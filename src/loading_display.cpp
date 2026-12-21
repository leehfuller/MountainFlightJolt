#include "loading_display.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <future>
#include <cstdio>
#include <cstring>
#include "arrival_shader.h"

namespace {
using Microsoft::WRL::ComPtr;
using Buffer = ComPtr<ID3D11Buffer>;
void check(HRESULT hr) {
    if (FAILED(hr))
        throw hr;
}

struct Pipeline {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    static ComPtr<ID3DBlob> compile(const char *entry, const char *profile) {
        ComPtr<ID3DBlob> code, error;
        HRESULT hr = D3DCompile(ARRIVAL_HLSL, std::strlen(ARRIVAL_HLSL), nullptr, nullptr, nullptr, entry, profile, 0, 0, &code, &error);
        if (FAILED(hr) && error)
            std::fprintf(stderr, "%s", static_cast<const char *>(error->GetBufferPointer()));
        check(hr);
        return code;
    }
    Pipeline(ID3D11Device *device, const char *vertex, const char *pixel, const D3D11_INPUT_ELEMENT_DESC *inputs = nullptr, unsigned count = 0) {
        auto v = compile(vertex, "vs_5_0"), p = compile(pixel, "ps_5_0");
        check(device->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs));
        check(device->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
        if (count)
            check(device->CreateInputLayout(inputs, count, v->GetBufferPointer(), v->GetBufferSize(), &layout));
    }
    void bind(ID3D11DeviceContext *ctx) const {
        ctx->IASetInputLayout(layout.Get());
        ctx->VSSetShader(vs.Get(), nullptr, 0);
        ctx->PSSetShader(ps.Get(), nullptr, 0);
    }
};

Buffer upload(ID3D11Device *device, const void *data, unsigned bytes) {
    Buffer buffer;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = data ? D3D11_BIND_VERTEX_BUFFER : D3D11_BIND_CONSTANT_BUFFER;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA initial{data};
    check(device->CreateBuffer(&desc, data ? &initial : nullptr, &buffer));
    return buffer;
}
struct Geometry {
    Buffer position, normal, uv, color;
    unsigned count;
    Geometry(ID3D11Device *device, const LoadingDisplay::MeshData &mesh)
        : position(upload(device, mesh.vertices, mesh.count * 12)), normal(upload(device, mesh.normals, mesh.count * 12)),
          uv(upload(device, mesh.uv, mesh.count * 8)), color(upload(device, mesh.colors, mesh.count * 4)), count(mesh.count) {}
    void draw(ID3D11DeviceContext *ctx) const {
        ID3D11Buffer *streams[]{position.Get(), normal.Get(), uv.Get(), color.Get()};
        const unsigned sizes[]{12, 12, 8, 4}, offsets[4]{};
        ctx->IASetVertexBuffers(0, 4, streams, sizes, offsets);
        ctx->Draw(count, 0);
    }
};

// Keep loading independent from the OpenGL driver's shader compilation and
// allocation locks. All D3D resources live only for the duration of generation.
void render(HWND parent, int w, int h, const LoadingDisplay::Assets &assets, const LoadingDisplay::Update &update, std::stop_token stop,
            std::promise<bool> &ready) {
    using Clock = std::chrono::steady_clock;
    // Compose directly over the game. The underlying OpenGL window keeps
    // presenting while the independently animated foreground fades away.
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx));
    ComPtr<IDXGIDevice> dxgi;
    check(device.As(&dxgi));
    dxgi->SetGPUThreadPriority(5);
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    check(dxgi->GetAdapter(&adapter));
    check(adapter->GetParent(IID_PPV_ARGS(&factory)));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = w;
    desc.Height = h;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    ComPtr<IDXGISwapChain1> chain;
    check(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &chain));
    ComPtr<IDCompositionDevice> compositor;
    ComPtr<IDCompositionTarget> targetWindow;
    ComPtr<IDCompositionVisual> layer;
    ComPtr<IDCompositionEffectGroup> fade;
    check(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&compositor)));
    check(compositor->CreateTargetForHwnd(parent, TRUE, &targetWindow));
    check(compositor->CreateVisual(&layer));
    check(compositor->CreateEffectGroup(&fade));
    check(layer->SetContent(chain.Get()));
    check(layer->SetEffect(fade.Get()));
    check(targetWindow->SetRoot(layer.Get()));
    float opacity = -1;
    ComPtr<ID3D11Texture2D> back, depth, plating;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> z;
    check(chain->GetBuffer(0, IID_PPV_ARGS(&back)));
    check(device->CreateRenderTargetView(back.Get(), nullptr, &target));
    D3D11_TEXTURE2D_DESC tex{};
    tex.Width = w;
    tex.Height = h;
    tex.MipLevels = tex.ArraySize = tex.SampleDesc.Count = 1;
    tex.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    tex.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    check(device->CreateTexture2D(&tex, nullptr, &depth));
    check(device->CreateDepthStencilView(depth.Get(), nullptr, &z));
    const D3D11_VIEWPORT area{0, 0, float(w), float(h), 0, 1};
    ctx->RSSetViewports(1, &area);
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    ComPtr<ID3D11RasterizerState> both;
    check(device->CreateRasterizerState(&raster, &both));
    ctx->RSSetState(both.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D11_BLEND_DESC mix{};
    auto &mode = mix.RenderTarget[0];
    mode.BlendEnable = TRUE;
    mode.SrcBlend = mode.SrcBlendAlpha = D3D11_BLEND_ONE;
    mode.DestBlend = mode.DestBlendAlpha = D3D11_BLEND_ONE;
    mode.BlendOp = mode.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    mode.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ComPtr<ID3D11BlendState> additive;
    check(device->CreateBlendState(&mix, &additive));

    tex.Width = assets.plateWidth;
    tex.Height = assets.plateHeight;
    tex.MipLevels = 0;
    tex.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    tex.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    tex.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    check(device->CreateTexture2D(&tex, nullptr, &plating));
    ctx->UpdateSubresource(plating.Get(), 0, nullptr, assets.plates, tex.Width * 4, 0);
    ComPtr<ID3D11ShaderResourceView> map;
    check(device->CreateShaderResourceView(plating.Get(), nullptr, &map));
    ctx->GenerateMips(map.Get());
    ctx->PSSetShaderResources(0, 1, map.GetAddressOf());
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    ComPtr<ID3D11SamplerState> repeat;
    check(device->CreateSamplerState(&sampler, &repeat));
    ctx->PSSetSamplers(0, 1, repeat.GetAddressOf());

    const D3D11_INPUT_ELEMENT_DESC mesh[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0},
                                             {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1},
                                             {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 2},
                                             {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 3}};
    const D3D11_INPUT_ELEMENT_DESC field[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
                                              {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1}};
    Pipeline model(device.Get(), "shipVS", "shipPS", mesh, 4), stars(device.Get(), "starVS", "starPS", field, 2), bar(device.Get(), "barVS", "barPS");
    Geometry hull(device.Get(), assets.hull), flames(device.Get(), assets.flames);
    const unsigned stride = 20, first = 0;
    Buffer points = upload(device.Get(), assets.stars, assets.count * stride);
    Buffer constants = upload(device.Get(), nullptr, sizeof(LoadingDisplay::Frame));
    ctx->VSSetConstantBuffers(0, 1, constants.GetAddressOf());
    ctx->PSSetConstantBuffers(0, 1, constants.GetAddressOf());

    const float night[]{0.008f, 0.016f, 0.051f, 1};
    auto last = Clock::now();
    bool initialized = false;
    while (!stop.stop_requested()) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        const auto now = Clock::now();
        auto frame = update(std::chrono::duration<float>(now - last).count(), w, h);
        last = now;
        ctx->UpdateSubresource(constants.Get(), 0, nullptr, &frame, 0, 0);
        ctx->ClearRenderTargetView(target.Get(), night);
        ctx->ClearDepthStencilView(z.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        ctx->OMSetBlendState(additive.Get(), nullptr, ~0u);
        stars.bind(ctx.Get());
        ctx->IASetVertexBuffers(0, 1, points.GetAddressOf(), &stride, &first);
        ctx->DrawInstanced(6, assets.count, 0, 0);
        ctx->OMSetRenderTargets(1, target.GetAddressOf(), z.Get());
        ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        model.bind(ctx.Get());
        hull.draw(ctx.Get());
        ctx->OMSetBlendState(additive.Get(), nullptr, ~0u);
        flames.draw(ctx.Get());
        ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        ctx->OMSetBlendState(nullptr, nullptr, ~0u);
        bar.bind(ctx.Get());
        ctx->Draw(6, 0);
        const auto status = chain->Present(1, 0);
        if (frame.opacity != opacity) {
            opacity = frame.opacity;
            if (FAILED(fade->SetOpacity(opacity)) || FAILED(compositor->Commit())) {
                if (!initialized) ready.set_value(false);
                return;
            }
        }
        if (opacity <= 0) break;
        if (FAILED(status)) {
            if (!initialized)
                ready.set_value(false);
            return;
        }
        if (!initialized) {
            ready.set_value(true);
            initialized = true;
        }
        if (status == DXGI_STATUS_OCCLUDED)
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}
} // namespace

bool LoadingDisplay::start(void *handle, const Assets &assets, const Update &update) {
    stop();
    HWND parent = static_cast<HWND>(handle);
    RECT bounds{};
    GetClientRect(parent, &bounds);
    std::promise<bool> ready;
    auto started = ready.get_future();
    finished = false;
    worker = std::jthread([this, parent, bounds, assets, update, signal = std::move(ready)](std::stop_token stop) mutable {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        try {
            render(parent, bounds.right, bounds.bottom, assets, update, stop, signal);
        } catch (HRESULT error) {
            std::fprintf(stderr, "Loading display error %08lx\n", error);
            signal.set_value(false);
        }
        finished = true;
    });
    // Service synchronous window notifications during graphics setup.
    while (started.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) {
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    }
    if (!started.get())
        stop();
    return running();
}
void LoadingDisplay::stop() {
    if (!worker.joinable())
        return;
    worker.request_stop();
    while (!finished) {
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        Sleep(1);
    }
    worker.join();
}
#else
void LoadingDisplay::stop() {}
bool LoadingDisplay::start(void *, const Assets &, const Update &) { return false; }
#endif

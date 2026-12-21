#pragma once
#include "ship.h"
#include "flight_controller.h"
#include "loading_display.h"
#include <cstring>
#include <random>
#include <chrono>
#include <atomic>

// The same chase view continues into orbit once the planet is ready.
class Arrival {
    struct Star {
        float angle, radius, speed, size;
        Color tint;
    };
    std::vector<Star> stars;
    double previous = 0;
    float age = 0;

    std::vector<Color> plating;
    std::atomic<float> completed{0}, opacity{1};
    float shown = 0;
    LoadingDisplay display;

    // Same device-pixel layout on both rendering paths.
    void bar(int w, int h, float dt) {
        shown += (completed.load() - shown) * (1 - std::exp(-7 * dt));
        const int length = std::min(w / 3, std::max(140, h / 4));
        const int thick = std::max(4, h / 160), margin = std::max(16, h / 25);
        const int x = w - margin - length, fill = int(std::lround(length * shown));
        glEnable(GL_SCISSOR_TEST);
        const auto rect = [](int left, int bottom, int width, int height, float r, float g, float b) {
            glScissor(left, bottom, width, height);
            glClearColor(r, g, b, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        };
        rect(x, margin, length, thick, 0.12f, 0.20f, 0.26f);
        rect(x, margin, fill, thick, 0.20f, 0.86f, 0.83f);
        if (fill > 2)
            rect(x + fill - 2, margin, 2, thick, 0.86f, 1, 1);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.008f, 0.016f, 0.051f, 1);
    }
    static float ease(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t*t*(3 - 2*t);
    }
    float drift() const { return 1 - ease((shown - 0.45f) / 0.30f); }
    float bankAngle() const { return drift() * (0.28f * std::exp(-age * 1.55f) + 0.035f * std::sin(age * 1.3f)); }
    Camera3D chaseView(int w, int h) const {
        // In ship-local coordinates, use exactly the view the player will inherit.
        FlightController level;
        level.yaw = level.pitch = 0;
        ChaseCamera chase;
        lockCamera(chase, level);
        Camera3D camera = chase.update(level, {}, SPEED, false, 0, [](float, float) { return -30000.0f; });
        camera.position = Vector3Lerp(camera.position, {22, 28, -10}, drift() * std::exp(-age * 1.55f));
        camera.fovy = ChaseCamera::fitted(camera.fovy, float(w) / std::max(1, h));
        return camera;
    }

public:
    static constexpr float SPEED = 1800, DURATION = 4.2f;
    static void lockCamera(ChaseCamera& chase, const FlightController& flight) {
        chase.snap(flight);
        chase.speed = std::sqrt(SPEED / FlightController::MAX_SPEED);
    }
    float pitch() const {
        const float t = ease((DURATION - remaining - 0.35f) / (DURATION - 0.35f));
        return Lerp(0.36f, -1.14f, t);
    }
    float foreground() const { return 1 - ease((DURATION - remaining - 0.15f) / 1.65f); }
    void presented() { opacity.store(foreground()); }
    bool independent() const { return display.running(); }
    // Called in member initialization order as the scene renderers are built.
    template <class T> T beginStage(float part) {
        advance(part);
        return T{};
    }
    void advance(float part) { completed.store(part); }
    void finish() {
        advance(1);
        remaining = DURATION;
    }
    void start(const ShipModel &ship) {
        display.stop();
        reset();
#ifdef _WIN32
        if (plating.empty()) {
            Image image = LoadImageFromTexture(ship.plates);
            if (!image.data)
                return;
            ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            const auto *pixels = static_cast<const Color *>(image.data);
            plating.assign(pixels, pixels + image.width * image.height);
            UnloadImage(image);
        }
        const auto mesh = [](const Mesh &m) {
            return LoadingDisplay::MeshData{m.vertices, m.normals, m.texcoords, m.colors, unsigned(m.vertexCount)};
        };
        static_assert(sizeof(Star) == 20);
        const LoadingDisplay::Assets assets{
            mesh(ship.hull), mesh(ship.flames),     plating.data(), unsigned(ship.plates.width), unsigned(ship.plates.height),
            stars.data(),    unsigned(stars.size())};
        if (!display.start(GetWindowHandle(), assets, [this](float dt, int w, int h) {
                age += std::min(dt, 0.020f);
                shown += (completed.load() - shown) * (1 - std::exp(-7 * dt));
                const Camera3D camera = chaseView(w, h);
                const SceneView view = SceneView::make({0, PLANET_RADIUS + 80000, 0}, {}, camera, w, h, 1, age);
                const Matrix rotation = MatrixRotateZ(-bankAngle());
                const Vector3 eye = Vector3Transform(camera.position, MatrixTranspose(rotation));
                const Matrix world = MatrixMultiply(rotation, MatrixTranslate(-camera.position.x, -camera.position.y, -camera.position.z));
                const float16 matrix = MatrixToFloatV(MatrixMultiply(world, view.viewProjection));
                LoadingDisplay::Frame frame{{}, {-eye.x, -eye.y, -eye.z}, age, float(w), float(h), shown, opacity.load()};
                std::memcpy(frame.matrix, matrix.v, sizeof(frame.matrix));
                return frame;
            }))
            TraceLog(LOG_WARNING, "Arrival using the main graphics context");
#else
        (void)ship;
#endif
    }


    float remaining = 0;

    Arrival() {
        std::mt19937 rng(713);
        std::uniform_real_distribution<float> unit(0, 1);
        for (int i = 0; i < 3600; ++i) {
            Color tint = i % 9 == 0 ? Color{255, 211, 164, 255} : i % 3 == 0 ? Color{154, 203, 255, 255} : Color{222, 235, 255, 255};
            stars.push_back({unit(rng) * 2 * PI, unit(rng), 0.035f + unit(rng) * 0.085f, unit(rng), tint});
        }
    }
    void reset() {
        previous = GetTime();
        age = remaining = shown = 0;
        opacity.store(1);
        advance(0.025f);
    }
    void sky() {
        const float x = GetScreenWidth() * 0.5f, y = GetScreenHeight() * 0.5f;
        const float reach = std::hypot(x, y);
        for (const Star &star : stars) {
            const float phase = std::fmod(star.radius + age * star.speed, 1.0f);
            const float r = reach * std::sqrt(phase);
            const float a = star.angle + age * 0.095f;
            const Vector2 p{x + std::cos(a) * r, y + std::sin(a) * r};
            if (p.x < -8 || p.x > 2 * x + 8 || p.y < -8 || p.y > 2 * y + 8)
                continue;
            const float alpha = std::min(1.0f, phase * 24) * (0.22f + 0.75f * star.size);
            const float size = std::max(0.65f, y / 390 * (0.4f + star.size * star.size * phase));
            if (star.size > 0.965f)
                DrawCircleV(p, size * 3, Fade(star.tint, alpha * 0.13f));
            DrawCircleV(p, size, Fade(star.tint, alpha));
        }
    }
    void draw(ShipModel &ship, const AtmosphereRenderer &air) {
        const double now = GetTime();
        const float elapsed = float(now - previous);
        age += std::min(elapsed, 0.08f);
        previous = now;
        glViewport(0, 0, GetRenderWidth(), GetRenderHeight());
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        restoreRaylibState();
        ClearBackground({2, 4, 13, 255});
        sky();
        const float bank = bankAngle();
        const Vector3 up{std::sin(bank), std::cos(bank), 0}, nose{0, 0, 1};
        const ShipAxes axes{Vector3CrossProduct(nose, up), up, nose};
        Camera3D camera = chaseView(GetRenderWidth(), GetRenderHeight());
        SceneView view = SceneView::make({0, PLANET_RADIUS + 80000, 0}, {}, camera, GetRenderWidth(), GetRenderHeight(), 1, age);
        view.sun = Vector3Normalize({-0.6f, 0.7f, -0.4f});
        const Vector3 at = Vector3Negate(camera.position);
        rlDrawRenderBatchActive();
        glViewport(0, 0, view.width, view.height);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        ship.draw(view, air, at, axes, 1, 0.7f, {}, false, true);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        ship.draw(view, air, at, axes, 1, 0.7f, {}, true, true);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        restoreRaylibState();
        bar(view.width, view.height, elapsed);
    }
};

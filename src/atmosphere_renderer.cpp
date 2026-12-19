#include "atmosphere_renderer.h"
#include "sky_shaders.h"
#include "weather.h"

namespace {
constexpr int VOLUME_WIDTH = 64, VOLUME_HEIGHT = 40, VOLUME_SLICES = 32;
constexpr int NOISE_SIZE = 128;
constexpr int WEATHER_SIZE = 256; // Along a face of the cube, so half a kilometre per pixel.
constexpr int SAMPLES = 4;

unsigned makeTexture3D(int width, int height, int depth, int internal, unsigned wrap) {
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_3D, id);
    glTexImage3D(GL_TEXTURE_3D, 0, internal, width, height, depth, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (const unsigned axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, axis, int(wrap));
    glBindTexture(GL_TEXTURE_3D, 0);
    return id;
}
} // namespace

AtmosphereRenderer::AtmosphereRenderer()
    : weatherShader(FULLSCREEN_VERTEX_SHADER, WEATHER_SHADER, "the weather"), airVolume(FULLSCREEN_VERTEX_SHADER, AIR_VOLUME_SHADER, "the air"), sky(FULLSCREEN_VERTEX_SHADER, SKY_SHADER, "the sky"),
      clouds(FULLSCREEN_VERTEX_SHADER, CLOUD_SHADER, "the clouds"), composite(FULLSCREEN_VERTEX_SHADER, COMPOSITE_SHADER, "the clouds in front"), present(FULLSCREEN_VERTEX_SHADER, PRESENT_SHADER, "the final picture") {
    const GpuShader sunlightShader(FULLSCREEN_VERTEX_SHADER, SUNLIGHT_SHADER, "sunlight"), bounceShader(FULLSCREEN_VERTEX_SHADER, BOUNCE_SHADER, "scattered light"),
        noiseShader(FULLSCREEN_VERTEX_SHADER, CLOUD_NOISE_SHADER, "cloud shapes");
    sunlight = makeTexture2D(512, 64, GL_RGBA16F, GL_RGBA, GL_FLOAT);
    bounce = makeTexture2D(32, 32, GL_RGBA16F, GL_RGBA, GL_FLOAT);
    volume = makeTexture3D(VOLUME_WIDTH, VOLUME_HEIGHT, VOLUME_SLICES, GL_RGBA16F, GL_CLAMP_TO_EDGE);
    noise = makeTexture3D(NOISE_SIZE, NOISE_SIZE, NOISE_SIZE, GL_RGBA8, GL_REPEAT);
    glGenTextures(1, &weatherMap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, weatherMap);
    for (int face = 0; face < 6; ++face) glTexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_RGBA16F, WEATHER_SIZE, WEATHER_SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    for (const unsigned axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, axis, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glGenFramebuffers(1, &work);
    glBindFramebuffer(GL_FRAMEBUFFER, work);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sunlight, 0);
    glViewport(0, 0, 512, 64);
    sunlightShader.use();
    drawFullscreen();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bounce, 0);
    glViewport(0, 0, 32, 32);
    bounceShader.texture("sunlightMap", SLOT_SUNLIGHT, sunlight);
    drawFullscreen();
    glViewport(0, 0, NOISE_SIZE, NOISE_SIZE);
    noiseShader.set("size", float(NOISE_SIZE));
    for (int i = 0; i < NOISE_SIZE; ++i) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, noise, 0, i);
        noiseShader.set("slice", float(i));
        drawFullscreen();
    }
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_3D, noise);
    glGenerateMipmap(GL_TEXTURE_3D);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glBindTexture(GL_TEXTURE_3D, 0);
    restoreRaylibState(SLOT_COUNT);
    glEnable(GL_BLEND);
    if (!ok) throw std::runtime_error("This graphics card or driver could not make the sky");
}

AtmosphereRenderer::~AtmosphereRenderer() {
    freeTargets();
    for (const unsigned id : {sunlight, bounce, volume, noise, weatherMap}) glDeleteTextures(1, &id);
    glDeleteFramebuffers(1, &work);
}

void AtmosphereRenderer::freeTargets() {
    if (!sceneBuffer) return;
    glDeleteFramebuffers(1, &sceneBuffer); glDeleteFramebuffers(1, &plainBuffer);
    glDeleteRenderbuffers(1, &sceneColor); glDeleteRenderbuffers(1, &sceneDepth);
    for (const unsigned id : {plainColor, plainDepth, cloudColor}) glDeleteTextures(1, &id);
    sceneBuffer = 0;
}

void AtmosphereRenderer::resize(int newWidth, int newHeight) {
    if (sceneBuffer && newWidth == width && newHeight == height) return;
    freeTargets();
    width = newWidth; height = newHeight;
    glGenFramebuffers(1, &sceneBuffer);
    glGenRenderbuffers(1, &sceneColor); glGenRenderbuffers(1, &sceneDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_DEPTH_COMPONENT32F, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sceneColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    plainColor = makeTexture2D(width, height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
    plainDepth = makeTexture2D(width, height, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, GL_NEAREST);
    cloudColor = makeTexture2D((width + 1) / 2, (height + 1) / 2, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST);
    glGenFramebuffers(1, &plainBuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, plainBuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, plainColor, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, plainDepth, 0);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) throw std::runtime_error("This graphics card or driver could not make the picture for the scene");
}

void AtmosphereRenderer::apply(const GpuShader& shader, const SceneView& view) const {
    shader.set("viewProjection", view.viewProjection);
    shader.set("sunDir", view.sun);
    shader.set("camUp", view.frame.toLocal(normalize(view.eye)));
    shader.set("camRadius", float(length(view.eye)));
    shader.set("camPlanet", toFloat(view.eye));
    shader.set("toPlanet", toFloat(view.frame.x), toFloat(view.frame.y), toFloat(view.frame.z));
    shader.set("screen", Vector2{float(view.width), float(view.height)});
    shader.set("time", view.time);
    shader.texture("sunlightMap", SLOT_SUNLIGHT, sunlight);
    shader.texture("airVolume", SLOT_AIR, volume, GL_TEXTURE_3D);
    shader.texture("cloudNoise", SLOT_CLOUDS, noise, GL_TEXTURE_3D);
    shader.texture("weatherMap", SLOT_WEATHER, weatherMap, GL_TEXTURE_CUBE_MAP);
    shader.set("cloudTurn", cloudTurn);
    shader.set("cloudTime", cloudTime);
    shader.set("lightning", lightning);
}

void AtmosphereRenderer::setWeather(const WeatherSystem& weather, const SceneView& view, bool newWorld) {
    cloudTurn = {float(std::cos(weather.turned())), float(std::sin(weather.turned()))};
    cloudTime = float(weather.time());
    lightning = 0;
    for (size_t i = 0; i < 6; ++i) {
        flashes[i] = {0, 0, 0, 0};
        if (i >= weather.lightning().size()) continue;
        const Lightning& l = weather.lightning()[i];
        const Vector3 at = view.relative(l.from);
        flashes[i] = {at.x, at.y, at.z, 5 * std::max(l.power(), 0.0f)};
        lightning += std::max(l.power(), 0.0f) * 0.9f / (1 + Vector3LengthSqr(at) / 4e7f);
    }
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_FRAMEBUFFER, work);
    glViewport(0, 0, WEATHER_SIZE, WEATHER_SIZE);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    Vector4 storms[WeatherSystem::STORMS];
    float strengths[WeatherSystem::STORMS];
    for (int i = 0; i < WeatherSystem::STORMS; ++i) {
        const Storm& s = weather.storms()[size_t(i)];
        storms[i] = {float(s.middle.x), float(s.middle.y), float(s.middle.z), s.radius};
        strengths[i] = s.strength();
    }
    weatherShader.texture("cloudNoise", SLOT_CLOUDS, noise, GL_TEXTURE_3D);
    weatherShader.set("storms", storms, WeatherSystem::STORMS);
    weatherShader.set("strengths", reinterpret_cast<const Vector4*>(strengths), WeatherSystem::STORMS / 4);
    weatherShader.set("cubeSize", float(WEATHER_SIZE));
    weatherShader.set("cloudTime", cloudTime);
    for (int i = 0; i < (newWorld ? 6 : 1); ++i, nextFace = (nextFace + 1) % 6) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + nextFace), weatherMap, 0);
        weatherShader.set("cubeFace", nextFace);
        drawFullscreen();
    }
}

void AtmosphereRenderer::setRays(const GpuShader& shader, const SceneView& view) const {
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(view.forward, view.camera.up)), up = Vector3CrossProduct(right, view.forward);
    const float tall = std::tan(view.camera.fovy * DEG2RAD / 2), wide = tall * float(view.width) / float(view.height);
    shader.set("rayX", Vector3Scale(right, wide));
    shader.set("rayY", Vector3Scale(up, tall));
    shader.set("rayZ", view.forward);
    shader.texture("bounceMap", 0, bounce);
}

void AtmosphereRenderer::begin(const SceneView& view) {
    rlDrawRenderBatchActive();
    resize(view.width, view.height);
    glBindFramebuffer(GL_FRAMEBUFFER, work);
    glViewport(0, 0, VOLUME_WIDTH, VOLUME_HEIGHT);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    apply(airVolume, view);
    airVolume.texture("airVolume", SLOT_AIR, 0, GL_TEXTURE_3D); // It is being drawn to.
    setRays(airVolume, view);
    airVolume.set("volumeSize", Vector2{float(VOLUME_WIDTH), float(VOLUME_HEIGHT)});
    for (int i = 0; i < VOLUME_SLICES; ++i) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, volume, 0, i);
        airVolume.set("slice", float(i));
        drawFullscreen();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glViewport(0, 0, width, height);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// From four samples per pixel to one, so that shaders can read it.
void AtmosphereRenderer::resolve() const {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneBuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, plainBuffer);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}
void AtmosphereRenderer::drawSky(const SceneView& view) const {
    apply(sky, view);
    setRays(sky, view);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    drawFullscreen();
    resolve();

    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, work);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, cloudColor, 0);
    glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
    apply(clouds, view);
    setRays(clouds, view);
    clouds.texture("depthMap", 1, plainDepth);
    clouds.set("flashes", flashes, 6);
    drawFullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glViewport(0, 0, width, height);
    apply(composite, view);
    composite.texture("sceneMap", 0, plainColor);
    composite.texture("depthMap", 1, plainDepth);
    composite.texture("cloudMap", 2, cloudColor);
    drawFullscreen();

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
void AtmosphereRenderer::finish(const SceneView& view, float flash) const {
    resolve();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    present.texture("sceneMap", 0, plainColor);
    present.set("screen", Vector2{float(view.width), float(view.height)});
    present.set("flash", flash);
    drawFullscreen();
    restoreRaylibState(SLOT_COUNT);
    glEnable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

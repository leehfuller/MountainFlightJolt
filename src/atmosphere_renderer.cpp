#include "atmosphere_renderer.h"
#include "sky_shaders.h"
#include "weather.h"

namespace {
constexpr int VOLUME_WIDTH = 64, VOLUME_HEIGHT = 40, VOLUME_SLICES = 32;
constexpr int NOISE_SIZE = 128;
constexpr int WEATHER_SIZE = 1024; // Along a face of the cube, so a quarter of a kilometre per pixel.
constexpr int WEATHER_PARTS = 8;   // A face takes this many frames.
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
      clouds(FULLSCREEN_VERTEX_SHADER, CLOUD_SHADER, "the clouds"), cloudHistory(FULLSCREEN_VERTEX_SHADER, CLOUD_HISTORY_SHADER, "the sharp clouds"), composite(FULLSCREEN_VERTEX_SHADER, COMPOSITE_SHADER, "the clouds in front"), present(FULLSCREEN_VERTEX_SHADER, PRESENT_SHADER, "the final picture"),
      deep(FULLSCREEN_VERTEX_SHADER, DEEP_SHADER, "the deep sea"), shafts(FULLSCREEN_VERTEX_SHADER, SHAFT_SHADER, "rays of light in the sea") {
    const GpuShader sunlightShader(FULLSCREEN_VERTEX_SHADER, SUNLIGHT_SHADER, "sunlight"), bounceShader(FULLSCREEN_VERTEX_SHADER, BOUNCE_SHADER, "scattered light"),
        noiseShader(FULLSCREEN_VERTEX_SHADER, CLOUD_NOISE_SHADER, "cloud shapes");
    sunlight = makeTexture2D(512, 64, GL_RGBA16F, GL_RGBA, GL_FLOAT);
    bounce = makeTexture2D(32, 32, GL_RGBA16F, GL_RGBA, GL_FLOAT);
    volume = makeTexture3D(VOLUME_WIDTH, VOLUME_HEIGHT, VOLUME_SLICES, GL_RGBA16F, GL_CLAMP_TO_EDGE);
    noise = makeTexture3D(NOISE_SIZE, NOISE_SIZE, NOISE_SIZE, GL_RGBA16, GL_REPEAT);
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
        if ((i + 1) % 8 == 0) glFinish();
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
    for (const unsigned id : {plainColor, plainDepth, cloudColor, cloudDistance, cloudFull[0], cloudFull[1], cloudDepth[0], cloudDepth[1]}) glDeleteTextures(1, &id);
    for (const unsigned id : {tracePass, historyPass[0], historyPass[1]}) glDeleteFramebuffers(1, &id);
    sceneBuffer = 0;
}

// The targets are as large as the window. If the scene is drawn with fewer pixels, it fills only a corner of them, because making new
// targets takes long enough to be seen.
void AtmosphereRenderer::resize(const SceneView& view) {
    if (view.width != width || view.height != height) keepClouds = 0;
    width = view.width; height = view.height;
    if (sceneBuffer && view.windowWidth == fullWidth && view.windowHeight == fullHeight) return;
    freeTargets();
    fullWidth = view.windowWidth; fullHeight = view.windowHeight;
    makeTargets(fullWidth, fullHeight);
}
void AtmosphereRenderer::makeTargets(int w, int h) {
    glGenFramebuffers(1, &sceneBuffer);
    glGenRenderbuffers(1, &sceneColor); glGenRenderbuffers(1, &sceneDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGB10_A2, w, h); // Finer steps than 8 bits, or dark skies show bands.
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_DEPTH_COMPONENT32F, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sceneColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    plainColor = makeTexture2D(w, h, GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV);
    plainDepth = makeTexture2D(w, h, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, GL_NEAREST);
    cloudColor = makeTexture2D((w + 1) / 2, (h + 1) / 2, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_NEAREST);
    cloudDistance = makeTexture2D((w + 1) / 2, (h + 1) / 2, GL_R16F, GL_RED, GL_FLOAT, GL_NEAREST);
    const auto makePass = [&](unsigned& pass, unsigned first, unsigned second) {
        const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glGenFramebuffers(1, &pass);
        glBindFramebuffer(GL_FRAMEBUFFER, pass);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, first, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, second, 0);
        glDrawBuffers(2, both);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    };
    makePass(tracePass, cloudColor, cloudDistance);
    for (int i = 0; i < 2; ++i) {
        cloudFull[i] = makeTexture2D(w, h, GL_RGBA16F, GL_RGBA, GL_FLOAT);
        cloudDepth[i] = makeTexture2D(w, h, GL_R16F, GL_RED, GL_FLOAT, GL_NEAREST);
        makePass(historyPass[i], cloudFull[i], cloudDepth[i]);
    }
    keepClouds = 0;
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
    const float warm = float(std::clamp(1.15 - 1.9 * std::pow(view.eye.y / length(view.eye), 2), 0.0, 1.0)); // Blue-green in the tropics.
    shader.set("seaTint", Vector3Lerp({0.010f, 0.052f, 0.078f}, {0.011f, 0.088f, 0.100f}, warm));
    shader.set("lampAt", view.lampAt);
    shader.set("lampDir", view.lampDir);
    shader.set("lampPower", view.lampPower);
}

void AtmosphereRenderer::setWeather(const WeatherSystem& weather, const SceneView& view, bool newWorld) {
    cloudTurn = {float(std::cos(weather.turned())), float(std::sin(weather.turned()))};
    cloudTime = float(weather.time());
    keepClouds = newWorld || lastView.underSea() || length(view.eye - lastView.eye) > 1500 ? 0.0f : 1.0f;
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
    weatherShader.set("cyclones", weather.cyclones().data(), WeatherSystem::CYCLONES);
    weatherShader.set("cubeSize", float(WEATHER_SIZE));
    glEnable(GL_SCISSOR_TEST);
    if (newWorld) nextPart = 0;
    for (int i = 0; i < (newWorld ? 6 * WEATHER_PARTS : 1); ++i, nextPart = (nextPart + 1) % (6 * WEATHER_PARTS)) {
        if (nextPart == 0) mapTime = cloudTime; // The whole map shows one moment, or the parts would not fit together.
        weatherShader.set("cloudTime", mapTime);
        glScissor(0, nextPart % WEATHER_PARTS * (WEATHER_SIZE / WEATHER_PARTS), WEATHER_SIZE, WEATHER_SIZE / WEATHER_PARTS);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + nextPart / WEATHER_PARTS), weatherMap, 0);
        weatherShader.set("cubeFace", nextPart / WEATHER_PARTS);
        drawFullscreen();
    }
    glDisable(GL_SCISSOR_TEST);
}

void AtmosphereRenderer::setRays(const GpuShader& shader, const SceneView& view) const {
    shader.set("rayX", Vector3Scale(view.right, view.wide));
    shader.set("rayY", Vector3Scale(view.up, view.tall));
    shader.set("rayZ", view.forward);
    shader.texture("bounceMap", 0, bounce);
}

void AtmosphereRenderer::begin(const SceneView& view) {
    rlDrawRenderBatchActive();
    resize(view);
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
    // What is behind the waves where nothing solid is: the sky from below, and deep water from above.
    const bool under = view.underSea();
    const float day = std::clamp((float(dot(normalize(view.eye), SUN_DIRECTION)) + 0.14f) / 0.4f, 0.08f, 1.0f);
    glClearColor((under ? 0.50f : 0.08f) * day, (under ? 0.72f : 0.25f) * day, (under ? 0.86f : 0.31f) * day, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

// From four samples per pixel to one, so that shaders can read it.
void AtmosphereRenderer::resolve() const {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneBuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, plainBuffer);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
}
void AtmosphereRenderer::drawDeep(const SceneView& view) {
    apply(deep, view);
    setRays(deep, view);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    drawFullscreen();
    resolve();
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    apply(shafts, view);
    setRays(shafts, view);
    shafts.texture("depthMap", 1, plainDepth);
    drawFullscreen();
    glEnable(GL_DEPTH_TEST);
    lastView = view;
}
void AtmosphereRenderer::drawSky(const SceneView& view) {
    if (view.underSea()) { drawDeep(view); return; }
    apply(sky, view);
    setRays(sky, view);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    drawFullscreen();
    resolve();

    glDisable(GL_DEPTH_TEST);
    constexpr Vector2 ORDER[] = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const Vector2 traced = ORDER[cloudFrame % 4];
    const int now = cloudFrame % 2, before = 1 - now;
    glBindFramebuffer(GL_FRAMEBUFFER, tracePass);
    glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
    apply(clouds, view);
    setRays(clouds, view);
    clouds.texture("depthMap", 1, plainDepth);
    clouds.set("flashes", flashes, 6);
    clouds.set("traced", traced);
    clouds.set("frameNumber", cloudFrame % 64);
    drawFullscreen();

    glBindFramebuffer(GL_FRAMEBUFFER, historyPass[now]);
    glViewport(0, 0, width, height);
    apply(cloudHistory, view);
    setRays(cloudHistory, view);
    cloudHistory.texture("depthMap", 1, plainDepth);
    cloudHistory.texture("cloudMap", 2, cloudColor);
    cloudHistory.texture("distanceMap", 3, cloudDistance);
    cloudHistory.texture("historyMap", 4, cloudFull[before]);
    cloudHistory.texture("historyDepth", 5, cloudDepth[before]);
    cloudHistory.set("lastViewProjection", lastView.viewProjection);
    cloudHistory.set("lastToPlanet", toFloat(lastView.frame.x), toFloat(lastView.frame.y), toFloat(lastView.frame.z));
    cloudHistory.set("moved", toFloat(view.eye - lastView.eye));
    cloudHistory.set("traced", traced);
    cloudHistory.set("keep", keepClouds * (1 - 0.5f * std::min(lightning, 1.0f))); // Lightning must not leave a trail.
    drawFullscreen();
    lastView = view;
    ++cloudFrame;
    glBindFramebuffer(GL_FRAMEBUFFER, sceneBuffer);
    glViewport(0, 0, width, height);
    composite.texture("sceneMap", 0, plainColor);
    composite.texture("cloudMap", 2, cloudFull[now]);
    drawFullscreen();

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
void AtmosphereRenderer::finish(const SceneView& view, float flash, float wet, bool offscreen, float opacity) const {
    resolve();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    // During warm-up the loading context owns the window. Reuse the multisample
    // target after resolving to exercise the presentation shader offscreen.
    glBindFramebuffer(GL_FRAMEBUFFER, offscreen ? sceneBuffer : 0);
    glViewport(0, 0, view.windowWidth, view.windowHeight);
    present.texture("sceneMap", 0, plainColor);
    present.set("window", Vector2{float(view.windowWidth), float(view.windowHeight)});
    present.set("screen", Vector2{float(view.width), float(view.height)});
    Vector2 at{};
    const float facing = Vector3DotProduct(view.sun, view.forward), out = std::clamp(float(altitudeOf(view.eye) - 9000) / 40000, 0.0f, 1.0f);
    const bool ahead = facing > 0.2f && !view.underSea() && view.onScreen(Vector3Scale(view.sun, 1000), at);
    const float margin = ahead ? std::clamp(1 + std::min({at.x, at.y, float(view.width) - at.x, float(view.height) - at.y}) / (0.15f * float(view.height)), 0.0f, 1.0f) : 0.0f; // Fades just outside the screen.
    const Vector4 sunAt{at.x, float(view.height) - at.y, 0.0095f / view.tall * float(view.height) / 2, margin * (0.45f + 0.55f * out)};
    present.set("sunAt", &sunAt, 1);
    Vector4 lens{};
    float lensDistance = 0;
    if (Vector2 middle{}; view.lensRadius > 0 && view.onScreen(view.lensAt, middle)) {
        lensDistance = Vector3DotProduct(view.lensAt, view.forward);
        lens = {middle.x, float(view.height) - middle.y, view.lensRadius / lensDistance / view.tall * float(view.height) / 2, lensDistance + view.lensRadius * 1.6f};
        if (lensDistance < view.lensRadius) lens.z = 0;
    }
    Vector4 flame{-1e5f, -1e5f, -1e5f, -1e5f};
    if (Vector2 a{}, b{}; lens.z > 0 && view.onScreen(view.flameFrom, a)) {
        if (!view.onScreen(view.flameTo, b)) b = a;
        flame = {a.x, float(view.height) - a.y, b.x, float(view.height) - b.y};
    }
    present.set("flame", &flame, 1);
    present.texture("depthMap", 1, plainDepth);
    present.set("lens", &lens, 1);
    present.set("flash", flash);
    present.set("wet", wet);
    present.set("time", std::fmod(view.time, 600.0f));
    if (opacity < 1) {
        glEnable(GL_BLEND);
        glBlendColor(0, 0, 0, opacity);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
    }
    drawFullscreen();
    if (opacity < 1) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (offscreen) glBindFramebuffer(GL_FRAMEBUFFER, 0);
    restoreRaylibState(SLOT_COUNT);
    glEnable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

// The air: scattered sunlight, the sky, and clouds that know what is in front of them. It also owns the picture that
// the scene is drawn into, because the clouds need its depth.
#pragma once
#include "scene_view.h"

class WeatherSystem;

class AtmosphereRenderer {
public:
    AtmosphereRenderer(); // Needs an open window. Throws std::runtime_error on failure.
    ~AtmosphereRenderer();
    AtmosphereRenderer(const AtmosphereRenderer&) = delete;
    AtmosphereRenderer& operator=(const AtmosphereRenderer&) = delete;

    // Tells the clouds about the storms. Call before begin(). A new world needs the whole map at once.
    void setWeather(const WeatherSystem& weather, const SceneView& view, bool newWorld);

    // One picture: begin(), all the solid things, drawSky(), all the see-through things, finish().
    void begin(const SceneView& view);
    // Adds the sky, and the clouds that are in front of the solid things. Afterwards OpenGL is ready for see-through
    // things: shaders give colours that are already multiplied by their alpha.
    void drawSky(const SceneView& view);
    // Puts the picture on the screen. `flash` (0 to 1) reddens the edges, and `wet` (0 to 1) leaves water on the window.
    void finish(const SceneView& view, float flash, float wet, bool offscreen = false, float opacity = 1) const;
    // Gives a shader built on SCENE_GLSL everything it needs about the frame and the air.
    void apply(const GpuShader& shader, const SceneView& view) const;

private:
    void resize(const SceneView& view);
    void makeTargets(int w, int h);
    void freeTargets();
    void setRays(const GpuShader& shader, const SceneView& view) const;

    void drawDeep(const SceneView& view); // Instead of the sky, when the camera is under water.
    void resolve() const;

    GpuShader weatherShader, airVolume, sky, clouds, cloudHistory, composite, present, deep, shafts;
    unsigned sunlight = 0, bounce = 0, volume = 0, noise = 0, weatherMap = 0;
    unsigned work = 0;                                        // Framebuffer for all the small passes.
    unsigned sceneBuffer = 0, sceneColor = 0, sceneDepth = 0; // With four samples per pixel.
    unsigned plainBuffer = 0, plainColor = 0, plainDepth = 0; // The same with one.
    unsigned cloudColor = 0, cloudDistance = 0;                // What is traced in this frame, at half the size.
    unsigned cloudFull[2]{}, cloudDepth[2]{};                 // The full picture of the clouds, for this frame and the last.
    unsigned tracePass = 0, historyPass[2]{};                 // Their framebuffers.
    int cloudFrame = 0;
    float keepClouds = 0;                                     // 0 after a jump, when the last frame is of no use.
    SceneView lastView;
    int width = 0, height = 0;         // Of the picture,
    int fullWidth = 0, fullHeight = 0; // and of the targets that it is drawn into.
    int nextPart = 0;                                         // Which part of the weather map is made next. One per frame.
    float mapTime = 0;                                        // The moment that the map shows.
    Vector2 cloudTurn{1, 0};
    float cloudTime = 0, lightning = 0;
    Vector4 flashes[6]{};
};

// Draws the buildings, traffic and lights of the cities. Everything is made of a few shapes that the graphics card repeats many
// thousand times, with windows, shop fronts and roofs painted by a shader.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"

class CityRenderer {
public:
    CityRenderer(); // Needs an open window. Throws std::runtime_error on failure.
    ~CityRenderer();
    CityRenderer(const CityRenderer&) = delete;
    CityRenderer& operator=(const CityRenderer&) = delete;

    void clear(); // Call before the cities go away.
    // Call once per frame before drawing: finds the cities in sight, and tells the view about the nearest one and its shadows.
    void prepare(const TerrainSystem& terrain, SceneView& view);
    void draw(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, unsigned rockTexture);
    void drawLights(const SceneView& view, const AtmosphereRenderer& air); // See-through. After the sky.

private:
    struct Loaded { const City* city; unsigned buffers[3]{}, partArrays[PART_SHAPES]{}, carArray = 0, lightArray = 0; double away = 0; };
    struct Solid { unsigned array = 0, buffer = 0; int count = 0; };
    void load(const Cities& cities);
    void free();
    void place(const GpuShader& shader, const SceneView& view, const City& city) const;
    void castShadows(const Loaded& l);

    GpuShader walls, shadows, cars, lights;
    Solid shapes[PART_SHAPES], carShape;
    std::vector<Loaded> loaded;
    std::vector<const Loaded*> seen; // In this frame, nearest first.
    const City* shadowed = nullptr;  // Whose shadows are in the map.
    unsigned shadowMap = 0, shadowBuffer = 0, skins = 0;
    Matrix sunMatrix{};              // From city metres to the shadow map.
};

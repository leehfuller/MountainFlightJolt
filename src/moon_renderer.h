// Draws the moon: its ground and rocks, and the colonies with their shadows and lamps.
#pragma once
#include "atmosphere_renderer.h"
#include "colony.h"

#include <memory>

// The moon of one world.
struct Moon {
    MoonShape shape;
    std::vector<Colony> colonies;
    Texture2D map{};              // All of it, like the map of the planet.
    explicit Moon(uint32_t seed); // Needs an open window.
    ~Moon() { UnloadTexture(map); }
    Moon(const Moon&) = delete;
    Moon& operator=(const Moon&) = delete;
    const Colony* nearest(Vec3d place) const; // The nearest colony, or null far from the moon.
    double heightAt(Vec3d place) const { const Vec3d p = place - MOON_PLACE; return MOON_RADIUS + shape.heightAt(normalize(p)); } // Of the ground there, from the middle.
    double above(Vec3d place) const { return length(place - MOON_PLACE) - heightAt(place); }
    float sunlightAt(Vec3d place) const { return shape.sunlightAt(normalize(place - MOON_PLACE), heightOverMoon(place)); }
};

class MoonRenderer {
public:
    MoonRenderer(); // Needs an open window and assets/hull.png. Throws std::runtime_error on failure.
    ~MoonRenderer();
    MoonRenderer(const MoonRenderer&) = delete;
    MoonRenderer& operator=(const MoonRenderer&) = delete;

    void show(const Moon* moon);                // Another world, or none.
    void prepare(Vec3d eye);                    // Waits for the ground around a place.
    void update(const SceneView& view, Vec3d velocity, Vec3d ship, double time); // Call once per frame, before drawing starts.
    void draw(const SceneView& view, const AtmosphereRenderer& air) const;
    void drawGlow(const SceneView& view, const AtmosphereRenderer& air) const; // The lamps, after the sky.
    std::vector<LunarBuilder::Solid> solids(const Colony& colony) const; // Boxes along the axes of the colony, for the physics.
    const MoonTerrain* ground() const { return terrain.get(); }

private:
    void castShadow(const SceneView& view);
    void light(const GpuShader& shader, const SceneView& view, const AtmosphereRenderer& air) const;

    Mesh parts[LunarBuilder::PARTS]{}, card{}, rock{};
    float reach[LunarBuilder::PARTS]{}; // Of a ball around each part, from its origin.
    std::vector<LunarBuilder::Light> lights[LunarBuilder::PARTS];
    std::vector<LunarBuilder::Solid> shapes[LunarBuilder::PARTS];
    Texture2D plates{};
    GpuShader groundShader, rockShader, colonyShader, halo, shadowShader;
    unsigned shadowBuffer = 0, shadowMap = 0;

    const Moon* moon = nullptr;
    std::unique_ptr<MoonTerrain> terrain;
    const Colony* colony = nullptr;    // The one that is near,
    std::vector<Colony::Module> pieces; // all its parts in this frame,
    std::vector<Vector4> lamps;        // its brightest lamps near the camera,
    float sunlight = 1, landing = 0;   // how much sun it gets, and whether the ship is about to land.
    const Colony* shadowed = nullptr;  // Whose shadow the map shows,
    double shadowTime = -1;            // and since when.
};

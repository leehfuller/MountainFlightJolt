// Moving water: splashes where the ship breaks through the waves, spray and a trail of foam when it skims them, bubbles and
// drifting specks under water, and water running down the window after a dive.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"

#include <random>
#include <vector>

// Foam that lies on the sea, as PlanetRenderer::drawWater() wants it: place relative to the camera with its age, and
// radius, strength of the outer ring and how quickly it fades.
struct FoamSpots {
    std::vector<Vector4> at, size;
    std::vector<Vector4> wakeAt, wakeWay; // Of the Swimmers: place and strength, direction and how tight they turn.
};
// Something large with two hulls that swims in the sea.
struct Swimmer {
    Vec3d middle, forward, velocity;
    Vec3d bows[2], shoulders[2], jets[2]; // Where the hulls begin to cut the water, where they are widest, and the engines.
    float curve = 0;                      // How tight it turns, in 1 / metres.
};

class WaterEffects {
public:
    WaterEffects(); // Needs an open window. Throws std::runtime_error on failure.
    ~WaterEffects();
    WaterEffects(const WaterEffects&) = delete;
    WaterEffects& operator=(const WaterEffects&) = delete;

    void clear(); // After a jump to another place.
    // Call once per frame. Watches the ship go in and out of the sea. Returns how hard it just hit the water, 0 to 1.
    float update(const TerrainSystem& terrain, Vec3d ship, Vec3d velocity, Vec3d nose, float dt);
    void splash(Vec3d place, Vec3d velocity, float strength); // A strength of 1 is the ship diving in at full speed.
    void follow(std::vector<Swimmer> all, Vec3d viewer, float dt); // Their spray, foam and bubbles. Call once per frame.
    void draw(const SceneView& view, const AtmosphereRenderer& air, float dt); // See-through. After the sky.

    FoamSpots foam(const SceneView& view) const;
    float wet() const { return wetness; } // Water on the window, 0 to 1.

private:
    enum class Kind { Splash, Spray, Bubbles, Bow };
    struct Burst { Kind kind; Vec3d place, velocity; float age, life, strength; int count; float seed; };
    struct Foam { Vec3d place; float age, size, ring, fade; };
    void add(Kind kind, Vec3d place, Vec3d velocity, float strength, int count);

    GpuShader drops, specks;
    std::mt19937 random{4711};
    std::vector<Burst> bursts;
    std::vector<Foam> foams;
    std::vector<Swimmer> swimmers;
    Vec3d before, lastFoam, drift, seen;
    bool known = false, cameraWasUnder = false;
    float wetness = 0, dripping = 0, waiting = 0, churning = 0;
};

// The Reaper: an alien interceptor that roams the planet on its own. ReaperModel draws one, and ReaperPack flies them.
#pragma once
#include "atmosphere_renderer.h"
#include "physics_world.h"

#include <random>

struct Reaper {
    Vec3d place;
    LocalFrame frame;                        // Level axes where it is.
    float yaw = 0, pitch = 0, roll = 0;      // As in FlightController.
    float speed = 190;
    Vec3d goal;                              // A direction on the planet that it is flying to.
    float charge = 0, wait = 8;              // Plasma between the blades, 0 to 1, and seconds until it starts to gather.
    float flash = 0, sunlight = 1, phase = 0;
    int body = 0;                            // In the physics, while the ship is near.
    Vector3 forward() const { return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)}; }
    Vector3 up() const;
    Pose pose() const;
    Vec3d at(Vector3 model) const;           // A point of the model in planet space.
};
struct PlasmaBolt {
    Vec3d place;
    Vector3 velocity; // In planet space.
    float age = 0;
};

class ReaperModel {
public:
    ReaperModel(); // Needs an open window and assets/reaper.png. Throws std::runtime_error on failure.
    ~ReaperModel();
    ReaperModel(const ReaperModel&) = delete;
    ReaperModel& operator=(const ReaperModel&) = delete;
    void draw(const Reaper& reaper, const SceneView& view, const AtmosphereRenderer& air) const;
    void drawGlow(const std::vector<Reaper>& pack, const std::vector<PlasmaBolt>& bolts, const SceneView& view, const AtmosphereRenderer& air) const; // See-through, after the sky.

private:
    GpuShader skin, plasma;
    Texture2D armour{};
    Mesh body{}, card{};
};

class ReaperPack {
public:
    static constexpr int COUNT = 3;
    static constexpr float BODY_RADIUS = 15;
    // They start a few kilometres from the ship and wander around that region.
    ReaperPack(const TerrainSystem& terrain, uint32_t seed, Vec3d start, Vec3d heading);
    // Call once per physics step.
    void step(PhysicsWorld& physics, Vec3d ship, float dt);
    const std::vector<Reaper>& all() const { return pack; }
    std::vector<Reaper> between(double t) const; // Between the last two steps, for smooth drawing.
    const std::vector<PlasmaBolt>& bolts() const { return shots; }
    std::vector<Vec3d> takeHits(); // Where bolts have struck the ground since the last call.

private:
    void newGoal(Reaper& r);
    const TerrainSystem& terrain;
    std::mt19937 random;
    Vec3d home;
    std::vector<Reaper> pack, before;
    std::vector<PlasmaBolt> shots;
    std::vector<Vec3d> hits;
};

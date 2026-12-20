// The Reapers: alien ships that roam the planet on their own. The interceptors fly over land, the Leviathans hunt at sea and the
// Eclipses patrol in orbit. ReaperModel draws them, and ReaperPack flies them.
#pragma once
#include "atmosphere_renderer.h"
#include "physics_world.h"
#include "water_effects.h"

#include <array>
#include <random>

enum class Breed { Interceptor, Leviathan, Eclipse };

struct Reaper {
    Breed breed = Breed::Interceptor;
    Vec3d place;
    LocalFrame frame;                         // Level axes where it is.
    float yaw = 0, pitch = 0, roll = 0;       // As in FlightController.
    float speed = 190;
    Vec3d goal, home;                         // Directions on the planet: where it is going to, and the middle of its region.
    float charge = 0, wait = 8;               // Plasma between the blades, 0 to 1, and seconds until it starts to gather.
                                              // For a Leviathan: how excited it is, and seconds until it dives or comes up.
    float flash = 0, sunlight = 1, phase = 0;
    float turn = 0, course = 0, thinking = 0; // Radians per second, the yaw it wants, and seconds until it looks ahead again.
    bool dived = false;
    std::array<int, 9> bodies{};              // In the physics, while the ship is near.
    Vector3 forward() const { return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)}; }
    Vector3 up() const;
    Pose pose() const;
    float size() const;                       // Metres for one unit of the model.
    float radius() const;                     // Of a ball around it, in metres.
    double sight() const;                     // From how far it can be seen.
    const char* name() const;
    Vec3d at(Vector3 model) const;            // A point of the model in planet space.
    Swimmer swimmer() const;                  // Only for a Leviathan: what it does to the water.
};
struct PlasmaBolt {
    Vec3d place;
    Vector3 velocity; // In planet space.
    float age = 0;
};

class ReaperModel {
public:
    ReaperModel(); // Needs an open window and the pictures in assets. Throws std::runtime_error on failure.
    ~ReaperModel();
    ReaperModel(const ReaperModel&) = delete;
    ReaperModel& operator=(const ReaperModel&) = delete;
    void draw(const Reaper& reaper, const SceneView& view, const AtmosphereRenderer& air) const;
    static void bendLight(const std::vector<Reaper>& pack, SceneView& view); // Around the ring of the nearest Eclipse.
    void drawGlow(const std::vector<Reaper>& pack, const std::vector<PlasmaBolt>& bolts, const SceneView& view, const AtmosphereRenderer& air) const; // See-through, after the sky.

private:
    static constexpr int BREEDS = 3;
    GpuShader skin, plasma;
    Texture2D armour[BREEDS]{}, relief[BREEDS]{}; // `relief` holds which way the surface leans in rg, where it glows in b, and the brightness in a.
    Mesh body[BREEDS]{}, card{};
};

class ReaperPack {
public:
    static constexpr int INTERCEPTORS = 3, LEVIATHANS = 2, ECLIPSES = 2;
    static constexpr double ORBIT = 78000; // Height of the Eclipses.
    // The interceptors start a few kilometres from the ship and wander around that region. The Leviathans live in the nearest deep
    // seas. One Eclipse keeps watch above the ship, and the other goes all around the planet.
    ReaperPack(const TerrainSystem& terrain, uint32_t seed, Vec3d start, Vec3d heading);
    // One physics step.
    void step(PhysicsWorld& physics, Vec3d ship, float dt);
    void meet(PhysicsWorld& physics, Vec3d ship, Vec3d heading); // The ship has jumped to orbit, and finds the Eclipse on watch there.
    const std::vector<Reaper>& all() const { return pack; }
    std::vector<Reaper> between(double t) const; // Between the last two steps, for smooth drawing.
    const std::vector<PlasmaBolt>& bolts() const { return shots; }
    std::vector<Vec3d> takeHits(); // Where plasma has hit the ground since the last call.
    struct Plunge { Vec3d place, velocity; float strength; };
    std::vector<Plunge> takePlunges(); // Where a Leviathan went through the waves since the last call.

private:
    void newGoal(Reaper& r);
    bool findSea(Reaper& r, Vec3d heading);
    void fly(Reaper& r, Vec3d ship, float dt);
    void shoot(Reaper& r, float dt);
    void swim(Reaper& r, Vec3d ship, float dt);
    void orbit(Reaper& r, bool onWatch, Vec3d ship, float dt);
    static void touch(Reaper& r, PhysicsWorld& physics, Vec3d ship); // Keeps its bodies in the physics where it is.
    static void letGo(Reaper& r, PhysicsWorld& physics);

    const TerrainSystem& terrain;
    std::mt19937 random;
    std::vector<Reaper> pack, before;
    std::vector<PlasmaBolt> shots;
    std::vector<Vec3d> hits;
    std::vector<Plunge> plunges;
};

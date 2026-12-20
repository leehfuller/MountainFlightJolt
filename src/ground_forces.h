// The Reapers' ground forces. They keep watch around the scientists and in other places, drive towards a ship that comes near, and shoot
// at it: the Sentinel from where it stands, the Stalker while it races around, and the Behemoth slowly, with two cannons at once.
#pragma once
#include "ground_builder.h"
#include "physics_world.h"
#include "reaper.h"

struct GroundUnit {
    enum Kind { SENTINEL, STALKER, BEHEMOTH, KINDS };
    Kind kind = SENTINEL;
    Vec3d home, place;
    LocalFrame frame;                     // Level axes there.
    Vector3 lean{0, 1, 0};                // Which way its top points, along those axes.
    float yaw = 0, speed = 0, turn = 0;   // Yaw as in FlightController.
    float aim = 0, lift = 0;              // How far the turret has turned on the hull, and how high the weapon points.
    float charge = 0, flash = 0, wait = 6; // As for a Reaper.
    float kick = 0;                       // Recoil, 1 right after a shot.
    float travel = 0;                     // How far the tracks have run, in units of the model.
    float course = 0, thinking = 0;       // The yaw it wants, and seconds until it thinks about that again.
    float sunlight = 1, phase = 0;
    bool hunting = false;
    Vec3d goal;
    int body = 0;                         // In the physics, while the ship is near.

    struct Axes { Vec3d at, x, y, z; };   // In planet space. The three directions are unit length.
    Axes hull() const;
    Axes turret() const;
    Axes weapon() const;
    Vec3d on(const Axes& a, Vector3 model) const;
    Vec3d muzzle(int barrel) const;       // 0, or also 1 for a Behemoth.
    int barrels() const { return kind == BEHEMOTH ? 2 : 1; }
    float size() const;                   // Metres for one unit of the model.
    float radius() const;                 // Of a ball around it, in metres.
    const char* name() const;
};

class GroundForces {
public:
    GroundForces(const Ground& ground, uint32_t seed) : ground(ground), random(seed + 1717) {}
    void patrol(Vec3d start, Vec3d heading);  // Groups around the start that do not guard anybody.
    void guard(Vec3d camp, bool first);       // Keep watch over a camp. The very first group is a small one.
    void step(PhysicsWorld& physics, PlasmaFire& fire, const Prey& prey, float dt);
    const std::vector<GroundUnit>& all() const { return units; }
    struct Dust { Vec3d place; Vector3 velocity; };
    std::vector<Dust> takeDust() { return std::exchange(dust, {}); } // Thrown up by tracks since the last call.

    static constexpr double SIGHT = 5000; // Where they can be seen from.

private:
    void add(GroundUnit::Kind kind, Vec3d near, double closest, double furthest);
    void drive(GroundUnit& u, const Prey& prey, double away, float dt);
    void shoot(GroundUnit& u, PlasmaFire& fire, const Prey& prey, double away, float dt);

    Ground ground;
    std::mt19937 random;
    std::vector<GroundUnit> units;
    std::vector<Dust> dust;
};

class GroundForcesModel {
public:
    GroundForcesModel(); // Needs an open window.
    ~GroundForcesModel();
    GroundForcesModel(const GroundForcesModel&) = delete;
    GroundForcesModel& operator=(const GroundForcesModel&) = delete;
    // They have the same skin as the Reapers' ships, so the model of those draws them.
    void draw(const std::vector<GroundUnit>& units, const ReaperModel& skin, const SceneView& view, const AtmosphereRenderer& air) const;
    static void drawGlow(const std::vector<GroundUnit>& units, const ReaperModel& skin, const SceneView& view, const AtmosphereRenderer& air);

private:
    Mesh parts[GroundUnit::KINDS][GroundBuilder::PARTS]{};
};

// Everything solid, simulated by Jolt: the ship, the ground near it, and loose and fixed things.
//
// Jolt works with floats, so its coordinates are metres from an origin that follows the ship. Whenever the ship is a few
// kilometres away from the origin, everything is shifted back. The ground comes and goes tile by tile. On the moon the ship is the only
// thing that moves, so there it is simply kept above the exact shape of the ground.
#pragma once
#include "moon.h"
#include "terrain_system.h"

#include <memory>
#include <vector>

enum class Thing { Ship, Ground, Boulder, Crate, Barrel, Spire, Mast, Enemy, Wreck, Ruin, Arch, Building, Debris };

struct Pose {
    Vec3d place;                      // The middle, in planet space.
    Quaternion turn{0, 0, 0, 1};      // From the thing's own axes to planet space.
};
// Two things that have just hit each other.
struct Impact {
    Thing a, b;
    Vec3d place;
    Vector3 normal; // In planet space.
    float speed;    // How fast they came together, in m/s.
};

class PhysicsWorld {
public:
    static constexpr double STEP = 1.0 / 60;
    static constexpr float SHIP_RADIUS = 12.0f; // The collision ball. The engines just fit inside it; the nose sticks out.

    PhysicsWorld(const TerrainSystem& terrain, const MoonShape& moon); // Throws std::runtime_error on failure.
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    // Call once per frame: adds the ground that the ship is coming to and removes what it has left behind.
    void stream(Vec3d velocity);
    void streamCity(const City* city, Vec3d velocity); // Makes the buildings near the ship solid, a district at a time.
    void settle(); // Waits until the ground around the ship is there.

    void ghost(bool on);         // Whether the ship has no body, because it was destroyed. Then it passes through everything.
    void moveShip(Vec3d place);  // Puts it somewhere else, standing still.
    void step(Vec3d velocity);   // One step of 1/60 s in which the ship tries to keep this velocity.
    Vec3d ship() const;
    Vec3d shipBetween(double t) const; // Between the last two steps, 0 to 1, for smooth drawing.

    // Loose things fall towards the planet and roll. In water, boulders sink and the rest floats, unless it is heavy (crates
    // and barrels with variant 1). Spires, masts, wrecks, ruins and arches stand still. Enemies go where moveEnemy() says.
    // size is the radius or half the height, whichever fits the shape. See props.h for the shapes.
    int add(Thing thing, const Pose& pose, float size, int variant = 0);
    int addDebris(const Pose& pose, Vector3 half, Vector3 velocity, Vector3 spin); // A box that tumbles. It works on the moon and in space as well.
    struct Block { Vector3 at, half; }; // A box along the axes of a frame.
    int addBuilding(Vec3d place, const LocalFrame& frame, const std::vector<Block>& blocks); // Stands still.
    void remove(int id);
    Pose pose(int id, double t) const;
    Vector3 velocityOf(int id) const;
    void moveEnemy(int id, const Pose& pose);
    bool groundReady(Vec3d place) const; // False where things would fall through, because the ground is not there yet.

    std::vector<Impact> takeImpacts(); // Since the last call.
    int rescues = 0;                   // How often the safety net in step() was needed.
    int groundTiles() const;
    Vec3d originNow() const;

private:
    struct Inside; // Keeps Jolt's headers out of the rest of the program.
    std::unique_ptr<Inside> in;
};

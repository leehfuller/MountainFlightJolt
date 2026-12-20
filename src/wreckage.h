// What is left of the ship when it is destroyed. The same hull breaks into pieces, which fall, tumble and come to rest on the ground,
// trailing fire and smoke.
#pragma once
#include "physics_world.h"
#include "ship.h"
#include "world_objects.h"

class Wreckage {
public:
    // Blows the ship up. `velocity` is how it moved, in planet space.
    void explode(PhysicsWorld& physics, WorldObjects& objects, const ShipModel& ship, Vec3d place, const Pose& pose, Vec3d velocity, uint32_t seed);
    // Call once per frame. Pieces go when the ship is far away.
    void update(PhysicsWorld& physics, WorldObjects& objects, Vec3d ship, float dt);
    void draw(const PhysicsWorld& physics, const ShipModel& ship, const SceneView& view, const AtmosphereRenderer& air, float sunlight, double between) const;
    void forget() { pieces.clear(); } // The world that it belongs to is gone.
    bool empty() const { return pieces.empty(); }
    Vec3d middle(const PhysicsWorld& physics) const; // Of the largest piece.
    size_t count() const { return pieces.size(); }

private:
    struct Piece { int body, shape; float age, burning, puff; };
    std::vector<Piece> pieces;
};

// Things to bump into: rolling boulders, crates and barrels, rock spires and radio masts. On the sea floor there are wrecks, drowned
// temples and arches of rock. Also dust, sparks, fire and smoke, and the beams of light over people who wait to be rescued.
#pragma once
#include "atmosphere_renderer.h"
#include "physics_world.h"

#include <random>

class WorldObjects {
public:
    WorldObjects(const TerrainSystem& terrain, uint32_t seed); // Needs an open window. Throws std::runtime_error on failure.
    ~WorldObjects();
    WorldObjects(const WorldObjects&) = delete;
    WorldObjects& operator=(const WorldObjects&) = delete;

    // Call once per frame. Things appear around the ship and go when it leaves.
    void update(PhysicsWorld& physics, Vec3d ship, float shipSpeed, float dt);
    void burst(const Impact& impact, float strength); // Dust or sparks.
    void blow(Vec3d ground, Vec3d along, float strength); // Dust that the engines push over the ground of the moon.
    void trail(Vec3d place, Vector3 velocity);            // Dust from the tracks of a tank.
    void explode(Vec3d place, Vector3 velocity, float size);
    void burn(Vec3d place, Vector3 velocity, float strength, bool smoke); // One puff of the fire in a wreck.

    void draw(const PhysicsWorld& physics, const SceneView& view, const AtmosphereRenderer& air, unsigned rockTexture, double between);
    // See-through: dust, fire, and a beam of light over each beacon. After the sky.
    void drawGlow(const std::vector<Vec3d>& beacons, const SceneView& view, const AtmosphereRenderer& air);
    // Round shadows for PlanetRenderer::draw(), nearest first.
    std::vector<Vector4> shadows(const PhysicsWorld& physics, const SceneView& view, double between) const;

    int count() const { return int(items.size()); }

private:
    struct Item { int body; Thing thing; float size; int variant; uint64_t tile; float sunlight, age; };
    enum PuffKind { DUST, SPARK, BEAM, FIRE, RING }; // As in the shader.
    struct Puff { Vec3d place; Vector3 velocity; float age, life, size; Color color; PuffKind kind; float rise = 0; };
    void fill(PhysicsWorld& physics, const Tile& tile);
    void addItem(PhysicsWorld& physics, Thing thing, uint64_t tile, Vec3d up, double above, float size, int variant, float turn);

    const TerrainSystem& terrain;
    std::mt19937 random;
    uint32_t seed;
    std::vector<Item> items;
    std::unordered_map<uint64_t, int> filled; // Tiles whose things are out.
    std::vector<Puff> puffs;
    GpuShader solid, glow;
    Mesh rocks[4]{}, spires[3]{}, wrecks[2]{}, ruins[2]{}, arches[2]{}, crate{}, barrel{}, mast{}, card{};
};

// Things to bump into and to find: rolling boulders, crates and barrels, rock spires and radio masts, dust and sparks, and
// the people who wait to be rescued. On the sea floor there are wrecks, drowned temples and arches of rock.
#pragma once
#include "atmosphere_renderer.h"
#include "physics_world.h"

#include <random>

struct Survivor {
    Vec3d place;       // Where the pod is, or where it will come down when the ship gets near.
    int body = 0;      // In the physics, while the ship is near.
    float lifted = 0;  // 0 to 1 while the ship takes it on board.
};

class WorldObjects {
public:
    WorldObjects(const TerrainSystem& terrain, uint32_t seed); // Needs an open window. Throws std::runtime_error on failure.
    ~WorldObjects();
    WorldObjects(const WorldObjects&) = delete;
    WorldObjects& operator=(const WorldObjects&) = delete;

    // Puts people who need help on the planet. The first is ahead of the starting place.
    void placeSurvivors(Vec3d start, Vec3d heading);
    // Call once per frame. Things appear around the ship and go when it leaves. Returns true when somebody was rescued.
    bool update(PhysicsWorld& physics, Vec3d ship, float shipSpeed, float dt);
    void burst(const Impact& impact, float strength); // Dust or sparks.
    void blow(Vec3d ground, Vec3d along, float strength); // Dust that the engines push over the ground of the moon.

    void draw(const PhysicsWorld& physics, const SceneView& view, const AtmosphereRenderer& air, unsigned rockTexture, double between);
    void drawGlow(const PhysicsWorld& physics, const SceneView& view, const AtmosphereRenderer& air, double between); // See-through: beacons and dust. After the sky.
    // Round shadows for PlanetRenderer::draw(), nearest first.
    std::vector<Vector4> shadows(const PhysicsWorld& physics, const SceneView& view, double between) const;

    const std::vector<Survivor>& survivors() const { return waiting; }
    const Survivor* nearestSurvivor(Vec3d ship) const;
    int rescued() const { return saved; }
    int count() const { return int(items.size()); }

    static constexpr double PICKUP_RANGE = 110; // Metres from the ship...
    static constexpr float PICKUP_SPEED = 170;  // ...and not faster than this.

private:
    struct Item { int body; Thing thing; float size; int variant; uint64_t tile; float sunlight, age; };
    struct Puff { Vec3d place; Vector3 velocity; float age, life, size; Color color; bool spark; };
    void fill(PhysicsWorld& physics, const Tile& tile);
    void addItem(PhysicsWorld& physics, Thing thing, uint64_t tile, Vec3d up, double above, float size, int variant, float turn);
    Survivor newSurvivor(Vec3d near, double closest, double furthest);
    Vec3d podPlace(const PhysicsWorld& physics, const Survivor& s, double between) const;

    const TerrainSystem& terrain;
    std::mt19937 random;
    uint32_t seed;
    std::vector<Item> items;
    std::unordered_map<uint64_t, int> filled; // Tiles whose things are out.
    std::vector<Puff> puffs;
    std::vector<Survivor> waiting;
    int saved = 0;
    GpuShader solid, glow;
    Mesh rocks[4]{}, spires[3]{}, wrecks[2]{}, ruins[2]{}, arches[2]{}, crate{}, barrel{}, pod{}, mast{}, card{};
};

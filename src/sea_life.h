// What swims in the sea: schools of fish, sharks, mantas, whales, and jellyfish and lantern fish that glow in the deep.
// Like the things on land, they belong to a tile, so the same animals live in the same place on every visit.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"

#include <unordered_map>
#include <vector>

class SeaLife {
public:
    SeaLife(); // Needs an open window. Throws std::runtime_error on failure.
    ~SeaLife();
    SeaLife(const SeaLife&) = delete;
    SeaLife& operator=(const SeaLife&) = delete;

    void clear() { tiles.clear(); } // For a new world.
    // Call once per frame. Animals keep out of the way of the ship.
    void draw(const TerrainSystem& terrain, uint32_t worldSeed, const SceneView& view, const AtmosphereRenderer& air, Vec3d ship, double seconds);
    int groups() const { return int(drawn); }

private:
    enum Kind { SILVER, REEF, LANTERN, SHARK, MANTA, WHALE, JELLY, KINDS };
    struct Group {
        Kind kind; int count;
        Vec3d middle;         // They swim in a wide circle around this place...
        double path, speed;   // ...with this radius and speed.
        float spread, size, seed, start;
    };
    std::vector<Group> populate(const TerrainSystem& terrain, const Tile& tile, uint32_t worldSeed) const;

    GpuShader shader;
    Mesh shapes[KINDS]{};
    std::unordered_map<uint64_t, std::vector<Group>> tiles;
    size_t drawn = 0;
};

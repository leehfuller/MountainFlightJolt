// Draws the ground, the sea and its floor, trees, corals and grass from the tiles of a TerrainSystem, from a blade of grass to the whole globe.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"
#include "water_effects.h"

class PlanetRenderer {
public:
    PlanetRenderer(); // Needs an open window. Throws std::runtime_error on failure.
    ~PlanetRenderer();
    PlanetRenderer(const PlanetRenderer&) = delete;
    PlanetRenderer& operator=(const PlanetRenderer&) = delete;

    // `blobs` are things that cast a round shadow on the ground: their middle relative to the camera, and radius.
    void draw(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, const std::vector<Vector4>& blobs);
    // The surface of the sea near the viewer. Call it after all solid things, because they can be seen through it.
    void drawWater(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, const FoamSpots& foam);
    unsigned rockTexture() const { return details[0]; }

    static constexpr int MOST_BLOBS = 16;

private:
    struct Plant { Mesh close, distant; float range; };
    // A square to draw with the heights of a tile. If it is split, the water is drawn apart from what is below it.
    struct Patch { const Mesh* mesh; const Tile* tile; TileKey node; double x, y; bool split; };
    // A square of ground. Down to the finest tile it is a whole tile, and below that a part of one.
    void drawNode(const TerrainSystem& terrain, const SceneView& view, const TileKey& node, const Tile& tile);
    void addPatch(const Mesh& mesh, const SceneView& view, const Tile& tile, const TileKey& node, const TileKey& covered, double x, double y);
    void drawPatches(const GpuShader& shader, const SceneView& view, const TerrainSystem& terrain, bool water);
    void useShared(const GpuShader& shader, const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air) const;
    void bindTile(const GpuShader& shader, const SceneView& view, const Tile& tile) const;
    void drawTrees(const SceneView& view);
    void drawGrass(const SceneView& view);

    unsigned details[6]{}; // Rock, soil, tree canopy, grass, water, leaves.
    GpuShader ground, water, trees, grass;
    Mesh patch{}, quarterPatch{}, tuft{};
    Plant plants[13]{};    // Conifer, broadleaf, palm, bush, acacia, cactus, kelp, four corals, sponge, vent chimney.
    std::vector<Patch> patches;
    std::vector<const Tile*> close; // Finest tiles near the viewer, for plants.
};

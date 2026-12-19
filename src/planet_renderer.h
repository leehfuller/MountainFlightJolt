// Draws the ground, sea, trees and grass from the tiles of a TerrainSystem, from a blade of grass to the whole globe.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"

class PlanetRenderer {
public:
    PlanetRenderer(); // Needs an open window. Throws std::runtime_error on failure.
    ~PlanetRenderer();
    PlanetRenderer(const PlanetRenderer&) = delete;
    PlanetRenderer& operator=(const PlanetRenderer&) = delete;

    // `blobs` are things that cast a round shadow on the ground: their middle relative to the camera, and radius.
    void draw(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, const std::vector<Vector4>& blobs);
    unsigned rockTexture() const { return details[0]; }

    static constexpr int MOST_BLOBS = 16;

private:
    struct Plant { Mesh close, distant; float range; };
    // A square of ground. Down to the finest tile it is a whole tile, and below that a part of one.
    void drawNode(const TerrainSystem& terrain, const SceneView& view, const TileKey& node, const Tile& tile);
    void drawPatch(const Mesh& mesh, const SceneView& view, const TerrainSystem& terrain, const Tile& tile, const TileKey& node, double x, double y);
    void bindTile(const GpuShader& shader, const SceneView& view, const Tile& tile) const;
    void drawTrees(const SceneView& view);
    void drawGrass(const SceneView& view);

    unsigned details[6]{}; // Rock, soil, tree canopy, grass, water, leaves.
    GpuShader ground, trees, grass;
    Mesh patch{}, quarterPatch{}, tuft{};
    Plant plants[6]{};     // Conifer, broadleaf, palm, bush, acacia, cactus.
    const Tile* bound = nullptr;
    std::vector<const Tile*> close; // Finest tiles near the viewer, for plants.
};

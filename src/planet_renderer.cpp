#include "planet_renderer.h"
#include "plants.h"
#include "terrain_shaders.h"

#include <iterator>

namespace {
// The ground is a quadtree of square nodes, all drawn with the same small grid. Each level down has half the size.
constexpr int PATCH_QUADS = 64;
constexpr int LAST_LEVEL = 11; // 128 m nodes with 2 m triangles. Below FINEST_LEVEL, nodes share the heights of a tile.
constexpr int DETAIL_SIZE = 1024;

constexpr int TREE_SQUARE_CELLS = 16, TREE_SQUARES = 8; // A finest tile has 8 x 8 squares of 128 m.
constexpr float TREE_SQUARE = float(FINEST_TILE) / TREE_SQUARES;
constexpr float TREE_RANGE = 1700.0f; // How far real trees reach. Lower it for slower graphics cards.
constexpr float LEAF_RANGE = 300.0f;  // How far trees have separate leaves.
constexpr float BUSH_RANGE = 800.0f;
constexpr float GRASS_SPACING = 0.5f;
constexpr int GRASS_SQUARE_CELLS = 32;
constexpr float GRASS_SQUARE = GRASS_SQUARE_CELLS * GRASS_SPACING;
constexpr float GRASS_RANGE = 170.0f; // How far real blades of grass reach.
constexpr float SEA_PLANT_RANGE = 620.0f; // How far corals and kelp reach.
constexpr float SPLIT_RANGE = 4800.0f;    // Nearer than this, the sea is see-through.
constexpr double SEA_SIGHT = 1900;        // Nothing further away is seen from under water.
constexpr int FIRST_SEA_PLANT = 7;
constexpr double FADE_IN = 0.45;      // Seconds in which a new tile takes over from the coarser one.

const char* const DETAIL_NAMES[] = {"rockMap", "soilMap", "treeMap", "grassMap", "waterMap", "foliageMap"};

// A square grid with a skirt hanging down from its edges.
Mesh makeGrid(int quads) {
    const int side = quads + 1, inner = side * side, around = quads * 4;
    Mesh mesh{};
    mesh.vertexCount = inner + around;
    mesh.triangleCount = quads * quads * 2 + around * 2;
    mesh.vertices = static_cast<float*>(MemAlloc(unsigned(mesh.vertexCount) * 3 * sizeof(float)));
    mesh.indices = static_cast<unsigned short*>(MemAlloc(unsigned(mesh.triangleCount) * 3 * sizeof(unsigned short)));
    const auto put = [&](int i, int x, int y, int z) { mesh.vertices[i * 3] = float(x); mesh.vertices[i * 3 + 1] = float(y); mesh.vertices[i * 3 + 2] = float(z); };
    for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) put(z * side + x, x, 0, z);
    int k = 0;
    const auto quad = [&](int a, int b, int c, int d) { for (const int i : {a, c, b, b, c, d}) mesh.indices[k++] = static_cast<unsigned short>(i); };
    for (int z = 0; z < quads; ++z) for (int x = 0; x < quads; ++x) quad(z * side + x, z * side + x + 1, (z + 1) * side + x, (z + 1) * side + x + 1);
    const auto edge = [&](int i, int& x, int& z) { // Walks once around the grid.
        const int part = i / quads % 4, step = i % quads;
        x = part == 0 ? step : part == 1 ? quads : part == 2 ? quads - step : 0;
        z = part == 0 ? 0 : part == 1 ? step : part == 2 ? quads : quads - step;
    };
    for (int i = 0; i < around; ++i) { int x, z; edge(i, x, z); put(inner + i, x, 1, z); }
    for (int i = 0; i < around; ++i) {
        int x, z, nx, nz; edge(i, x, z); edge(i + 1, nx, nz);
        quad(z * side + x, nz * side + nx, inner + i, inner + (i + 1) % around);
    }
    UploadMesh(&mesh, false);
    return mesh;
}
} // namespace

PlanetRenderer::PlanetRenderer()
    : ground(TERRAIN_VERTEX_SHADER, TERRAIN_FRAGMENT_SHADER, "the ground"), water(TERRAIN_VERTEX_SHADER, WATER_FRAGMENT_SHADER, "the sea"), trees(TREE_VERTEX_SHADER, TREE_FRAGMENT_SHADER, "trees"),
      grass(GRASS_VERTEX_SHADER, GRASS_FRAGMENT_SHADER, "grass") {
    const GpuShader detail(FULLSCREEN_VERTEX_SHADER, DETAIL_SHADER, "materials"), foliage(FULLSCREEN_VERTEX_SHADER, FOLIAGE_SHADER, "leaves");
    unsigned framebuffer = 0;
    glGenFramebuffers(1, &framebuffer);
    for (int i = 0; i < 6; ++i) {
        details[i] = makeTexture2D(DETAIL_SIZE, DETAIL_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, details[i], 0);
        glViewport(0, 0, DETAIL_SIZE, DETAIL_SIZE);
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
        if (i < 5) detail.set("kind", i); else foliage.use();
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        Texture2D texture{details[i], DETAIL_SIZE, DETAIL_SIZE, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
        SetTextureFilter(texture, TEXTURE_FILTER_ANISOTROPIC_8X);
        SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);
    }
    glDeleteFramebuffers(1, &framebuffer);
    restoreRaylibState();
    glEnable(GL_BLEND);

    patch = makeGrid(PATCH_QUADS);
    quarterPatch = makeGrid(PATCH_QUADS / 2);
    tuft = PlantBuilder::grassTuft();
    for (int kind = 1; kind <= int(std::size(plants)); ++kind)
        plants[kind - 1] = {PlantBuilder::tree(kind), PlantBuilder::distantTree(kind), kind >= FIRST_SEA_PLANT ? SEA_PLANT_RANGE : kind == 4 || kind == 6 ? BUSH_RANGE : TREE_RANGE};
    trees.set("squareCells", TREE_SQUARE_CELLS);
    grass.set("squareCells", GRASS_SQUARE_CELLS);
    grass.set("grassRange", GRASS_RANGE);
    grass.set("grassSpacing", GRASS_SPACING);
    for (const GpuShader* shader : {&ground, &water, &trees}) shader->set("treeRange", TREE_RANGE);
    trees.set("seaRange", SEA_PLANT_RANGE);
    water.set("splitRange", SPLIT_RANGE);
    glUseProgram(0);
}

PlanetRenderer::~PlanetRenderer() {
    for (const Mesh& mesh : {patch, quarterPatch, tuft}) UnloadMesh(mesh);
    for (const Plant& plant : plants) { UnloadMesh(plant.close); UnloadMesh(plant.distant); }
    glDeleteTextures(6, details);
}

void PlanetRenderer::bindTile(const GpuShader& shader, const SceneView& view, const Tile& tile) const {
    const FaceAxes& axes = FACES[tile.key.face];
    const double u = tile.key.u(), v = tile.key.v();
    const auto repeat = [](double metres) { return float(metres - 32768.0 * std::floor(metres / 32768.0)); };
    shader.set("tileTan", Vector2{float(std::tan(u / PLANET_RADIUS)), float(std::tan(v / PLANET_RADIUS))});
    shader.set("tileSize", float(tile.key.size()));
    shader.set("tileFace", tile.key.face);
    shader.set("tileCell", tile.key.x * 128, tile.key.y * 128);
    shader.set("tileAxes", view.frame.toLocal(axes.east), view.frame.toLocal(axes.out), view.frame.toLocal(axes.north));
    shader.set("tileOffset", view.relative(directionOf({tile.key.face, u, v}) * PLANET_RADIUS));
    shader.set("tileMetres", Vector2{repeat(u), repeat(v)});
    shader.texture("heightMap", SLOT_HEIGHT, tile.height);
    shader.texture("surfaceMap", SLOT_SURFACE, tile.surface);
    shader.texture("coverMap", SLOT_COVER, tile.cover);
}

void PlanetRenderer::addPatch(const Mesh& mesh, const SceneView& view, const Tile& tile, const TileKey& node, const TileKey& covered, double x, double y) {
    const double away = TerrainSystem::distanceTo(covered, tile.low, tile.high, view.eye);
    if (view.underSea() && away > SEA_SIGHT) return;
    patches.push_back({&mesh, &tile, node, x, y, tile.low < 0 && (view.underSea() || away < SPLIT_RANGE)});
}

void PlanetRenderer::drawPatches(const GpuShader& shader, const SceneView& view, const TerrainSystem& terrain, bool onlyWater) {
    const Tile* bound = nullptr;
    for (const Patch& p : patches) {
        if (onlyWater && !p.split) continue;
        if (bound != p.tile) {
            bound = p.tile;
            bindTile(shader, view, *bound);
            const TileKey& k = bound->key;
            const Tile* parent = k.level > 0 ? terrain.find({k.face, k.level - 1, k.x / 2, k.y / 2}) : bound;
            if (!parent) parent = bound;
            shader.texture("parentHeightMap", SLOT_PARENT_HEIGHT, parent->height);
            shader.texture("parentSurfaceMap", SLOT_PARENT_SURFACE, parent->surface);
            shader.set("parentPlace", Vector3{float(parent->key.u() - k.u()), float(parent->key.v() - k.v()), float(parent->key.size())});
        }
        const bool whole = p.node.level <= FINEST_LEVEL;
        const float young = float(1 - std::clamp((GetTime() - bound->born) / FADE_IN, 0.0, 1.0));
        shader.set("layer", onlyWater ? 2 : p.split ? 1 : 0);
        shader.set("parentMix", Vector2{young, whole && p.node.level > 0 ? 1.0f : 0.0f});
        shader.set("slideGrid", p.node.level > 0 ? 1.0f : 0.0f);
        shader.set("patchReach", float(reachOf(p.node.size())));
        shader.set("patchOrigin", Vector3{float(p.x - bound->key.u()), float(p.y - bound->key.v()), float(p.node.size() / PATCH_QUADS)});
        drawVertices(*p.mesh);
    }
}

// Finds what to draw of a node, splitting it where the viewer is close. Parts whose own tile has not been made yet are drawn with this
// node's coarser grid and heights.
void PlanetRenderer::drawNode(const TerrainSystem& terrain, const SceneView& view, const TileKey& node, const Tile& tile) {
    const double half = node.size() / 2, radius = length(view.eye);
    // Skip what is behind the horizon...
    const FacePoint at = onFace(node.face, view.eye);
    const Vec3d nearest = directionOf({node.face, std::clamp(at.u, node.u() - half, node.u() + half), std::clamp(at.v, node.v() - half, node.v() + half)});
    const double away = std::acos(std::clamp(dot(nearest, view.eye) / radius, -1.0, 1.0));
    const auto dip = [](double r) { return std::acos(std::min(PLANET_RADIUS / r, 1.0)); };
    if (away > dip(radius) + dip(PLANET_RADIUS + tile.high + 5)) return;
    // ...or outside the screen.
    const Vec3d middle = directionOf({node.face, node.u(), node.v()});
    const double depth = node.size() * node.size() / (4 * PLANET_RADIUS); // How far the corners curve down.
    const double lift = (tile.low + tile.high) / 2 - depth / 2, reach = std::sqrt(half * half * 2 + std::pow((tile.high - tile.low) / 2 + depth / 2 + 5, 2)) * 1.03;
    if (!view.sees(view.relative(middle * (PLANET_RADIUS + lift)), float(reach))) return;

    const double left = node.u() - half, top = node.v() - half;
    const double childReach = reachOf(half);
    if (node.level == LAST_LEVEL || TerrainSystem::distanceTo(node, tile.low, tile.high, view.eye) > childReach) {
        addPatch(patch, view, tile, node, node, left, top);
        return;
    }
    for (int i = 0; i < 4; ++i) {
        const TileKey child{node.face, node.level + 1, node.x * 2 + i % 2, node.y * 2 + i / 2};
        const Tile* own = child.level <= FINEST_LEVEL ? terrain.find(child) : &tile;
        if (own && TerrainSystem::distanceTo(child, own->low, own->high, view.eye) < childReach) drawNode(terrain, view, child, *own);
        else addPatch(quarterPatch, view, tile, node, child, left + (i % 2) * half, top + (i / 2) * half);
    }
}

void PlanetRenderer::drawTrees(const SceneView& view) {
    for (const Tile* tile : close) {
        bindTile(trees, view, *tile);
        uint16_t any = 0;
        for (const uint16_t kinds : tile->plantKinds) any |= kinds;
        if (!any) continue;
        // Where each square is, worked out once for all kinds of plants.
        struct Square { Vector3 centre; float distance; int x, y; uint16_t kinds; };
        std::vector<Square> squares;
        for (int y = 0; y < TREE_SQUARES; ++y) for (int x = 0; x < TREE_SQUARES; ++x) {
            const uint16_t kinds = tile->plantKinds[size_t(y * TREE_SQUARES + x)];
            if (!kinds) continue;
            const float h = tile->heights ? tile->heights->sample((x * 2 + 1) * TILE_QUADS / (TREE_SQUARES * 2), (y * 2 + 1) * TILE_QUADS / (TREE_SQUARES * 2)) : 0;
            const Vec3d up = directionOf({tile->key.face, tile->key.u() + (x + 0.5 - TREE_SQUARES / 2) * TREE_SQUARE, tile->key.v() + (y + 0.5 - TREE_SQUARES / 2) * TREE_SQUARE});
            const Vector3 centre = view.relative(up * (PLANET_RADIUS + h + 5));
            if (view.sees(centre, TREE_SQUARE * 0.95f)) squares.push_back({centre, Vector3Length(centre), x, y, kinds});
        }
        for (int kind = 1; kind <= int(std::size(plants)); ++kind) {
            const bool sea = kind >= FIRST_SEA_PLANT;
            if (!(any >> kind & 1) || (sea && !view.underSea() && altitudeOf(view.eye) > 320)) continue;
            const Plant& plant = plants[kind - 1];
            trees.set("kind", kind);
            for (int solid = 0; solid < 2; ++solid) {
                const float split = kind == 4 || kind == 6 || sea ? LEAF_RANGE / 2 : LEAF_RANGE, nearest = solid ? split : 0.0f, furthest = solid ? plant.range : split;
                trees.set("distances", Vector2{nearest, furthest});
                trees.set("solid", int((solid && kind != 3) || sea)); // Palms keep their leaf pictures.
                const float radius = TREE_SQUARE * 0.95f; // The shader varies the distance per tree by 12%.
                for (const Square& s : squares) {
                    if (!(s.kinds >> kind & 1) || s.distance - radius > furthest / 0.88f || s.distance + radius < nearest / 1.12f) continue;
                    trees.set("squareCell", s.x * TREE_SQUARE_CELLS, s.y * TREE_SQUARE_CELLS);
                    drawVertices(solid ? plant.distant : plant.close, TREE_SQUARE_CELLS * TREE_SQUARE_CELLS);
                }
            }
        }
    }
}

void PlanetRenderer::drawGrass(const SceneView& view) {
    constexpr int SQUARES = int(FINEST_TILE / GRASS_SQUARE);
    for (const Tile* tile : close) {
        if (!tile->heights || TerrainSystem::distanceTo(tile->key, tile->low, tile->high, view.eye) > GRASS_RANGE) continue;
        bindTile(grass, view, *tile);
        const FacePoint at = onFace(tile->key.face, view.eye);
        const double left = tile->key.u() - FINEST_TILE / 2, top = tile->key.v() - FINEST_TILE / 2;
        const auto index = [](double metres) { return std::clamp(int(std::floor(metres / GRASS_SQUARE)), 0, SQUARES - 1); };
        const double range = GRASS_RANGE * 1.4; // Squares are narrower near the corners of a face.
        for (int y = index(at.v - range - top); y <= index(at.v + range - top); ++y) for (int x = index(at.u - range - left); x <= index(at.u + range - left); ++x) {
            const double u = left + (x + 0.5) * GRASS_SQUARE, v = top + (y + 0.5) * GRASS_SQUARE;
            const float h = tile->heights->heightAt(u, v);
            const Vector3 centre = view.relative(directionOf({tile->key.face, u, v}) * (PLANET_RADIUS + h));
            if (std::fabs(h) < 0.5f || h < -40 || Vector3Length(centre) > GRASS_RANGE + GRASS_SQUARE || !view.sees(centre, GRASS_SQUARE)) continue;
            grass.set("squareCell", x * GRASS_SQUARE_CELLS, y * GRASS_SQUARE_CELLS);
            drawVertices(tuft, GRASS_SQUARE_CELLS * GRASS_SQUARE_CELLS);
        }
    }
}

void PlanetRenderer::useShared(const GpuShader& shader, const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(shader, view);
    shader.texture("climateMap", SLOT_CLIMATE, terrain.climateMap(), GL_TEXTURE_CUBE_MAP);
    shader.texture("regionMap", SLOT_REGION, terrain.regionMap(), GL_TEXTURE_CUBE_MAP);
    shader.texture("featureMap", SLOT_FEATURE, terrain.featureMap(), GL_TEXTURE_CUBE_MAP);
    shader.texture("wildMap", SLOT_WILD, terrain.wildMap(), GL_TEXTURE_CUBE_MAP);
    shader.texture("settledMap", SLOT_SETTLED, terrain.settledMap(), GL_TEXTURE_CUBE_MAP);
    const City* city = view.city;
    shader.set("cityOn", view.citySeen ? 1.0f : 0.0f);
    // Both textures are always there, even if they are not used. Without them, some drivers translate the shader again, which takes half a second.
    shader.texture("blockMap", SLOT_BLOCKS, city ? city->blockMap : 0);
    shader.texture("cityShadowMap", SLOT_CITY_SHADOW, view.cityShadowMap);
    shader.texture("citySkins", SLOT_CITY_SKINS, view.citySkins, GL_TEXTURE_2D_ARRAY);
    shader.set("cityShadowOn", view.citySunny ? 1.0f : 0.0f);
    shader.set("cityShadow", view.cityShadow);
    if (city) {
        shader.set("cityAt", view.relative(city->middle()));
        shader.set("cityAxes", view.frame.toLocal(city->x), view.frame.toLocal(city->up), view.frame.toLocal(city->z));
    }
    for (int i = 0; i < 6; ++i) shader.texture(DETAIL_NAMES[i], SLOT_DETAIL + i, details[i]);
}

void PlanetRenderer::draw(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, const std::vector<Vector4>& blobs) {
    for (const GpuShader* shader : {&ground, &water, &trees, &grass}) useShared(*shader, terrain, view, air);
    const int count = std::min(int(blobs.size()), MOST_BLOBS);
    for (const GpuShader* shader : {&ground, &water}) {
        shader->texture("shipShadowMap", SLOT_SHIP_SHADOW, view.shipShadowMap);
        shader->set("shipShadow", view.shipShadow);
        shader->set("shipShadowOn", view.shipShadowMap ? 1.0f : 0.0f);
        shader->set("blobCount", count);
        if (count) shader->set("blobs", blobs.data(), count);
    }
    glDisable(GL_CULL_FACE);
    patches.clear();
    for (int face = 0; face < 6; ++face) if (const Tile* root = terrain.find({face, 0, 0, 0})) drawNode(terrain, view, root->key, *root);
    drawPatches(ground, view, terrain, false);

    // Plants only grow on the finest tiles. Look for those around the viewer, on neighbouring faces too.
    close.clear();
    if (altitudeOf(view.eye) < HIGHEST_GROUND + TREE_RANGE) {
        close = terrain.finestNear(view.eye, TREE_RANGE / 0.88);
        drawTrees(view);
        drawGrass(view);
    }
    glEnable(GL_CULL_FACE);
}

void PlanetRenderer::drawWater(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, const FoamSpots& foam) {
    if (std::none_of(patches.begin(), patches.end(), [](const Patch& p) { return p.split; })) return;
    useShared(water, terrain, view, air);
    water.texture("shipShadowMap", SLOT_SHIP_SHADOW, view.shipShadowMap);
    const int count = int(std::min(foam.at.size(), size_t(40)));
    water.set("foamCount", count);
    if (count) { water.set("foamAt", foam.at.data(), count); water.set("foamSize", foam.size.data(), count); }
    const int wakes = int(std::min(foam.wakeAt.size(), size_t(2)));
    water.set("wakeCount", wakes);
    if (wakes) { water.set("wakeAt", foam.wakeAt.data(), wakes); water.set("wakeWay", foam.wakeWay.data(), wakes); }
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    drawPatches(water, view, terrain, true);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
}

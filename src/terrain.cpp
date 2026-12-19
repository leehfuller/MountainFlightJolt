#include "terrain.h"
#include "parallel.h"
#include "plants.h"
#include "terrain_shaders.h"

#include "rlgl.h"
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include "external/glad.h" // raylib's own OpenGL loader, for the 16-bit height texture that raylib does not offer.
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <stdexcept>

static_assert((TERRAIN_GRID & (TERRAIN_GRID - 1)) == 0, "Index wrapping needs a power of two");
static_assert(TERRAIN_GRID == 16384 && TERRAIN_STEP == 4.0f, "Also change the constants in world_shaders.h");

const Vector3 SUN_DIRECTION = Vector3Normalize({-0.74f, 0.52f, -0.36f});

namespace {
// Level of detail (CDLOD): the ground is a quadtree of square nodes, all drawn with the same small grid.
// Each level up has twice the node size and grid spacing, and covers twice the distance.
constexpr int PATCH_QUADS = 64;
constexpr float FINEST_SPACING = 2.0f;
constexpr float FINEST_NODE = PATCH_QUADS * FINEST_SPACING;
constexpr float FINEST_RANGE = 500.0f; // Raise for more detail further away, lower for slower graphics cards.
constexpr int LEVELS = 6;              // The coarsest nodes are 4 km across.
constexpr int FINEST_NODES = int(TERRAIN_PERIOD / FINEST_NODE); // Along one side of the map.
constexpr float BUMP_HEIGHT = 4.0f;    // The most that the vertex shader raises or lowers the ground.
constexpr int DETAIL_SIZE = 1024;
constexpr int CLIMATE_SIZE = 2048, MAP_SIZE = 2048, FEATURE_SIZE = 4096, SURFACE_SIZE = 8192;
constexpr int HEIGHT_FORMAT = 0; // One 16-bit channel, which raylib has no name for.

// Plants. The map has one cell per possible tree, and they are drawn tile by tile.
constexpr int PLANT_GRID = 8192;
constexpr float PLANT_CELL = TERRAIN_PERIOD / PLANT_GRID; // 8 m
constexpr int TREE_TILE_CELLS = 16;
constexpr float TREE_TILE = TREE_TILE_CELLS * PLANT_CELL;
constexpr int TREE_TILES = PLANT_GRID / TREE_TILE_CELLS;
constexpr float TREE_RANGE = 1700.0f;  // How far real trees reach. Lower it for slower graphics cards.
constexpr float LEAF_RANGE = 300.0f;   // How far trees have separate leaves.
constexpr float BUSH_RANGE = 800.0f;
constexpr float GRASS_SPACING = 0.5f;
constexpr int GRASS_TILE_CELLS = 32;
constexpr float GRASS_TILE = GRASS_TILE_CELLS * GRASS_SPACING;
constexpr float GRASS_RANGE = 170.0f;  // How far real blades of grass reach.

// Texture slots, in the order the textures are created.
enum { HEIGHT_MAP, SURFACE_MAP, CLIMATE_MAP, PLANT_MAP, ROCK_MAP, SOIL_MAP, TREE_MAP, GRASS_MAP, WATER_MAP, FOLIAGE_MAP, REGION_MAP, FEATURE_MAP };
const char* const SAMPLERS[] = {"heightMap", "surfaceMap", "climateMap", "plantMap", "rockMap", "soilMap", "treeMap", "grassMap", "waterMap", "foliageMap", "regionMap", "featureMap"};
constexpr int SHIP_SHADOW_SLOT = int(std::size(SAMPLERS));

Mesh makeGrid(int quads) {
    const int side = quads + 1;
    Mesh mesh{};
    mesh.vertexCount = side * side;
    mesh.triangleCount = quads * quads * 2;
    mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned>(mesh.vertexCount) * 3 * sizeof(float)));
    mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned>(mesh.triangleCount) * 3 * sizeof(unsigned short)));
    for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x) {
        mesh.vertices[(z * side + x) * 3 + 0] = float(x);
        mesh.vertices[(z * side + x) * 3 + 2] = float(z);
    }
    int k = 0;
    for (int z = 0; z < quads; ++z) for (int x = 0; x < quads; ++x) {
        const auto a = static_cast<unsigned short>(z * side + x), b = static_cast<unsigned short>(a + 1);
        const auto c = static_cast<unsigned short>(a + side), d = static_cast<unsigned short>(c + 1);
        for (unsigned short index : {a, c, b, b, c, d}) mesh.indices[k++] = index; // Faces up.
    }
    UploadMesh(&mesh, false);
    return mesh;
}

// Fills a new texture by running a fragment shader over it once.
Texture2D generateTexture(int size, int format, const char* source, const std::function<void(Shader)>& setUniforms) {
    Shader shader = LoadShaderFromMemory(nullptr, source);
    Texture2D texture{0, size, size, 1, format};
    if (format == HEIGHT_FORMAT) {
        glGenTextures(1, &texture.id);
        glBindTexture(GL_TEXTURE_2D, texture.id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R16, size, size, 0, GL_RED, GL_UNSIGNED_SHORT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); // The default would wait for mipmaps.
        glBindTexture(GL_TEXTURE_2D, 0);
    } else texture.id = rlLoadTexture(nullptr, size, size, format, 1);
    RenderTexture2D target{rlLoadFramebuffer(), texture, {}};
    rlFramebufferAttach(target.id, texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    const bool ok = shader.id != rlGetShaderIdDefault() && texture.id != 0 && rlFramebufferComplete(target.id);
    if (ok) {
        BeginTextureMode(target);
        rlDisableColorBlend();
        // Work in strips: one huge draw could trip the driver's time limit on a slow graphics card.
        const int strip = 128;
        for (int y = 0; y < size; y += strip) {
            BeginShaderMode(shader);
            setUniforms(shader);
            DrawRectangle(0, y, size, strip, WHITE);
            EndShaderMode();
        }
        rlEnableColorBlend();
        EndTextureMode();
    }
    rlUnloadFramebuffer(target.id);
    UnloadShader(shader);
    if (!ok) {
        rlUnloadTexture(texture.id);
        throw std::runtime_error("This graphics card or driver could not generate the terrain (OpenGL 3.3, 16384-pixel textures and about 2 GB of graphics memory are required)");
    }
    return texture;
}

void setFilter(Texture2D& texture, bool mipmaps) {
    if (mipmaps) GenTextureMipmaps(&texture);
    SetTextureFilter(texture, mipmaps ? TEXTURE_FILTER_TRILINEAR : TEXTURE_FILTER_BILINEAR);
    if (mipmaps) SetTextureFilter(texture, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(texture, TEXTURE_WRAP_REPEAT);
}
} // namespace

float wrapCoordinate(float v) { return v - TERRAIN_PERIOD * std::floor(v / TERRAIN_PERIOD + 0.5f); }

Terrain::Terrain(uint32_t seed) {
    // Each map is made from the ones before it.
    const auto generate = [this, seed](int size, int format, const char* source, int kind = -1) {
        return generateTexture(size, format, source, [&](Shader shader) {
            SetShaderValue(shader, GetShaderLocation(shader, "sunDir"), &SUN_DIRECTION, SHADER_UNIFORM_VEC3);
            SetShaderValue(shader, GetShaderLocation(shader, "kind"), &kind, SHADER_UNIFORM_INT);
            SetShaderValue(shader, GetShaderLocation(shader, "worldSeed"), &seed, SHADER_UNIFORM_UINT);
            for (size_t i = 0; i < textures.size(); ++i) {
                const int location = GetShaderLocation(shader, SAMPLERS[i]);
                if (textures[i].id == 0 || location < 0) continue;
                const int slot = int(i) + 1; // raylib draws with slot 0.
                SetShaderValue(shader, location, &slot, SHADER_UNIFORM_INT);
                rlActiveTextureSlot(slot);
                rlEnableTexture(textures[i].id);
            }
            rlActiveTextureSlot(0);
        });
    };
    textures.resize(std::size(SAMPLERS));
    textures[CLIMATE_MAP] = generate(CLIMATE_SIZE, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, CLIMATE_SHADER);
    setFilter(textures[CLIMATE_MAP], false);
    textures[REGION_MAP] = generate(CLIMATE_SIZE, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, REGION_SHADER);
    setFilter(textures[REGION_MAP], false);
    textures[FEATURE_MAP] = generate(FEATURE_SIZE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, FEATURE_SHADER);
    setFilter(textures[FEATURE_MAP], true);
    for (const char* source : {LAND_SHADER, EROSION_SHADER, SMOOTH_SHADER}) {
        const Texture2D previous = textures[HEIGHT_MAP];
        textures[HEIGHT_MAP] = generate(TERRAIN_GRID, HEIGHT_FORMAT, source);
        if (previous.id != 0) UnloadTexture(previous);
    }
    setFilter(textures[HEIGHT_MAP], false);
    textures[SURFACE_MAP] = generate(SURFACE_SIZE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, SURFACE_SHADER);
    setFilter(textures[SURFACE_MAP], true);
    textures[PLANT_MAP] = generate(PLANT_GRID, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, PLANT_SHADER);
    setFilter(textures[PLANT_MAP], true);
    mapTexture = generate(MAP_SIZE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, MAP_SHADER);
    setFilter(mapTexture, true);
    for (int kind = 0; kind < 5; ++kind) {
        textures[ROCK_MAP + kind] = generate(DETAIL_SIZE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, DETAIL_SHADER, kind);
        setFilter(textures[ROCK_MAP + kind], true);
    }
    textures[FOLIAGE_MAP] = generate(DETAIL_SIZE, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, FOLIAGE_SHADER);
    setFilter(textures[FOLIAGE_MAP], true);

    // Unused slots from here on: raylib expects to find them empty.
    for (int i = int(textures.size()); i >= 0; --i) { rlActiveTextureSlot(i); rlDisableTexture(); }

    // Physics and culling need the same heights on the CPU.
    heights.resize(size_t(TERRAIN_GRID) * TERRAIN_GRID);
    glBindTexture(GL_TEXTURE_2D, textures[HEIGHT_MAP].id);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RED, GL_UNSIGNED_SHORT, heights.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Could not read the terrain back from the graphics card");

    auto* cells = static_cast<uint8_t*>(rlReadTexturePixels(textures[PLANT_MAP].id, PLANT_GRID, PLANT_GRID, textures[PLANT_MAP].format));
    if (!cells) throw std::runtime_error("Could not read the plant map back from the graphics card");
    plantKinds.assign(size_t(TREE_TILES) * TREE_TILES, 0);
    parallelFor(TREE_TILES, [&](int row) { for (int z = row * TREE_TILE_CELLS; z < (row + 1) * TREE_TILE_CELLS; ++z) for (int x = 0; x < PLANT_GRID; ++x) {
        const int kind = (cells[(size_t(z) * PLANT_GRID + size_t(x)) * 4] * 8 + 127) / 255;
        if (kind) plantKinds[size_t(z / TREE_TILE_CELLS) * TREE_TILES + size_t(x / TREE_TILE_CELLS)] |= uint8_t(1 << kind);
    } });
    MemFree(cells);

    ranges.resize(LEVELS);
    const int samples = TERRAIN_GRID / FINEST_NODES;
    ranges[0].resize(size_t(FINEST_NODES) * FINEST_NODES);
    parallelFor(FINEST_NODES, [&](int z) { for (int x = 0; x < FINEST_NODES; ++x) {
        uint16_t low = 65535, high = 0;
        for (int sz = 0; sz <= samples; ++sz) {
            const uint16_t* row = heights.data() + size_t((z * samples + sz) & (TERRAIN_GRID - 1)) * TERRAIN_GRID;
            for (int sx = 0; sx <= samples; ++sx) {
                const uint16_t h = row[(x * samples + sx) & (TERRAIN_GRID - 1)];
                low = std::min(low, h); high = std::max(high, h);
            }
        }
        const auto metres = [](uint16_t h) { return std::max(float(h) * (TERRAIN_SPAN / 65535.0f) + TERRAIN_LOW, 0.0f); };
        ranges[0][size_t(z) * FINEST_NODES + size_t(x)] = {metres(low) - BUMP_HEIGHT, metres(high) + BUMP_HEIGHT};
    } });
    for (int level = 1; level < LEVELS; ++level) {
        const int nodes = FINEST_NODES >> level;
        for (int z = 0; z < nodes; ++z) for (int x = 0; x < nodes; ++x) {
            Range r{1e9f, -1e9f};
            for (int i = 0; i < 4; ++i) {
                const Range& child = ranges[level - 1][size_t(z * 2 + i / 2) * size_t(nodes * 2) + size_t(x * 2 + i % 2)];
                r = {std::min(r.low, child.low), std::max(r.high, child.high)};
            }
            ranges[level].push_back(r);
        }
    }

    patch = makeGrid(PATCH_QUADS);
    quarterPatch = makeGrid(PATCH_QUADS / 2);

    tuft = PlantBuilder::grassTuft();
    for (int kind = 1; kind <= int(std::size(plants)); ++kind)
        plants[kind - 1] = {PlantBuilder::tree(kind), PlantBuilder::distantTree(kind), kind == 4 || kind == 6 ? BUSH_RANGE : TREE_RANGE};

    ground = loadProgram(TERRAIN_VERTEX_SHADER, TERRAIN_FRAGMENT_SHADER);
    locPatch = GetShaderLocation(ground.shader, "patchOrigin");
    locShadow = GetShaderLocation(ground.shader, "shipShadow");
    locShadowOn = GetShaderLocation(ground.shader, "shipShadowOn");
    SetShaderValue(ground.shader, GetShaderLocation(ground.shader, "shipShadowMap"), &SHIP_SHADOW_SLOT, SHADER_UNIFORM_INT);
    SetShaderValue(ground.shader, GetShaderLocation(ground.shader, "lodRange"), &FINEST_RANGE, SHADER_UNIFORM_FLOAT);
    SetShaderValue(ground.shader, GetShaderLocation(ground.shader, "lodSpacing"), &FINEST_SPACING, SHADER_UNIFORM_FLOAT);
    trees = loadProgram(TREE_VERTEX_SHADER, TREE_FRAGMENT_SHADER);
    locTreeTile = GetShaderLocation(trees.shader, "tileCell");
    locTreeKind = GetShaderLocation(trees.shader, "kind");
    locTreeDistances = GetShaderLocation(trees.shader, "distances");
    locTreeSolid = GetShaderLocation(trees.shader, "solid");
    SetShaderValue(trees.shader, GetShaderLocation(trees.shader, "tileCells"), &TREE_TILE_CELLS, SHADER_UNIFORM_INT);
    grass = loadProgram(GRASS_VERTEX_SHADER, GRASS_FRAGMENT_SHADER);
    locGrassTile = GetShaderLocation(grass.shader, "tileCell");
    SetShaderValue(grass.shader, GetShaderLocation(grass.shader, "tileCells"), &GRASS_TILE_CELLS, SHADER_UNIFORM_INT);
    SetShaderValue(grass.shader, GetShaderLocation(grass.shader, "grassRange"), &GRASS_RANGE, SHADER_UNIFORM_FLOAT);
    SetShaderValue(grass.shader, GetShaderLocation(grass.shader, "grassSpacing"), &GRASS_SPACING, SHADER_UNIFORM_FLOAT);
}

Terrain::~Terrain() {
    for (const Mesh& mesh : {patch, quarterPatch, tuft}) UnloadMesh(mesh);
    for (const Plant& plant : plants) { UnloadMesh(plant.close); UnloadMesh(plant.distant); }
    for (const Program& program : {ground, trees, grass}) UnloadShader(program.shader);
    for (const Texture2D& texture : textures) UnloadTexture(texture);
    UnloadTexture(mapTexture);
}

Terrain::Program Terrain::loadProgram(const char* vertex, const char* fragment) const {
    Program p{};
    p.shader = LoadShaderFromMemory(vertex, fragment);
    if (p.shader.id == rlGetShaderIdDefault()) throw std::runtime_error("Could not compile a world shader");
    for (int i = 0; i < int(std::size(SAMPLERS)); ++i) SetShaderValue(p.shader, GetShaderLocation(p.shader, SAMPLERS[i]), &i, SHADER_UNIFORM_INT);
    SetShaderValue(p.shader, GetShaderLocation(p.shader, "treeRange"), &TREE_RANGE, SHADER_UNIFORM_FLOAT);
    p.viewProjection = GetShaderLocation(p.shader, "viewProjection");
    p.camera = GetShaderLocation(p.shader, "cameraPos");
    p.sun = GetShaderLocation(p.shader, "sunDir");
    p.haze = GetShaderLocation(p.shader, "hazeColor");
    p.sky = GetShaderLocation(p.shader, "skyColor");
    p.opacity = GetShaderLocation(p.shader, "opacity");
    p.time = GetShaderLocation(p.shader, "time");
    return p;
}

float Terrain::heightAt(float x, float z) const {
    const float gx = x / TERRAIN_STEP, gz = z / TERRAIN_STEP;
    const int ix = int(std::floor(gx)), iz = int(std::floor(gz));
    const float fx = gx - float(ix), fz = gz - float(iz);
    return Lerp(Lerp(sample(ix, iz), sample(ix + 1, iz), fx), Lerp(sample(ix, iz + 1), sample(ix + 1, iz + 1), fx), fz);
}

float Terrain::highestNear(float x, float z, float radius) const {
    const int cx = int(std::floor(x / TERRAIN_STEP)), cz = int(std::floor(z / TERRAIN_STEP));
    const int r = int(std::ceil(radius / TERRAIN_STEP));
    float highest = sample(cx, cz);
    for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) highest = std::max(highest, sample(cx + dx, cz + dz));
    return highest;
}

std::vector<float> Terrain::collisionHeights(int left, int top, int size, int stride) const {
    std::vector<float> result(size_t(size) * size_t(size));
    float* out = result.data();
    for (int z = 0; z < size; ++z) for (int x = 0; x < size; ++x) {
        const int cx = left + x * stride, cz = top + z * stride;
        float high = 0;
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) high = std::max(high, sample(cx + dx, cz + dz));
        *out++ = high;
    }
    return result;
}

struct Terrain::View {
    Vector3 position, forward;
    float coneCos, coneSin; // A cone that contains the whole screen.
    Matrix viewProjection;
    bool sees(Vector3 centre, float radius) const {
        const Vector3 to = Vector3Subtract(centre, position);
        const float along = Vector3DotProduct(to, forward);
        const float across = std::sqrt(std::max(Vector3LengthSqr(to) - along * along, 0.0f));
        return across * coneCos - along * coneSin <= radius;
    }
};

void Terrain::drawPatch(const Mesh& mesh, int level, float x, float z) const {
    const float origin[3] = {x, z, FINEST_SPACING * float(1 << level)};
    rlSetUniform(locPatch, origin, RL_SHADER_UNIFORM_VEC3, 1);
    rlEnableVertexArray(mesh.vaoId);
    rlDrawVertexArrayElements(0, mesh.triangleCount * 3, nullptr);
}

// Draws a node, splitting it where the viewer is close. Returns false if it is too far away for its level, in
// which case the parent covers that area with its own coarser grid.
bool Terrain::drawNode(const View& view, int level, int x, int z) const {
    const float size = FINEST_NODE * float(1 << level);
    const int nodes = FINEST_NODES >> level;
    const Range& r = ranges[level][size_t(z & (nodes - 1)) * size_t(nodes) + size_t(x & (nodes - 1))];
    const Vector3 low{float(x) * size, r.low, float(z) * size}, high{low.x + size, r.high, low.z + size};
    const float distance = Vector3Distance(Vector3Max(low, Vector3Min(view.position, high)), view.position);
    const float range = FINEST_RANGE * float(1 << level);
    if (distance > (level == LEVELS - 1 ? TERRAIN_VIEW_DISTANCE : range)) return false;

    if (!view.sees(Vector3Lerp(low, high, 0.5f), Vector3Distance(low, high) / 2)) return true; // Nothing to draw.

    if (level == 0 || distance > range / 2) {
        drawPatch(patch, level, low.x, low.z);
        return true;
    }
    for (int i = 0; i < 4; ++i) {
        const int cx = i % 2, cz = i / 2;
        if (!drawNode(view, level - 1, x * 2 + cx, z * 2 + cz))
            drawPatch(quarterPatch, level, low.x + float(cx) * size / 2, low.z + float(cz) * size / 2);
    }
    return true;
}

void Terrain::begin(const Program& p, const View& view, const Atmosphere& air, float opacity) const {
    const auto rgb = [](Color c) { return Vector3{float(c.r) / 255, float(c.g) / 255, float(c.b) / 255}; };
    const Vector3 haze = rgb(air.haze), sky = rgb(air.sky);
    SetShaderValueMatrix(p.shader, p.viewProjection, view.viewProjection); // Also makes this the active shader.
    SetShaderValue(p.shader, p.camera, &view.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(p.shader, p.sun, &air.sunDirection, SHADER_UNIFORM_VEC3);
    SetShaderValue(p.shader, p.haze, &haze, SHADER_UNIFORM_VEC3);
    SetShaderValue(p.shader, p.sky, &sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(p.shader, p.opacity, &opacity, SHADER_UNIFORM_FLOAT);
    SetShaderValue(p.shader, p.time, &air.time, SHADER_UNIFORM_FLOAT);
    rlEnableShader(p.shader.id);
}

void Terrain::drawTrees(const View& view) const {
    const auto tile = [](float v) { return int(std::floor(v / TREE_TILE)); };
    for (int kind = 1; kind <= int(std::size(plants)); ++kind) {
        const Plant& plant = plants[kind - 1];
        rlSetUniform(locTreeKind, &kind, RL_SHADER_UNIFORM_INT, 1);
        for (int solid = 0; solid < 2; ++solid) {
            const Mesh& mesh = solid ? plant.distant : plant.close;
            const float split = kind == 4 || kind == 6 ? LEAF_RANGE / 2 : LEAF_RANGE;
            const float distances[2] = {solid ? split : 0.0f, solid ? plant.range : split};
            const int plain = solid && kind != 3; // Palms keep their leaf pictures.
            rlSetUniform(locTreeDistances, distances, RL_SHADER_UNIFORM_VEC2, 1);
            rlSetUniform(locTreeSolid, &plain, RL_SHADER_UNIFORM_INT, 1);
            rlEnableVertexArray(mesh.vaoId);
            const float reach = distances[1] / 0.88f; // The shader varies the distance per tree by 12%.
            for (int z = tile(view.position.z - reach); z <= tile(view.position.z + reach); ++z)
                for (int x = tile(view.position.x - reach); x <= tile(view.position.x + reach); ++x) {
                    if (!(plantKinds[size_t(z & (TREE_TILES - 1)) * TREE_TILES + size_t(x & (TREE_TILES - 1))] >> kind & 1)) continue;
                    const float cx = (float(x) + 0.5f) * TREE_TILE, cz = (float(z) + 0.5f) * TREE_TILE;
                    const Vector3 centre{cx, heightAt(cx, cz) + 5, cz};
                    const float radius = TREE_TILE * 0.95f, distance = Vector3Distance(centre, view.position);
                    if (distance - radius > reach || distance + radius < distances[0] / 1.12f || !view.sees(centre, radius)) continue;
                    const int cell[2] = {x * TREE_TILE_CELLS, z * TREE_TILE_CELLS};
                    rlSetUniform(locTreeTile, cell, RL_SHADER_UNIFORM_IVEC2, 1);
                    rlDrawVertexArrayElementsInstanced(0, mesh.triangleCount * 3, nullptr, TREE_TILE_CELLS * TREE_TILE_CELLS);
                }
        }
    }
}

void Terrain::drawGrass(const View& view) const {
    const auto tile = [](float v) { return int(std::floor(v / GRASS_TILE)); };
    rlEnableVertexArray(tuft.vaoId);
    for (int z = tile(view.position.z - GRASS_RANGE); z <= tile(view.position.z + GRASS_RANGE); ++z)
        for (int x = tile(view.position.x - GRASS_RANGE); x <= tile(view.position.x + GRASS_RANGE); ++x) {
            const float cx = (float(x) + 0.5f) * GRASS_TILE, cz = (float(z) + 0.5f) * GRASS_TILE, h = heightAt(cx, cz);
            const Vector3 centre{cx, h, cz};
            if (h < 2 || Vector3Distance(centre, view.position) > GRASS_RANGE + GRASS_TILE || !view.sees(centre, GRASS_TILE)) continue;
            const int cell[2] = {x * GRASS_TILE_CELLS, z * GRASS_TILE_CELLS};
            rlSetUniform(locGrassTile, cell, RL_SHADER_UNIFORM_IVEC2, 1);
            rlDrawVertexArrayElementsInstanced(0, tuft.triangleCount * 3, nullptr, GRASS_TILE_CELLS * GRASS_TILE_CELLS);
        }
}

void Terrain::draw(const Camera3D& camera, float aspect, const Atmosphere& air, float opacity) const {
    Matrix rotation = rlGetMatrixModelview();
    rotation.m12 = rotation.m13 = rotation.m14 = 0; // The shaders subtract the camera position themselves.
    const float coneAngle = std::atan(std::tan(camera.fovy * DEG2RAD / 2) * std::sqrt(1 + aspect * aspect));
    const View view{camera.position, Vector3Normalize(Vector3Subtract(camera.target, camera.position)),
                    std::cos(coneAngle), std::sin(coneAngle), MatrixMultiply(rotation, rlGetMatrixProjection())};
    rlDrawRenderBatchActive();
    for (int i = 0; i < int(textures.size()); ++i) {
        rlActiveTextureSlot(i);
        rlEnableTexture(textures[size_t(i)].id);
    }

    rlActiveTextureSlot(SHIP_SHADOW_SLOT);
    rlEnableTexture(air.shipShadowMap);
    const float shadowOn = air.shipShadowMap != 0 ? 1.0f : 0.0f;
    SetShaderValue(ground.shader, locShadowOn, &shadowOn, SHADER_UNIFORM_FLOAT);
    SetShaderValueMatrix(ground.shader, locShadow, air.shipShadow);
    begin(ground, view, air, opacity);
    const float size = FINEST_NODE * float(1 << (LEVELS - 1));
    const auto index = [size](float v) { return int(std::floor(v / size)); };
    const Vector3 p = camera.position;
    for (int z = index(p.z - TERRAIN_VIEW_DISTANCE); z <= index(p.z + TERRAIN_VIEW_DISTANCE); ++z)
        for (int x = index(p.x - TERRAIN_VIEW_DISTANCE); x <= index(p.x + TERRAIN_VIEW_DISTANCE); ++x)
            drawNode(view, LEVELS - 1, x, z);

    const float above = p.y - heightAt(p.x, p.z);
    rlDisableBackfaceCulling();
    begin(trees, view, air, opacity);
    drawTrees(view);
    if (above < GRASS_RANGE * 2) {
        begin(grass, view, air, opacity);
        drawGrass(view);
    }
    rlEnableBackfaceCulling();

    rlDisableVertexArray();
    rlDisableShader();
    for (int i = SHIP_SHADOW_SLOT; i >= 0; --i) {
        rlActiveTextureSlot(i);
        rlDisableTexture();
    }
}

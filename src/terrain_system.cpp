#include "terrain_system.h"
#include "parallel.h"
#include "world_shaders.h"

#include <cstring>

namespace {
constexpr int SURFACE_SIZE = 264, COVER_SIZE = 136, COVER_BORDER = 4, COVER_CELLS = 128;
constexpr int BASE_SIZE = 2048, CLIMATE_SIZE = 1024, FEATURE_SIZE = 1024;
constexpr int MAP_WIDTH = 2048, MAP_HEIGHT = 1024;
constexpr int MOST_TILES = 1000; // About 0.6 MB of graphics memory each.
static_assert(HEIGHT_SIZE == 273 && TILE_QUADS == 256, "Also change the constants in world_shaders.h");

void setMipmaps(int last) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, last);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 8.0f);
}
// OpenGL's way of finding the face of a cube map and the place on it, 0 to 1.
struct CubePoint { int face; double s, t; };
CubePoint cubePoint(Vec3d d) {
    const double x = std::fabs(d.x), y = std::fabs(d.y), z = std::fabs(d.z);
    int face; double s, t, m;
    if (x >= y && x >= z) { face = d.x > 0 ? 0 : 1; s = d.x > 0 ? -d.z : d.z; t = -d.y; m = x; }
    else if (y >= z) { face = d.y > 0 ? 2 : 3; s = d.x; t = d.y > 0 ? d.z : -d.z; m = y; }
    else { face = d.z > 0 ? 4 : 5; s = d.z > 0 ? d.x : -d.x; t = -d.y; m = z; }
    return {face, (s / m + 1) / 2, (t / m + 1) / 2};
}
} // namespace

float TileHeights::heightAt(double u, double v) const {
    const double step = key.size() / TILE_QUADS;
    const double gx = (u - key.u()) / step + TILE_QUADS / 2, gy = (v - key.v()) / step + TILE_QUADS / 2;
    const int x = int(std::floor(gx)), y = int(std::floor(gy));
    const float fx = float(gx - x), fy = float(gy - y);
    return Lerp(Lerp(sample(x, y), sample(x + 1, y), fx), Lerp(sample(x, y + 1), sample(x + 1, y + 1), fx), fy);
}

TerrainSystem::TerrainSystem(uint32_t worldSeed, TilePool& pool, const Progress& progress) : seed(worldSeed), spare(pool.free) {
    while (glGetError() != GL_NO_ERROR) {}
    glGenFramebuffers(1, &framebuffer);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    land = GpuShader(FULLSCREEN_VERTEX_SHADER, LAND_SHADER, "the land");
    const auto bytes = [&](const char* source, const char* name) { return makeCube(FEATURE_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GpuShader(FULLSCREEN_VERTEX_SHADER, source, name)); };
    climate = makeCube(CLIMATE_SIZE, GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT, GpuShader(FULLSCREEN_VERTEX_SHADER, CLIMATE_SHADER, "the climate"));
    if (progress) progress(0.06f);
    region = bytes(REGION_SHADER, "the regions");
    feature = bytes(FEATURE_SHADER, "the special landscapes");
    wild = bytes(WILD_SHADER, "the rare landscapes");
    if (progress) progress(0.15f);
    base = makeCube(BASE_SIZE, GL_R16, GL_RED, GL_UNSIGNED_SHORT, land);
    baseHeights.resize(size_t(BASE_SIZE) * BASE_SIZE * 6);
    readBase();
    if (progress) progress(0.29f);
    settle();
    bindCities(land, nullptr);
    drawCube(base, BASE_SIZE, land); // Again, with the ground of the cities.
    readBase();
    if (progress) progress(0.45f);
    bindCities(land, nullptr);

    const GpuShader mapShader(FULLSCREEN_VERTEX_SHADER, MAP_SHADER, "the map");
    mapTexture = {makeTexture2D(MAP_WIDTH, MAP_HEIGHT, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE), MAP_WIDTH, MAP_HEIGHT, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mapTexture.id, 0);
    glViewport(0, 0, MAP_WIDTH, MAP_HEIGHT);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    bindPlanet(mapShader);
    mapShader.set("texel", 128.0f);
    drawFullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    restoreRaylibState();
    GenTextureMipmaps(&mapTexture);
    SetTextureFilter(mapTexture, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(mapTexture, TEXTURE_WRAP_REPEAT);

    erosion = GpuShader(FULLSCREEN_VERTEX_SHADER, EROSION_SHADER, "erosion");
    smoothing = GpuShader(FULLSCREEN_VERTEX_SHADER, SMOOTH_SHADER, "smoothing");
    surface = GpuShader(FULLSCREEN_VERTEX_SHADER, SURFACE_SHADER, "the surface");
    cover = GpuShader(FULLSCREEN_VERTEX_SHADER, PLANT_SHADER, "the plants");
    // All the graphics memory for the ground at once, because asking for it while flying makes the game stutter.
    while (spare.size() < MOST_TILES + 8) {
        spare.push_back(makeTextures());
        if (progress && spare.size() % 16 == 0) progress(0.48f + 0.14f * float(spare.size()) / (MOST_TILES + 8));
    }
    if (progress) progress(0.62f);
    while (spareBuffers.size() < 24) spareBuffers.push_back(makeBuffers());
    for (unsigned& id : scratch) id = makeTexture2D(HEIGHT_SIZE, HEIGHT_SIZE, GL_R32F, GL_RED, GL_FLOAT, GL_NEAREST);
    glEnable(GL_BLEND);
    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("This graphics card or driver could not make the planet (OpenGL 3.3 is required)");
}

TerrainSystem::TilePool::~TilePool() {
    for (const Textures& t : free) {
        const unsigned ids[] = {t.height, t.surface, t.cover};
        glDeleteTextures(3, ids);
    }
}

TerrainSystem::~TerrainSystem() {
    for (auto& [id, tile] : tiles) {
        if (tile->arrived) glDeleteSync(tile->arrived);
        if (tile->buffers[0]) glDeleteBuffers(2, tile->buffers);
        spare.push_back({tile->height, tile->surface, tile->cover});
    }

    for (const Buffers& b : spareBuffers) { glDeleteBuffers(1, &b.height); glDeleteBuffers(1, &b.cover); }
    for (const unsigned id : {climate, region, feature, wild, settled, base, scratch[0], scratch[1]}) glDeleteTextures(1, &id);
    for (const City& city : towns.all()) glDeleteTextures(1, &city.blockMap);
    glDeleteFramebuffers(1, &framebuffer);
    UnloadTexture(mapTexture);
}

void TerrainSystem::bindPlanet(const GpuShader& shader) const {
    shader.set("worldSeed", seed);
    shader.texture("climateMap", 1, climate, GL_TEXTURE_CUBE_MAP);
    shader.texture("regionMap", 2, region, GL_TEXTURE_CUBE_MAP);
    shader.texture("featureMap", 3, feature, GL_TEXTURE_CUBE_MAP);
    shader.texture("baseMap", 4, base, GL_TEXTURE_CUBE_MAP);
    shader.texture("wildMap", 8, wild, GL_TEXTURE_CUBE_MAP);
    shader.texture("settledMap", 9, settled, GL_TEXTURE_CUBE_MAP);
    shader.set("sunDir", toFloat(SUN_DIRECTION));
}

void TerrainSystem::bindCities(const GpuShader& shader, const TileKey* key) const {
    Vector4 places[Cities::MOST]; float levels[Cities::MOST]; int count = 0;
    const Vec3d middle = key ? directionOf({key->face, key->u(), key->v()}) : Vec3d{};
    for (const City& c : towns.all()) {
        if (key && length(c.up - middle) * PLANET_RADIUS > key->size() * 0.85 + c.radius * 1.8) continue;
        places[count] = {float(c.up.x), float(c.up.y), float(c.up.z), float(c.radius)};
        levels[count++] = float(c.level);
    }
    shader.set("cityCount", count);
    if (count) { shader.set("cities", places, count); shader.set("cityLevels", levels, count); }
}

void TerrainSystem::readBase() {
    glBindTexture(GL_TEXTURE_CUBE_MAP, base);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (int face = 0; face < 6; ++face)
        glGetTexImage(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_RED, GL_UNSIGNED_SHORT, baseHeights.data() + size_t(face) * BASE_SIZE * BASE_SIZE);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
}

void TerrainSystem::settle() {
    constexpr int SITE_SIZE = 512, PLAN = 256;
    const unsigned map = makeCube(SITE_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GpuShader(FULLSCREEN_VERTEX_SHADER, SITE_SHADER, "places for cities"));
    std::vector<uint8_t> sites(size_t(SITE_SIZE) * SITE_SIZE * 4 * 6);
    glBindTexture(GL_TEXTURE_CUBE_MAP, map);
    for (int face = 0; face < 6; ++face) glGetTexImage(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, GL_RGBA, GL_UNSIGNED_BYTE, sites.data() + size_t(face) * SITE_SIZE * SITE_SIZE * 4);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glDeleteTextures(1, &map);
    towns.choose(seed, [&](Vec3d d) { return roughFloorAt(d); }, [&](Vec3d d) {
        const CubePoint p = cubePoint(d);
        const auto index = [](double t) { return std::clamp(int(t * SITE_SIZE), 0, SITE_SIZE - 1); };
        const uint8_t* s = &sites[((size_t(p.face) * SITE_SIZE + size_t(index(p.t))) * SITE_SIZE + size_t(index(p.s))) * 4];
        return Cities::Site{s[0] > 127, float(s[1]) / 255, float(s[2]) / 255};
    });

    // The real heights of each place tell the planners where the water is.
    std::vector<City>& all = towns.all();
    std::vector<std::vector<float>> plans(all.size(), std::vector<float>(size_t(PLAN) * PLAN));
    const unsigned plan = makeTexture2D(PLAN, PLAN, GL_R32F, GL_RED, GL_FLOAT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, plan, 0);
    glViewport(0, 0, PLAN, PLAN);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    bindPlanet(land);
    bindCities(land, nullptr);
    land.set("texel", 32.0f);
    for (size_t i = 0; i < all.size(); ++i) {
        const City& c = all[i];
        land.set("planAxes", toFloat(c.x), toFloat(c.up), toFloat(c.z));
        land.set("planRound", float(c.round()));
        drawFullscreen();
        glReadPixels(0, 0, PLAN, PLAN, GL_RED, GL_FLOAT, plans[i].data());
    }
    land.set("planRound", 0.0f);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteTextures(1, &plan);
    parallelFor(int(all.size()), [&](int i) { Cities::build(all[size_t(i)], plans[size_t(i)]); }, 8);
    for (City& c : all) {
        c.blockMap = makeTexture2D(City::BLOCKS, City::BLOCKS, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, c.blockMap);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, City::BLOCKS, City::BLOCKS, GL_RGBA, GL_UNSIGNED_BYTE, c.blocks.data());
    }
    glBindTexture(GL_TEXTURE_2D, 0);

    const GpuShader shader(FULLSCREEN_VERTEX_SHADER, SETTLED_SHADER, "towns and farmland");
    std::vector<Vector4> places;
    for (const City& c : all) places.push_back({float(c.up.x), float(c.up.y), float(c.up.z), float(c.radius)});
    shader.set("cityCount", int(places.size()));
    if (!places.empty()) shader.set("allCities", places.data(), int(places.size()));
    settled = makeCube(FEATURE_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, shader);
    TraceLog(LOG_INFO, "WORLD: %d cities", int(all.size()));
}

unsigned TerrainSystem::makeCube(int size, int internal, unsigned format, unsigned type, const GpuShader& shader) {
    unsigned id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, id);
    for (int face = 0; face < 6; ++face) glTexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), 0, internal, size, size, 0, format, type, nullptr);
    for (const unsigned axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, axis, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    drawCube(id, size, shader);
    return id;
}

void TerrainSystem::drawCube(unsigned id, int size, const GpuShader& shader) {
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, size, size);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    for (int face = 0; face < 6; ++face) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), id, 0);
        bindPlanet(shader);
        shader.set("cubeFace", face);
        shader.set("cubeSize", float(size));
        shader.set("texel", float(FACE_SIZE / size));
        // Bound the amount of terrain queued ahead of a loading frame. Scissor
        // keeps the full face's coordinates and texture derivatives unchanged.
        glEnable(GL_SCISSOR_TEST);
        const int rows = std::min(size, 512 * 512 / size);
        for (int y = 0; y < size; y += rows) {
            glScissor(0, y, size, std::min(rows, size - y));
            drawFullscreen();
            glFinish();
        }
        glDisable(GL_SCISSOR_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    restoreRaylibState();
    glEnable(GL_BLEND);
}

void TerrainSystem::setPlace(const GpuShader& shader, const TileKey& key, double texel) const {
    const FaceAxes& axes = FACES[key.face];
    shader.set("cubeFace", -1);
    shader.set("texel", float(texel));
    shader.set("tileFace", key.face);
    shader.set("tileSize", float(key.size()));
    shader.set("tileTan", Vector2{float(std::tan(key.u() / PLANET_RADIUS)), float(std::tan(key.v() / PLANET_RADIUS))});
    shader.set("tileMiddle", Vector2{float(key.u()), float(key.v())});
    shader.set("tileCell", key.x * COVER_CELLS, key.y * COVER_CELLS);
    shader.set("faceAxes", toFloat(axes.east), toFloat(axes.out), toFloat(axes.north));
}

TerrainSystem::Textures TerrainSystem::makeTextures() const {
    const Textures t{makeTexture2D(HEIGHT_SIZE, HEIGHT_SIZE, GL_R16, GL_RED, GL_UNSIGNED_SHORT), makeTexture2D(SURFACE_SIZE, SURFACE_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE),
                     makeTexture2D(COVER_SIZE, COVER_SIZE, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE)};
    for (const unsigned id : {t.surface, t.cover}) {
        glBindTexture(GL_TEXTURE_2D, id);
        setMipmaps(2); // More would mix in ground from outside the border.
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}
TerrainSystem::Buffers TerrainSystem::makeBuffers() const {
    Buffers b{};
    for (const auto& [id, bytes] : {std::pair{&b.height, HEIGHT_SIZE * HEIGHT_SIZE * 2}, std::pair{&b.cover, COVER_SIZE * COVER_SIZE * 4}}) {
        glGenBuffers(1, id);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, *id);
        glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return b;
}

void TerrainSystem::make(const TileKey& key) {
    auto owned = std::make_unique<Tile>();
    Tile& tile = *owned;
    tile.key = key;
    tile.lastUsed = frame;
    tile.born = GetTime();
    const Tile* parent = key.level > 0 ? find({key.face, key.level - 1, key.x / 2, key.y / 2}) : nullptr;
    if (parent) { tile.low = parent->low; tile.high = parent->high; }
    if (spare.empty()) spare.push_back(makeTextures());
    if (spareBuffers.empty()) spareBuffers.push_back(makeBuffers());
    tile.height = spare.back().height; tile.surface = spare.back().surface; tile.cover = spare.back().cover;
    tile.buffers[0] = spareBuffers.back().height; tile.buffers[1] = spareBuffers.back().cover;
    spare.pop_back();
    spareBuffers.pop_back();
    const double texel = key.size() / TILE_QUADS;
    const auto target = [&](unsigned texture, int size) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glViewport(0, 0, size, size);
    };
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);

    target(scratch[0], HEIGHT_SIZE);
    bindPlanet(land); bindCities(land, &key); setPlace(land, key, texel);
    drawFullscreen();
    target(scratch[1], HEIGHT_SIZE);
    bindPlanet(erosion); bindCities(erosion, &key); setPlace(erosion, key, texel);
    erosion.texture("heightMap", 5, scratch[0]);
    drawFullscreen();
    target(tile.height, HEIGHT_SIZE);
    smoothing.texture("heightMap", 5, scratch[1]);
    drawFullscreen();
    // The processor needs the heights too. Reading them into a buffer does not make anything wait.
    const bool finest = key.level == FINEST_LEVEL;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, tile.buffers[0]);
    glReadPixels(0, 0, HEIGHT_SIZE, HEIGHT_SIZE, GL_RED, GL_UNSIGNED_SHORT, nullptr);

    target(tile.surface, SURFACE_SIZE);
    bindPlanet(surface); setPlace(surface, key, texel);
    surface.texture("heightMap", 5, tile.height);
    int slot = 6;
    for (const auto& [name, place, up] : {std::tuple{"widerMap", "wider", 1}, std::tuple{"widestMap", "widest", 3}}) {
        const Tile* other = &tile;
        for (int i = 0; i < up && other->key.level > 0; ++i) {
            const Tile* next = find({key.face, other->key.level - 1, other->key.x / 2, other->key.y / 2});
            if (!next) break;
            other = next;
        }
        surface.texture(name, slot++, other->height);
        surface.set(place, Vector3{float(other->key.u() - key.u()), float(other->key.v() - key.v()), float(other->key.size())});
    }
    drawFullscreen();
    target(tile.cover, COVER_SIZE);
    bindPlanet(cover); setPlace(cover, key, texel);
    cover.set("texel", float(key.size() / COVER_CELLS));
    cover.texture("heightMap", 5, tile.height);
    cover.texture("surfaceMap", 6, tile.surface);
    const City* city = key.level >= 5 ? towns.near(directionOf({key.face, key.u(), key.v()}), key.size()) : nullptr;
    cover.set("cityOn", city ? 1.0f : 0.0f);
    cover.texture("blockMap", 10, city ? city->blockMap : towns.all().empty() ? 0 : towns.all()[0].blockMap);
    if (city) { cover.set("cityPlan", toFloat(city->x), toFloat(city->up), toFloat(city->z)); cover.set("cityRound", float(city->round())); }
    drawFullscreen();
    if (finest) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, tile.buffers[1]);
        glReadPixels(0, 0, COVER_SIZE, COVER_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    tile.arrived = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    for (const unsigned id : {tile.surface, tile.cover}) {
        glBindTexture(GL_TEXTURE_2D, id);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    onTheWay.push_back(&tile);
    tiles[key.packed()] = std::move(owned);
    ++made;
}

void TerrainSystem::collect(bool wait) {
    std::erase_if(onTheWay, [&](Tile* tile) {
        const GLenum state = glClientWaitSync(tile->arrived, wait ? GL_SYNC_FLUSH_COMMANDS_BIT : 0, wait ? GLuint64(2'000'000'000) : 0);
        if (state == GL_TIMEOUT_EXPIRED) return false;
        glDeleteSync(tile->arrived);
        tile->arrived = nullptr;
        auto heights = std::make_shared<TileHeights>();
        heights->key = tile->key;
        heights->stored.resize(size_t(HEIGHT_SIZE) * HEIGHT_SIZE);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, tile->buffers[0]);
        glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(heights->stored.size() * 2), heights->stored.data());
        const auto [low, high] = std::minmax_element(heights->stored.begin(), heights->stored.end());
        const auto metres = [](uint16_t h) { return float(h) * (HEIGHT_SPAN / 65535.0f) + HEIGHT_LOW; };
        tile->low = metres(*low);
        tile->high = tile->low < 0 ? std::max(metres(*high), 0.0f) : metres(*high); // Over a sea floor there is water.
        if (tile->key.level == FINEST_LEVEL) {
            std::vector<uint8_t> cells(size_t(COVER_SIZE) * COVER_SIZE * 4);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, tile->buffers[1]);
            glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(cells.size()), cells.data());
            for (int y = 0; y < COVER_CELLS; ++y) for (int x = 0; x < COVER_CELLS; ++x) {
                const int kind = (cells[size_t((y + COVER_BORDER) * COVER_SIZE + x + COVER_BORDER) * 4] * 16 + 127) / 255;
                if (kind) tile->plantKinds[size_t(y / 16 * 8 + x / 16)] |= uint16_t(1 << kind);
            }
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        spareBuffers.push_back({tile->buffers[0], tile->buffers[1]});
        tile->buffers[0] = tile->buffers[1] = 0;
        tile->heights = std::move(heights);
        return true;
    });
}

const Tile* TerrainSystem::find(const TileKey& key) const {
    const auto found = tiles.find(key.packed());
    return found == tiles.end() ? nullptr : found->second.get();
}

double TerrainSystem::distanceTo(const TileKey& key, double low, double high, Vec3d viewer) {
    const FacePoint at = onFace(key.face, viewer);
    const double half = key.size() / 2, radius = length(viewer);
    const Vec3d nearest = directionOf({key.face, std::clamp(at.u, key.u() - half, key.u() + half), std::clamp(at.v, key.v() - half, key.v() + half)});
    return length(nearest * std::clamp(radius, PLANET_RADIUS + low, PLANET_RADIUS + high) - viewer);
}

// Walks down the tree and notes every tile that should be there. A tile is made only after the one around it.
void TerrainSystem::look(const TileKey& key, Vec3d viewer, Vec3d ahead) {
    const auto found = tiles.find(key.packed());
    if (found == tiles.end()) {
        const double near = std::min(distanceTo(key, HEIGHT_LOW, HIGHEST_GROUND, viewer), distanceTo(key, HEIGHT_LOW, HIGHEST_GROUND, ahead));
        wanted.push_back({key, near / key.size()});
        return;
    }
    Tile& tile = *found->second;
    tile.lastUsed = frame;
    if (key.level == FINEST_LEVEL) return;
    for (int i = 0; i < 4; ++i) {
        const TileKey child{key.face, key.level + 1, key.x * 2 + i % 2, key.y * 2 + i / 2};
        const double reach = reachOf(child.size()) * 1.08; // A little early, so that it is there in time.
        if (distanceTo(child, tile.low, tile.high, viewer) < reach || distanceTo(child, tile.low, tile.high, ahead) < reach) look(child, viewer, ahead);
    }
}

void TerrainSystem::update(Vec3d viewer, Vec3d velocity, int mostNewTiles) {
    ++frame;
    collect(false);
    wanted.clear();
    for (int face = 0; face < 6; ++face) look({face, 0, 0, 0}, viewer, viewer + velocity * 0.35);
    if (wanted.empty() || mostNewTiles <= 0) { dropOld(); return; }
    std::sort(wanted.begin(), wanted.end(), [](const Wish& a, const Wish& b) { return a.urgency < b.urgency; });
    rlDrawRenderBatchActive();
    const size_t count = std::min(wanted.size(), size_t(mostNewTiles));
    for (size_t i = 0; i < count; ++i) make(wanted[i].key);
    wanted.erase(wanted.begin(), wanted.begin() + std::ptrdiff_t(count));
    restoreRaylibState();
    glEnable(GL_BLEND);
    dropOld();
}

void TerrainSystem::prepare(Vec3d viewer, const Progress& progress) {
    int batch = 0;
    do {
        update(viewer, {}, progress ? 12 : 64);
        if (progress) progress(1.0f - 1.0f / float(++batch + 1));
        collect(true); // The real heights decide which tiles come next.
    } while (!wanted.empty());
    update(viewer, {}, 64);
    collect(true);
    for (auto& [id, tile] : tiles) tile->born = -10; // Do not fade in.
}

void TerrainSystem::dropOld() {
    if (tiles.size() <= MOST_TILES) return;
    std::vector<Tile*> old;
    for (auto& [id, tile] : tiles) if (tile->lastUsed < frame && tile->key.level > 0 && !tile->arrived) old.push_back(tile.get());
    // Small tiles first, because a tile must not outlive the one around it.
    std::sort(old.begin(), old.end(), [](const Tile* a, const Tile* b) { return a->lastUsed != b->lastUsed ? a->lastUsed < b->lastUsed : a->key.level > b->key.level; });
    size_t extra = tiles.size() - MOST_TILES;
    for (const Tile* tile : old) {
        if (extra-- == 0) break;
        spare.push_back({tile->height, tile->surface, tile->cover});
        tiles.erase(tile->key.packed());
    }
}

double TerrainSystem::floorAt(Vec3d place) const {
    const int face = faceOf(place);
    const FacePoint at = onFace(face, place);
    const double size = FACE_SIZE / (1 << FINEST_LEVEL);
    const int last = (1 << FINEST_LEVEL) - 1;
    int x = std::clamp(int((at.u + FACE_SIZE / 2) / size), 0, last), y = std::clamp(int((at.v + FACE_SIZE / 2) / size), 0, last);
    for (int level = FINEST_LEVEL; level >= 3; --level, x /= 2, y /= 2)
        if (const Tile* tile = find({face, level, x, y}); tile && tile->heights) return tile->heights->heightAt(at.u, at.v);
    return roughFloorAt(place);
}

double TerrainSystem::roughFloorAt(Vec3d d) const {
    const CubePoint p = cubePoint(d);
    const int face = p.face;
    const double gx = p.s * BASE_SIZE - 0.5, gy = p.t * BASE_SIZE - 0.5;
    const int ix = int(std::floor(gx)), iy = int(std::floor(gy));
    const auto at = [&](int i, int j) {
        const uint16_t h = baseHeights[(size_t(face) * BASE_SIZE + size_t(std::clamp(j, 0, BASE_SIZE - 1))) * BASE_SIZE + size_t(std::clamp(i, 0, BASE_SIZE - 1))];
        return double(h) * (HEIGHT_SPAN / 65535.0) + HEIGHT_LOW;
    };
    const double fx = gx - ix, fy = gy - iy;
    return (at(ix, iy) * (1 - fx) + at(ix + 1, iy) * fx) * (1 - fy) + (at(ix, iy + 1) * (1 - fx) + at(ix + 1, iy + 1) * fx) * fy;
}

std::vector<const Tile*> TerrainSystem::finestNear(Vec3d place, double radius) const {
    std::vector<const Tile*> result;
    const int along = 1 << FINEST_LEVEL, reach = int(std::ceil(radius / FINEST_TILE * 1.4)); // Tiles are narrower near the corners of a face.
    const Vec3d up = normalize(place);
    for (int face = 0; face < 6; ++face) {
        if (dot(FACES[face].out, up) < 0.5) continue;
        const FacePoint at = onFace(face, place);
        const int cx = int(std::floor((at.u + FACE_SIZE / 2) / FINEST_TILE)), cy = int(std::floor((at.v + FACE_SIZE / 2) / FINEST_TILE));
        for (int y = std::max(cy - reach, 0); y <= std::min(cy + reach, along - 1); ++y) for (int x = std::max(cx - reach, 0); x <= std::min(cx + reach, along - 1); ++x)
            if (const Tile* tile = find({face, FINEST_LEVEL, x, y}); tile && distanceTo(tile->key, tile->low, tile->high, place) < radius) result.push_back(tile);
    }
    return result;
}

float TerrainSystem::sunlightAt(Vec3d place) const {
    if (altitudeOf(place) < 0) place = normalize(place) * PLANET_RADIUS; // Under water, it is the light on the waves above.
    const double height = dot(normalize(place), SUN_DIRECTION);
    float lit = float(std::clamp((height + 0.07) / 0.1, 0.0, 1.0));
    double t = 10;
    for (int i = 0; i < 60 && lit > 0; ++i) {
        const Vec3d q = place + SUN_DIRECTION * t;
        lit = std::min(lit, float(0.5 + 14 * (altitudeOf(q) - heightAt(q)) / t));
        t += 8 + t * 0.07;
    }
    return std::clamp(lit, 0.0f, 1.0f);
}

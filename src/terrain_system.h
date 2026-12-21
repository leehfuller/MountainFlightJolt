// The ground of the whole planet. Six square faces are split into ever smaller tiles, and the graphics card makes a tile
// when the viewer comes near it. Every tile has the same number of samples, so a tile half the size shows twice the detail.
#pragma once
#include "cities.h"
#include "geometry.h"
#include "gpu.h"

#include <array>
#include <functional>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

constexpr int TILE_QUADS = 256;                                 // Height samples along a tile, 4 m apart in the finest.
constexpr int FINEST_LEVEL = 8;                                 // Level 0 is a whole face, and each level halves the size.
constexpr double FINEST_TILE = FACE_SIZE / (1 << FINEST_LEVEL); // 1024 m
constexpr int HEIGHT_BORDER = 8, HEIGHT_SIZE = TILE_QUADS + 1 + 2 * HEIGHT_BORDER;
constexpr float HEIGHT_LOW = -1300.0f, HEIGHT_SPAN = 5600.0f;   // Heights are stored as 16 bits over this range.
constexpr float HIGHEST_GROUND = HEIGHT_LOW + HEIGHT_SPAN;
// A tile is used up to this many times its own size away. Raise it for more detail far away, lower it for speed.
constexpr double LEVEL_REACH = 3.9;
constexpr double reachOf(double size) { return LEVEL_REACH * size; }

struct TileKey {
    int face = 0, level = 0, x = 0, y = 0;
    double size() const { return FACE_SIZE / (1 << level); }
    double u() const { return (x + 0.5) * size() - FACE_SIZE / 2; } // The middle, in metres along the face.
    double v() const { return (y + 0.5) * size() - FACE_SIZE / 2; }
    uint64_t packed() const { return uint64_t(face) << 40 | uint64_t(level) << 32 | uint64_t(x) << 16 | uint64_t(y); }
};

// The heights of a tile for use on the processor. They stay alive while the physics still works with them.
struct TileHeights {
    TileKey key;
    std::vector<uint16_t> stored; // HEIGHT_SIZE x HEIGHT_SIZE, with the border.
    float sample(int x, int y) const { // Height of the ground, below 0 for the sea floor. 0 to TILE_QUADS is the tile itself.
        const int i = std::clamp(x + HEIGHT_BORDER, 0, HEIGHT_SIZE - 1), j = std::clamp(y + HEIGHT_BORDER, 0, HEIGHT_SIZE - 1);
        return float(stored[size_t(j) * HEIGHT_SIZE + size_t(i)]) * (HEIGHT_SPAN / 65535.0f) + HEIGHT_LOW;
    }
    float heightAt(double u, double v) const; // Interpolated. In metres along the face.
};

struct Tile {
    TileKey key;
    unsigned height = 0, surface = 0, cover = 0; // Textures.
    float low = HEIGHT_LOW, high = HIGHEST_GROUND; // Lowest and highest ground or water, once `heights` has arrived.
    std::shared_ptr<const TileHeights> heights;  // Empty until the graphics card has sent them back.
    std::array<uint16_t, 64> plantKinds{};       // Finest tiles: for each of 8 x 8 squares, a bit per kind of plant.
    uint64_t lastUsed = 0;
    double born = 0; // When it was made, so that it can fade in.
    unsigned buffers[2]{};
    GLsync arrived = nullptr;
};

class TerrainSystem {
public:
    // Every seed gives a different planet. Needs an open window. Throws std::runtime_error on failure.
    using Progress = std::function<void(float)>;
    struct Textures { unsigned height, surface, cover; };
    // Only storage survives a world change. Each new tile overwrites all three maps.
    struct TilePool {
        std::vector<Textures> free;
        TilePool() = default;
        TilePool(const TilePool&) = delete;
        TilePool& operator=(const TilePool&) = delete;
        ~TilePool();
    };
    explicit TerrainSystem(uint32_t seed, TilePool& pool, const Progress& progress = {});
    ~TerrainSystem();
    TerrainSystem(const TerrainSystem&) = delete;
    TerrainSystem& operator=(const TerrainSystem&) = delete;

    // Call once per frame. Makes the most urgent missing tiles around the viewer and drops the ones not used for longest.
    void update(Vec3d viewer, Vec3d velocity, int mostNewTiles);
    void prepare(Vec3d viewer, const Progress& progress = {}); // Makes everything needed at a place at once, for a start or a jump.

    double floorAt(Vec3d place) const;       // Height of the ground under a place. Below 0 it is the sea floor.
    double heightAt(Vec3d place) const { return std::max(floorAt(place), 0.0); } // The same, but 0 on the sea.
    double roughFloorAt(Vec3d place) const;  // Works everywhere at once, but leaves out everything small.
    double roughHeightAt(Vec3d place) const { return std::max(roughFloorAt(place), 0.0); }
    double clearAt(Vec3d place) const { return std::max(heightAt(place), towns.roofAt(place)); } // Above the buildings too.
    const Cities& cities() const { return towns; }
    const Tile* find(const TileKey& key) const;
    std::vector<const Tile*> finestNear(Vec3d place, double radius) const; // Finest tiles within a distance.
    float sunlightAt(Vec3d place) const; // 1 in the sun, and 0 at night or in the shadow of a mountain.
    // Nearest distance from the viewer to a square of the ground, whose heights lie between low and high.
    static double distanceTo(const TileKey& key, double low, double high, Vec3d viewer);

    unsigned climateMap() const { return climate; }
    unsigned regionMap() const { return region; }
    unsigned featureMap() const { return feature; }
    unsigned wildMap() const { return wild; }
    unsigned settledMap() const { return settled; }
    Texture2D map() const { return mapTexture; } // The whole planet: 360 degrees across and 180 down, north at the top.
    int tileCount() const { return int(tiles.size()); }
    int waiting() const { return int(wanted.size()); }
    long long tilesMade() const { return made; }

private:
    struct Wish { TileKey key; double urgency; };

    struct Buffers { unsigned height, cover; };          // For sending heights and plants back.
    Textures makeTextures() const;
    Buffers makeBuffers() const;
    unsigned makeCube(int size, int internal, unsigned format, unsigned type, const GpuShader& shader);
    void drawCube(unsigned id, int size, const GpuShader& shader);
    void readBase();     // Copies the rough heights to the processor.
    void settle();       // Finds places for the cities and plans them.
    void bindPlanet(const GpuShader& shader) const;
    void bindCities(const GpuShader& shader, const TileKey* key) const; // Those that matter to a tile, or all.
    void setPlace(const GpuShader& shader, const TileKey& key, double texel) const;
    void look(const TileKey& key, Vec3d viewer, Vec3d ahead);
    void make(const TileKey& key);
    void collect(bool wait); // Takes in the heights that the graphics card has finished sending.
    void dropOld();

    uint32_t seed;
    unsigned climate = 0, region = 0, feature = 0, wild = 0, settled = 0, base = 0;
    Cities towns;
    Texture2D mapTexture{};
    std::vector<uint16_t> baseHeights; // Six faces in OpenGL's cube map order.
    GpuShader land, erosion, smoothing, surface, cover;
    unsigned scratch[2]{}, framebuffer = 0;
    std::unordered_map<uint64_t, std::unique_ptr<Tile>> tiles;
    std::vector<Textures>& spare;
    std::vector<Buffers> spareBuffers;
    std::vector<Tile*> onTheWay;
    std::vector<Wish> wanted;
    uint64_t frame = 1;
    long long made = 0;
};

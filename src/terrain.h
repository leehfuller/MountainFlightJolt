// The world: continents, seas, climates, mountains and plants. It is generated on the GPU and repeats seamlessly, so
// it can be flown over forever.
#pragma once
#include "raylib.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// The map is TERRAIN_GRID x TERRAIN_GRID samples and repeats every TERRAIN_PERIOD metres in X and Z.
// The equator is at Z = 0 and the poles at Z = +-TERRAIN_PERIOD / 2. North is +Z and east is -X.
constexpr int TERRAIN_GRID = 16384;
constexpr float TERRAIN_STEP = 4.0f;
constexpr float TERRAIN_PERIOD = TERRAIN_GRID * TERRAIN_STEP;
constexpr float TERRAIN_VIEW_DISTANCE = 16000.0f;
constexpr float TERRAIN_LOW = -300.0f, TERRAIN_SPAN = 3200.0f; // Heights are stored as 16 bits over this range.

// Colours and light shared by the sky and the world.
struct Atmosphere {
    Vector3 sunDirection; // Unit vector pointing towards the sun.
    Color haze;           // Horizon colour that distant ground fades into.
    Color sky;            // Overhead colour, reflected by the sea.
    float time;           // Seconds, for waves and wind.
    Matrix shipShadow{};          // See ShipModel::castShadow().
    unsigned int shipShadowMap = 0;
};

class Terrain {
public:
    // Every seed gives a different world. Needs an open window, because the GPU generates the map.
    explicit Terrain(uint32_t seed = 0); // Throws std::runtime_error on failure.
    ~Terrain();
    Terrain(const Terrain&) = delete;
    Terrain& operator=(const Terrain&) = delete;

    // Height of the ground, or 0 on the sea. Grid indices wrap around, so any integer is valid.
    float sample(int x, int z) const {
        const float h = heights[size_t(z & (TERRAIN_GRID - 1)) * TERRAIN_GRID + size_t(x & (TERRAIN_GRID - 1))] * (TERRAIN_SPAN / 65535.0f) + TERRAIN_LOW;
        return h > 0 ? h : 0;
    }
    float heightAt(float x, float z) const;                  // Interpolated height.
    float highestNear(float x, float z, float radius) const; // Highest ground within a square.
    // A size x size grid of every stride-th height, starting at sample (x, z). Each is the highest of its neighbours,
    // so that no thin spire is missed.
    std::vector<float> collisionHeights(int x, int z, int size, int stride) const;
    void draw(const Camera3D& camera, float aspect, const Atmosphere& air, float opacity) const;
    Texture2D map() const { return mapTexture; } // The whole world from above: u and v are x and z / TERRAIN_PERIOD.

private:
    struct Range { float low, high; };
    struct View;
    struct Program { Shader shader; int viewProjection, camera, sun, haze, sky, opacity, time; };
    struct Plant { Mesh close, distant; float range; };
    Program loadProgram(const char* vertex, const char* fragment) const;
    void begin(const Program& program, const View& view, const Atmosphere& air, float opacity) const;
    bool drawNode(const View& view, int level, int x, int z) const;
    void drawPatch(const Mesh& mesh, int level, float x, float z) const;
    void drawTrees(const View& view) const;
    void drawGrass(const View& view) const;

    std::vector<uint16_t> heights;
    std::vector<std::vector<Range>> ranges; // Lowest and highest ground in every node, for each level.
    std::vector<uint8_t> plantKinds;        // For every tree tile, one bit per kind of plant that grows there.
    std::vector<Texture2D> textures;
    Texture2D mapTexture{};
    Mesh patch{}, quarterPatch{}, tuft{};
    Plant plants[6]{};                      // Conifer, broadleaf, palm, bush, acacia, cactus.
    Program ground{}, trees{}, grass{};
    int locPatch{}, locShadowOn{}, locShadow{}, locTreeTile{}, locTreeKind{}, locTreeDistances{}, locTreeSolid{}, locGrassTile{};
};

extern const Vector3 SUN_DIRECTION;

// Maps a world coordinate into [-TERRAIN_PERIOD/2, TERRAIN_PERIOD/2).
float wrapCoordinate(float v);

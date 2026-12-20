// The moon: its shape, and the tiles that show it. MoonShape gives the exact height of any place. MoonTerrain splits the six faces
// of a cube into ever smaller tiles near the viewer, and works them out on spare processor cores. Places are directions from the
// middle of the moon along the axes of planet space, because the moon does not turn.
#pragma once
#include "geometry.h"
#include "gpu.h"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class MoonShape {
public:
    explicit MoonShape(uint32_t seed);
    double heightAt(Vec3d direction) const { return heightAt(direction, 1.0); } // Metres above MOON_RADIUS.
    double heightAt(Vec3d direction, double finest) const;                      // Leaves out what is smaller than `finest` metres.
    // The same for a square of `wide` x `wide` directions on a tile, some twenty times faster, and how much bright dust craters have thrown there.
    void heightsOver(const std::vector<Vec3d>& directions, int wide, double finest, std::vector<float>& heights, std::vector<float>& fresh) const;
    double freshAt(Vec3d direction) const;      // Bright dust, as above.
    double roughAt(Vec3d direction) const;       // From a map, very quickly. Good to some 100 m across.
    float brightness(Vec3d direction) const { return brightness(direction, freshAt(direction)); } // Of the ground, about 0 to 1: dark seas, pale highlands and bright rays.
    float sunlightAt(Vec3d direction, double height) const; // 0 in the shadow of a mountain or at night.

    // Level ground for a colony, in the middle of a large old crater.
    struct Site { Vec3d up; double floor; }; // `floor` is the height of the plain, whose ground is perfectly flat.
    static constexpr double FLAT = 430, PLAIN = 1500, WALL = 5200; // Metres from the middle: flat ground, the plain and the crater's wall.
    const std::vector<Site>& sites() const { return places; }

    static constexpr int MAP = 512;                          // Samples along a face of the map.
    const std::vector<float>& map() const { return rough; }  // Six faces of (MAP + 1) x (MAP + 1) heights.
    static Vec3d directionOf(int face, double a, double b);  // a and b run from -1 to 1 across a face.
    static void onFace(int face, Vec3d direction, double& a, double& b);

    friend class MoonTerrain;
private:
    struct Crater { Vec3d middle; double radius, depth, rim; float fresh; };
    float brightness(Vec3d direction, double fresh) const;
    double withSites(Vec3d direction, double height) const; // Makes room for the colonies.
    bool craterIn(int x, int y, int z, int octave, Crater& crater) const; // Whether this cell holds one.
    template <class Use> void cratersNear(Vec3d direction, int octave, const Use& use) const;
    static double bowl(const Crater& c, double away); // Height that a crater adds, at `away` times its radius.
    double ground(Vec3d direction, double finest) const; // Without craters and sites.

    uint32_t seed;
    std::vector<Site> places;
    std::vector<float> rough;
};

struct MoonTileKey {
    int face = 0, level = 0, x = 0, y = 0;
    uint64_t packed() const { return uint64_t(face) << 40 | uint64_t(level) << 32 | uint64_t(x) << 16 | uint64_t(y); }
    double size() const { return MOON_RADIUS * 3.14159265358979323846 / 2 / (1 << level); } // Metres.
    Vec3d at(double u, double v) const { const double s = 2.0 / (1 << level); return MoonShape::directionOf(face, (x + u) * s - 1, (y + v) * s - 1); } // 0 to 1 across the tile.
};

class MoonTerrain {
public:
    static constexpr int QUADS = 64, FINE = QUADS * 2, FINEST = 9; // Squares along a tile, samples for its shading, and the last level.
    static constexpr double REACH = 2.7; // A tile is split when it is nearer than this many times its own size.

    // What a processor core works out for a tile.
    struct Data {
        MoonTileKey key;
        Vec3d middle;                     // Where the tile's own positions start, from the middle of the moon.
        std::vector<float> heights;       // (FINE + 1) x (FINE + 1).
        struct Corner { float x, y, z, drop; };
        std::vector<Corner> corners;      // And the skirt that hides gaps. `drop` is how much lower the next coarser tile is there.
        std::vector<uint16_t> shading;    // Direction of the surface, brightness and sunlight for each sample.
        std::vector<Vector4> rocks;       // Place and size. Only on the finest tiles.
        LocalFrame axes; Vector3 low{}, high{}; // A box around it along these axes, from `middle`.
        std::shared_ptr<const Data> parent;
    };
    struct Tile {
        std::shared_ptr<const Data> data;
        unsigned shape = 0, buffer = 0, shading = 0, rockShape = 0, rockBuffer = 0;
        uint64_t lastUsed = 0;
        double born = 0;
    };
    MoonTerrain(const MoonShape& shape, unsigned rockMesh, unsigned rockNormals); // Vertex buffers of the rock that is drawn many times.
    ~MoonTerrain();
    MoonTerrain(const MoonTerrain&) = delete;
    MoonTerrain& operator=(const MoonTerrain&) = delete;

    // Both take the viewer relative to the middle of the moon.
    void update(Vec3d viewer, Vec3d velocity);
    void prepare(Vec3d viewer); // Waits until everything is there, or most of it. The finest tiles may still fade in afterwards.
    struct Shown { const Tile* tile; const Tile* parent; };
    const std::vector<Shown>& shown() const { return visible; }
    int waiting() const { return int(wishes.size()); }
    int tileCount() const { return int(tiles.size()); }
    static int indexCount();

private:
    struct Wish { MoonTileKey key; double urgency; std::shared_ptr<const Data> parent; };
    std::shared_ptr<const Data> make(const MoonTileKey& key, const std::shared_ptr<const Data>& parent) const;
    void work();
    void upload(std::shared_ptr<const Data> data);
    void look(const MoonTileKey& key, const Tile& tile, const Tile* parent, Vec3d viewer, Vec3d ahead);
    static double distanceTo(const Data& data, Vec3d viewer);
    static bool overHorizon(const Data& data, Vec3d viewer);
    void drop(Tile& tile);

    const MoonShape& shape;
    unsigned indices = 0, rockMesh, rockNormals;
    std::unordered_map<uint64_t, Tile> tiles;
    std::vector<Shown> visible;
    std::vector<Wish> wishes;
    uint64_t frame = 1;

    std::vector<std::thread> workers;
    std::mutex lock;
    std::condition_variable wake, done;
    std::vector<Wish> todo;                        // The most urgent last.
    std::unordered_set<uint64_t> busy;
    std::vector<std::shared_ptr<const Data>> ready;
    bool stopping = false;
};

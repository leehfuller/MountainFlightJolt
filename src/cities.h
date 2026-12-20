// Where the cities of a world are, and what stands in them. A city is a grid of blocks of 128 m with streets between them,
// laid over ground that TerrainSystem levels for it. Every building is made of a few simple parts, which CityRenderer draws
// and PhysicsWorld makes solid.
#pragma once
#include "geometry.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

enum class PartShape { Box, Cylinder, Gable, Dome, Twisted };
constexpr int PART_SHAPES = 5;
// What a part is made of. CityRenderer's shader knows them by number.
// From Skin on, it is a layer of the pictures of the cities.
enum class PartLook { BlueGlass, DarkGlass, Concrete, Brick, Stone, Plaster, Metal, Tiles, Dark, Green, Neon, Lamp, House, Deck, Gold, Truss, Skin };
// The first layer of each kind of picture, see city_skins.h. Each has four variations.
enum CitySkin { SKIN_PARK = 0, SKIN_SQUARE = 4, SKIN_TOWERS = 8, SKIN_FLATS = 12, SKIN_HOUSES = 16, SKIN_INDUSTRY = 20, SKIN_ROOFS = 24, SKIN_SHOPS = 28,
                SKIN_ROADS = 32, SKIN_PAVEMENTS = 36, SKIN_CARPARKS = 40, SKIN_SITES = 44, SKIN_COUNT = 48 };

// In metres along the axes of the city. Goes to the graphics card as it is.
struct CityPart {
    float x, z, bottom, turn;             // The middle of its foot, with `bottom` above the streets.
    float halfX, halfZ, height, luck;
    float taper, twist, shape, look;      // How wide the top is compared to the foot, and radians from bottom to top.
};
struct CityCar { float along, from, length, upDown; float speed, phase, side, luck; }; // upDown is 1 for streets along z.
struct CityLight { float x, z, height, kind; };                                        // 0 warm, 1 white, 2 coloured, 3 a red beacon.

enum class CityKind { Modern, Desert, Old, Future };

struct City {
    static constexpr int BLOCKS = 64;      // Along one side of the grid.
    static constexpr double BLOCK = 128;
    Vec3d up, x, z;                        // Its middle, and its axes along the ground.
    double radius = 0, level = 0;          // Metres. `level` is the height of the streets above the sea.
    CityKind kind = CityKind::Modern;
    uint32_t seed = 0;
    std::string name;
    std::vector<CityPart> parts;           // Sorted by shape.
    int first[PART_SHAPES + 1]{};          // Where each shape begins.
    std::vector<CityCar> cars;
    std::vector<CityLight> lights;
    std::vector<uint8_t> blocks;           // Four bytes per block, as CITY_GLSL_LAYOUT wants them.
    unsigned blockMap = 0;                 // The same as a texture. Belongs to TerrainSystem.
    float highest = 0;                     // The top of its tallest building, above the streets.

    double round() const { return PLANET_RADIUS + level; }
    Vec3d middle() const { return up * round(); }
    Vec3d place(double ax, double az, double above) const;  // From city metres to planet space.
    Vector2 local(Vec3d place) const { const Vec3d d = normalize(place) * round(); return {float(dot(d, x)), float(dot(d, z))}; }
    // How high the buildings reach around a place, above the sea. 0 outside of the city.
    double roofAt(Vec3d place) const;

private:
    friend class Cities;
    std::vector<uint16_t> roofs;           // The highest roof in each block.
};

class Cities {
public:
    static constexpr int MOST = 96;        // Also in SETTLED_SHADER.
    struct Site { bool fine; float heat, wet; };
    // Looks for good places: gentle land, best beside water.
    void choose(uint32_t seed, const std::function<double(Vec3d)>& height, const std::function<Site(Vec3d)>& site);
    // Plans the streets and buildings. `heights` are 256 x 256 samples, 32 m apart, around the middle.
    static void build(City& city, const std::vector<float>& heights);

    std::vector<City>& all() { return list; }
    const std::vector<City>& all() const { return list; }
    const City* near(Vec3d place, double margin) const; // The nearest one whose edge is less than `margin` away.
    double roofAt(Vec3d place) const { const City* c = near(place, 800); return c ? c->roofAt(place) : 0; }

private:
    std::vector<City> list;
};

// Colonies on the moon. Every building has the same round ports (see LunarBuilder), so any two can be joined. A colony starts from a
// command centre and grows along corridors. The first one follows the plan of the reference pictures, and the others are made up.
#pragma once
#include "geometry.h"
#include "lunar_builder.h"
#include "moon.h"
#include "placing.h"

#include <random>
#include <string>

struct Colony {
    struct Module { LunarBuilder::Part part; Placing where; int turn; }; // In metres from the middle of the colony. `turn` counts quarter turns.
    struct Port { float x, z; int way; };                  // Looks towards +z, +x, -z or -x for 0 to 3.

    std::string name;
    Vec3d place;                   // On the ground, in planet space.
    LocalFrame frame;              // Level axes.
    float reach = 0;               // How far it spreads from its middle,
    float road = 0;                // and the radius of the track that the rover drives on.
    std::vector<Module> modules;   // Everything that stands still.

    Colony(const MoonShape& shape, int site, uint32_t seed);
    std::vector<Module> pieces(double time) const; // With everything that moves.
    Vec3d at(Vector3 p) const { return place + frame.toPlanet(p); }
    const std::vector<Vector3>& pads() const { return platforms; } // Middles of the landing decks.

private:
    struct Step { LunarBuilder::Part part; int in, out; }; // Enter through port `in`. The next one joins port `out`.
    struct Area { float x0, z0, x1, z1; };
    static const std::vector<Port>& portsOf(LunarBuilder::Part part);
    static Area areaOf(LunarBuilder::Part part);
    static Area turned(const Area& a, int turn, float x, float z);
    bool free(const Area& area) const;
    void add(LunarBuilder::Part part, int turn, float x, float z);
    bool grow(size_t from, const std::vector<Step>& way); // All of them or none. Their other ports stay open.
    bool put(LunarBuilder::Part part, int turn, float x, float z); // Without a corridor.
    void scatter(LunarBuilder::Part part, int count, float nearest, float furthest, std::mt19937& random);
    void plan();
    void invent(std::mt19937& random);

    std::vector<Port> open;
    std::vector<Area> taken;
    std::vector<Vector3> platforms;
};

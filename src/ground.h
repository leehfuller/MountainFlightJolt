// Where the ground is, on the planet and on the moon alike. For everything that walks, drives or lands.
#pragma once
#include "moon_renderer.h"
#include "terrain_system.h"

struct Ground {
    const TerrainSystem& terrain;
    const Moon& moon;

    // The same direction, at `above` metres over the ground. Over the sea this is the surface of the water.
    Vec3d on(Vec3d place, double above = 0) const {
        if (nearMoon(place)) return place - upFrom(place) * (moon.above(place) - above);
        return normalize(place) * (PLANET_RADIUS + terrain.heightAt(place) + above);
    }
    double above(Vec3d place) const { return nearMoon(place) ? moon.above(place) : altitudeOf(place) - terrain.heightAt(place); }
    bool dry(Vec3d place) const { return nearMoon(place) || terrain.floorAt(place) > 2; }
    // Which way the ground faces, from places this many metres apart.
    Vec3d normal(Vec3d place, double reach) const {
        const LocalFrame f = frame(place, northAt(place));
        const double a = reach / 2, x = above(place + f.x * a) - above(place - f.x * a), z = above(place + f.z * a) - above(place - f.z * a);
        return normalize(f.y + f.x * (x / reach) + f.z * (z / reach));
    }
    double slope(Vec3d place, double reach) const { const double c = dot(normal(place, reach), upFrom(place)); return std::sqrt(std::max(1 - c * c, 0.0)) / std::max(c, 0.05); }
    float sunlight(Vec3d place) const { return nearMoon(place) ? moon.sunlightAt(place) : terrain.sunlightAt(place); }
    // Whether nothing but a little ground is between two places.
    bool sees(Vec3d from, Vec3d to) const {
        const int parts = std::clamp(int(length(to - from) / 60), 4, 24);
        for (int i = 1; i < parts; ++i) if (above(from + (to - from) * (double(i) / parts)) < -1) return false;
        return true;
    }
    static LocalFrame frame(Vec3d place, Vec3d forward) { return LocalFrame::at(upFrom(place), forward); }
};

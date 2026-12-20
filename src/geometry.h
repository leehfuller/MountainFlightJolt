// The shape of the planet: double-precision positions, the six faces of the cube-sphere, and the local frame that
// everything near the ship is drawn in.
//
// Planet space has its origin in the middle of the planet, +Y through the north pole, and does not turn. Positions in it
// are doubles, because a float is only good to about a centimetre out at the surface. Whatever reaches the graphics card
// or Jolt is first made relative to a nearby point (the camera, or the physics origin) and only then turned into floats.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

struct Vec3d {
    double x = 0, y = 0, z = 0;
};
inline Vec3d operator+(Vec3d a, Vec3d b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3d operator-(Vec3d a, Vec3d b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3d operator*(Vec3d a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(Vec3d a, Vec3d b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3d cross(Vec3d a, Vec3d b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(Vec3d a) { return std::sqrt(dot(a, a)); }
inline Vec3d normalize(Vec3d a) { return a * (1 / length(a)); }
inline Vector3 toFloat(Vec3d a) { return {float(a.x), float(a.y), float(a.z)}; }
inline Vec3d toDouble(Vector3 a) { return {a.x, a.y, a.z}; }

// Each face of the cube is FACE_SIZE metres along its middle lines, which sets the radius of the planet.
constexpr double FACE_SIZE = 262144.0;
constexpr double PLANET_RADIUS = FACE_SIZE * 2 / 3.14159265358979323846; // 166.9 km

// Where the sun is, in planet space. The planet does not turn, so one side always has day and the other night.
inline const Vec3d SUN_DIRECTION = normalize({0.86, 0.22, 0.46});

// Axes of a cube face: `east` and `north` run along it and `out` points away from the planet. east x out = north.
struct FaceAxes {
    Vec3d east, out, north;
};
inline const FaceAxes FACES[6] = {
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
    {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}}, {{-1, 0, 0}, {0, -1, 0}, {0, 0, 1}},
};

// A place on a face in metres from its middle, -FACE_SIZE / 2 to FACE_SIZE / 2. Equal steps are equal angles, which
// keeps the sizes of the tiles alike all over the planet.
struct FacePoint {
    int face;
    double u, v;
};
inline Vec3d directionOf(FacePoint p) {
    const FaceAxes& f = FACES[p.face];
    return normalize(f.out + f.east * std::tan(p.u / PLANET_RADIUS) + f.north * std::tan(p.v / PLANET_RADIUS));
}
inline int faceOf(Vec3d d) {
    const double x = std::fabs(d.x), y = std::fabs(d.y), z = std::fabs(d.z);
    return x >= y && x >= z ? (d.x > 0 ? 0 : 1) : z >= y ? (d.z > 0 ? 2 : 3) : (d.y > 0 ? 4 : 5);
}
// The direction seen from a given face. Directions beyond its edges give points outside it, and those behind the
// planet end up far outside.
inline FacePoint onFace(int face, Vec3d d) {
    const FaceAxes& f = FACES[face];
    const double out = std::max(dot(d, f.out), 1e-9 * length(d));
    return {face, std::atan(dot(d, f.east) / out) * PLANET_RADIUS, std::atan(dot(d, f.north) / out) * PLANET_RADIUS};
}

// Directions at a place on the planet: x and z are level and y points up. z is any level direction, not always north.
struct LocalFrame {
    Vec3d x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};

    static LocalFrame at(Vec3d position, Vec3d roughlyForward) {
        LocalFrame f;
        f.z = roughlyForward;
        f.moveTo(position);
        return f;
    }
    // Carries the frame along to another place without turning it, so flight stays straight even across the poles.
    void moveTo(Vec3d position) {
        y = normalize(position);
        Vec3d level = z - y * dot(z, y);
        if (length(level) < 1e-6) level = cross(x, y);
        z = normalize(level);
        x = cross(y, z);
    }
    Vec3d toPlanet(Vector3 v) const { return x * v.x + y * v.y + z * v.z; }
    Vector3 toLocal(Vec3d v) const { return {float(dot(v, x)), float(dot(v, y)), float(dot(v, z))}; }
};

// Level direction towards the north pole.
inline Vec3d northAt(Vec3d position) {
    const Vec3d up = normalize(position), north = Vec3d{0, 1, 0} - up * up.y;
    return length(north) < 1e-6 ? Vec3d{0, 0, 1} : normalize(north);
}
inline double altitudeOf(Vec3d position) { return length(position) - PLANET_RADIUS; }

// The moon hangs still above the planet. Its middle is far enough away to look about six degrees wide.
constexpr double MOON_RADIUS = 45000, MOON_REACH = 60000; // Within MOON_REACH of its ground, down is towards the moon.
inline const Vec3d MOON_PLACE = normalize({-0.35, 0.42, 0.84}) * 880000;
inline double heightOverMoon(Vec3d position) { return length(position - MOON_PLACE) - MOON_RADIUS; } // Above its mean radius.
inline bool nearMoon(Vec3d position) { return heightOverMoon(position) < MOON_REACH; }
// The middle of whatever is below a place, the planet or the moon.
inline Vec3d middleBelow(Vec3d position) { return nearMoon(position) ? MOON_PLACE : Vec3d{}; }
inline Vec3d upFrom(Vec3d position) { return normalize(position - middleBelow(position)); }

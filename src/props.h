// The shapes of the loose and fixed things in the world. The physics and the pictures use the same numbers. All have size 1:
// the radius of round things and half the height of tall ones. y points up.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

// Collects triangles with a colour. The colour's alpha is the material: 0 plain, 128 rock, 255 glowing.
class SolidBuilder {
public:
    void triangle(Vector3 a, Vector3 b, Vector3 c, Color color) {
        const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
        corner(a, n, color); corner(b, n, color); corner(c, n, color);
    }
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color color) { triangle(a, b, c, color); triangle(a, c, d, color); }
    void box(Vector3 at, Vector3 half, Color color) {
        for (int axis = 0; axis < 3; ++axis) for (const float side : {-1.0f, 1.0f}) {
            const auto point = [&](float s, float t) {
                float p[3]; p[axis] = side; p[(axis + 1) % 3] = s * side; p[(axis + 2) % 3] = t;
                return Vector3{at.x + p[0] * half.x, at.y + p[1] * half.y, at.z + p[2] * half.z};
            };
            quad(point(-1, -1), point(1, -1), point(1, 1), point(-1, 1), color);
        }
    }
    // A round shape around the y axis. The profile is a list of radius and height from the bottom up.
    void lathe(const std::vector<Vector2>& profile, int sides, const std::function<Color(int)>& color) {
        for (size_t i = 0; i + 1 < profile.size(); ++i) for (int k = 0; k < sides; ++k) {
            const auto point = [&](Vector2 p, int s) { const float a = 2 * PI * float(s) / float(sides); return Vector3{std::cos(a) * p.x, p.y, std::sin(a) * p.x}; };
            const Vector3 a = point(profile[i], k), b = point(profile[i], k + 1), c = point(profile[i + 1], k + 1), d = point(profile[i + 1], k);
            if (profile[i].x > 0) triangle(a, c, b, color(int(i)));
            if (profile[i + 1].x > 0) triangle(a, d, c, color(int(i)));
        }
    }
    void beam(Vector3 from, Vector3 to, float width, Color color) {
        const Vector3 axis = Vector3Normalize(Vector3Subtract(to, from));
        const Vector3 x = Vector3Scale(Vector3Normalize(Vector3CrossProduct(axis, std::fabs(axis.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})), width), z = Vector3CrossProduct(axis, x);
        const Vector3 side[4] = {Vector3Add(x, z), Vector3Subtract(z, x), Vector3Scale(Vector3Add(x, z), -1), Vector3Subtract(x, z)};
        for (int i = 0; i < 4; ++i) quad(Vector3Add(from, side[i]), Vector3Add(to, side[i]), Vector3Add(to, side[(i + 1) % 4]), Vector3Add(from, side[(i + 1) % 4]), color);
    }
    Mesh upload() const {
        Mesh mesh{};
        mesh.vertexCount = int(positions.size());
        mesh.triangleCount = mesh.vertexCount / 3;
        const auto copy = [](const auto& from) { void* to = MemAlloc(unsigned(from.size() * sizeof(from[0]))); std::memcpy(to, from.data(), from.size() * sizeof(from[0])); return to; };
        mesh.vertices = static_cast<float*>(copy(positions));
        mesh.normals = static_cast<float*>(copy(normals));
        mesh.colors = static_cast<unsigned char*>(copy(colors));
        UploadMesh(&mesh, false);
        return mesh;
    }

    const std::vector<Vector3>& corners() const { return positions; }
    size_t count() const { return positions.size(); }
    // Turns and moves everything added since there were `first` corners.
    void place(size_t first, Quaternion turn, Vector3 by) {
        for (size_t i = first; i < positions.size(); ++i) { positions[i] = Vector3Add(Vector3RotateByQuaternion(positions[i], turn), by); normals[i] = Vector3RotateByQuaternion(normals[i], turn); }
    }

private:
    void corner(Vector3 p, Vector3 n, Color c) { positions.push_back(p); normals.push_back(n); colors.push_back(c); }
    std::vector<Vector3> positions, normals;
    std::vector<Color> colors;
};

namespace Props {
constexpr int ROCKS = 4, SPIRES = 3, RELICS = 2; // Shapes of each kind. Relics are wrecks, ruins and arches.
constexpr float BARREL_WIDTH = 0.66f, POD_LENGTH = 0.8f, MAST_WIDTH = 0.035f;

inline float bumps(Vector3 d, int variant, float scale) { // -1 to 1.
    float sum = 0, size = 0.5f;
    for (int i = 0; i < 4; ++i, scale *= 2.1f, size *= 0.5f) {
        const float s = float(variant * 7 + i * 3);
        sum += size * std::sin(d.x * scale + s) * std::sin(d.y * scale * 1.1f + s * 1.7f + d.z * 1.3f) * std::cos(d.z * scale * 0.9f + s * 2.3f + d.x);
    }
    return sum * 1.6f;
}
// How far a rock reaches in a direction: a lumpy ball with a few flat faces broken off.
inline float rockReach(Vector3 d, int variant) {
    float reach = 1.0f + 0.22f * bumps(d, variant, 2.2f);
    for (int i = 0; i < 7; ++i) {
        const float a = float(i) * 2.4f + float(variant) * 1.3f, y = 1 - 2 * (float(i) + 0.5f) / 7, s = std::sqrt(1 - y * y);
        const float along = Vector3DotProduct(d, {std::cos(a) * s, y, std::sin(a) * s});
        if (along > 0.1f) reach = std::min(reach, (0.76f + 0.05f * std::sin(float(i * 5 + variant))) / along);
    }
    return reach;
}
inline std::vector<Vector3> ball(int splits) { // Corners of the triangles of a ball, three at a time.
    const float g = 1.618034f;
    const Vector3 v[12] = {{-1, g, 0}, {1, g, 0}, {-1, -g, 0}, {1, -g, 0}, {0, -1, g}, {0, 1, g}, {0, -1, -g}, {0, 1, -g}, {g, 0, -1}, {g, 0, 1}, {-g, 0, -1}, {-g, 0, 1}};
    const int f[60] = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    std::vector<Vector3> t;
    for (const int i : f) t.push_back(Vector3Normalize(v[i]));
    for (int s = 0; s < splits; ++s) {
        std::vector<Vector3> next;
        for (size_t i = 0; i < t.size(); i += 3) {
            const Vector3 a = t[i], b = t[i + 1], c = t[i + 2];
            const Vector3 ab = Vector3Normalize(Vector3Add(a, b)), bc = Vector3Normalize(Vector3Add(b, c)), ca = Vector3Normalize(Vector3Add(c, a));
            for (const Vector3 p : {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca}) next.push_back(p);
        }
        t = std::move(next);
    }
    return t;
}
inline std::vector<Vector3> rockPoints(int variant) {
    std::vector<Vector3> points;
    for (const Vector3 d : ball(1)) points.push_back(Vector3Scale(d, rockReach(d, variant)));
    return points;
}
inline Vector3 spirePoint(float up, float angle, int variant) { // up is -1 to 1.
    const float width = 0.30f * std::pow(std::max(1 - (up + 1) * 0.5f, 0.0f), 0.62f) + 0.025f;
    const Vector3 d{std::cos(angle), up * 1.6f, std::sin(angle)};
    const float r = width * (1 + 0.42f * bumps(d, variant + 20, 2.6f));
    return {d.x * r + 0.06f * std::sin(up * 2.2f + float(variant)), up, d.z * r + 0.06f * std::cos(up * 1.9f + float(variant * 2))};
}
inline std::vector<Vector3> spirePoints(int variant) {
    std::vector<Vector3> points;
    for (int i = 0; i < 5; ++i) for (int k = 0; k < 8; ++k) points.push_back(spirePoint(-1 + float(i) * 0.5f, float(k) * PI / 4, variant));
    return points;
}

inline Mesh rock(int variant) {
    SolidBuilder b;
    const std::vector<Vector3> t = ball(3);
    for (size_t i = 0; i < t.size(); i += 3) {
        Vector3 p[3];
        for (int k = 0; k < 3; ++k) p[k] = Vector3Scale(t[i + k], rockReach(t[i + k], variant));
        b.triangle(p[0], p[1], p[2], {150, 140, 128, 128});
    }
    return b.upload();
}
inline Mesh spire(int variant) {
    SolidBuilder b;
    constexpr int RINGS = 40, SIDES = 22;
    for (int i = 0; i < RINGS; ++i) for (int k = 0; k < SIDES; ++k) {
        const auto at = [&](int ring, int side) { return spirePoint(-1 + 2 * float(ring) / RINGS, 2 * PI * float(side) / SIDES, variant); };
        b.quad(at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k + 1), {155, 135, 115, 128});
    }
    return b.upload();
}
// The wreck of a freighter, broken in two. It lies along z, with the bow at 1, and the keel is at y = 0.
inline SolidBuilder wreck(int variant) {
    SolidBuilder b;
    uint32_t state = 77u + uint32_t(variant) * 991u;
    const auto chance = [&] { state = state * 1664525u + 1013904223u; return float(state >> 8) / 16777216.0f; };
    const auto rust = [&](float light) { const float r = chance() * 0.16f, t = chance(); return Color{static_cast<unsigned char>(255 * light * (0.42f + r + 0.10f * t)), static_cast<unsigned char>(255 * light * (0.36f + r * 0.6f)), static_cast<unsigned char>(255 * light * (0.31f + r * 0.5f)), 0}; };
    const auto wide = [](float z) { const float s = z > 0.55f ? (z - 0.55f) / 0.45f : z < -0.8f ? (-z - 0.8f) / 0.35f : 0.0f; return 0.145f * std::sqrt(std::max(1 - s * s, 0.0f)); };
    const auto hull = [&](float z, float part) { // part runs from the keel (0) up to the deck (1).
        const float w = wide(z), bend = std::min(part / 0.35f, 1.0f), rise = 0.26f + (z > 0.6f ? (z - 0.6f) * 0.20f : 0.0f);
        return Vector3{w * (0.78f * std::sqrt(1 - (1 - bend) * (1 - bend)) + 0.22f * part), part * rise, z};
    };
    const auto plate = [&](Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color) { b.quad(a, c, d, e, color); b.quad(e, d, c, a, color); };
    const auto half = [&](float from, float to) {
        constexpr int ROWS = 6;
        const int steps = int((to - from) / 0.05f);
        for (int i = 0; i < steps; ++i) {
            const float z0 = from + (to - from) * float(i) / float(steps), z1 = from + (to - from) * float(i + 1) / float(steps), torn = std::min(std::fabs(z0 - 0.05f), std::fabs(z1 - 0.05f)) < 0.13f ? 0.45f : 0.07f;
            for (const float side : {-1.0f, 1.0f}) {
                const auto at = [&](float z, float part) { Vector3 p = hull(z, part); p.x *= side; return p; };
                for (int r = 0; r < ROWS; ++r) if (chance() > torn * (0.5f + float(r) / ROWS)) plate(at(z0, float(r) / ROWS), at(z1, float(r) / ROWS), at(z1, float(r + 1) / ROWS), at(z0, float(r + 1) / ROWS), rust(r < 2 ? 0.75f : 1.0f));
                for (int r = 0; r < ROWS; ++r) b.beam(Vector3Scale(at(z0, float(r) / ROWS), 0.995f), Vector3Scale(at(z0, float(r + 1) / ROWS), 0.995f), 0.0035f, rust(0.7f)); // Ribs.
            }
            const float w0 = wide(z0), w1 = wide(z1), high0 = hull(z0, 0.93f).y, high1 = hull(z1, 0.93f).y;
            const bool hatch = (z0 > -0.35f && z0 < -0.12f) || (z0 > 0.25f && z0 < 0.55f);
            if (!hatch && chance() > torn) plate({-w0, high0, z0}, {w0, high0, z0}, {w1, high1, z1}, {-w1, high1, z1}, rust(0.85f));
            else for (const float side : {-1.0f, 1.0f}) plate({side * w0, high0, z0}, {side * w0 * 0.62f, high0, z0}, {side * w1 * 0.62f, high1, z1}, {side * w1, high1, z1}, rust(0.85f));
            b.beam({-w0, high0, z0}, {w0, high0, z0}, 0.004f, rust(0.7f));
        }
    };
    half(0.14f, 1.0f);
    for (const float z : {0.40f, 0.70f}) { b.beam({0, 0.24f, z}, {0.02f, 0.52f, z - 0.03f}, 0.006f, rust(0.8f)); b.beam({0.015f, 0.46f, z - 0.02f}, {-0.07f, 0.33f, z + 0.14f}, 0.004f, rust(0.8f)); }
    b.place(0, QuaternionFromEuler(0.07f, 0.16f, -0.34f), {0.05f, -0.01f, 0.06f});
    const size_t stern = b.count();
    half(-1.05f, -0.02f);
    b.box({0, 0.31f, -0.72f}, {0.10f, 0.07f, 0.13f}, rust(1.15f));
    b.box({0, 0.415f, -0.70f}, {0.085f, 0.04f, 0.085f}, rust(1.2f));
    b.box({0, 0.475f, -0.67f}, {0.11f, 0.022f, 0.035f}, rust(1.1f));
    const size_t funnel = b.count();
    b.lathe({{0.032f, 0}, {0.034f, 0.16f}, {0.026f, 0.16f}, {0.026f, 0.02f}}, 12, [&](int) { return rust(1.0f); });
    b.place(funnel, QuaternionFromEuler(-0.15f, 0, 0.1f), {0, 0.43f, -0.80f});
    b.beam({0, 0.24f, -0.23f}, {-0.03f, 0.56f, -0.20f}, 0.006f, rust(0.8f));
    b.place(stern, QuaternionFromEuler(-0.05f, -0.12f, 0.26f), {0, -0.02f, -0.06f});
    return b;
}
// A drowned temple: steps, columns, some of them broken, and beams on top.
inline SolidBuilder ruin(int variant) {
    SolidBuilder b;
    uint32_t state = 5u + uint32_t(variant) * 7919u;
    const auto chance = [&] { state = state * 1664525u + 1013904223u; return float(state >> 8) / 16777216.0f; };
    const auto stone = [&] { const float l = 0.66f + 0.16f * chance(); return Color{static_cast<unsigned char>(255 * l), static_cast<unsigned char>(250 * l), static_cast<unsigned char>(225 * l), 0}; };
    for (int i = 0; i < 3; ++i) b.box({0, -0.02f + 0.045f * float(i), 0}, {0.72f - 0.05f * float(i), 0.03f, 1.05f - 0.05f * float(i)}, stone());
    constexpr int LONG = 7, WIDE = 4;
    const auto column = [&](float x, float z, float tall, bool whole) {
        const size_t first = b.count();
        for (int k = 0; k < 4; ++k) if (float(k) * 0.16f < tall) b.lathe({{0.056f - 0.003f * float(k), 0.16f * float(k)}, {0.053f - 0.003f * float(k), std::min(0.16f * float(k + 1) - 0.005f, tall)}, {0.0f, std::min(0.16f * float(k + 1) - 0.005f, tall)}}, 10, [&](int) { return stone(); });
        if (whole) b.box({0, 0.66f, 0}, {0.075f, 0.022f, 0.075f}, stone());
        b.place(first, QuaternionIdentity(), {x, 0.10f, z});
    };
    for (int i = 0; i < LONG; ++i) for (int j = 0; j < WIDE; ++j) {
        if (i > 0 && i < LONG - 1 && j > 0 && j < WIDE - 1) continue;
        const float x = -0.48f + 0.32f * float(j), z = -0.84f + 0.28f * float(i), luck = chance();
        if (luck < 0.60f) {
            column(x, z, 0.64f, true);
            if (chance() < 0.7f && i + 1 < LONG && (j == 0 || j == WIDE - 1)) b.box({x, 0.82f, z + 0.14f}, {0.07f, 0.038f, 0.14f}, stone());
        } else if (luck < 0.85f) column(x, z, 0.12f + 0.4f * chance(), false);
        else { const size_t first = b.count(); column(0, 0, 0.64f, true); b.place(first, QuaternionFromEuler(1.5f, chance() * 6, 0), {x * 1.5f, 0.03f, z * 1.1f}); }
    }
    for (int i = 0; i < 12; ++i) { const size_t first = b.count(); b.box({0, 0, 0}, {0.04f + 0.04f * chance(), 0.03f, 0.04f + 0.06f * chance()}, stone()); b.place(first, QuaternionFromEuler(chance(), chance() * 6, chance()), {(chance() - 0.5f) * 2, 0.02f, (chance() - 0.5f) * 2.5f}); }
    return b;
}
// A bridge of rock, wide enough to fly through.
inline SolidBuilder arch(int variant) {
    SolidBuilder b;
    constexpr int AROUND = 44, SIDES = 18;
    const auto at = [&](int i, int k) {
        const float a = PI * (-0.12f + 1.24f * float(i) / AROUND), s = 2 * PI * float(k % SIDES) / SIDES, lean = float(variant);
        const Vector3 out{std::cos(a), std::sin(a), 0}, d{out.x * std::cos(s), out.y * std::cos(s), std::sin(s)}, middle{out.x * (1.0f + 0.08f * std::sin(lean * 2)), out.y * (0.95f + 0.10f * std::cos(lean)), 0.10f * std::sin(a * 2 + lean)};
        const float foot = std::pow(std::fabs(out.x), 3.0f), r = (0.17f + 0.17f * foot) * (1 + 0.55f * bumps(Vector3Add(d, Vector3Scale(middle, 1.7f)), variant + 40, 2.1f));
        return Vector3Add(middle, Vector3Scale(d, r));
    };
    for (int i = 0; i < AROUND; ++i) for (int k = 0; k < SIDES; ++k) b.quad(at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k + 1), {150, 140, 128, 128});
    return b;
}
inline Mesh crate() {
    SolidBuilder b;
    b.box({0, 0, 0}, {0.94f, 0.94f, 0.94f}, {74, 88, 82, 0});
    for (const float s : {-1.0f, 1.0f}) for (const float t : {-1.0f, 1.0f}) { // Edges.
        b.box({s * 0.92f, t * 0.92f, 0}, {0.08f, 0.08f, 1}, {176, 120, 40, 0});
        b.box({s * 0.92f, 0, t * 0.92f}, {0.08f, 1, 0.08f}, {176, 120, 40, 0});
        b.box({0, s * 0.92f, t * 0.92f}, {1, 0.08f, 0.08f}, {176, 120, 40, 0});
    }
    return b.upload();
}
inline Mesh barrel() {
    SolidBuilder b;
    const float w = BARREL_WIDTH;
    b.lathe({{0, -0.94f}, {w * 0.92f, -0.94f}, {w, -1}, {w, -0.9f}, {w * 0.94f, -0.88f}, {w * 0.94f, -0.36f}, {w, -0.33f}, {w, -0.27f}, {w * 0.94f, -0.24f}, {w * 0.94f, 0.24f},
             {w, 0.27f}, {w, 0.33f}, {w * 0.94f, 0.36f}, {w * 0.94f, 0.88f}, {w, 0.9f}, {w, 1}, {w * 0.92f, 0.94f}, {0, 0.94f}}, 20,
        [](int i) { return i == 9 ? Color{214, 190, 60, 0} : i < 3 || i > 13 ? Color{70, 70, 72, 0} : Color{168, 52, 30, 0}; });
    return b.upload();
}
inline Mesh pod() { // An escape pod: white and orange, with glowing bands and a window.
    SolidBuilder b;
    std::vector<Vector2> profile;
    for (int i = 0; i <= 8; ++i) { const float a = (float(i) / 8 - 1) * PI / 2; profile.push_back({std::cos(a), std::sin(a) - POD_LENGTH}); }
    for (const float y : {-0.55f, -0.42f, 0.42f, 0.55f}) profile.push_back({1, y});
    for (int i = 0; i <= 8; ++i) { const float a = float(i) / 8 * PI / 2; profile.push_back({std::cos(a), std::sin(a) + POD_LENGTH}); }
    b.lathe(profile, 24, [](int i) { return i == 9 || i == 11 ? Color{90, 255, 190, 255} : i == 10 ? Color{226, 98, 24, 0} : i < 5 || i > 16 ? Color{96, 100, 104, 0} : Color{222, 222, 214, 0}; });
    b.box({0, 0.05f, 0.96f}, {0.34f, 0.26f, 0.10f}, {40, 60, 70, 0});
    b.box({0, 0.05f, 1.03f}, {0.26f, 0.18f, 0.06f}, {160, 235, 255, 255});
    for (int i = 0; i < 4; ++i) { const float a = float(i) * PI / 2 + PI / 4; b.beam({std::cos(a) * 0.8f, -1.2f, std::sin(a) * 0.8f}, {std::cos(a) * 1.05f, -1.75f, std::sin(a) * 1.05f}, 0.07f, {80, 82, 86, 0}); }
    return b.upload();
}
inline Mesh mast() { // A lattice tower with red lamps.
    SolidBuilder b;
    const float w = MAST_WIDTH;
    const Color steel{150, 60, 45, 0}, pale{196, 196, 190, 0};
    constexpr int PARTS = 16;
    const auto leg = [&](int k, float y) { const float s = w * (1.15f - 0.75f * (y + 1) / 2); return Vector3{k == 0 || k == 3 ? -s : s, y, k < 2 ? -s : s}; };
    for (int i = 0; i < PARTS; ++i) {
        const float y0 = -1 + 1.8f * float(i) / PARTS, y1 = -1 + 1.8f * float(i + 1) / PARTS;
        const Color color = i / 2 % 2 ? pale : steel;
        for (int k = 0; k < 4; ++k) {
            b.beam(leg(k, y0), leg(k, y1), 0.0036f, color);
            b.beam(leg(k, y0), leg((k + 1) % 4, y1), 0.0020f, color);
            b.beam(leg(k, y1), leg((k + 1) % 4, y1), 0.0020f, color);
        }
    }
    b.beam({0, 0.78f, 0}, {0, 1, 0}, 0.0034f, pale);
    for (const float y : {1.0f, 0.4f, -0.2f}) b.box({0, y, 0}, {0.010f, 0.012f, 0.010f}, {255, 40, 24, 255});
    b.box({0, -0.99f, 0}, {w * 1.9f, 0.02f, w * 1.9f}, {120, 118, 112, 0});
    return b.upload();
}
} // namespace Props

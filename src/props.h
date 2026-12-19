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

private:
    void corner(Vector3 p, Vector3 n, Color c) { positions.push_back(p); normals.push_back(n); colors.push_back(c); }
    std::vector<Vector3> positions, normals;
    std::vector<Color> colors;
};

namespace Props {
constexpr int ROCKS = 4, SPIRES = 3;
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

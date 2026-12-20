// Basic shapes for things that people have built: plates, girders, pipes, tanks, lamps and railings, all a bit battered. ShipBuilder
// and OrbitalBuilder put them together. One unit is a metre.
#pragma once
#include "parallel.h"
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

class IndustrialBuilder {
public:
    // The first ones are drawn by INDUSTRIAL_GLSL in ship_shaders.h. Those after FLAME are only for things in orbit.
    enum Material { HULL, PIPE, DARK, GIRDER, RUST, PAINT, GLASS, GLOW, LAMP, BEACON, WHITE_DOME, FLAME = 12, SOLAR, FOIL, DISH, LENS, WINDOWS, SCREEN, CHROME, GRILLE, NAV_RED, NAV_GREEN };

protected:
    Mesh upload(float materials = 12) const { // The shader divides by the same number of materials.
        Mesh mesh{};
        mesh.vertexCount = int(vertices.size());
        mesh.triangleCount = mesh.vertexCount / 3;
        const auto count = static_cast<unsigned>(mesh.vertexCount);
        mesh.vertices = static_cast<float*>(MemAlloc(count * 3 * sizeof(float)));
        mesh.normals = static_cast<float*>(MemAlloc(count * 3 * sizeof(float)));
        mesh.texcoords = static_cast<float*>(MemAlloc(count * 2 * sizeof(float)));
        mesh.colors = static_cast<unsigned char*>(MemAlloc(count * 4));
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vertex& v = vertices[i];
            std::memcpy(mesh.vertices + i * 3, &v.p, sizeof(v.p));
            std::memcpy(mesh.normals + i * 3, &v.n, sizeof(v.n));
            std::memcpy(mesh.texcoords + i * 2, &v.uv, sizeof(v.uv));
            const float channels[4] = {v.open, v.random, v.marking, float(v.material) / materials};
            for (size_t c = 0; c < 4; ++c) mesh.colors[i * 4 + c] = static_cast<unsigned char>(std::clamp(channels[c], 0.0f, 1.0f) * 255 + 0.5f);
        }
        UploadMesh(&mesh, false);
        return mesh;
    }

    static constexpr float PLATE_TILE = 5.0f; // Metres covered by the hull picture.
    struct Vertex { Vector3 p, n; Vector2 uv; float open, random, marking; int material; };
    std::vector<Vertex> vertices;
    uint32_t state = 12345;
    float partRandom = 0.5f, marking = 0;

    float random(float low = 0, float high = 1) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * float(state >> 8) / 16777215.0f;
    }

    // ------------------------------------------------------------------------------------------ Basic shapes
    static Vector2 project(Vector3 p, Vector3 n) { // Lays the hull picture flat on a surface. Long plates run along the ship.
        const float x = std::fabs(n.x), y = std::fabs(n.y), z = std::fabs(n.z);
        const Vector2 uv = y >= x && y >= z ? Vector2{p.z, p.x} : x >= z ? Vector2{p.z, p.y} : Vector2{p.x, p.y};
        return {uv.x / PLATE_TILE, uv.y / PLATE_TILE};
    }
    // A flat four-sided face a-b-c-d. Its outside is the side that faces away from `inside`.
    void face(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 inside, int material) {
        Vector3 n = Vector3CrossProduct(c - a, d - b);
        if (Vector3Length(n) < 1e-6f) return;
        n = Vector3Normalize(n);
        if (Vector3DotProduct(n, (a + b + c + d) * 0.25f - inside) < 0) n = n * -1.0f;
        // Split large faces, because shading is stored per corner.
        const int nu = std::clamp(int(std::max(Vector3Distance(a, b), Vector3Distance(c, d)) / 0.9f) + 1, 1, 24);
        const int nv = std::clamp(int(std::max(Vector3Distance(b, c), Vector3Distance(a, d)) / 0.9f) + 1, 1, 24);
        const auto at = [&](int i, int j) {
            const Vector3 p = Vector3Lerp(Vector3Lerp(a, b, float(i) / float(nu)), Vector3Lerp(d, c, float(i) / float(nu)), float(j) / float(nv));
            return Vertex{p, n, project(p, n), 1, partRandom, marking, material};
        };
        for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i)
            for (const Vertex& v : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)}) vertices.push_back(v);
    }
    // Skin over a row of eight-cornered cross-sections, closed at both ends.
    using Ring = std::array<Vector3, 8>;
    static Vector3 centre(const Ring& ring) {
        Vector3 sum{};
        for (Vector3 p : ring) sum = sum + p;
        return sum * (1.0f / float(ring.size()));
    }
    void loft(const std::vector<Ring>& rings, int material) {
        for (size_t r = 0; r + 1 < rings.size(); ++r) {
            const Vector3 inside = (centre(rings[r]) + centre(rings[r + 1])) * 0.5f;
            for (size_t i = 0; i < 8; ++i) {
                partRandom = random();
                face(rings[r][i], rings[r][(i + 1) % 8], rings[r + 1][(i + 1) % 8], rings[r + 1][i], inside, material);
            }
        }
        const Vector3 middle = (centre(rings.front()) + centre(rings.back())) * 0.5f;
        for (const Ring* ring : {&rings.front(), &rings.back()})
            for (size_t i = 0; i < 8; ++i) face((*ring)[i], (*ring)[(i + 1) % 8], centre(*ring), centre(*ring), middle, material);
    }
    void orientedBox(Vector3 c, Vector3 x, Vector3 y, Vector3 z, int material) { // x, y and z reach from the centre to the faces.
        partRandom = random();
        const std::array<Vector3, 3> axis{x, y, z};
        for (size_t i = 0; i < 3; ++i) for (float s : {-1.0f, 1.0f}) {
            const Vector3 m = c + axis[i] * s, u = axis[(i + 1) % 3], v = axis[(i + 2) % 3];
            face(m - u - v, m + u - v, m + u + v, m - u + v, c, material);
        }
    }
    void box(Vector3 c, Vector3 half, int material) { orientedBox(c, {half.x, 0, 0}, {0, half.y, 0}, {0, 0, half.z}, material); }
    static void frame(Vector3 dir, Vector3& side, Vector3& up) {
        side = Vector3Normalize(Vector3CrossProduct(std::fabs(dir.y) > 0.95f ? Vector3{0, 0, 1} : Vector3{0, 1, 0}, dir));
        up = Vector3CrossProduct(dir, side);
    }
    void beam(Vector3 from, Vector3 to, float width, int material) {
        const Vector3 along = (to - from) * 0.5f;
        Vector3 side, up;
        frame(Vector3Normalize(along), side, up);
        orientedBox((from + to) * 0.5f, side * (width / 2), up * (width / 2), along, material);
    }
    // Turned on a lathe: {radius, distance along the axis} from one end to the other. `smooth` rounds the shading.
    void lathe(Vector3 origin, Vector3 axis, const std::vector<Vector2>& profile, int sides, int material, bool smooth = true) {
        partRandom = random();
        Vector3 side, up;
        frame(axis, side, up);
        for (size_t i = 0; i + 1 < profile.size(); ++i) {
            const Vector2 a = profile[i], b = profile[i + 1];
            const Vector2 slope = Vector2Normalize({b.y - a.y, a.x - b.x}); // Outwards and along the axis.
            const int steps = std::clamp(int(std::hypot(b.x - a.x, b.y - a.y) / 0.9f) + 1, 1, 8);
            const auto at = [&](int step, int j, float facing) {
                const float t = float(step) / float(steps), angle = 2 * PI * float(j) / float(sides), normalAngle = 2 * PI * facing / float(sides);
                const float radius = Lerp(a.x, b.x, t), along = Lerp(a.y, b.y, t);
                const Vector3 out = side * std::cos(angle) + up * std::sin(angle), facingOut = side * std::cos(normalAngle) + up * std::sin(normalAngle);
                return Vertex{origin + out * radius + axis * along, Vector3Normalize(facingOut * slope.x + axis * slope.y),
                              {along / PLATE_TILE, angle * std::max(a.x, b.x) / PLATE_TILE}, 1, partRandom, marking, material};
            };
            for (int step = 0; step < steps; ++step) for (int j = 0; j < sides; ++j) {
                const float f0 = smooth ? float(j) : float(j) + 0.5f, f1 = smooth ? float(j + 1) : f0;
                for (const Vertex& v : {at(step, j, f0), at(step, j + 1, f1), at(step + 1, j + 1, f1), at(step, j, f0), at(step + 1, j + 1, f1), at(step + 1, j, f0)}) vertices.push_back(v);
            }
        }
    }
    void rod(Vector3 from, Vector3 to, float radius, int material, int sides = 6) {
        const float length = Vector3Distance(from, to);
        lathe(from, Vector3Normalize(to - from), {{0, 0}, {radius, 0}, {radius, length}, {0, length}}, sides, material);
    }
    // A pipe along a path, with rounded corners and collars.
    void pipe(const std::vector<Vector3>& path, float radius, int material, int sides = 12) {
        std::vector<Vector3> points{path.front()};
        for (size_t i = 1; i + 1 < path.size(); ++i) {
            const Vector3 in = path[i - 1] - path[i], out = path[i + 1] - path[i];
            const float cut = std::min({radius * 2.4f, Vector3Length(in) * 0.45f, Vector3Length(out) * 0.45f});
            const Vector3 a = path[i] + Vector3Normalize(in) * cut, b = path[i] + Vector3Normalize(out) * cut;
            collar(a, Vector3Normalize(in), radius);
            collar(b, Vector3Normalize(out), radius);
            for (int k = 0; k <= 5; ++k) { const float t = float(k) / 5; points.push_back(Vector3Lerp(Vector3Lerp(a, path[i], t), Vector3Lerp(path[i], b, t), t)); }
        }
        points.push_back(path.back());
        partRandom = random();
        std::vector<std::array<Vector3, 3>> rings; // Centre, side and up, carried along so that the pipe does not twist.
        Vector3 side, up;
        frame(Vector3Normalize(points[1] - points[0]), side, up);
        for (size_t i = 0; i < points.size(); ++i) {
            const Vector3 dir = Vector3Normalize(points[std::min(i + 1, points.size() - 1)] - points[i ? i - 1 : 0]);
            side = Vector3Normalize(side - dir * Vector3DotProduct(side, dir));
            up = Vector3CrossProduct(dir, side);
            rings.push_back({points[i], side, up});
        }
        for (size_t i = 0; i + 1 < rings.size(); ++i) {
            const int steps = std::clamp(int(Vector3Distance(rings[i][0], rings[i + 1][0]) / 1.2f) + 1, 1, 12);
            const auto at = [&](int step, int j) {
                const float t = float(step) / float(steps), a = 2 * PI * float(j) / float(sides);
                const Vector3 n = Vector3Normalize(Vector3Lerp(rings[i][1], rings[i + 1][1], t) * std::cos(a) + Vector3Lerp(rings[i][2], rings[i + 1][2], t) * std::sin(a));
                return Vertex{Vector3Lerp(rings[i][0], rings[i + 1][0], t) + n * radius, n, {0, 0}, 1, partRandom, 0, material};
            };
            for (int step = 0; step < steps; ++step) for (int j = 0; j < sides; ++j)
                for (const Vertex& v : {at(step, j), at(step, j + 1), at(step + 1, j + 1), at(step, j), at(step + 1, j + 1), at(step + 1, j)}) vertices.push_back(v);
        }
    }
    void collar(Vector3 at, Vector3 dir, float radius) {
        const float w = radius * 0.35f, r = radius * 1.22f;
        lathe(at - dir * (w / 2), dir, {{radius * 0.9f, 0}, {r, 0}, {r, w}, {radius * 0.9f, w}}, 12, random() < 0.3f ? RUST : DARK);
    }
    void dome(Vector3 at, float radius, int material) {
        std::vector<Vector2> profile;
        for (int i = 0; i <= 6; ++i) { const float a = PI / 2 * float(i) / 6; profile.push_back({radius * std::cos(a), radius * std::sin(a)}); }
        lathe(at, {0, 1, 0}, profile, 16, material);
    }
    void lamp(Vector3 at, Vector3 half) { // Two bright bulbs in a dark housing, facing forward.
        box(at, half, DARK);
        for (float s : {-0.48f, 0.48f}) box({at.x + s * half.x, at.y, at.z + half.z}, {half.x * 0.36f, half.y * 0.6f, 0.05f}, LAMP);
    }
    void joint(Vector3 at, float size) { // A riveted plate where girders meet.
        box(at, {0.24f, size, size}, RUST);
        for (float y : {-0.6f, 0.6f}) for (float z : {-0.6f, 0.6f}) box({at.x, at.y + y * size, at.z + z * size}, {0.30f, 0.07f, 0.07f}, DARK);
    }
    void railing(const std::vector<Vector3>& path, float height = 0.95f) {
        for (size_t i = 0; i + 1 < path.size(); ++i) {
            const Vector3 a = path[i], b = path[i + 1];
            for (float h : {height, height * 0.5f}) rod(a + Vector3{0, h, 0}, b + Vector3{0, h, 0}, 0.05f, PAINT, 5);
            const int posts = std::max(int(Vector3Distance(a, b) / 1.1f), 1);
            for (int k = 0; k <= posts; ++k) { const Vector3 p = Vector3Lerp(a, b, float(k) / float(posts)); rod(p, p + Vector3{0, height, 0}, 0.05f, PAINT, 5); }
        }
    }
    void clutter(int count, Vector3 low, Vector3 high, Vector3 largest, float s) { // Small boxes break up plain walls.
        for (int i = 0; i < count; ++i) {
            const float luck = random();
            const Vector3 at{s * random(low.x, high.x), random(low.y, high.y), random(low.z, high.z)};
            box(at, {random(0.12f, largest.x), random(0.12f, largest.y), random(0.12f, largest.z)}, luck < 0.18f ? RUST : luck < 0.36f ? PIPE : DARK);
        }
    }

    // Works out how much open sky every corner sees, by walking through a coarse grid of filled cells.
    void shade(const float CELL, const float REACH) { // The size of a cell, and how far it looks, in metres.
        Vector3 low = vertices.front().p, high = low;
        for (const Vertex& v : vertices) { low = Vector3Min(low, v.p); high = Vector3Max(high, v.p); }
        const auto whole = [=](float x) { return int(std::floor(x / CELL)); };
        const int LX = whole(low.x) - 2, LY = whole(low.y) - 2, LZ = whole(low.z) - 2, NX = whole(high.x) - LX + 3, NY = whole(high.y) - LY + 3, NZ = whole(high.z) - LZ + 3;
        std::vector<char> filled(size_t(NX) * size_t(NY) * size_t(NZ), 0);
        const auto cell = [=](Vector3 p) -> int {
            const int x = whole(p.x) - LX, y = whole(p.y) - LY, z = whole(p.z) - LZ;
            return x < 0 || y < 0 || z < 0 || x >= NX || y >= NY || z >= NZ ? -1 : (z * NY + y) * NX + x;
        };
        for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
            const Vector3 a = vertices[i].p, u = vertices[i + 1].p - a, v = vertices[i + 2].p - a;
            const int steps = int(std::max(Vector3Length(u), Vector3Length(v)) / (CELL * 0.6f)) + 1;
            for (int j = 0; j <= steps; ++j) for (int k = 0; k + j <= steps; ++k) {
                const int at = cell(a + u * (float(j) / float(steps)) + v * (float(k) / float(steps)));
                if (at >= 0) filled[size_t(at)] = 1;
            }
        }
        constexpr int RAYS = 26, BLOCK = 2048;
        parallelFor(int(vertices.size()) / BLOCK + 1, [&](int block) {
            for (size_t i = size_t(block) * BLOCK; i < std::min(vertices.size(), size_t(block + 1) * BLOCK); ++i) {
                Vertex& v = vertices[i];
                float seen = 0, total = 0;
                for (int r = 0; r < RAYS; ++r) {
                    const float y = 1 - 2 * (float(r) + 0.5f) / RAYS, ring = std::sqrt(1 - y * y), a = float(r) * 2.39996f;
                    Vector3 dir{ring * std::cos(a), y, ring * std::sin(a)};
                    float weight = Vector3DotProduct(dir, v.n);
                    if (weight < 0) { dir = dir * -1.0f; weight = -weight; }
                    float open = 1;
                    for (float t = CELL * 2.2f; t < REACH; t += CELL) {
                        const int at = cell(v.p + v.n * (CELL * 0.6f) + dir * t);
                        if (at >= 0 && filled[size_t(at)]) { open = t / REACH * 0.7f; break; }
                    }
                    seen += open * weight; total += weight;
                }
                v.open = 0.25f + 0.75f * seen / total;
            }
        });
    }
};

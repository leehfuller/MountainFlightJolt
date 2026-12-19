// Builds the Reaper, a biomechanical alien interceptor, out of curved surfaces: two scythe blades reaching forward, an
// armoured head with a slit of an eye, bundles of sinew, two engines, and fans of spines. +Z is forward, +Y up, in metres.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

class ReaperBuilder {
public:
    enum Material { ARMOUR, SINEW, EYE, ENGINE };
    // Between the blade tips, where the plasma gathers, and the openings of the engines (mirrored in x).
    static constexpr Vector3 MUZZLE{0, -3.2f, 35.0f}, NOZZLE{4.3f, 0.2f, -21.0f}, TIP{5.6f, -4.4f, 42.0f};

    Mesh build() {
        head();
        for (const float s : {-1.0f, 1.0f}) {
            side = s;
            blade();
            shoulder();
            engine();
            spines();
        }
        side = 1;
        return upload();
    }

private:
    struct Vertex { Vector3 p, n; Vector2 uv; float edge, random; int material; };
    std::vector<Vertex> vertices;
    float side = 1, partRandom = 0.5f;
    uint32_t state = 9;

    using Surface = std::function<Vector3(float, float)>;
    float random(float low, float high) { state = state * 1664525u + 1013904223u; return low + (high - low) * float(state >> 8) / 16777215.0f; }
    static float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
    static Vector3 add(Vector3 a, Vector3 b) { return Vector3Add(a, b); }
    static Vector3 mul(Vector3 a, float s) { return Vector3Scale(a, s); }

    // A surface from u and v in 0 to 1. `creases` splits v into strips that meet at sharp edges; 0 makes it round.
    // `inside` is a point behind the surface, which decides where its normals point.
    void surface(int nu, int nv, int creases, int material, const Surface& f, const std::function<Vector3(float)>& inside, float uScale, float vScale) {
        partRandom = random(0, 1);
        const auto normal = [&](float u, float v, float strip0, float strip1) {
            const float e = 0.004f, u0 = std::max(u - e, 0.0f), u1 = std::min(u + e, 1.0f);
            const float v0 = creases ? std::max(v - e, strip0) : v - e, v1 = creases ? std::min(v + e, strip1) : v + e;
            Vector3 n = Vector3CrossProduct(Vector3Subtract(f(u1, v), f(u0, v)), Vector3Subtract(f(u, v1), f(u, v0)));
            if (Vector3LengthSqr(n) < 1e-14f) { const float w = u < 0.5f ? u + 0.02f : u - 0.02f; n = Vector3CrossProduct(Vector3Subtract(f(w + e, v), f(w - e, v)), Vector3Subtract(f(w, v1), f(w, v0))); }
            n = Vector3Normalize(n);
            return Vector3DotProduct(n, Vector3Subtract(f(u, v), inside(u))) < 0 ? mul(n, -1) : n;
        };
        for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) {
            const float v0 = float(j) / nv, v1 = float(j + 1) / nv, middle = (v0 + v1) / 2;
            const float strip0 = creases ? std::floor(middle * creases) / creases : 0, strip1 = creases ? strip0 + 1.0f / creases : 1;
            const auto corner = [&](float u, float v) {
                // Armour is thinnest, and worn pale, along its sharp edges and at the back end of every plate.
                const float across = creases ? std::min(v - strip0, strip1 - v) * float(creases) : 0.5f;
                const float edge = material == ARMOUR ? std::max(1 - across * 14, 1 - (1 - u) * 26) : 0;
                Vector3 p = f(u, v), n = normal(u, v, strip0, strip1);
                p.x *= side; n.x *= side;
                return Vertex{p, n, {v * vScale, u * uScale}, std::clamp(edge, 0.0f, 1.0f), partRandom, material};
            };
            const float u0 = float(i) / nu, u1 = float(i + 1) / nu;
            const Vertex a = corner(u0, v0), b = corner(u1, v0), c = corner(u1, v1), d = corner(u0, v1);
            for (const Vertex& x : {a, b, c, a, c, d}) vertices.push_back(x);
        }
    }

    // A curve through points (Catmull-Rom).
    static Vector3 along(const std::vector<Vector3>& points, float t) {
        const float x = std::clamp(t, 0.0f, 1.0f) * float(points.size() - 1);
        const int i = std::min(int(x), int(points.size()) - 2);
        const auto at = [&](int k) { return points[size_t(std::clamp(k, 0, int(points.size()) - 1))]; };
        const float s = x - float(i);
        return Vector3CubicHermite(at(i), mul(Vector3Subtract(at(i + 1), at(i - 1)), 0.5f), at(i + 1), mul(Vector3Subtract(at(i + 2), at(i)), 0.5f), s);
    }
    // Directions across a curve: `out` to the side and `up`.
    struct Cross { Vector3 middle, out, up; };
    static Cross cross(const std::vector<Vector3>& path, float t) {
        const Vector3 dir = Vector3Normalize(Vector3Subtract(along(path, std::min(t + 0.01f, 1.0f)), along(path, std::max(t - 0.01f, 0.0f))));
        const Vector3 out = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, dir));
        return {along(path, t), out, Vector3CrossProduct(dir, out)};
    }
    static Vector2 outline(const std::vector<Vector2>& points, float v) { // Straight lines around a closed outline.
        const float x = (v - std::floor(v)) * float(points.size());
        const size_t i = size_t(x) % points.size();
        return Vector2Lerp(points[i], points[(i + 1) % points.size()], x - std::floor(x));
    }
    static Vector3 place(const Cross& c, Vector2 p) { return add(c.middle, add(mul(c.out, p.x), mul(c.up, p.y))); }

    // A strand of sinew around a path. Several of them twist around each other.
    void strand(const std::vector<Vector3>& path, float from, float to, float twist, float phase, const std::function<float(float)>& distance, float thick) {
        const auto middle = [=, this](float u) {
            const float t = from + (to - from) * u;
            const Cross c = cross(path, t);
            const float a = phase + twist * u * 2 * PI, d = distance(t);
            return place(c, {std::cos(a) * d, std::sin(a) * d * 0.8f});
        };
        const float size = thick * random(0.75f, 1.25f);
        surface(34, 7, 0, SINEW, [=](float u, float v) {
            const Vector3 m = middle(u), dir = Vector3Normalize(Vector3Subtract(middle(std::min(u + 0.01f, 1.0f)), middle(std::max(u - 0.01f, 0.0f))));
            const Vector3 x = Vector3Normalize(Vector3CrossProduct(dir, {0.3f, 1, 0.1f})), y = Vector3CrossProduct(dir, x);
            const float r = size * (0.8f + 0.2f * std::sin(u * 23 + phase * 5)) * (0.55f + 0.45f * std::sin(PI * u));
            return add(m, add(mul(x, std::cos(v * 2 * PI) * r), mul(y, std::sin(v * 2 * PI) * r)));
        }, middle, 5, 1);
    }
    void bundle(const std::vector<Vector3>& path, float from, float to, int count, float twist, const std::function<float(float)>& distance, float thick) {
        for (int i = 0; i < count; ++i) strand(path, from, to, twist * random(0.7f, 1.3f), 2 * PI * (float(i) + random(-0.2f, 0.2f)) / float(count), distance, thick);
        surface(30, 10, 0, SINEW, [=](float u, float v) { // A dark core, so that nobody can look through.
            const float t = from + (to - from) * u;
            return place(cross(path, t), {std::cos(v * 2 * PI) * distance(t) * 0.92f, std::sin(v * 2 * PI) * distance(t) * 0.74f});
        }, [=](float u) { return along(path, from + (to - from) * u); }, 4, 2);
    }
    // A curved horn with sharp edges, thick at the start and ending in a point.
    void horn(const std::vector<Vector3>& path, float wide, float tall) {
        surface(22, 8, 4, ARMOUR, [=](float u, float v) {
            const float size = std::pow(1 - u, 0.75f) * (0.55f + 0.45f * smooth(0, 0.22f, u)) + 0.004f;
            return place(cross(path, u), Vector2Scale(outline({{1, 0.1f}, {0, 1}, {-1, -0.1f}, {0, -0.7f}}, v), size) * Vector2{wide, tall});
        }, [=](float u) { return along(path, u); }, 2.2f, 0.7f);
    }

    // -- Head and spine: rings along the ship. The front ends in a beak.
    static float headWidth(float z) { return z > 2 ? 6.3f * std::pow(std::max((16.5f - z) / 14.5f, 0.0f), 0.72f) : 6.3f - 2.9f * smooth(2, -18, z); }
    static float headTop(float z) { return (z > 1 ? 8.0f * std::pow(std::max((16.5f - z) / 15.5f, 0.0f), 0.62f) : 8.0f - 4.6f * smooth(1, -19, z)) - 2.0f * smooth(8, 16.5f, z); }
    static float headBottom(float z) { return (z > 4 ? -4.2f * std::pow(std::max((16.5f - z) / 12.5f, 0.0f), 0.55f) : -4.2f + 1.6f * smooth(4, -18, z)) - 2.0f * smooth(8, 16.5f, z); }
    // a runs around the ring from the ridge on top (0) to the keel below (0.5) and back.
    static Vector3 headPoint(float z, float a, float lift) {
        const float s = a < 0.5f ? 1.0f : -1.0f, b = a < 0.5f ? a * 2 : 2 - a * 2; // 0 at the ridge and 1 at the keel.
        const float w = headWidth(z) + lift, t = headTop(z) + lift, k = headBottom(z) - lift * 0.5f;
        const Vector2 corner[5] = {{0, t}, {w * 0.56f, t * 0.70f + 0.1f}, {w, t * 0.14f}, {w * 0.62f, k * 0.68f}, {0, k}};
        const float x = std::min(b * 4, 3.9999f);
        const Vector2 p = Vector2Lerp(corner[int(x)], corner[int(x) + 1], x - std::floor(x));
        return {p.x * s, p.y, z};
    }
    void head() {
        side = 1;
        const auto middle = [](float z) { return Vector3{0, (headTop(z) + headBottom(z)) / 2, z}; };
        surface(60, 32, 8, SINEW, [](float u, float v) { return headPoint(16.0f - u * 34, v, -0.45f); }, [=](float u) { return middle(16.0f - u * 34); }, 5, 4);
        // Overlapping plates, from the back to the beak. Their rear edges lift off and run out into points.
        struct Plate { float front, back, reach, lift, point; };
        for (const Plate p : {Plate{-8, -17, 0.30f, 0.9f, 2.4f}, {-2, -11, 0.32f, 1.0f, 2.8f}, {4.5f, -5, 0.34f, 1.1f, 3.2f}, {11, 1, 0.36f, 0.9f, 3.0f}, {16.5f, 6.5f, 0.40f, 0.45f, 2.2f}})
            surface(26, 24, 8, ARMOUR, [=](float u, float v) {
                const float a = (v - 0.5f) * 2 * p.reach, across = std::fabs(v - 0.5f) * 2; // Centred on the ridge.
                const float teeth = p.point * (0.55f * std::fabs(std::cos(across * PI * 1.5f)) + (across < 0.12f ? 0.5f * (1 - across / 0.12f) : 0));
                const float z = p.front - u * (p.front - p.back + teeth) + across * across * 1.8f * (1 - u);
                return headPoint(std::min(z, 16.49f), a < 0 ? a + 1 : a, 0.10f + p.lift * u * u);
            }, [=](float u) { return middle(p.front - u * (p.front - p.back)); }, 1.3f, 1.6f);
        // The jaw below.
        surface(30, 16, 4, ARMOUR, [](float u, float v) {
            const float z = 16.45f - u * 17 - 2.5f * std::fabs(std::cos((v - 0.5f) * 2 * PI)) * u;
            return headPoint(z, 0.5f + (v - 0.5f) * 0.26f, 0.12f + 0.5f * u * u);
        }, [=](float u) { return middle(16.45f - u * 17); }, 2, 1);
        // The eye: a tall slit across the front of the head, between two lids.
        const auto slit = [](float u, float out, float lift) {
            const float z = 14.6f - 8.2f * u, w = out * std::sin(PI * std::clamp(u, 0.0f, 1.0f));
            const Vector3 p{w, headTop(z) + lift - 0.22f * std::fabs(w), z + 0.1f};
            return add(p, {0, 0, lift * 0.75f});
        };
        surface(30, 10, 0, EYE, [=](float u, float v) { const float x = v * 2 - 1; return slit(u, x * 0.92f, 0.34f + 0.42f * (1 - x * x) * std::sin(PI * u)); }, [](float u) { return Vector3{0, 0, 13.0f - 7 * u}; }, 1, 1);
        for (const float s : {-1.0f, 1.0f})
            surface(30, 9, 3, ARMOUR, [=](float u, float v) {
                const float x = v * 3, across = x < 1 ? 0.85f - 0.05f * x : x < 2 ? 0.80f + 0.7f * (x - 1) : 1.5f + 1.3f * (x - 2), lift = x < 1 ? 0.2f + 0.85f * x : x < 2 ? 1.05f - 0.25f * (x - 1) : 0.80f - 1.0f * (x - 2);
                Vector3 p = slit(u * 1.16f - 0.08f, 0, lift * (0.35f + 0.65f * std::sin(PI * u)));
                p.x = s * across * (0.06f + 0.94f * std::sin(PI * u));
                return p;
            }, [=](float u) { return Vector3{s * 1.2f, -2, 14 - 8 * u}; }, 1.4f, 0.4f);
    }

    // -- A scythe blade: sinew for most of its length, plates over it, and a solid point.
    const std::vector<Vector3> arm{{6.5f, 0.2f, -5}, {11.2f, 0.6f, 0}, {14.4f, 0.7f, 8}, {14.8f, 0.0f, 17}, {12.6f, -1.2f, 26}, {9.4f, -2.8f, 34.5f}, {TIP.x, TIP.y, TIP.z}};
    static float armSize(float t) { return 3.75f * std::pow(1 - t, 0.60f) * (0.75f + 0.25f * smooth(0, 0.2f, t)) + 0.02f; }
    void blade() {
        bundle(arm, 0.0f, 0.74f, 9, 0.55f, [](float t) { return armSize(t) * 0.68f; }, 0.55f);
        const std::vector<Vector3> path = arm;
        // The point: sharp on the inside and outside.
        surface(44, 12, 4, ARMOUR, [=](float u, float v) {
            const float t = 0.60f + 0.40f * u, size = armSize(t) * smooth(-0.15f, 0.12f, u);
            return place(cross(path, t), Vector2Scale(outline({{1.18f, 0}, {0.05f, 0.72f}, {-1.25f, -0.1f}, {0, -0.62f}}, v), size));
        }, [=](float u) { return along(path, 0.60f + 0.40f * u); }, 2.6f, 0.8f);
        // Plates over the top and the outside, each tucked under the one before it and running out into a barb.
        struct Plate { float front, back; };
        int i = 0;
        for (const Plate p : {Plate{0.80f, 0.55f}, {0.66f, 0.40f}, {0.51f, 0.26f}, {0.37f, 0.12f}, {0.23f, 0.0f}}) {
            const float barb = 0.065f + 0.02f * float(i % 2), inner = i % 2 ? -0.25f : -1.15f;
            ++i;
            surface(24, 15, 5, ARMOUR, [=](float u, float v) {
                const float back = p.back - barb * (v < 0.2f ? 1.0f - v * 5 : v > 0.55f && v < 0.85f ? 1 - std::fabs(v - 0.7f) / 0.15f : 0.0f);
                const float t = std::clamp(p.front + (back - p.front) * u, 0.0f, 1.0f), size = armSize(t) * (0.96f + 0.30f * u * u) * smooth(-0.35f, 0.25f, u);
                const Vector2 ring[6] = {{inner, inner < -1 ? 0.30f : 0.88f}, {std::max(inner, -0.45f), 0.98f}, {0.35f, 1.05f}, {1.15f, 0.35f}, {1.02f, -0.50f}, {0.35f, -0.92f}};
                const float x = std::min(v * 5, 4.9999f);
                return place(cross(path, t), Vector2Scale(Vector2Lerp(ring[int(x)], ring[int(x) + 1], x - std::floor(x)), size));
            }, [=](float u) { return along(path, std::clamp(p.front + (p.back - p.front) * u, 0.0f, 1.0f)); }, 1.2f, 1.1f);
        }
        for (const float t : {0.22f, 0.36f, 0.50f, 0.63f}) { // Barbs on the inside of the curve.
            const Cross c = cross(path, t); const float s = armSize(t);
            const Vector3 from = place(c, {-0.7f * s, -0.45f * s});
            horn({from, add(from, add(mul(c.out, -0.7f * s), {0, -0.2f * s, 0.2f * s})), add(from, add(mul(c.out, -1.15f * s), {0, -0.4f * s, 1.3f * s}))}, 1.3f, 0.55f);
        }
    }
    void shoulder() {
        const std::vector<Vector3> joint{{2.2f, 0.4f, 1.5f}, {5.6f, 0.9f, -0.4f}, {8.8f, 0.7f, -1.0f}, {11.4f, 0.6f, 1.2f}};
        bundle(joint, 0, 1, 10, 0.4f, [](float t) { return 2.5f - 0.5f * t; }, 0.55f);
        const std::vector<Vector3> back{{3.0f, 0.6f, -9}, {6.4f, 0.8f, -8.4f}, {9.0f, 0.8f, -5.0f}, {10.5f, 0.7f, -1.0f}};
        bundle(back, 0, 1, 9, 0.5f, [](float t) { return 2.1f - 0.4f * t; }, 0.5f);
        struct Shell { Vector3 at; float wide, high, deep, turn; };
        for (const Shell c : {Shell{{9.4f, 0.9f, -4.5f}, 3.6f, 2.5f, 6.2f, 0.45f}, {{10.6f, 0.7f, 0.2f}, 3.5f, 2.6f, 6.4f, 0.25f}, {{6.6f, 1.5f, -1.4f}, 2.6f, 2.4f, 5.4f, 0.70f}})
            surface(22, 12, 4, ARMOUR, [=](float u, float v) { // Shield-shaped, coming to a point behind.
                const float a = (v - 0.5f) * PI * 1.12f, z = 1 - 2 * u, wide = std::pow(std::max(1 - z * z, 0.0f), 0.5f) * (0.72f + 0.28f * z) + 0.01f;
                const float step = std::round((v - 0.5f) * 4) / 4 * PI * 1.12f, flat = Lerp(a, step, 0.0f);
                const Vector3 p{std::sin(flat) * wide * c.wide, (std::cos(flat) * 0.85f + 0.15f) * wide * c.high + 0.5f * u, z * c.deep - 1.6f * u * u};
                return add(c.at, Vector3RotateByAxisAngle(p, {0, 1, 0}, c.turn));
            }, [=](float) { return add(c.at, {0, -2, 0}); }, 1.1f, 0.9f);
    }
    void engine() {
        const std::vector<Vector3> path{{3.4f, 0.3f, -5.5f}, {4.0f, 0.3f, -11}, {NOZZLE.x, NOZZLE.y, -16}, {NOZZLE.x, NOZZLE.y, NOZZLE.z}};
        bundle(path, 0, 0.9f, 9, 0.5f, [](float t) { return 2.0f + 0.5f * t; }, 0.5f);
        struct Plate { float front, back, size; };
        for (const Plate p : {Plate{0.05f, 0.52f, 1.0f}, {0.32f, 0.80f, 1.04f}, {0.62f, 1.0f, 1.06f}})
            surface(18, 24, 8, ARMOUR, [=](float u, float v) {
                const float teeth = 0.05f * std::fabs(std::sin(v * 8 * PI * 0.5f)) * (p.back < 1 ? 1.0f : 0.5f), t = p.front + (p.back + teeth - p.front) * u;
                const float corner = std::round(v * 8) / 8, a = v * 2 * PI, size = (2.35f + 1.0f * t - 0.55f * smooth(0.85f, 1.05f, t)) * p.size * (0.86f + 0.20f * u);
                const float flat = std::cos(PI / 8) / std::cos((v - (std::floor(v * 8) + 0.5f) / 8) * 2 * PI); // Eight flat sides.
                (void)corner;
                const Cross c = cross(path, std::min(t, 1.0f));
                return add(place(c, {std::cos(a) * size * flat, std::sin(a) * size * flat * 0.94f}), {0, 0, t > 1 ? -(t - 1) * 15 : 0});
            }, [=](float u) { return along(path, p.front + (p.back - p.front) * u); }, 1.2f, 2.2f);
        surface(10, 24, 0, ENGINE, [](float u, float v) { // The glowing hollow.
            const float a = v * 2 * PI, r = 2.45f * (1 - u) + 0.02f;
            return Vector3{NOZZLE.x + std::cos(a) * r, NOZZLE.y + std::sin(a) * r * 0.94f, NOZZLE.z + 0.2f + 2.6f * std::sqrt(u)};
        }, [](float) { return Vector3{NOZZLE.x, NOZZLE.y, NOZZLE.z + 12}; }, 1, 1);
    }
    void spines() { // Four long spines that sweep up, out and back.
        for (int i = 0; i < 4; ++i) {
            const float k = float(i), length = 13.5f - 1.2f * k;
            const Vector3 root{9.2f + 0.7f * k, 2.3f - 0.75f * k, -6.8f + 1.3f * k};
            const Vector3 out = Vector3Normalize({0.50f + 0.20f * k, 0.78f - 0.24f * k, -0.35f});
            horn({root, add(root, mul(out, length * 0.33f)), add(root, add(mul(out, length * 0.55f), {0, 0.3f, -length * 0.30f})), add(root, add(mul(out, length * 0.66f), {0, 0.9f, -length * 0.78f}))}, 0.95f - 0.06f * k, 1.15f - 0.06f * k);
        }
        bundle({{6.0f, 0.9f, -9.5f}, {8.6f, 1.2f, -7.5f}, {10.8f, 0.6f, -4.0f}}, 0, 1, 7, 0.4f, [](float) { return 1.35f; }, 0.4f);
    }

    Mesh upload() const {
        Mesh mesh{};
        mesh.vertexCount = int(vertices.size());
        mesh.triangleCount = mesh.vertexCount / 3;
        const unsigned count = unsigned(mesh.vertexCount);
        mesh.vertices = static_cast<float*>(MemAlloc(count * 12));
        mesh.normals = static_cast<float*>(MemAlloc(count * 12));
        mesh.texcoords = static_cast<float*>(MemAlloc(count * 8));
        mesh.colors = static_cast<unsigned char*>(MemAlloc(count * 4));
        for (size_t i = 0; i < vertices.size(); ++i) {
            const Vertex& v = vertices[i];
            std::memcpy(mesh.vertices + i * 3, &v.p, 12);
            std::memcpy(mesh.normals + i * 3, &v.n, 12);
            std::memcpy(mesh.texcoords + i * 2, &v.uv, 8);
            const unsigned char c[4] = {static_cast<unsigned char>(v.edge * 255), static_cast<unsigned char>(v.random * 255), 0, static_cast<unsigned char>(v.material * 50)};
            std::memcpy(mesh.colors + i * 4, c, 4);
        }
        UploadMesh(&mesh, false);
        return mesh;
    }
};

// Builds the ship's shape from simple parts. +Z is forward, +Y is up, one unit is a metre, and the ship is centred on
// the origin. It is 38 m long and 18 m wide. Most parts come in pairs, so `s` is +1 or -1 for the side.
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

class ShipBuilder {
public:
    enum Material { HULL, PIPE, DARK, GIRDER, RUST, PAINT, GLASS, GLOW, LAMP, BEACON, WHITE_DOME, FLAME = 12 };

    void build() {
        nose();
        bridge();
        for (float side : {-1.0f, 1.0f}) {
            flank(side);
            truss(side);
            engine(side);
        }
        spine();
        railings();
        shade();
    }
    void buildFlames() { // The shader stretches these backwards. The first picture coordinate runs along the flame.
        for (float side : {-1.0f, 1.0f}) for (int layer = 0; layer < 2; ++layer) {
            const float r = layer ? 1.15f : 1.95f;
            constexpr int STEPS = 12, SIDES = 24;
            const auto at = [&](int i, int j) {
                const float t = float(i) / STEPS * (layer ? 0.75f : 1.0f), a = 2 * PI * float(j) / SIDES, w = r * (1 - t * 0.85f);
                return Vertex{{side * ENGINE_X + std::cos(a) * w, std::sin(a) * w, -18.6f}, {std::cos(a), std::sin(a), 0}, {t, 0}, 1, 0, 0, FLAME};
            };
            for (int i = 0; i < STEPS; ++i) for (int j = 0; j < SIDES; ++j)
                for (const Vertex& v : {at(i, j), at(i, j + 1), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1), at(i + 1, j)}) vertices.push_back(v);
        }
    }
    Mesh upload() const {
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
            const float channels[4] = {v.open, v.random, v.marking, float(v.material) / 12.0f};
            for (size_t c = 0; c < 4; ++c) mesh.colors[i * 4 + c] = static_cast<unsigned char>(std::clamp(channels[c], 0.0f, 1.0f) * 255 + 0.5f);
        }
        UploadMesh(&mesh, false);
        return mesh;
    }

private:
    static constexpr float PLATE_TILE = 5.0f; // Metres covered by the hull picture.
    static constexpr float ENGINE_X = 5.3f;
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

    // ------------------------------------------------------------------------------------------ Parts of the ship
    // A hull section: half width and height of the deck edge, shoulder, chine and keel.
    static Ring section(float z, Vector2 deck, Vector2 shoulder, Vector2 chine, Vector2 keel) {
        return {Vector3{deck.x, deck.y, z}, {shoulder.x, shoulder.y, z}, {chine.x, chine.y, z}, {keel.x, keel.y, z},
                {-keel.x, keel.y, z}, {-chine.x, chine.y, z}, {-shoulder.x, shoulder.y, z}, {-deck.x, deck.y, z}};
    }
    void nose() {
        marking = 1; // Warning stripes.
        loft({section(18.8f, {1.6f, -2.0f}, {2.35f, -2.35f}, {2.2f, -2.7f}, {1.5f, -2.75f}),
              section(15.0f, {2.3f, -0.55f}, {3.8f, -2.2f}, {3.4f, -4.2f}, {2.2f, -4.8f}),
              section(11.5f, {2.9f, 0.65f}, {5.2f, -1.2f}, {4.6f, -3.9f}, {3.0f, -5.0f}),
              section(8.0f, {3.4f, 1.35f}, {5.35f, 0.3f}, {4.8f, -3.5f}, {3.1f, -5.0f}),
              section(6.6f, {3.5f, 1.4f}, {5.3f, 0.6f}, {4.7f, -2.6f}, {3.1f, -4.9f})}, HULL);
        marking = 0;
        // The mouth: two jaws around a dark recess with a winch and towing hooks.
        for (float s : {-1.0f, 1.0f}) {
            orientedBox({s * 2.05f, -3.4f, 17.6f}, {0.42f, 0, s * -0.12f}, {s * -0.10f, 0.95f, 0}, {0, 0.25f, 1.1f}, HULL);
            joint({s * 2.0f, -2.65f, 18.45f}, 0.30f);
            lamp({s * 2.25f, -2.35f, 18.95f}, {0.46f, 0.32f, 0.22f});
            lamp({s * 3.2f, -4.2f, 15.6f}, {0.34f, 0.16f, 0.2f});
            // Hooks hang on an axle.
            std::vector<Vector3> hook;
            for (int i = 0; i <= 9; ++i) { const float a = PI * (0.5f + 1.55f * float(i) / 9); hook.push_back({s * 0.95f, -4.35f + 0.36f * std::sin(a), 18.75f + 0.36f * std::cos(a)}); }
            pipe({{s * 0.95f, -3.6f, 18.75f}, {s * 0.95f, -4.0f, 18.75f}}, 0.12f, PAINT, 8);
            for (size_t i = 0; i + 1 < hook.size(); ++i) rod(hook[i], hook[i + 1], 0.11f, PAINT, 8);
        }
        box({0, -3.6f, 16.7f}, {1.8f, 0.9f, 0.5f}, DARK);
        box({0, -4.45f, 17.2f}, {1.9f, 0.18f, 1.2f}, HULL);
        lathe({-1.2f, -3.2f, 18.1f}, {1, 0, 0}, {{0, 0}, {0.62f, 0}, {0.62f, 0.15f}, {0.42f, 0.15f}, {0.46f, 1.2f}, {0.42f, 2.25f}, {0.62f, 2.25f}, {0.62f, 2.4f}, {0, 2.4f}}, 18, PIPE);
        rod({-1.7f, -3.65f, 18.75f}, {1.7f, -3.65f, 18.75f}, 0.09f, DARK);

        // Deck fittings follow the slope of the nose.
        const Vector3 slopeZ = Vector3Normalize({0, -1.2f, 3.5f}), slopeY = Vector3Normalize({0, 3.5f, 1.2f});
        const auto onDeck = [](float x, float z) { return Vector3{x, z > 11.5f ? Lerp(0.65f, -0.55f, (z - 11.5f) / 3.5f) : Lerp(1.35f, 0.65f, (z - 8) / 3.5f), z}; };
        orientedBox(onDeck(0, 12.9f), {0.75f, 0, 0}, slopeY * 0.07f, slopeZ * 0.85f, HULL);
        orientedBox(onDeck(0, 12.9f), {0.55f, 0, 0}, slopeY * 0.11f, slopeZ * 0.65f, DARK);
        box({0, 1.0f, 10.0f}, {1.0f, 0.12f, 0.9f}, DARK);
        for (float s : {-1.0f, 1.0f}) {
            box({s * 0.45f, 1.12f, 10.0f}, {0.07f, 0.1f, 0.9f}, RUST);
            pipe({onDeck(s * 2.0f, 12.4f), onDeck(s * 2.0f, 12.4f) + slopeY * 0.35f, onDeck(s * 2.0f, 11.4f) + slopeY * 0.35f, onDeck(s * 2.0f, 11.4f)}, 0.07f, DARK, 8);
            pipe({{s * 3.1f, 0.6f, 10.4f}, {s * 3.1f, 1.15f, 10.2f}, {s * 3.1f, 1.55f, 8.8f}, {s * 3.1f, 1.2f, 8.6f}}, 0.17f, PIPE, 8);
            orientedBox({s * 4.55f, -0.45f, 9.5f}, {0.28f, 0, 0}, {s * -0.25f, 0.35f, 0}, {0, 0, 0.45f}, DARK); // Vents.
            box({s * 4.95f, 0.45f, 7.3f}, {0.25f, 0.32f, 0.5f}, DARK);
        }
        // Belly plates and keel.
        box({0, -5.15f, 11.0f}, {2.2f, 0.25f, 2.6f}, DARK);
        box({0, -5.2f, 4.0f}, {2.6f, 0.35f, 3.4f}, HULL);
        box({0, -5.1f, -1.0f}, {1.9f, 0.3f, 1.4f}, DARK);
    }
    static Ring bridgeRing(float y, float front, float back, float half, float cut) {
        return {Vector3{half - cut, y, front}, {half, y, front - cut * 1.25f}, {half, y, back + cut * 0.7f}, {half - cut * 0.7f, y, back},
                {-half + cut * 0.7f, y, back}, {-half, y, back + cut * 0.7f}, {-half, y, front - cut * 1.25f}, {-half + cut, y, front}};
    }
    void bridge() {
        box({0, 1.2f, 4.0f}, {4.9f, 0.3f, 3.3f}, HULL); // The deck behind the nose.
        const Ring low = bridgeRing(2.35f, 8.0f, 1.9f, 2.45f, 1.25f), high = bridgeRing(3.65f, 8.9f, 1.4f, 3.2f, 1.6f);
        loft({bridgeRing(1.3f, 9.2f, 1.6f, 2.9f, 1.5f), low}, HULL);
        loft({low, high}, GLASS);
        for (size_t i = 0; i < 8; ++i) { // Window frames, with extra bars on the long sides.
            const size_t next = (i + 1) % 8;
            const int bars = Vector3Distance(high[i], high[next]) > 2.4f ? 3 : 1;
            for (int k = 0; k < bars; ++k) beam(Vector3Lerp(low[i], low[next], float(k) / float(bars)), Vector3Lerp(high[i], high[next], float(k) / float(bars)), 0.16f, DARK);
            beam(low[i], low[next], 0.2f, HULL);
        }
        loft({bridgeRing(2.3f, 3.2f, 1.35f, 2.75f, 0.5f), bridgeRing(3.7f, 3.2f, 1.25f, 3.1f, 0.5f)}, HULL); // Solid rear wall.
        loft({bridgeRing(3.6f, 9.15f, 1.2f, 3.4f, 1.7f), bridgeRing(3.95f, 9.1f, 1.2f, 3.35f, 1.7f), bridgeRing(4.5f, 7.7f, 1.9f, 2.5f, 1.2f)}, HULL);
        box({0, 4.6f, 5.4f}, {1.15f, 0.14f, 1.0f}, HULL);
        box({0.35f, 4.85f, 6.1f}, {0.5f, 0.32f, 0.6f}, HULL);
        lamp({0.35f, 5.3f, 6.4f}, {0.42f, 0.18f, 0.25f});
        for (float s : {-1.0f, 1.0f}) {
            box({s * 1.85f, 4.5f, 4.9f}, {0.22f, 0.12f, 0.7f}, DARK);
            lamp({s * 1.9f, 4.15f, 8.75f}, {0.3f, 0.14f, 0.2f});
        }
        box({0, 4.65f, 2.9f}, {0.55f, 0.2f, 0.55f}, DARK);
        rod({0, 4.8f, 2.9f}, {0, 5.35f, 2.9f}, 0.22f, DARK, 10);
        dome({0, 5.35f, 2.9f}, 0.52f, WHITE_DOME);
        rod({1.5f, 4.4f, 2.4f}, {1.5f, 7.2f, 2.4f}, 0.09f, DARK);
        for (float y : {5.2f, 6.0f, 6.7f}) box({1.5f, y, 2.4f}, {0.28f, 0.05f, 0.05f}, DARK);
        box({1.5f, 7.35f, 2.4f}, {0.13f, 0.16f, 0.13f}, BEACON);
        for (Vector3 p : {Vector3{-1.6f, 4.4f, 5.6f}, Vector3{-1.9f, 4.4f, 2.2f}, Vector3{1.9f, 4.4f, 1.8f}}) rod(p, p + Vector3{0, 2.7f, 0}, 0.035f, DARK, 5);
        // Small fittings on the deck beside the bridge.
        for (float s : {-1.0f, 1.0f}) {
            box({s * 3.9f, 1.75f, 6.4f}, {0.35f, 0.28f, 0.5f}, DARK);
            rod({s * 3.9f, 1.5f, 1.2f}, {s * 3.9f, 2.9f, 1.2f}, 0.14f, PIPE, 10);
            dome({s * 3.9f, 2.9f, 1.2f}, 0.24f, WHITE_DOME);
            lamp({s * 4.4f, 1.75f, 1.0f}, {0.35f, 0.2f, 0.25f});
        }
    }
    // Machinery that shows between the armour and the truss.
    void flank(float s) {
        box({s * 2.1f, -1.9f, 3.7f}, {1.75f, 2.8f, 3.0f}, DARK);
        pipe({{s * 4.2f, -0.4f, 6.9f}, {s * 4.9f, -0.4f, 6.0f}, {s * 4.9f, -0.4f, 1.0f}}, 0.40f, PIPE, 14);
        pipe({{s * 4.3f, -3.7f, 7.6f}, {s * 5.0f, -3.7f, 6.9f}, {s * 5.0f, -3.7f, 4.9f}, {s * 5.0f, -1.2f, 4.9f}, {s * 5.0f, -1.2f, 2.0f}, {s * 4.0f, -1.2f, 1.6f}}, 0.30f, PIPE, 12);
        pipe({{s * 4.5f, -4.2f, 7.0f}, {s * 5.25f, -3.0f, 5.9f}, {s * 5.25f, -1.75f, 5.6f}, {s * 5.25f, -1.75f, 3.2f}, {s * 4.2f, -1.75f, 2.9f}}, 0.22f, PAINT, 12);
        pipe({{s * 4.0f, -4.5f, 7.0f}, {s * 4.4f, -4.5f, 3.0f}, {s * 4.4f, -4.3f, 0.5f}}, 0.20f, PIPE);
        for (int i = 0; i < 4; ++i) {
            const float back = 0.5f * float(i);
            pipe({{s * 4.3f, 0.7f, 3.6f - back}, {s * 4.75f, 0.3f, 3.4f - back}, {s * 4.75f, -2.4f, 3.0f - back}, {s * 4.0f, -2.7f, 2.8f - back}}, 0.11f, i % 2 ? DARK : PIPE, 8);
        }
        // A yellow tank with dark bands.
        lathe({s * 5.35f, -3.15f, 1.6f}, {0, 0, 1}, {{0, 0}, {0.5f, 0}, {0.68f, 0.2f}, {0.68f, 2.9f}, {0.5f, 3.1f}, {0, 3.1f}}, 20, PAINT);
        for (float z : {1.95f, 3.15f, 4.35f}) lathe({s * 5.35f, -3.15f, z}, {0, 0, 1}, {{0.6f, -0.09f}, {0.74f, -0.09f}, {0.74f, 0.09f}, {0.6f, 0.09f}}, 20, DARK);
        box({s * 4.6f, -3.15f, 3.1f}, {0.5f, 0.8f, 1.2f}, DARK);
        lamp({s * 5.0f, -2.55f, 7.0f}, {0.36f, 0.16f, 0.4f});
        // Ladder.
        for (float z : {1.35f, 1.95f}) rod({s * 5.5f, 1.3f, z}, {s * 5.5f, -2.5f, z}, 0.05f, PAINT, 5);
        for (int i = 0; i < 9; ++i) { const float y = -2.3f + 0.42f * float(i); rod({s * 5.5f, y, 1.35f}, {s * 5.5f, y, 1.95f}, 0.04f, PAINT, 5); }
        clutter(26, {3.6f, -4.3f, 1.2f}, {4.1f, 0.5f, 6.4f}, {0.35f, 0.35f, 0.5f}, s);
    }
    void truss(float s) {
        const float x = s * 5.0f, top = 0.85f, bottom = -2.6f, front = 0.7f, middle = -4.3f, back = -8.9f;
        for (float y : {top, bottom}) beam({x, y, front}, {x, y, back}, 0.42f, GIRDER);
        for (float z : {front, middle}) beam({x, top, z}, {x, bottom, z}, 0.5f, GIRDER);
        beam({x, top, back}, {x, bottom, back}, 0.35f, GIRDER);
        const float peak = (front + middle) / 2 - 0.9f, peak2 = (middle + back) / 2;
        beam({x, bottom, front}, {x, top, peak}, 0.32f, GIRDER);
        beam({x, top, peak}, {x, bottom, middle}, 0.32f, GIRDER);
        beam({x, bottom, middle}, {x, top, peak2}, 0.32f, GIRDER);
        beam({x, top, peak2}, {x, bottom, back}, 0.32f, GIRDER);
        beam({x, top, peak2}, {s * 5.3f, 2.3f, -9.8f}, 0.34f, GIRDER); // Up to the engine.
        for (float z : {front, middle, back}) for (float y : {top, bottom}) joint({x, y, z}, z == front ? 0.62f : 0.48f);
        joint({x, top, peak2}, 0.45f);
        // Across the ship, with diagonals seen from above.
        const float inner = s * 1.6f;
        for (float y : {top, bottom}) {
            beam({x, y, middle}, {inner, y, front}, 0.26f, GIRDER);
            beam({x, y, middle}, {inner, y, back}, 0.26f, GIRDER);
            for (float z : {front, middle, back}) beam({x, y, z}, {0, y, z}, 0.36f, GIRDER);
        }
        // Long pipes feed the engine.
        pipe({{s * 3.7f, 0.95f, 1.4f}, {s * 3.7f, 1.35f, 0.3f}, {s * 3.4f, 1.35f, -7.0f}, {s * 4.6f, 1.0f, -9.6f}}, 0.40f, PIPE, 14);
        pipe({{s * 2.4f, 0.6f, 1.0f}, {s * 2.4f, 0.7f, -6.6f}, {s * 4.2f, 0.4f, -9.6f}}, 0.50f, PIPE, 14);
        pipe({{s * 4.3f, -0.5f, 1.0f}, {s * 4.3f, -0.5f, -9.6f}}, 0.36f, PIPE, 12);
        pipe({{s * 3.4f, -1.6f, 1.0f}, {s * 3.4f, -1.6f, -8.0f}, {s * 4.8f, -1.2f, -9.8f}}, 0.45f, PIPE, 12);
        pipe({{s * 4.4f, -2.1f, 1.0f}, {s * 4.4f, -2.1f, -9.0f}}, 0.22f, DARK, 8);
        pipe({{s * 2.6f, -2.6f, 1.0f}, {s * 2.6f, -2.6f, -7.0f}, {s * 3.8f, -2.2f, -9.4f}}, 0.28f, PAINT, 10);
        for (float z : {-0.6f, -2.6f, -5.6f, -7.2f}) {
            collar({s * 4.3f, -0.5f, z}, {0, 0, 1}, 0.36f);
            collar({s * 2.4f, 0.68f, z}, {0, 0, 1}, 0.50f);
            collar({s * 3.4f, -1.6f, z}, {0, 0, 1}, 0.45f);
        }
        clutter(18, {1.6f, -3.0f, -8.6f}, {4.6f, 0.3f, 0.4f}, {0.5f, 0.4f, 0.8f}, s);
        // The cradle under the truss.
        beam({s * 3.4f, -2.8f, -0.5f}, {s * 2.4f, -4.5f, -2.0f}, 0.24f, GIRDER);
        beam({s * 2.4f, -4.5f, -2.0f}, {s * 2.4f, -4.5f, -5.0f}, 0.28f, GIRDER);
        beam({s * 2.4f, -4.5f, -5.0f}, {s * 3.4f, -2.8f, -6.6f}, 0.24f, GIRDER);
        lamp({s * 2.4f, -4.35f, -1.8f}, {0.3f, 0.12f, 0.2f});
    }
    void spine() { // The middle of the ship behind the bridge.
        box({0, -0.9f, -3.5f}, {1.3f, 1.7f, 5.4f}, DARK);
        box({0, 1.0f, -1.2f}, {1.35f, 0.25f, 1.6f}, HULL);
        lathe({0, 0.5f, -9.6f}, {0, 0, 1}, {{0, 0}, {0.8f, 0}, {0.8f, 0.7f}, {1.15f, 0.9f}, {1.15f, 3.6f}, {1.3f, 3.7f}, {1.3f, 5.4f}, {0.9f, 5.8f}, {0, 5.8f}}, 24, PIPE);
        for (float z : {-8.4f, -7.3f, -6.4f, -5.0f}) lathe({0, 0.5f, z}, {0, 0, 1}, {{1.1f, -0.12f}, {1.4f, -0.12f}, {1.4f, 0.12f}, {1.1f, 0.12f}}, 24, z < -7 ? RUST : PAINT);
        for (float x : {-1.2f, 1.2f}) rod({x, 1.4f, -2.6f}, {x, 1.6f, -9.0f}, 0.08f, PAINT);
        // The yoke that holds the engines together.
        box({0, 1.1f, -11.6f}, {2.6f, 0.28f, 0.9f}, RUST);
        box({0, -1.9f, -11.6f}, {2.6f, 0.28f, 0.9f}, RUST);
        for (float x : {-1.9f, 1.9f}) box({x, -0.4f, -11.6f}, {0.3f, 1.5f, 0.75f}, RUST);
        for (float y : {-1.3f, 0.5f}) beam({-2.6f, y, -13.2f}, {2.6f, y, -13.2f}, 0.4f, GIRDER);
        lathe({0, -0.4f, -14.6f}, {0, 0, 1}, {{0, 0}, {0.55f, 0}, {0.8f, 0.35f}, {0.8f, 2.6f}, {1.1f, 2.8f}, {1.1f, 5.0f}}, 20, DARK);
        lathe({0, -0.4f, -14.62f}, {0, 0, 1}, {{0, 0}, {0.34f, 0}}, 20, GLOW);
        for (float x : {-1.0f, 1.0f}) { box({x, 0.1f, -13.6f}, {0.22f, 1.1f, 0.5f}, PIPE); lamp({x * 1.6f, 1.55f, -11.0f}, {0.28f, 0.14f, 0.2f}); }
        for (float x : {-0.55f, 0.55f}) box({x, -1.5f, -14.0f}, {0.12f, 0.12f, 0.1f}, BEACON);
        clutter(22, {-1.6f, -2.6f, -12.8f}, {1.6f, 0.9f, -9.8f}, {0.45f, 0.45f, 0.5f}, 1);
    }
    void engine(float s) {
        const Vector3 c{s * ENGINE_X, 0, 0}, z{0, 0, 1};
        const auto around = [](int i, int count, float shift, Vector3& out, Vector3& side) {
            const float a = 2 * PI * (float(i) + shift) / float(count);
            out = {std::cos(a), std::sin(a), 0}; side = {-out.y, out.x, 0};
        };
        Vector3 out{}, side{};
        marking = 0.5f;
        lathe(c, z, {{3.05f, -9.9f}, {3.30f, -10.4f}, {3.55f, -11.6f}, {3.72f, -12.9f}, {3.74f, -14.4f}, {3.62f, -15.8f}}, 28, HULL, false);
        marking = 0;
        // Intake: dark lip, glowing fan and blades.
        lathe(c, z, {{3.1f, -10.0f}, {3.1f, -9.5f}, {2.95f, -9.2f}, {2.7f, -9.2f}, {2.55f, -9.6f}, {2.5f, -10.6f}}, 32, DARK);
        lathe(c, z, {{0, -10.5f}, {2.5f, -10.5f}}, 32, GLOW);
        for (int i = 0; i < 22; ++i) {
            around(i, 22, 0, out, side);
            const Vector3 chord = Vector3Normalize(side * 0.5f + z * 0.85f), thick = Vector3CrossProduct(out, chord);
            orientedBox(c + out * 1.5f + z * -10.2f, out * 1.0f, chord * 0.17f, thick * 0.03f, DARK);
        }
        lathe(c, z, {{0.75f, -10.4f}, {0.75f, -9.9f}, {0.45f, -9.4f}, {0, -9.2f}}, 20, DARK);
        // Steps and ribs towards the nozzle.
        lathe(c, z, {{3.62f, -15.8f}, {3.78f, -15.85f}, {3.78f, -16.1f}, {3.45f, -16.15f}, {3.40f, -17.0f}, {3.15f, -17.3f}, {2.55f, -17.35f}}, 28, HULL, false);
        for (int i = 0; i < 14; ++i) { // Grilles around the last step.
            around(i, 14, 0.5f, out, side);
            orientedBox(c + out * 3.40f + z * -16.6f, out * 0.10f, side * 0.48f, z * 0.30f, i % 3 ? DARK : RUST);
        }
        // Nozzle: a dark ring with glowing slits and ribs, and a hot, deep throat.
        lathe(c, z, {{2.62f, -17.3f}, {2.62f, -17.6f}}, 32, DARK);
        lathe(c, z, {{2.50f, -17.6f}, {2.40f, -18.5f}}, 32, GLOW);
        lathe(c, z, {{2.62f, -18.5f}, {2.55f, -19.0f}, {2.28f, -19.0f}, {2.10f, -17.9f}, {1.75f, -17.0f}}, 32, DARK);
        for (int i = 0; i < 20; ++i) {
            around(i, 20, 0, out, side);
            orientedBox(c + out * 2.55f + z * -18.05f, out * 0.12f, side * 0.15f, z * 0.55f, DARK);
            orientedBox(c + out * 1.95f + z * -18.0f, out * 0.10f, side * 0.06f, z * 0.75f, PIPE);
        }
        marking = 1; // The hottest part.
        lathe(c, z, {{0, -17.2f}, {1.85f, -17.2f}}, 32, GLOW);
        marking = 0.3f;
        lathe(c, z, {{2.08f, -18.1f}, {1.98f, -17.7f}}, 32, GLOW);
        marking = 0;
        lathe(c, z, {{0.75f, -17.1f}, {0.65f, -17.7f}, {0.3f, -18.3f}, {0, -18.4f}}, 16, DARK);
        // Seams, hatches and the carrying handle on top.
        for (float at : {-11.6f, -13.6f}) {
            const float r = at < -13 ? 3.80f : 3.63f;
            lathe(c, z, {{3.4f, at - 0.07f}, {r, at - 0.07f}, {r, at + 0.07f}, {3.4f, at + 0.07f}}, 28, RUST, false);
        }
        box(c + Vector3{0, 3.75f, -13.0f}, {0.9f, 0.2f, 1.7f}, HULL);
        pipe({c + Vector3{0, 3.8f, -11.9f}, c + Vector3{0, 4.35f, -12.0f}, c + Vector3{0, 4.35f, -14.2f}, c + Vector3{0, 3.8f, -14.3f}}, 0.13f, DARK, 8);
        box(c + Vector3{0, -3.75f, -13.2f}, {1.2f, 0.25f, 1.5f}, DARK);
        box(c + Vector3{s * 3.62f, -0.2f, -12.4f}, {0.14f, 0.6f, 0.5f}, DARK);
        lamp(c + Vector3{0, -3.9f, -11.7f}, {0.34f, 0.14f, 0.2f});
        for (int i = 0; i < 12; ++i) { // Plates bolted on at random.
            around(0, 1, random(), out, side);
            const float at = random(-15.2f, -11.0f), wide = random(0.2f, 0.6f), deep = random(0.2f, 0.5f);
            orientedBox(c + out * 3.62f + z * at, out * 0.15f, side * wide, z * deep, i % 4 ? HULL : RUST);
        }
    }
    void railings() {
        for (float s : {-1.0f, 1.0f}) {
            railing({{s * 3.4f, 1.45f, 7.2f}, {s * 4.7f, 1.45f, 5.2f}, {s * 4.7f, 1.45f, 1.0f}});
            railing({{s * 3.0f, 1.75f, 0.6f}, {s * 1.9f, 1.75f, -1.2f}, {s * 1.9f, 1.75f, -7.6f}}, 0.8f);
        }
        railing({{-2.0f, 4.45f, 2.0f}, {2.0f, 4.45f, 2.0f}}, 0.6f);
    }

    // Works out how much open sky every corner sees, by walking through a coarse grid of filled cells.
    void shade() {
        constexpr float CELL = 0.3f, REACH = 4.2f;
        constexpr int NX = 64, NY = 48, NZ = 136;
        std::vector<char> filled(size_t(NX) * NY * NZ, 0);
        const auto cell = [](Vector3 p) -> int {
            const int x = int(std::floor(p.x / CELL)) + NX / 2, y = int(std::floor(p.y / CELL)) + 20, z = int(std::floor(p.z / CELL)) + NZ / 2;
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

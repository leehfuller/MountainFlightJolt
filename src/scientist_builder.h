// Builds the two scientists who wait to be rescued: one in a yellow suit with two oxygen tanks, and a geologist in white and orange with
// sample jars and a lit backpack. They stand upright with hanging arms, 1.87 m tall, facing +Z with +Y up, so their left is +X. Every
// corner belongs to one or two bones, and Skeleton says where those are.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

enum Bone { PELVIS, CHEST, HEAD, ARM_L, FOREARM_L, HAND_L, ARM_R, FOREARM_R, HAND_R, THIGH_L, SHIN_L, FOOT_L, THIGH_R, SHIN_R, FOOT_R, BONES };
// Where each bone turns, and what it hangs on.
struct Joint { int parent; Vector3 at; };
inline constexpr Joint SKELETON[BONES] = {
    {-1, {0, 0.98f, 0}}, {PELVIS, {0, 1.06f, 0}}, {CHEST, {0, 1.54f, 0}},
    {CHEST, {0.205f, 1.43f, 0}}, {ARM_L, {0.245f, 1.17f, 0}}, {FOREARM_L, {0.25f, 0.92f, 0}},
    {CHEST, {-0.205f, 1.43f, 0}}, {ARM_R, {-0.245f, 1.17f, 0}}, {FOREARM_R, {-0.25f, 0.92f, 0}},
    {PELVIS, {0.095f, 0.92f, 0}}, {THIGH_L, {0.10f, 0.51f, 0}}, {SHIN_L, {0.105f, 0.10f, -0.01f}},
    {PELVIS, {-0.095f, 0.92f, 0}}, {THIGH_R, {-0.10f, 0.51f, 0}}, {SHIN_R, {-0.105f, 0.10f, -0.01f}},
};

class ScientistBuilder {
public:
    enum Stuff { CLOTH, RIB, HARD, WEB, LEATHER, METAL, SKIN, HAIR, LIGHT, JAR, EYE, GLASS }; // scientists.cpp knows them by number.

    void build(bool geologist) {
        white = geologist;
        main = white ? Color{214, 208, 192, 255} : Color{226, 166, 24, 255};
        body();
        for (const float s : {1.0f, -1.0f}) { side = s; arm(); leg(); }
        side = 1;
        head();
        if (white) geologistKit(); else fieldKit();
    }
    void buildGlass() { // The bubble of the helmet, which is see-through.
        ball({0, 1.705f, 0.005f}, {0.182f, 0.186f, 0.182f}, 1, HEAD, WHITE, GLASS, 40, 24);
    }
    Mesh upload() const {
        Mesh mesh{};
        mesh.vertexCount = int(vertices.size());
        mesh.triangleCount = mesh.vertexCount / 3;
        const auto fill = [&](auto*& to, size_t bytes, const auto& from) {
            to = static_cast<std::remove_reference_t<decltype(to)>>(MemAlloc(unsigned(vertices.size() * bytes)));
            for (size_t i = 0; i < vertices.size(); ++i) std::memcpy(reinterpret_cast<char*>(to) + i * bytes, from(vertices[i]), bytes);
        };
        fill(mesh.vertices, 12, [](const Vertex& v) { return &v.p; });
        fill(mesh.normals, 12, [](const Vertex& v) { return &v.n; });
        fill(mesh.tangents, 16, [](const Vertex& v) { return &v.bones; });
        fill(mesh.colors, 4, [](const Vertex& v) { return &v.color; });
        UploadMesh(&mesh, false);
        return mesh;
    }

private:
    struct Vertex { Vector3 p, n; Vector4 bones; Color color; }; // bones: the first, the second, the share of the second, and the stuff.
    struct Bind { int a, b; float share; };
    struct Look { Color color; int stuff; };
    using Place = std::function<Vector3(float, float)>;
    std::vector<Vertex> vertices;
    float side = 1;
    bool white = false;
    Color main{};
    static constexpr Color DARK{58, 60, 64, 255}, TANGERINE{222, 110, 28, 255}, CREAM{214, 208, 198, 255}, STEEL{150, 152, 156, 255}, CYAN{60, 240, 255, 255};

    static float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
    static float bump(float x, float wide) { return std::exp(-x * x / (wide * wide)); }
    int bone(int left) const { return side > 0 ? left : left + (left >= THIGH_L ? 3 : 3); } // The same one on the other side.
    Vector3 on(Vector3 p) const { return {p.x * side, p.y, p.z}; }

    // u runs along it and v around it, both from 0 to 1.
    void surface(int nu, int nv, const Place& f, const std::function<Vector3(float)>& inside, const std::function<Look(float, float, Vector3)>& look, const std::function<Bind(Vector3)>& bind) {
        const auto corner = [&](int i, int j) {
            const float u = float(i) / float(nu), v = float(j) / float(nv), e = 0.004f;
            const Vector3 p = f(u, v);
            const float w = std::clamp(u, 0.012f, 0.988f);
            Vector3 n = Vector3Normalize(Vector3CrossProduct(f(std::min(w + e, 1.0f), v) - f(std::max(w - e, 0.0f), v), f(w, v + e) - f(w, v - e)));
            if (Vector3DotProduct(n, f(w, v) - inside(w)) < 0) n = n * -1.0f;
            const Look l = look(u, v, p);
            const Bind b = bind(p);
            return Vertex{on(p), on(n), {float(b.a), float(b.b), b.share, float(l.stuff)}, l.color};
        };
        std::vector<Vertex> grid;
        for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) grid.push_back(corner(i, j));
        for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) {
            const auto at = [&](int a, int b) { return grid[size_t((i + a) * (nv + 1) + j + b)]; };
            for (const Vertex& v : {at(0, 0), at(1, 0), at(1, 1), at(0, 0), at(1, 1), at(0, 1)}) vertices.push_back(v);
        }
    }
    static std::function<Bind(Vector3)> all(int b) { return [b](Vector3) { return Bind{b, b, 0}; }; }
    // A ball or, with `round` below 1, a box with round edges.
    void ball(Vector3 at, Vector3 half, float round, int bone_, Color color, int stuff, int nu = 14, int nv = 8, Quaternion turn = {0, 0, 0, 1}) {
        const auto power = [round](float x) { return std::copysign(std::pow(std::fabs(x), round), x); };
        surface(nv, nu, [=](float u, float v) {
            const float a = PI * (u - 0.5f), b = 2 * PI * v, ring = power(std::cos(a));
            return at + Vector3RotateByQuaternion({ring * power(std::cos(b)) * half.x, power(std::sin(a)) * half.y, ring * power(std::sin(b)) * half.z}, turn);
        }, [=](float) { return at; }, [=](float, float, Vector3) { return Look{color, stuff}; }, all(bone_));
    }
    void block(Vector3 at, Vector3 half, int bone_, Color color, int stuff = HARD, float round = 0.28f, Quaternion turn = {0, 0, 0, 1}) { ball(at, half, round, bone_, color, stuff, 24, 12, turn); }

    struct Knot { Vector3 at; float wide, deep; }; // A tube through these points. `wide` is across and `deep` from front to back.
    static Knot along(const std::vector<Knot>& k, float u) {
        const float x = std::clamp(u, 0.0f, 1.0f) * float(k.size() - 1);
        const int i = std::min(int(x), int(k.size()) - 2), last = int(k.size()) - 1;
        const float t = x - float(i);
        const auto get = [&](int n) { return k[size_t(std::clamp(n, 0, last))]; };
        const auto mix = [&](float a, float b, float c, float d) { return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))); };
        const Knot a = get(i - 1), b = get(i), c = get(i + 1), d = get(i + 2);
        return {{mix(a.at.x, b.at.x, c.at.x, d.at.x), mix(a.at.y, b.at.y, c.at.y, d.at.y), mix(a.at.z, b.at.z, c.at.z, d.at.z)}, std::max(mix(a.wide, b.wide, c.wide, d.wide), 0.0005f), std::max(mix(a.deep, b.deep, c.deep, d.deep), 0.0005f)};
    }
    void tube(const std::vector<Knot>& k, int nu, int nv, const std::function<Look(float, float, Vector3)>& look, const std::function<Bind(Vector3)>& bind, float folds = 0) {
        surface(nu, nv, [=](float u, float v) {
            const Knot m = along(k, u);
            const Vector3 dir = Vector3Normalize(along(k, std::min(u + 0.01f, 1.0f)).at - along(k, std::max(u - 0.01f, 0.0f)).at);
            const Vector3 x = Vector3Normalize(Vector3CrossProduct(dir, std::fabs(dir.z) > 0.9f ? Vector3{0, 1, 0} : Vector3{0, 0, 1})), z = Vector3CrossProduct(x, dir);
            const float a = 2 * PI * v, crease = 1 + folds * std::sin(u * 37 + 2.2f * std::sin(a + u * 9) + 5 * u * u) * std::sin(PI * u);
            return m.at + x * (std::cos(a) * m.wide * crease) + z * (std::sin(a) * m.deep * crease);
        }, [=](float u) { return along(k, u).at; }, look, bind);
    }
    void tube(const std::vector<Knot>& k, int nu, int nv, Color color, int stuff, int bone_) { tube(k, nu, nv, [=](float, float, Vector3) { return Look{color, stuff}; }, all(bone_)); }
    void hose(const std::vector<Vector3>& path, float r, Color color, int stuff, int bone_) {
        std::vector<Knot> k;
        for (const Vector3 p : path) k.push_back({p, r, r});
        tube(k, int(path.size()) * 7, 8, color, stuff, bone_);
    }
    void can(Vector3 foot, float r, float high, Color color, int stuff, int bone_) { // A round tank with domed ends.
        const float d = std::min(r * 0.8f, high * 0.3f);
        tube({{foot, 0.001f, 0.001f}, {foot + Vector3{0, d * 0.25f, 0}, r * 0.75f, r * 0.75f}, {foot + Vector3{0, d, 0}, r, r}, {foot + Vector3{0, high * 0.5f, 0}, r, r}, {foot + Vector3{0, high - d, 0}, r, r},
              {foot + Vector3{0, high - d * 0.25f, 0}, r * 0.75f, r * 0.75f}, {foot + Vector3{0, high, 0}, 0.001f, 0.001f}}, 24, 16, color, stuff, bone_);
    }
    void band(float y, float wide, float deep, float tall, float thick, Color color, int stuff, const std::function<Bind(Vector3)>& bind, float x = 0, float z = 0) { // Around the body or a limb.
        tube({{{x, y - tall, z}, wide, deep}, {{x, y - tall * 0.8f, z}, wide + thick, deep + thick}, {{x, y, z}, wide + thick, deep + thick}, {{x, y + tall * 0.8f, z}, wide + thick, deep + thick}, {{x, y + tall, z}, wide, deep}}, 8, 28,
             [=](float, float, Vector3) { return Look{color, stuff}; }, bind);
    }

    // ------------------------------------------------------------------------------------------ Parts that both have
    static Bind waist(Vector3 p) { return {PELVIS, CHEST, smooth(0.99f, 1.12f, p.y)}; }
    Bind armAt(Vector3 p) const {
        if (p.y > 1.30f) return {CHEST, bone(ARM_L), smooth(0.145f, 0.215f, p.x + (1.43f - p.y) * 0.8f)};
        if (p.y > 1.03f) return {bone(ARM_L), bone(FOREARM_L), smooth(1.215f, 1.125f, p.y)};
        return {bone(FOREARM_L), bone(HAND_L), smooth(0.945f, 0.905f, p.y)};
    }
    Bind legAt(Vector3 p) const {
        if (p.y > 0.72f) return {PELVIS, bone(THIGH_L), smooth(0.99f, 0.85f, p.y)};
        if (p.y > 0.28f) return {bone(THIGH_L), bone(SHIN_L), smooth(0.565f, 0.455f, p.y)};
        return {bone(SHIN_L), bone(FOOT_L), smooth(0.15f, 0.08f, p.y)};
    }
    void body() {
        tube({{{0, 0.84f, 0}, 0.05f, 0.06f}, {{0, 0.88f, -0.004f}, 0.155f, 0.112f}, {{0, 0.96f, -0.006f}, 0.178f, 0.128f}, {{0, 1.06f, 0}, 0.158f, 0.117f}, {{0, 1.16f, 0.004f}, 0.160f, 0.120f}, {{0, 1.28f, 0.004f}, 0.182f, 0.134f},
              {{0, 1.38f, 0}, 0.190f, 0.128f}, {{0, 1.45f, -0.006f}, 0.165f, 0.110f}, {{0, 1.50f, -0.006f}, 0.115f, 0.100f}, {{0, 1.535f, 0}, 0.095f, 0.095f}}, 60, 40,
             [this](float, float, Vector3 p) { return Look{white && p.y > 1.345f + 0.05f * std::cos(p.x * 9) - 0.05f ? TANGERINE : main, CLOTH}; }, waist, 0.022f);
        band(1.045f, 0.163f, 0.121f, 0.024f, 0.010f, DARK, WEB, all(PELVIS));
        block({0, 1.045f, 0.133f}, {0.030f, 0.020f, 0.010f}, PELVIS, STEEL, METAL);
        // The collar that the helmet sits on.
        for (const auto& [y, r, c] : {std::tuple{1.525f, 0.118f, white ? CREAM : STEEL}, {1.550f, 0.140f, white ? CREAM : STEEL}, {1.572f, 0.134f, white ? TANGERINE : DARK}}) {
            std::vector<Vector3> ring;
            for (int i = 0; i <= 16; ++i) { const float a = 2 * PI * float(i) / 16; ring.push_back({std::cos(a) * r, y - 0.012f * std::sin(a), std::sin(a) * r}); }
            hose(ring, 0.0145f, c, METAL, CHEST);
        }
        block({0.05f, 1.540f, 0.150f}, {0.028f, 0.005f, 0.006f}, CHEST, CYAN, LIGHT);
    }
    void arm() {
        const Color cuff = DARK;
        tube({{{0.12f, 1.445f, -0.004f}, 0.030f, 0.045f}, {{0.180f, 1.440f, -0.002f}, 0.066f, 0.076f}, {{0.224f, 1.390f, 0}, 0.070f, 0.076f}, {{0.240f, 1.30f, 0}, 0.062f, 0.068f}, {{0.245f, 1.20f, 0}, 0.055f, 0.060f}, {{0.246f, 1.13f, 0}, 0.056f, 0.060f},
              {{0.248f, 1.05f, 0}, 0.055f, 0.058f}, {{0.250f, 0.97f, 0}, 0.047f, 0.049f}, {{0.250f, 0.935f, 0}, 0.040f, 0.042f}}, 60, 24,
             [this](float, float, Vector3 p) {
                 if (white) return Look{p.y > 1.335f ? TANGERINE : main, CLOTH};
                 return p.y < 1.245f && p.y > 1.125f ? Look{DARK, RIB} : Look{main, CLOTH};
             }, [this](Vector3 p) { return armAt(p); }, 0.045f);
        if (white) { // A pad on the shoulder, and a screen on the arm.
            block({0.262f, 1.375f, 0}, {0.030f, 0.052f, 0.060f}, bone(ARM_L), TANGERINE, HARD, 0.6f);
            block({0.298f, 1.02f, 0.01f}, {0.008f, 0.040f, 0.022f}, bone(FOREARM_L), DARK);
        } else {
            block({0.300f, 1.30f, 0}, {0.012f, 0.050f, 0.036f}, bone(ARM_L), main, CLOTH, 0.35f);
            block({0.311f, 1.30f, 0}, {0.004f, 0.030f, 0.008f}, bone(ARM_L), CREAM);
        }
        band(0.940f, 0.044f, 0.046f, 0.020f, 0.008f, cuff, WEB, all(bone(FOREARM_L)), 0.25f);
        // The glove. Its palm faces the leg.
        const Color glove = white ? CREAM : DARK, tip = DARK;
        const int hand = bone(HAND_L);
        ball({0.250f, 0.868f, 0.002f}, {0.021f, 0.050f, 0.042f}, 0.7f, hand, glove, LEATHER, 16, 10);
        ball({0.264f, 0.868f, 0.002f}, {0.012f, 0.032f, 0.034f}, 0.5f, hand, white ? glove : main, HARD, 14, 8);
        for (int i = 0; i < 4; ++i) {
            const float z = -0.030f + 0.0205f * float(i), length = i == 0 ? 0.062f : i == 3 ? 0.072f : 0.082f, y = 0.832f;
            tube({{{0.250f, y, z}, 0.0115f, 0.0110f}, {{0.249f, y - length * 0.45f, z * 1.10f}, 0.0115f, 0.0105f}, {{0.240f, y - length * 0.80f, z * 1.14f}, 0.0105f, 0.0098f}, {{0.234f, y - length, z * 1.14f}, 0.004f, 0.004f}}, 9, 9, i < 4 && white ? tip : glove, LEATHER, hand);
        }
        tube({{{0.246f, 0.886f, 0.030f}, 0.014f, 0.014f}, {{0.240f, 0.860f, 0.056f}, 0.0135f, 0.013f}, {{0.234f, 0.830f, 0.066f}, 0.0115f, 0.011f}, {{0.230f, 0.812f, 0.068f}, 0.004f, 0.004f}}, 10, 9, white ? tip : glove, LEATHER, hand);
    }
    void leg() {
        tube({{{0.060f, 0.985f, -0.004f}, 0.050f, 0.085f}, {{0.088f, 0.92f, -0.005f}, 0.096f, 0.112f}, {{0.098f, 0.82f, 0}, 0.092f, 0.102f}, {{0.100f, 0.70f, 0.002f}, 0.082f, 0.090f}, {{0.100f, 0.57f, 0.006f}, 0.070f, 0.076f}, {{0.101f, 0.49f, 0.006f}, 0.068f, 0.072f},
              {{0.103f, 0.40f, -0.008f}, 0.070f, 0.078f}, {{0.104f, 0.28f, -0.012f}, 0.066f, 0.070f}, {{0.105f, 0.205f, -0.010f}, 0.064f, 0.066f}, {{0.105f, 0.185f, -0.010f}, 0.050f, 0.052f}}, 72, 28,
             [this](float, float, Vector3 p) {
                 const bool knee = p.y < 0.595f && p.y > 0.435f;
                 if (white) return Look{main, knee && p.z < 0.02f ? RIB : CLOTH};
                 return knee && p.z > -0.02f ? Look{DARK, RIB} : Look{main, CLOTH};
             }, [this](Vector3 p) { return legAt(p); }, 0.050f);
        const int shin = bone(SHIN_L), foot = bone(FOOT_L), thigh = bone(THIGH_L);
        const Color boot = white ? Color{204, 200, 190, 255} : Color{88, 74, 60, 255}, sole = white ? Color{176, 170, 158, 255} : Color{52, 44, 36, 255}, lace = white ? CREAM : main;
        tube({{{0.105f, 0.265f, -0.012f}, 0.056f, 0.060f}, {{0.105f, 0.255f, -0.012f}, 0.068f, 0.071f}, {{0.105f, 0.19f, -0.010f}, 0.062f, 0.066f}, {{0.105f, 0.12f, -0.005f}, 0.053f, 0.064f}, {{0.105f, 0.06f, 0.0f}, 0.052f, 0.074f}}, 18, 22,
             [=](float, float, Vector3 p) { return Look{p.y > 0.235f ? DARK : boot, LEATHER}; }, [this](Vector3 p) { return legAt(p); });
        ball({0.105f, 0.062f, 0.048f}, {0.051f, 0.052f, 0.122f}, 0.62f, foot, boot, LEATHER, 26, 12);
        ball({0.105f, 0.060f, 0.125f}, {0.047f, 0.042f, 0.052f}, 0.75f, foot, white ? boot : sole, LEATHER, 18, 10);
        block({0.105f, 0.018f, 0.044f}, {0.056f, 0.018f, 0.138f}, foot, sole, LEATHER, 0.30f);
        for (int i = 0; i < 5; ++i) block({0.105f, 0.014f, -0.07f + 0.056f * float(i)}, {0.060f, 0.012f, 0.014f}, foot, sole, LEATHER, 0.2f);
        for (int i = 0; i < 4; ++i) block({0.105f, 0.112f + 0.030f * float(i), 0.096f - 0.018f * float(i)}, {0.026f, 0.004f, 0.005f}, i < 1 ? foot : shin, lace, WEB);
        if (white) {
            block({0.101f, 0.515f, 0.068f}, {0.052f, 0.070f, 0.026f}, shin, TANGERINE, HARD, 0.55f);
            for (const float y : {0.47f, 0.56f}) ball({0.101f, y, 0.094f}, {0.006f, 0.006f, 0.004f}, 1, shin, STEEL, METAL, 8, 6);
        } else {
            band(0.645f, 0.077f, 0.084f, 0.014f, 0.006f, DARK, WEB, all(thigh), 0.10f, 0.003f);
            band(0.405f, 0.070f, 0.078f, 0.012f, 0.006f, DARK, WEB, all(shin), 0.103f, -0.008f);
        }
        if (!white || side > 0) { // A pocket on the thigh.
            block({0.196f, 0.735f, 0.005f}, {0.026f, 0.088f, 0.058f}, thigh, main, CLOTH, 0.32f);
            block({0.200f, 0.795f, 0.005f}, {0.030f, 0.024f, 0.061f}, thigh, main, CLOTH, 0.32f);
            for (const float z : {-0.018f, 0.022f}) block({0.224f, 0.715f, z}, {0.003f, 0.060f, 0.006f}, thigh, CREAM, WEB);
        }
        hose({{0.085f, 1.03f, 0.122f}, {0.105f, 0.94f, 0.124f}, {0.120f, 0.86f, 0.106f}}, 0.0095f, DARK, WEB, PELVIS);
    }
    void head() {
        const Vector3 middle{0, 1.690f, 0.006f};
        const bool w = white;
        const auto shape = [=](float u, float v) { // u from the crown to the neck, v around with the face at 0.25.
            const float a = PI * u, b = 2 * PI * v, y = std::cos(a), ring = std::sin(a), x = ring * std::cos(b), z = ring * std::sin(b);
            const float front = std::max(z, 0.0f), jaw = smooth(0.0f, -0.9f, y);
            Vector3 p{x * (0.076f - 0.020f * jaw), y * 0.112f, z * (z > 0 ? 0.092f - 0.012f * jaw : 0.094f)};
            const float face = front * front;
            p.z += face * (0.024f * bump(x, 0.16f) * bump(y + 0.12f, 0.20f) * (1.0f + 0.5f * bump(y + 0.22f, 0.10f)) + 0.007f * bump(y - 0.22f, 0.12f) + 0.012f * bump(x, 0.30f) * bump(y + 0.72f, 0.16f)
                           - 0.009f * (bump(x - 0.36f, 0.15f) + bump(x + 0.36f, 0.15f)) * bump(y - 0.04f, 0.12f) + 0.006f * bump(x, 0.22f) * bump(y + 0.42f, 0.07f));
            p.x += std::copysign(0.006f, x) * bump(std::fabs(x) - 0.75f, 0.25f) * bump(y + 0.12f, 0.2f);
            return middle + p;
        };
        const Color skin = w ? Color{122, 78, 54, 255} : Color{206, 150, 118, 255}, beard{150, 142, 134, 255}, lips = w ? Color{116, 58, 48, 255} : Color{166, 96, 82, 255}, hair = w ? Color{34, 28, 26, 255} : Color{148, 142, 138, 255};
        surface(56, 64, shape, [=](float) { return middle; }, [=](float u, float v, Vector3) {
            const float a = PI * u, b = 2 * PI * v, y = std::cos(a), x = std::sin(a) * std::cos(b), z = std::sin(a) * std::sin(b);
            if (z > 0.2f && std::fabs(y + 0.42f) < 0.035f && std::fabs(x) < 0.24f) return Look{lips, SKIN};
            if (z > 0.2f && std::fabs(y - 0.21f - 0.10f * std::fabs(x)) < 0.035f && std::fabs(std::fabs(x) - 0.34f) < 0.16f) return Look{w ? Color{30, 24, 22, 255} : Color{120, 112, 106, 255}, HAIR};
            if (!w && y < -0.28f && y > -0.97f && z > -0.15f && !(std::fabs(x) < 0.22f && y > -0.36f)) return Look{beard, HAIR};
            return Look{skin, SKIN};
        }, all(HEAD));
        tube({{{0, 1.50f, -0.008f}, 0.060f, 0.062f}, {{0, 1.62f, -0.004f}, 0.052f, 0.056f}}, 4, 18, skin, SKIN, HEAD);
        for (const float s : {1.0f, -1.0f}) {
            ball({0.029f * s, 1.695f, 0.0815f}, {0.0135f, 0.0085f, 0.0095f}, 1, HEAD, {232, 228, 222, 255}, EYE, 12, 8);
            ball({0.029f * s, 1.695f, 0.0895f}, {0.0062f, 0.0066f, 0.0030f}, 1, HEAD, w ? Color{46, 30, 20, 255} : Color{70, 84, 92, 255}, EYE, 10, 6);
            ball({0.078f * s, 1.685f, -0.004f}, {0.009f, 0.026f, 0.017f}, 1, HEAD, skin, SKIN, 10, 8);
        }
        // Hair: short curls, or swept back.
        surface(40, 56, [=](float u, float v) {
            const float b = 2 * PI * v, face = std::max(std::sin(b), 0.0f), reach = w ? 0.60f - 0.27f * smooth(0.15f, 0.75f, face) : 0.66f - 0.34f * smooth(0.10f, 0.80f, face), a = u * reach;
            const Vector3 p = shape(a, v), out = Vector3Normalize(p - middle);
            const float curl = w ? 0.5f + 0.5f * std::sin(p.x * 260) * std::sin(p.y * 240 + 1) * std::sin(p.z * 250 + 2) : 0.5f + 0.5f * std::sin(v * 150 + 4 * std::sin(u * 7)), edge = std::min((1 - u) * 5, 1.0f);
            return p + out * ((w ? 0.020f + 0.009f * curl : 0.008f + 0.006f * curl + 0.010f * face) * edge - 0.002f);
        }, [=](float) { return middle; }, [=](float, float, Vector3) { return Look{hair, HAIR}; }, all(HEAD));
    }

    // ------------------------------------------------------------------------------------------ What they carry
    void straps(float x) { // Over the shoulders, from the belt in front to the pack behind.
        for (const float s : {1.0f, -1.0f}) tube({{{x * 1.05f * s, 1.12f, 0.128f}, 0.018f, 0.007f}, {{x * s, 1.28f, 0.146f}, 0.018f, 0.007f}, {{x * s, 1.41f, 0.128f}, 0.019f, 0.008f}, {{x * s, 1.490f, 0.055f}, 0.020f, 0.008f}, {{x * s, 1.500f, -0.03f}, 0.020f, 0.008f}, {{x * s, 1.44f, -0.115f}, 0.020f, 0.008f}, {{x * s, 1.34f, -0.140f}, 0.020f, 0.008f}}, 40, 10, DARK, WEB, CHEST);
        for (const float s : {1.0f, -1.0f}) block({x * s, 1.385f, 0.143f}, {0.022f, 0.018f, 0.010f}, CHEST, white ? CREAM : STEEL, METAL);
    }
    void fieldKit() {
        straps(0.112f);
        block({0, 1.285f, 0.122f}, {0.108f, 0.135f, 0.030f}, CHEST, CREAM, HARD, 0.30f);
        block({-0.035f, 1.385f, 0.150f}, {0.018f, 0.011f, 0.007f}, CHEST, DARK);
        ball({-0.035f, 1.205f, 0.150f}, {0.015f, 0.015f, 0.008f}, 1, CHEST, DARK, HARD);
        for (const float x : {-0.088f, 0.088f}) for (const float y : {1.185f, 1.385f}) ball({x, y, 0.150f}, {0.005f, 0.005f, 0.004f}, 1, CHEST, STEEL, METAL, 8, 6);
        block({0.062f, 1.262f, 0.160f}, {0.042f, 0.054f, 0.014f}, CHEST, main, HARD, 0.25f); // Samples in a clear pouch.
        block({0.062f, 1.256f, 0.170f}, {0.033f, 0.040f, 0.008f}, CHEST, {90, 96, 98, 255}, JAR, 0.25f);
        for (int i = 0; i < 3; ++i) can({0.042f + 0.020f * float(i), 1.222f, 0.177f}, 0.0065f, 0.060f, {236, 238, 236, 255}, HARD, CHEST);
        hose({{-0.085f, 1.335f, 0.150f}, {-0.125f, 1.28f, 0.165f}, {-0.165f, 1.20f, 0.120f}, {-0.185f, 1.17f, 0.03f}, {-0.165f, 1.18f, -0.07f}, {-0.105f, 1.20f, -0.14f}}, 0.0135f, DARK, RIB, CHEST);
        // Two tanks of oxygen.
        for (const float s : {1.0f, -1.0f}) {
            can({0.058f * s, 1.085f, -0.188f}, 0.0500f, 0.380f, {220, 214, 204, 255}, HARD, CHEST);
            for (const float y : {1.155f, 1.375f}) band(y, 0.050f, 0.050f, 0.013f, 0.004f, DARK, METAL, all(CHEST), 0.058f * s, -0.188f);
            can({0.058f * s, 1.455f, -0.188f}, 0.015f, 0.045f, STEEL, METAL, CHEST);
            hose({{0.058f * s, 1.490f, -0.188f}, {0.095f * s, 1.525f, -0.185f}, {0.135f * s, 1.475f, -0.165f}, {0.140f * s, 1.33f, -0.150f}, {0.125f * s, 1.16f, -0.145f}}, 0.0125f, DARK, RIB, CHEST);
        }
        hose({{-0.058f, 1.485f, -0.188f}, {0, 1.492f, -0.188f}, {0.058f, 1.485f, -0.188f}}, 0.0085f, STEEL, METAL, CHEST);
        block({0, 1.28f, -0.185f}, {0.017f, 0.190f, 0.052f}, CHEST, DARK);
        block({0, 1.34f, -0.240f}, {0.0075f, 0.038f, 0.006f}, CHEST, CYAN, LIGHT);
        block({0, 1.27f, -0.140f}, {0.095f, 0.160f, 0.018f}, CHEST, DARK);
    }
    void geologistKit() {
        straps(0.100f);
        block({0.0f, 1.300f, 0.158f}, {0.058f, 0.044f, 0.024f}, CHEST, CREAM); // A camera.
        ball({0.022f, 1.292f, 0.184f}, {0.021f, 0.021f, 0.010f}, 0.8f, CHEST, TANGERINE, HARD, 18, 8);
        ball({0.022f, 1.292f, 0.193f}, {0.014f, 0.014f, 0.006f}, 1, CHEST, DARK, EYE, 14, 8);
        for (int i = 0; i < 3; ++i) block({-0.028f, 1.318f - 0.011f * float(i), 0.183f}, {0.016f, 0.003f, 0.003f}, CHEST, DARK);
        for (const float s : {1.0f, -1.0f}) block({0.062f * s, 1.215f, 0.132f}, {0.005f, 0.034f, 0.005f}, CHEST, s > 0 ? TANGERINE : DARK, WEB);
        // The backpack and its beacon.
        block({0, 1.275f, -0.198f}, {0.124f, 0.188f, 0.066f}, CHEST, CREAM, HARD, 0.22f);
        block({0, 1.285f, -0.262f}, {0.098f, 0.150f, 0.006f}, CHEST, {200, 194, 182, 255}, HARD, 0.18f);
        for (const float s : {1.0f, -1.0f}) {
            for (const float y : {1.125f, 1.425f}) block({0.075f * s, y, -0.262f}, {0.010f, 0.022f, 0.009f}, CHEST, TANGERINE);
            block({0.124f * s, 1.23f, -0.200f}, {0.005f, 0.080f, 0.012f}, CHEST, TANGERINE);
        }
        for (int i = 0; i < 4; ++i) block({0.035f, 1.155f + 0.011f * float(i), -0.268f}, {0.028f, 0.003f, 0.003f}, CHEST, DARK);
        can({0, 1.455f, -0.195f}, 0.024f, 0.030f, DARK, HARD, CHEST);
        can({0, 1.480f, -0.195f}, 0.0185f, 0.058f, CYAN, LIGHT, CHEST);
        // The back of the helmet, with a speaker over each ear.
        surface(20, 40, [](float u, float v) {
            const float a = 0.10f + 1.42f * u, b = 2 * PI * v;
            return Vector3{0, 1.705f, 0.005f} + Vector3{std::sin(a) * std::cos(b) * 0.188f, std::sin(a) * std::sin(b) * 0.192f, -std::cos(a) * 0.188f};
        }, [](float) { return Vector3{0, 1.705f, 0.005f}; }, [](float u, float v, Vector3 p) { (void)u; (void)v; return Look{std::fabs(p.x) < 0.030f ? TANGERINE : CREAM, HARD}; }, all(HEAD));
        for (const float s : {1.0f, -1.0f}) for (const auto& [y, z, r] : {std::tuple{1.755f, -0.015f, 0.032f}, {1.655f, 0.020f, 0.025f}}) {
            ball({0.186f * s, y, z}, {0.017f, r, r}, 0.6f, HEAD, CREAM, HARD, 18, 10);
            ball({0.202f * s, y, z}, {0.006f, r * 0.66f, r * 0.66f}, 1, HEAD, TANGERINE, HARD, 16, 8);
            ball({0.206f * s, y, z}, {0.005f, r * 0.40f, r * 0.40f}, 1, HEAD, {255, 246, 220, 255}, LIGHT, 12, 6);
        }
        // Jars of rock at the right hip, and a tablet on the thigh.
        for (int i = 0; i < 2; ++i) {
            const Vector3 at{-0.188f - 0.012f * float(i), 0.865f, 0.072f - 0.072f * float(i)};
            can(at, 0.032f, 0.135f, {118, 100, 82, 255}, JAR, PELVIS);
            for (const float y : {0.872f, 0.985f}) band(y, 0.031f, 0.031f, 0.015f, 0.004f, y > 0.9f ? DARK : CREAM, HARD, all(PELVIS), at.x, at.z);
        }
        block({-0.196f, 0.700f, 0.012f}, {0.012f, 0.085f, 0.055f}, THIGH_R, TANGERINE, HARD, 0.2f);
        block({-0.205f, 0.700f, 0.012f}, {0.007f, 0.070f, 0.042f}, THIGH_R, {34, 40, 46, 255}, EYE, 0.2f);
        band(0.715f, 0.086f, 0.094f, 0.013f, 0.006f, DARK, WEB, all(THIGH_R), -0.10f, 0.002f);
    }
};

// Builds the Reapers' ground forces from the same armour, sinew and horns as their ships: the Sentinel, a gun that has dug itself in, the
// Stalker, a low and fast tank with one long lance, and the Behemoth, a heavy tank with four tracks and two cannons. Each has a hull, a
// turret that turns on it, and a weapon that goes up and down on the turret. +Z is forward and +Y up. The hull stands on y = 0, the turret
// turns around its own y axis, and the weapon around its x axis.
#pragma once
#include "bio_builder.h"

class GroundBuilder : BioBuilder {
public:
    enum Part { HULL, TURRET, WEAPON, PARTS };

    Mesh build(int kind, int part) { // Still has to be uploaded.
        if (kind == 0) { part == HULL ? nest() : part == TURRET ? nestTurret() : jaws(); }
        else if (kind == 1) { part == HULL ? stalker() : part == TURRET ? stalkerTurret() : lance(); }
        else { part == HULL ? behemoth() : part == TURRET ? behemothTurret() : cannons(); }
        return arrays();
    }

private:
    // -- Shapes
    enum Axis { X, Y, Z };
    static Vector3 turn(Axis axis, float a, float r, float along) {
        const float c = std::cos(a) * r, s = std::sin(a) * r;
        return axis == X ? Vector3{along, s, c} : axis == Y ? Vector3{c, along, s} : Vector3{c, s, along};
    }
    // Turned around an axis, from {radius, distance along it}. `sides` makes it many-sided, and 0 round.
    void turned(Vector3 at, Axis axis, const std::vector<Vector2>& profile, int around, int sides, int material, float uScale, float vScale) {
        float low = 1e9f, high = -1e9f;
        for (const Vector2 p : profile) { low = std::min(low, p.y); high = std::max(high, p.y); }
        surface(int(profile.size() - 1) * 2, around, sides, material, [=](float u, float v) {
            const float x = u * float(profile.size() - 1);
            const size_t i = std::min(size_t(x), profile.size() - 2);
            const Vector2 p = Vector2Lerp(profile[i], profile[i + 1], x - float(i));
            const float flat = sides ? std::cos(PI / float(sides)) / std::cos((v - (std::floor(v * float(sides)) + 0.5f) / float(sides)) * 2 * PI) : 1;
            return add(at, turn(axis, v * 2 * PI, p.x * flat + 0.001f, p.y));
        }, [=](float) { return add(at, turn(axis, 0, 0, (low + high) / 2)); }, uScale, vScale);
    }
    // A chain around wheels, standing on the ground. `at` is below its middle.
    void track(Vector3 at, float half, float radius, float wide) {
        const float straight = half - radius, length = 4 * straight + 2 * PI * radius;
        const Vector3 middle = add(at, {0, radius, 0});
        const auto loop = [=](float u, float grow) {
            float d = (u - std::floor(u)) * length;
            const float r = radius + grow;
            if (d < 2 * straight) return Vector3{0, -r, -straight + d};
            d -= 2 * straight;
            if (d < PI * radius) { const float a = d / radius; return Vector3{0, -std::cos(a) * r, straight + std::sin(a) * r}; }
            d -= PI * radius;
            if (d < 2 * straight) return Vector3{0, r, straight - d};
            d -= 2 * straight;
            const float a = d / radius;
            return Vector3{0, std::cos(a) * r, -straight - std::sin(a) * r};
        };
        surface(96, 10, 0, TRACK, [=](float u, float v) { // Wrapped over its edges.
            const float x = (v - 0.5f) * 2.0f, edge = smooth(0.80f, 1.0f, std::fabs(x));
            return add(middle, add(loop(u, 0.25f - 0.9f * edge), {x * wide, 0, 0}));
        }, [=](float) { return middle; }, length, 1);
        for (const float s : {-1.0f, 1.0f}) {
            const int wheels = std::max(int(2 * straight / (radius * 1.25f)), 2);
            for (int i = 0; i <= wheels; ++i) {
                const bool end = i == 0 || i == wheels;
                const float z = -straight + 2 * straight * float(i) / float(wheels), r = radius * (end ? 0.84f : 0.62f), y = end ? 0 : -radius * 0.26f;
                turned(add(middle, {s * wide * 0.70f, y, z}), X, {{r, -s * 0.8f}, {r, s * 0.55f}, {r * 0.82f, s * 0.75f}, {r * 0.60f, s * 0.35f}, {r * 0.30f, s * 0.45f}, {r * 0.24f, s * 0.95f}, {0, s * 1.0f}}, 24, 0, STEEL, 1, 1);
            }
        }
        surface(4, 4, 0, STEEL, [=](float u, float v) { return add(middle, {0, (v - 0.5f) * radius * 1.3f, (u - 0.5f) * 2 * straight}); }, [=](float) { return add(middle, {-1, 0, 0}); }, 0, 0); // A dark web between the wheels.
    }
    // A curved plate like the shell of a beetle, pointed at the front.
    void shell(Vector3 at, Vector3 size, float yaw, float pitch, float reach = 1.2f) {
        surface(26, 12, 4, ARMOUR, [=](float u, float v) {
            const float a = (v - 0.5f) * PI * reach, z = 1 - 2 * u, wide = std::sqrt(std::max(1 - z * z, 0.0f)) * (0.72f - 0.28f * z) + 0.01f;
            const Vector3 p{std::sin(a) * wide * size.x, (std::cos(a) * 0.85f + 0.15f) * wide * size.y + 0.6f * u, z * size.z};
            return add(at, Vector3RotateByAxisAngle(Vector3RotateByAxisAngle(p, {1, 0, 0}, pitch), {0, 1, 0}, yaw));
        }, [=](float) { return add(at, {0, -size.y, 0}); }, 1.6f, 1.3f);
    }
    struct Section { float z, low, wideLow, middle, wide, top, wideTop; };
    void body(const std::vector<Section>& s) { // An armoured hull with eight edges.
        const auto at = [=](float u) {
            const float x = u * float(s.size() - 1);
            const size_t i = std::min(size_t(x), s.size() - 2);
            const float t = x - float(i);
            const Section &a = s[i], &b = s[i + 1];
            const auto mix = [t](float p, float q) { return Lerp(p, q, t); };
            return Section{mix(a.z, b.z), mix(a.low, b.low), mix(a.wideLow, b.wideLow), mix(a.middle, b.middle), mix(a.wide, b.wide), mix(a.top, b.top), mix(a.wideTop, b.wideTop)};
        };
        surface(int(s.size() - 1) * 5, 32, 8, ARMOUR, [=](float u, float v) {
            const Section c = at(u);
            const Vector2 p = outline({{0, c.top}, {c.wideTop, c.top - 0.2f}, {c.wide, c.middle}, {c.wideLow, c.low + 0.2f}, {0, c.low}, {-c.wideLow, c.low + 0.2f}, {-c.wide, c.middle}, {-c.wideTop, c.top - 0.2f}}, v);
            return Vector3{p.x, p.y, c.z};
        }, [=](float u) { const Section c = at(u); return Vector3{0, c.middle, c.z * 0.9f}; }, 3, 3);
    }
    // Glowing cracks in the armour: a strip with a curved, jagged course.
    void fissure(std::vector<Vector3> path, float wide, bool lies = true) {
        if (lies) { // Right on top of the armour that is already there.
            std::vector<Vector3> fine;
            for (int i = 0; i <= 12; ++i) fine.push_back(along(path, float(i) / 12));
            for (Vector3& p : fine) {
                float top = -1e9f;
                for (const Vertex& v : vertices) if (v.material == ARMOUR && v.p.y > top && std::hypot(v.p.x - p.x * side, v.p.z - p.z) < 1.1f) top = v.p.y;
                if (top > -1e8f) p.y = top + 0.05f;
            }
            path = fine;
        }
        surface(36, 4, 0, FISSURE, [=](float u, float v) {
            const Cross c = cross(path, u);
            const float fork = std::sin(u * 13 + wide * 3) * std::sin(u * 7 + 1) * 0.35f, thin = std::sin(PI * std::clamp(u, 0.02f, 0.98f)) * (0.55f + 0.45f * std::sin(u * 21 + wide));
            return place(c, {((v - 0.5f) * 0.75f * thin + fork) * wide, 0.14f * std::sin(PI * v)});
        }, [=](float u) { return add(along(path, u), {0, -2, 0}); }, 4, 0);
    }
    void ring(float radius, float high, int slits) { // What a turret turns on: two rings with a glowing gap between them.
        turned({0, 0, 0}, Y, {{radius * 1.10f, -high}, {radius * 1.10f, -high * 0.45f}, {radius * 0.96f, -high * 0.35f}}, 48, 16, ARMOUR, 0.4f, 5);
        turned({0, 0, 0}, Y, {{radius * 0.98f, -high * 0.5f}, {radius * 0.98f, high * 0.15f}}, 48, 0, FISSURE, 1, float(slits) / 4);
        turned({0, 0, 0}, Y, {{radius * 0.97f, 0}, {radius * 1.04f, high * 0.10f}, {radius * 1.00f, high * 0.55f}, {radius * 0.70f, high * 0.85f}, {0, high * 0.9f}}, 48, 16, ARMOUR, 1.0f, 5);
    }
    void crest(Vector3 at, float length, int count, float spread, float lift) { // Horns fanned out behind a turret.
        for (int i = 0; i < count; ++i) {
            const float t = count > 1 ? float(i) / float(count - 1) : 0, l = length * (1 - 0.40f * t);
            const Vector3 root = add(at, {1.0f + spread * 0.30f * t, -1.6f * t, 1.2f * t}), out = Vector3Normalize({0.12f + 0.75f * t, lift * (1 - 0.70f * t), -0.9f});
            for (const float s : {1.0f, -1.0f}) {
                side = s;
                horn({root, add(root, add(mul(out, l * 0.35f), {0.4f, 0.5f, 0})), add(root, add(mul(out, l * 0.70f), {0.5f + t, 0.9f, 0})), add(root, add(mul(out, l), {0.2f + t * 1.4f, 2.2f * lift, 0}))}, 1.15f, 1.5f);
            }
        }
        side = 1;
    }
    void exhaust(Vector3 at, float radius) { // Pairs of glowing holes.
        for (const float s : {1.0f, -1.0f}) {
            side = s;
            turned(at, Z, {{radius * 0.9f, 3}, {radius * 1.25f, 1.2f}, {radius * 1.15f, -1.6f}, {radius * 0.85f, -1.9f}}, 24, 8, ARMOUR, 0.8f, 1.2f);
            surface(8, 20, 0, ENGINE, [=](float u, float v) { const float a = v * 2 * PI, r = radius * 0.9f * (1 - u) + 0.02f; return add(at, {std::cos(a) * r, std::sin(a) * r, -1.5f + 2 * std::sqrt(u)}); }, [=](float) { return add(at, {0, 0, 9}); }, 1, 1);
        }
        side = 1;
    }
    void barrel(float x, float from, float to, float thick) { // A cannon with bands, vents and a glowing bore.
        turned({x, 0, 0}, Z, {{thick * 1.35f, from}, {thick * 1.40f, from + 2}, {thick * 1.30f, from + 7}, {thick, from + 8}}, 32, 8, ARMOUR, 1.2f, 2);
        turned({x, 0, 0}, Z, {{thick * 0.80f, from + 6}, {thick * 0.80f, to - 4}}, 32, 0, SINEW, 3, 2);
        const float length = (to - from - 12) / 3;
        for (int i = 0; i < 3; ++i) {
            const float z = from + 8.4f + length * float(i);
            turned({x, 0, 0}, Z, {{thick * 0.85f, z}, {thick * 1.02f, z + 0.3f}, {thick * 0.98f, z + length * 0.72f}, {thick * 0.80f, z + length * 0.80f}}, 32, 8, ARMOUR, 0.9f, 2);
            turned({x, 0, 0}, Z, {{thick * 0.90f, z + length * 0.80f}, {thick * 0.90f, z + length * 0.97f}}, 32, 0, FISSURE, 1, 2);
        }
        turned({x, 0, 0}, Z, {{thick * 0.9f, to - 4.4f}, {thick * 1.32f, to - 3.6f}, {thick * 1.36f, to - 0.8f}, {thick * 1.05f, to}, {thick * 0.78f, to}}, 32, 8, ARMOUR, 0.8f, 2);
        surface(10, 24, 0, ENGINE, [=](float u, float v) { const float a = v * 2 * PI, r = thick * 0.80f * (1 - u) + 0.02f; return Vector3{x + std::cos(a) * r, std::sin(a) * r, to - 0.1f - 3.0f * std::sqrt(u)}; }, [=](float) { return Vector3{x, 0, to - 12}; }, 1, 1);
    }

    // -- Sentinel: a nest with claws in the ground
    void nest() {
        turned({0, 0, 0}, Y, {{16.5f, -3}, {16.0f, 1.2f}, {14.2f, 2.4f}, {13.6f, 2.6f}}, 64, 16, ARMOUR, 1.4f, 7);
        turned({0, 0, 0}, Y, {{13.3f, 2.2f}, {13.0f, 3.9f}}, 64, 0, FISSURE, 1, 10);
        turned({0, 0, 0}, Y, {{13.9f, 3.7f}, {13.6f, 4.8f}, {11.2f, 5.8f}, {10.6f, 7.6f}, {9.6f, 8.6f}, {0, 8.8f}}, 64, 16, ARMOUR, 1.8f, 6);
        for (int i = 0; i < 4; ++i) { // The claws, with a shield over each.
            const float a = PI / 4 + float(i) * PI / 2;
            const Vector3 out{std::sin(a), 0, std::cos(a)};
            const auto on = [&](float r, float y, float shift) { return add(add(mul(out, r), {0, y, 0}), mul({out.z, 0, -out.x}, shift)); };
            bundle({on(7, 4, 0), on(12, 6.5f, 0), on(17, 6, 0), on(21, 1.5f, 0)}, 0, 1, 8, 0.5f, [](float t) { return 2.2f - 0.7f * t; }, 0.6f);
            for (const float s : {-1.0f, 0.0f, 1.0f}) horn({on(16, 6.5f, s * 2), on(20, 5.5f, s * 4), on(23.5f, 1.5f, s * 5.5f), on(24.5f, -3.5f, s * 6)}, 1.5f, 1.7f);
            shell(on(17.0f, 4.2f, 0), {5.2f, 5.0f, 7.0f}, a, 0.42f, 1.25f);
            shell(on(13.0f, 5.6f, 0), {4.4f, 4.0f, 6.0f}, a, 0.20f, 1.25f);
            fissure({on(12, 9.6f, 0), on(15, 9.8f, 0.5f), on(18, 9.2f, 0)}, 1.2f);
        }
        for (int i = 0; i < 12; ++i) { // Spikes between them.
            const float a = float(i) * PI / 6 + 0.26f;
            if (std::fabs(std::sin(2 * a)) > 0.9f) continue;
            const Vector3 out{std::sin(a), 0, std::cos(a)};
            horn({mul(out, 14), add(mul(out, 18), {0, 2.5f, 0}), add(mul(out, 21), {0, 6.5f, 0})}, 1.1f, 1.3f);
        }
    }
    void nestTurret() {
        ring(9.4f, 2.4f, 40);
        fit({0.95f, 0.95f, 0.85f}, {0, 7.5f, -3});
        head();
        fit();
        crest({1.4f, 13, -8}, 19, 5, 4, 0.75f);
        for (const float s : {1.0f, -1.0f}) { // Arms that hold the weapon.
            side = s;
            shell({8.8f, 8.0f, 0}, {3.0f, 5.8f, 9.0f}, 0.06f, 0, 1.5f);
            shell({9.2f, 4.4f, -3}, {3.2f, 4.2f, 8.0f}, 0.10f, 0.15f, 1.5f);
            bundle({{5.5f, 1.5f, -2}, {8.5f, 4, 0}, {8.6f, 8, 3}}, 0, 1, 8, 0.5f, [](float) { return 2.2f; }, 0.6f);
            turned({9.0f, 9.0f, 4}, X, {{3.6f, -2.0f}, {3.8f, 1.6f}, {3.0f, 2.7f}, {2.2f, 2.8f}}, 32, 12, ARMOUR, 0.8f, 2);
            turned({9.0f, 9.0f, 4}, X, {{2.3f, 2.4f}, {1.7f, 2.9f}, {0, 3.1f}}, 32, 0, FISSURE, 1, 2);
        }
        side = 1;
        exhaust({3.2f, 5.5f, -15}, 1.9f);
    }
    void jaws() { // Two long jaws, with the plasma between their tips.
        for (const float up : {1.0f, -1.0f}) {
            blade({{0, 1.5f * up, -5}, {0, 4.6f * up, 3}, {0, 6.2f * up, 12}, {0, 5.4f * up, 21}, {0, 2.2f * up, 30}}, 3.1f);
            for (const float s : {1.0f, -1.0f}) { side = s; fissure({{1.9f, 4.3f * up, 4}, {2.0f, 5.6f * up, 10}, {1.4f, 5.4f * up, 17}}, 0.9f, false); }
            side = 1;
        }
        turned({0, 0, 0}, X, {{0, -8.5f}, {2.4f, -8.5f}, {2.4f, 8.5f}, {0, 8.5f}}, 24, 8, STEEL, 1, 1);
        turned({0, 0, 0}, Z, {{3.4f, -7}, {3.8f, -4}, {3.4f, 3}, {2.2f, 5}}, 32, 8, ARMOUR, 1.4f, 2);
        surface(8, 20, 0, ENGINE, [](float u, float v) { const float a = v * 2 * PI, r = 2.2f * (1 - u) + 0.02f; return Vector3{std::cos(a) * r, std::sin(a) * r, 5.1f - 2 * std::sqrt(u)}; }, [](float) { return Vector3{0, 0, -6}; }, 1, 1);
    }

    // -- Stalker: low, long and fast
    void stalker() {
        body({{-15, 2.6f, 2.2f, 4.0f, 4.5f, 5.4f, 3.0f}, {-11, 1.8f, 4.4f, 4.2f, 7.0f, 7.0f, 4.6f}, {2, 1.7f, 4.8f, 4.4f, 7.4f, 7.6f, 5.2f}, {10, 2.0f, 3.8f, 3.8f, 6.2f, 6.2f, 3.6f}, {17, 2.6f, 1.2f, 3.2f, 2.0f, 3.9f, 0.8f}});
        for (const float s : {1.0f, -1.0f}) {
            side = s;
            track({10.2f, 0, -1}, 13.5f, 2.9f, 2.5f);
            blade({{9.0f, 5.5f, -15}, {11.6f, 7.4f, -5}, {12.4f, 7.2f, 7}, {11.0f, 5.4f, 18}, {8.0f, 3.2f, 29}}, 4.1f);
            shell({11.6f, 5.4f, -8}, {4.0f, 3.6f, 9.0f}, 0.05f, -0.04f);
            shell({11.9f, 5.6f, 3}, {4.0f, 3.4f, 9.5f}, -0.04f, 0.03f);
            fissure({{13.2f, 8.4f, -14}, {13.6f, 8.9f, -8}, {13.4f, 8.8f, -2}}, 1.2f);
            fissure({{4.0f, 7.4f, 6}, {3.2f, 6.8f, 9}, {1.6f, 5.6f, 13}}, 1.0f); // The V on its nose.
            for (int i = 0; i < 3; ++i) { const float k = float(i); horn({{10.5f + k, 6.5f - k, -13 + k}, {12.5f + k * 1.4f, 8.5f - k * 1.2f, -18}, {13.5f + k * 1.8f, 10.5f - k * 2.4f, -25 + k * 2}}, 1.2f, 1.3f); }
            bundle({{5.5f, 3.6f, -8}, {8.0f, 4.6f, -8}, {10.0f, 5.0f, -7}}, 0, 1, 7, 0.4f, [](float) { return 1.5f; }, 0.5f);
            bundle({{5.5f, 3.6f, 6}, {8.0f, 4.4f, 6}, {10.0f, 4.8f, 5}}, 0, 1, 7, 0.4f, [](float) { return 1.4f; }, 0.5f);
        }
        side = 1;
        exhaust({2.6f, 4.4f, -14}, 1.3f);
    }
    void stalkerTurret() {
        ring(5.8f, 1.5f, 28);
        fit({0.62f, 0.56f, 0.72f}, {0, 3.4f, -1});
        head();
        fit();
        crest({0.9f, 6.2f, -6}, 15, 5, 3, 0.50f);
        for (const float s : {1.0f, -1.0f}) { side = s; shell({4.4f, 2.6f, -2}, {2.4f, 2.6f, 8.0f}, 0.10f, 0.05f, 1.4f); }
        side = 1;
    }
    void lance() {
        bundle({{0, 0, -3}, {0, 0.1f, 8}, {0, 0, 22}}, 0, 1, 6, 1.2f, [](float t) { return 1.0f - 0.45f * t; }, 0.35f);
        turned({0, 0, 0}, Z, {{1.9f, -3.5f}, {2.1f, -1}, {1.8f, 4}, {1.1f, 6.5f}}, 24, 6, ARMOUR, 1.1f, 1);
        for (int i = 0; i < 4; ++i) { const float z = 6.5f + 4.6f * float(i); turned({0, 0, 0}, Z, {{0.9f, z}, {1.3f - 0.10f * float(i), z + 0.3f}, {1.1f - 0.10f * float(i), z + 3.2f}, {0.7f, z + 3.8f}}, 24, 6, ARMOUR, 0.6f, 1); }
        for (const float a : {0.0f, 1.0f, 2.0f}) { // Three prongs around the tip.
            const float c = std::cos(a * 2 * PI / 3 + PI / 2), s = std::sin(a * 2 * PI / 3 + PI / 2);
            horn({{c * 0.8f, s * 0.8f, 23}, {c * 1.5f, s * 1.5f, 26}, {c * 1.0f, s * 1.0f, 30}, {c * 0.2f, s * 0.2f, 33}}, 0.5f, 0.6f);
        }
        surface(16, 12, 0, ENGINE, [](float u, float v) { const float a = v * 2 * PI, r = 0.62f * std::sqrt(std::max(1 - u, 0.0f)) + 0.01f; return Vector3{std::cos(a) * r, std::sin(a) * r, 23 + 8 * u}; }, [](float u) { return Vector3{0, 0, 22 + 8 * u}; }, 1, 1);
    }

    // -- Behemoth: wide and heavy
    void behemoth() {
        body({{-20, 4.5f, 4.0f, 7.0f, 7.0f, 9.0f, 5.0f}, {-15, 3.0f, 7.0f, 7.0f, 10.5f, 11.4f, 7.5f}, {0, 2.8f, 7.5f, 7.0f, 11.5f, 12.2f, 9.0f}, {12, 3.0f, 6.5f, 6.5f, 10.0f, 10.6f, 6.5f}, {21, 4.2f, 2.2f, 5.6f, 3.6f, 6.8f, 1.6f}});
        for (const float s : {1.0f, -1.0f}) {
            side = s;
            for (const float z : {12.5f, -12.5f}) {
                track({16.0f, 0, z}, 10.5f, 4.2f, 3.9f);
                shell({17.2f, 7.6f, z - 1.5f}, {6.4f, 6.0f, 12.0f}, z > 0 ? -0.03f : 0.05f, z > 0 ? 0.08f : -0.10f, 1.25f);
                shell({18.4f, 6.2f, z + 4}, {5.4f, 5.4f, 9.0f}, -0.05f, 0.16f, 1.2f);
                shell({14.6f, 9.4f, z}, {5.0f, 4.0f, 9.5f}, 0, 0, 1.2f);
                bundle({{8, 6, z}, {12, 8, z}, {16, 8, z}}, 0, 1, 9, 0.4f, [](float) { return 2.6f; }, 0.8f);
                fissure({{19.0f, 13.6f, z - 8}, {18.4f, 14.4f, z - 2}, {18.8f, 13.9f, z + 4}}, 1.5f);
                for (int i = 0; i < 2; ++i) { const float k = float(i); horn({{21.0f, 7.5f - 2 * k, z - 4 + 5 * k}, {24.0f, 8.0f - 2 * k, z - 7 + 5 * k}, {26.0f, 10.5f - 3 * k, z - 13 + 5 * k}}, 1.3f, 1.5f); }
            }
            blade({{9.0f, 9.5f, 6}, {12.5f, 10.5f, 16}, {12.0f, 9.0f, 26}, {8.0f, 6.0f, 35}, {3.5f, 3.6f, 41}}, 4.6f); // The tusks.
            for (int i = 0; i < 4; ++i) { const float k = float(i); fissure({{2.5f + 2.6f * k, 11.6f, -18}, {3.5f + 2.4f * k, 12.4f, -14 + k}, {2.8f + 2.5f * k, 12.6f, -9}}, 1.3f); }
            for (int i = 0; i < 4; ++i) { const float k = float(i); horn({{4.0f + 3.4f * k, 10.5f - 0.6f * k, -17 + k}, {5.0f + 4.4f * k, 13.5f - k, -23 + k}, {5.5f + 5.2f * k, 18.0f - 2.6f * k, -31 + 2 * k}}, 1.6f, 1.9f); }
        }
        side = 1;
        exhaust({4.0f, 7.4f, -19}, 2.2f);
    }
    void behemothTurret() {
        ring(11.5f, 2.8f, 56);
        fit({1.18f, 1.02f, 1.02f}, {0, 6.4f, -3});
        head();
        fit();
        crest({1.8f, 12, -11}, 21, 6, 6, 0.55f);
        for (const float s : {1.0f, -1.0f}) {
            side = s;
            shell({9.6f, 4.6f, -2}, {4.4f, 5.0f, 12.0f}, 0.06f, 0.03f, 1.4f);
            shell({7.6f, 7.6f, -5}, {4.0f, 4.2f, 10.0f}, 0.10f, 0.10f, 1.3f);
            fissure({{10.6f, 9.6f, -9}, {10.2f, 9.9f, -3}, {9.4f, 9.4f, 4}}, 1.2f);
        }
        side = 1;
    }
    void cannons() {
        for (const float x : {7.2f, -7.2f}) barrel(x, -4, 30, 2.5f);
        turned({0, 0, 0}, X, {{0, -8}, {2.2f, -8}, {2.2f, 8}, {0, 8}}, 24, 8, STEEL, 1, 1);
    }
};

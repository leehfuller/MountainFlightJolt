// Builds the Reaper Leviathan, the hunter of the seas: two wave-piercing hulls that end in scythes, joined by an arched back with a
// head in the middle. It has a dorsal fin like a shark, fins to steer with below, gills that glow and two water engines.
// +Z is forward and +Y up. It floats with the middle of its hulls about 4 above the water line.
#pragma once
#include "bio_builder.h"

class LeviathanBuilder : BioBuilder {
public:
    // Where the hulls cut the water, and the openings of the engines (both mirrored in x).
    static constexpr Vector3 TIP{8.4f, -5.6f, 55}, NOZZLE{13.6f, 0.4f, -45.0f};

    Mesh build() { // Still has to be uploaded.
        fit({0.95f, 0.56f, 1.45f}, {0, 5.2f, -9});
        head(false);
        fit();
        eye();
        fin({0, 8.4f, 4}, {0, 15.5f, -6}, {0, 27.0f, -27}, {0, 7.2f, -19}, {0, 12.5f, -15}, 1.15f, 4);
        for (int i = 0; i < 3; ++i) { // Small ones behind it.
            const float z = -22 - 5.0f * float(i), y = 7.6f - 0.7f * float(i);
            horn({{0, y, z}, {0, y + 2.2f, z - 2}, {0, y + 3.4f, z - 6.5f}}, 0.5f, 1.2f);
        }
        for (const float s : {-1.0f, 1.0f}) {
            side = s;
            hull();
            gills(0.36f, 0.64f, -0.52f, 1);   // Outside,
            gills(0.36f, 0.60f, -0.52f, -1);  // inside,
            gills(0.17f, 0.31f, 0.42f, 1);    // and a short row above.
            back();
            spines();
            steering();
            fit({1.50f, 1.50f, 1.15f}, {NOZZLE.x - 1.50f * BioBuilder::NOZZLE.x, NOZZLE.y - 1.50f * BioBuilder::NOZZLE.y, NOZZLE.z - 1.15f * BioBuilder::NOZZLE.z});
            engine();
            fit();
        }
        side = 1;
        return arrays();
    }

private:
    const std::vector<Vector3> keel{{13.4f, 0.4f, -32}, {16.4f, 0.8f, -20}, {18.6f, 0.6f, -4}, {18.5f, 0.1f, 10}, {16.6f, -0.9f, 26}, {13.0f, -2.9f, 41}, TIP};
    static float hullSize(float t) { return 6.3f * std::pow(1 - t, 0.58f) * (0.66f + 0.34f * smooth(0, 0.28f, t)) + 0.02f; }

    void hull() {
        const std::vector<Vector3> path = keel;
        bundle(path, 0.0f, 0.80f, 10, 0.5f, [](float t) { return hullSize(t) * 0.80f; }, 0.75f);
        // The bottom: a sharp keel that parts the water.
        surface(70, 16, 4, ARMOUR, [=](float u, float v) {
            const float size = hullSize(u);
            const Vector2 ring[5] = {{1.02f, -0.30f}, {0.80f, -0.82f}, {0, -1.42f}, {-0.80f, -0.82f}, {-1.02f, -0.30f}};
            const float x = std::min(v * 4, 3.9999f);
            return place(cross(path, u), Vector2Scale(Vector2Lerp(ring[int(x)], ring[int(x) + 1], x - std::floor(x)), size));
        }, [=](float u) { return along(path, u); }, 7, 1.6f);
        // The scythe in front is solid.
        surface(50, 12, 4, ARMOUR, [=](float u, float v) {
            const float t = 0.62f + 0.38f * u, size = hullSize(t) * smooth(-0.15f, 0.10f, u);
            return place(cross(path, t), Vector2Scale(outline({{1.10f, -0.1f}, {0.05f, 0.95f}, {-1.12f, -0.1f}, {0, -1.40f}}, v), size));
        }, [=](float u) { return along(path, 0.62f + 0.38f * u); }, 3.0f, 1.0f);
        // Plates over the top. Each is tucked under the one in front of it, with barbs at its back.
        struct Plate { float front, back; };
        int i = 0;
        for (const Plate p : {Plate{0.86f, 0.62f}, {0.74f, 0.50f}, {0.60f, 0.37f}, {0.47f, 0.24f}, {0.33f, 0.11f}, {0.20f, 0.0f}}) {
            const float barb = 0.05f + 0.02f * float(i++ % 2);
            surface(26, 18, 6, ARMOUR, [=](float u, float v) {
                const float back = p.back - barb * (v < 0.17f ? 1 - v * 6 : v > 0.83f ? 1 - (1 - v) * 6 : v > 0.4f && v < 0.6f ? 0.8f * (1 - std::fabs(v - 0.5f) / 0.1f) : 0.0f);
                const float t = std::clamp(p.front + (back - p.front) * u, 0.0f, 1.0f), size = hullSize(t) * (0.98f + 0.22f * u * u) * smooth(-0.35f, 0.25f, u);
                const Vector2 ring[7] = {{1.16f, 0.02f}, {1.0f, 0.50f}, {0.55f, 0.90f}, {0, 1.06f}, {-0.55f, 0.90f}, {-1.0f, 0.50f}, {-1.16f, 0.02f}};
                const float x = std::min(v * 6, 5.9999f);
                return place(cross(path, t), Vector2Scale(Vector2Lerp(ring[int(x)], ring[int(x) + 1], x - std::floor(x)), size));
            }, [=](float u) { return along(path, std::clamp(p.front + (p.back - p.front) * u, 0.0f, 1.0f)); }, 1.6f, 1.6f);
        }
    }
    // A long opening in the flank, `f` is 1 outside and -1 inside. Light comes out between its ribs.
    void gills(float from, float to, float angle, float f) {
        const std::vector<Vector3> path = keel;
        const auto skin = [=](float t, float a, float lift) { return place(cross(path, t), Vector2Scale({f * std::cos(a), std::sin(a)}, hullSize(t) * lift)); };
        const auto open = [](float u) { return 0.42f * std::pow(std::sin(PI * std::clamp(u, 0.001f, 0.999f)), 0.6f); };
        const auto middle = [=](float u) { return along(path, from + (to - from) * u); };
        surface(40, 8, 0, GILL, [=](float u, float v) { return skin(from + (to - from) * u, angle + (v * 2 - 1) * open(u), 1.07f); }, middle, 1, 1);
        for (int i = 1; i < 12; ++i) { // Ribs lean back.
            const float u = float(i) / 12, t = from + (to - from) * u, lean = (to - from) * 0.07f, w = open(u) * 1.05f;
            horn({skin(t + lean, angle + w, 1.10f), skin(t, angle, 1.17f), skin(t - lean * 1.6f, angle - w, 1.08f)}, 0.42f, 0.30f);
        }
        for (const float lid : {-1.0f, 1.0f}) // A lip above and below.
            surface(40, 6, 3, ARMOUR, [=](float u, float v) {
                const float x = v * 3, wide = x < 1 ? 0.86f : x < 2 ? 0.86f + 0.36f * (x - 1) : 1.22f + 0.5f * (x - 2), lift = x < 1 ? 1.02f + 0.17f * x : x < 2 ? 1.19f : 1.19f - 0.22f * (x - 2);
                const float s = u * 1.2f - 0.1f;
                return skin(std::clamp(from + (to - from) * s, 0.0f, 1.0f), angle + lid * (open(s) * wide + 0.05f * (x / 3)), lift);
            }, middle, 2.4f, 0.4f);
    }
    // The arch between the head and a hull: sinew with shells of armour on it.
    void back() {
        const std::vector<Vector3> front{{1.5f, 5.4f, 1}, {7.5f, 6.2f, -1.5f}, {13.5f, 4.8f, -3.5f}, {18.2f, 1.2f, -4}}, rear{{1.5f, 5.0f, -13}, {7.0f, 5.4f, -15}, {12.5f, 4.0f, -18}, {16.4f, 1.2f, -20}};
        bundle(front, 0, 1, 11, 0.4f, [](float t) { return 3.2f - 0.4f * t; }, 0.7f);
        bundle(rear, 0, 1, 10, 0.4f, [](float t) { return 2.9f - 0.3f * t; }, 0.65f);
        bundle({{3, 4.8f, 6}, {9, 5.0f, 7.5f}, {15, 2.2f, 9}, {18, 0.6f, 10}}, 0, 1, 9, 0.6f, [](float t) { return 1.9f - 0.2f * t; }, 0.5f);
        struct Shell { Vector3 at; float wide, high, deep, turn, tilt; };
        for (const Shell c : {Shell{{6.0f, 6.6f, -3}, 4.6f, 3.2f, 10.5f, 0.50f, -0.10f}, {{10.6f, 5.8f, -5.5f}, 4.4f, 3.2f, 10.0f, 0.42f, -0.34f}, {{14.8f, 4.0f, -7.5f}, 4.2f, 3.2f, 9.5f, 0.25f, -0.62f},
                              {{6.4f, 5.6f, -16}, 4.0f, 2.8f, 8.0f, 0.35f, -0.12f}, {{11.4f, 4.6f, -19}, 4.0f, 2.8f, 8.5f, 0.25f, -0.42f}})
            surface(26, 12, 4, ARMOUR, [=](float u, float v) { // Shaped like a shield, coming to a point behind.
                const float a = (v - 0.5f) * PI * 1.12f, z = 1 - 2 * u, wide = std::sqrt(std::max(1 - z * z, 0.0f)) * (0.72f + 0.28f * z) + 0.01f;
                const Vector3 p{std::sin(a) * wide * c.wide, (std::cos(a) * 0.85f + 0.15f) * wide * c.high + 0.7f * u, z * c.deep - 2.4f * u * u};
                return add(c.at, Vector3RotateByAxisAngle(Vector3RotateByAxisAngle(p, {0, 1, 0}, c.turn), {0, 0, 1}, c.tilt));
            }, [=](float) { return add(c.at, {0, -2.5f, 0}); }, 1.6f, 1.2f);
    }
    void spines() {
        for (int i = 0; i < 5; ++i) { // A fan over each engine that sweeps up, out and back.
            const float k = float(i), length = 15.5f - 1.3f * k;
            const Vector3 root{16.4f + 0.9f * k, 4.6f - 0.95f * k, -13.0f - 1.6f * k}, out = Vector3Normalize({0.34f + 0.20f * k, 0.86f - 0.20f * k, -0.3f});
            horn({root, add(root, mul(out, length * 0.30f)), add(root, add(mul(out, length * 0.48f), {0, 0.2f, -length * 0.32f})), add(root, add(mul(out, length * 0.56f), {0, 0.8f, -length * 0.82f}))}, 1.0f, 1.5f);
        }
        for (int i = 0; i < 3; ++i) { // Smaller ones in front, on the shoulder.
            const Cross c = cross(keel, 0.56f - 0.07f * float(i));
            const Vector3 root = place(c, {0.1f, 4.6f});
            const float length = 7.5f - 1.2f * float(i);
            horn({root, add(root, {0.5f, length * 0.36f, -length * 0.25f}), add(root, {0.9f, length * 0.58f, -length * 0.95f})}, 0.6f, 1.1f);
        }
    }
    void steering() { // Below the water. The points reach forward, like the claws of the other Reapers.
        fin({16.8f, -5.2f, 28}, {17.2f, -9, 31}, {17.4f, -17.5f, 34}, {16.8f, -5.6f, 18}, {17.2f, -11, 21}, 0.75f, 0);
        fin({17.8f, -5.6f, 18}, {18.2f, -9, 21}, {18.4f, -15.5f, 24.5f}, {17.8f, -5.8f, 10}, {18.2f, -10, 13}, 0.65f, 0);
        fin({15.6f, -4.0f, -20}, {15.8f, -9, -18}, {16.0f, -18.0f, -14}, {14.8f, -3.6f, -32}, {15.4f, -11, -25}, 0.85f, 3);
    }
    void eye() { // A glowing slit that bends around the beak, under a heavy brow.
        const auto slit = [](float s, float high, float lift) { // s from -1 to 1 goes around, and high from 0 to 1 goes up.
            const float w = std::fabs(s), z = 16.1f - 7.4f * std::pow(w, 1.35f), open = std::sin(PI * std::clamp(0.5f + 0.5f * w * 0.96f, 0.0f, 1.0f));
            Vector3 p = headPoint(z, 0.262f - (0.02f + 0.075f * high) * open, lift);
            p.x = std::fabs(p.x) * (s < 0 ? -1.0f : 1.0f);
            return Vector3{p.x * 0.95f, p.y * 0.56f + 5.2f, p.z * 1.45f - 9 + lift * 0.8f};
        };
        const auto inside = [](float) { return Vector3{0, 5.2f, 2}; };
        surface(60, 6, 0, EYE, [=](float u, float v) { return slit(u * 2 - 1, 0.5f - 0.5f * std::cos(v * 2 * PI), 0.30f + 0.12f * std::sin(v * 2 * PI)); }, inside, 1, 1);
        for (const float lid : {0.0f, 1.0f})
            surface(60, 6, 3, ARMOUR, [=](float u, float v) {
                const float x = v * 3, out = x < 1 ? 0.05f : x < 2 ? 0.05f + 0.45f * (x - 1) : 0.5f + 0.9f * (x - 2), lift = x < 1 ? 0.1f + 0.75f * x : x < 2 ? 0.85f : 0.85f - 0.75f * (x - 2);
                return slit((u * 2 - 1) * 0.995f, lid > 0 ? 0.92f + out * 1.6f : 0.08f - out, lift);
            }, inside, 2, 0.4f);
    }
};

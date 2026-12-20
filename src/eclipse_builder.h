// Builds the Reaper Eclipse, a cruiser that stays in orbit: two great claws and a head with one eye, a long spine of armoured
// vertebrae, a ring of energy that turns around it without touching it, and three plasma engines. +Z is forward and +Y up.
#pragma once
#include "bio_builder.h"

class EclipseBuilder : BioBuilder {
public:
    static constexpr float RING_Z = -67, RING_RADIUS = 25.5f, TAIL = -87;
    static constexpr int SEGMENTS = 8;
    static constexpr Vector3 NOZZLES[3] = {{0, 5.4f, TAIL}, {5.5f, -3.6f, TAIL}, {-5.5f, -3.6f, TAIL}};
    static constexpr Vector3 EYE_AT{0, 4.5f, 32};

    Mesh build() { // Still has to be uploaded.
        fit({1.30f, 1.22f, 1.30f}, {0, 0.6f, 15});
        head();
        fit();
        for (const float s : {-1.0f, 1.0f}) {
            side = s;
            blade({{7.5f, -0.5f, 2}, {15.0f, -0.2f, 8}, {22.0f, -0.4f, 20}, {24.5f, -1.6f, 37}, {21.5f, -4.0f, 55}, {15.0f, -7.2f, 72}, {7.5f, -10.5f, 86}}, 6.6f);
            shoulder();
        }
        side = 1;
        spine();
        engines();
        turning = true;
        ring();
        turning = false;
        return arrays();
    }

private:
    static float thick(float z) { return 4.0f + 3.6f * smooth(-18, 4, z) + 3.0f * smooth(-52, -74, z); } // Of the spine.
    static Vector3 middle(float z) { return {0, 1.2f * smooth(-30, 10, z), z}; }

    void shoulder() {
        bundle({{2.5f, 0.5f, 10}, {8.0f, 1.0f, 5}, {13.0f, 0.5f, 5}, {17.5f, 0, 10}}, 0, 1, 11, 0.4f, [](float t) { return 4.2f - 0.6f * t; }, 0.9f);
        bundle({{2.5f, 0.4f, -8}, {7.5f, 0.8f, -5}, {12.0f, 0.4f, 0}, {15.5f, 0, 7}}, 0, 1, 10, 0.5f, [](float t) { return 3.5f - 0.5f * t; }, 0.8f);
        struct Shell { Vector3 at; float wide, high, deep, turn; };
        for (const Shell c : {Shell{{13.5f, 1.6f, 0}, 6.0f, 4.4f, 10.5f, 0.55f}, {{16.5f, 1.2f, 9}, 5.8f, 4.4f, 10.5f, 0.25f}, {{9.0f, 2.4f, 5}, 4.4f, 4.0f, 9.0f, 0.75f}, {{9.5f, 1.6f, -8}, 4.6f, 3.6f, 9.5f, 0.50f}})
            surface(26, 12, 4, ARMOUR, [=](float u, float v) {
                const float a = (v - 0.5f) * PI * 1.2f, z = 1 - 2 * u, wide = std::sqrt(std::max(1 - z * z, 0.0f)) * (0.72f + 0.28f * z) + 0.01f;
                const Vector3 p{std::sin(a) * wide * c.wide, (std::cos(a) * 0.85f + 0.15f) * wide * c.high + 0.8f * u, z * c.deep - 2.8f * u * u};
                return add(c.at, Vector3RotateByAxisAngle(p, {0, 1, 0}, c.turn));
            }, [=](float) { return add(c.at, {0, -3, 0}); }, 1.6f, 1.3f);
        for (int i = 0; i < 4; ++i) { // A crest that sweeps up and back.
            const float k = float(i), length = 19.0f - 2.6f * k;
            const Vector3 root{11.5f + 1.5f * k, 4.6f - 0.8f * k, 2.0f + 2.5f * k}, out = Vector3Normalize({0.42f + 0.18f * k, 0.85f - 0.20f * k, -0.3f});
            horn({root, add(root, mul(out, length * 0.32f)), add(root, add(mul(out, length * 0.52f), {0, 0.3f, -length * 0.30f})), add(root, add(mul(out, length * 0.62f), {0, 1.0f, -length * 0.80f}))}, 1.2f, 1.6f);
        }
    }
    void spine() {
        const std::vector<Vector3> path{middle(8), middle(-10), middle(-28), middle(-46), middle(-64), middle(-82)};
        bundle(path, 0, 1, 12, 1.6f, [](float t) { return thick(8 - 90 * t) * 0.80f; }, 0.8f);
        constexpr int COUNT = 17;
        for (int i = COUNT - 1; i >= 0; --i) { // From the tail forward. Each shell lies over the one behind it.
            const float front = 3 - 4.7f * float(i), length = 7.6f, size = thick(front - 3);
            surface(18, 24, 8, ARMOUR, [=](float u, float v) {
                const float a = (v - 0.25f) * 2 * PI, flat = std::cos(PI / 8) / std::cos((v - (std::floor(v * 8) + 0.5f) / 8) * 2 * PI);
                const float tooth = std::fabs(std::cos(v * 4 * PI)), r = size * flat * (0.86f + 0.36f * u * u);
                // The sides stay open, so that the sinew shows.
                const float z = front - u * length * (0.45f + 0.75f * tooth * tooth);
                return add(middle(z), {std::cos(a) * r, std::sin(a) * r * (a < 0 || a > PI ? 1.0f : 1.12f), 0});
            }, [=](float u) { return middle(front - u * 5); }, 1.5f, 2.6f);
            const float tall = (i < 4 ? 8.5f : 7.0f) * (1 - 0.018f * float(i)), z = front - 2;
            if (i < COUNT - 2) horn({{0, size * 0.95f + middle(z).y, z}, {0, size + tall * 0.55f + middle(z).y, z - tall * 0.30f}, {0, size + tall * 0.92f + middle(z).y, z - tall * 1.15f}}, 0.65f, 1.5f);
            for (const float s : {-1.0f, 1.0f}) { // Barbs to the sides and below.
                side = s;
                horn({{size * 0.85f, size * 0.25f, z}, {size + 2.0f, size * 0.30f + 0.5f, z - 1.8f}, {size + 3.0f, size * 0.30f + 0.8f, z - 6.5f}}, 0.9f, 0.5f);
                if (i % 2 == 0) horn({{size * 0.45f, -size * 0.80f, z}, {size * 0.60f, -size - 1.6f, z - 1.8f}, {size * 0.65f, -size - 2.6f, z - 6}}, 0.5f, 0.9f);
            }
            side = 1;
        }
    }
    void engines() {
        for (const Vector3 n : NOZZLES) {
            fit({1.85f, 1.85f, 1.10f}, {n.x - 1.85f * NOZZLE.x, n.y - 1.85f * NOZZLE.y, n.z - 1.10f * NOZZLE.z});
            engine();
        }
        fit();
        for (const float s : {-1.0f, 1.0f}) {
            side = s;
            for (int i = 0; i < 3; ++i) { // Spikes around the engines.
                const float a = 0.75f - 0.62f * float(i), length = 13;
                const Vector3 out{std::cos(a), std::sin(a), 0}, root = add(mul(out, 8.4f), {0, 0, -72});
                horn({root, add(root, mul(out, 4.2f)), add(root, add(mul(out, 5.8f), {0, 1.2f, -length * 0.4f})), add(root, add(mul(out, 5.4f), {0, 2.6f, -length}))}, 1.1f, 1.4f);
            }
        }
        side = 1;
        horn({{0, -6, -70}, {0, -11, -73}, {0, -14.5f, -80}}, 0.8f, 1.8f);
    }
    void ring() {
        const auto on = [](float angle, float r, float z) { return Vector3{std::cos(angle) * r, std::sin(angle) * r, RING_Z + z}; };
        const auto middleOf = [=](float from, float to) { return [=](float u) { return on(from + (to - from) * u, RING_RADIUS, 0); }; };
        const float part = 2 * PI / float(SEGMENTS);
        for (int i = 0; i < SEGMENTS; ++i) {
            const float a0 = part * float(i), a1 = a0 + part;
            surface(20, 18, 6, ARMOUR, [=](float u, float v) { // Six-sided. Thicker at the joints.
                const float a = a0 + part * u, joint = std::pow(std::fabs(u * 2 - 1), 6.0f);
                const Vector2 p = outline({{1.9f, 0}, {1.35f, 1.9f}, {-1.35f, 1.9f}, {-1.9f, 0}, {-1.35f, -1.9f}, {1.35f, -1.9f}}, v);
                return on(a, RING_RADIUS + p.x * (1 + 0.35f * joint), p.y * (1 + 0.45f * joint));
            }, middleOf(a0, a1), 6, 1.6f);
            // Panels of light on its four sides. Along them, u is the angle, so that a pulse can run around the whole ring.
            const float from = a0 + part * 0.17f, to = a1 - part * 0.17f;
            for (const float face : {-1.0f, 1.0f}) {
                surface(16, 4, 0, ENERGY, [=](float u, float v) {
                    const float s = v * 2 - 1, wide = 0.95f * std::pow(std::sin(PI * (0.06f + 0.88f * u)), 0.4f);
                    return on(from + (to - from) * u, RING_RADIUS + s * wide, face * (1.96f + 0.15f * (1 - s * s)));
                }, middleOf(from, to), 1, 1);
                surface(16, 4, 0, ENERGY, [=](float u, float v) {
                    const float s = v * 2 - 1, wide = 0.95f * std::pow(std::sin(PI * (0.06f + 0.88f * u)), 0.4f);
                    return on(from + (to - from) * u, RING_RADIUS + face * (1.78f + 0.15f * (1 - s * s)), s * wide);
                }, middleOf(from, to), 1, 1);
            }
            // A joint with a red gem, a long spike that points out and shorter ones to the sides.
            const float big = i % 2 ? 0.75f : 1.0f;
            horn({on(a0, RING_RADIUS + 1.2f, 0), on(a0, RING_RADIUS + 4, 0), on(a0, RING_RADIUS + 8.5f * big, 0)}, 1.5f, 1.5f);
            horn({on(a0, RING_RADIUS - 1.2f, 0), on(a0, RING_RADIUS - 2.6f, 0), on(a0, RING_RADIUS - 4.8f * big, 0)}, 1.0f, 1.0f);
            for (const float s : {-1.0f, 1.0f}) {
                horn({on(a0, RING_RADIUS, s * 1.4f), on(a0, RING_RADIUS, s * 3.2f), on(a0 + 0.02f, RING_RADIUS, s * 5.8f * big)}, 1.3f, 1.3f);
                horn({on(a0 + s * 0.04f, RING_RADIUS + 1.2f, 0), on(a0 + s * 0.09f, RING_RADIUS + 2.8f, 0), on(a0 + s * 0.17f, RING_RADIUS + 3.4f, 0)}, 1.0f, 0.7f);
                surface(6, 4, 4, EYE, [=](float u, float v) { // The gem.
                    const Vector2 p = outline({{1.1f, 0}, {0, 0.05f}, {-1.1f, 0}, {0, -0.05f}}, v);
                    return on(a0 + p.y * (1 - u), RING_RADIUS + p.x * (1 - u), s * (2.7f + 0.8f * u));
                }, [=](float) { return on(a0, RING_RADIUS, 0); }, 1, 1);
            }
        }
    }
};

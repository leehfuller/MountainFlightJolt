// Builds the Reaper, a biomechanical alien interceptor, out of curved surfaces: two scythe blades reaching forward, an
// armoured head with a slit of an eye, bundles of sinew, two engines, and fans of spines. +Z is forward, +Y up, in metres.
#pragma once
#include "bio_builder.h"

class ReaperBuilder : BioBuilder {
public:
    // Between the blade tips, where the plasma gathers, and the openings of the engines (mirrored in x).
    static constexpr Vector3 MUZZLE{0, -3.2f, 35.0f}, NOZZLE = BioBuilder::NOZZLE, TIP{5.6f, -4.4f, 42.0f};

    Mesh build() { // Still has to be uploaded.
        head();
        for (const float s : {-1.0f, 1.0f}) {
            side = s;
            blade({{6.5f, 0.2f, -5}, {11.2f, 0.6f, 0}, {14.4f, 0.7f, 8}, {14.8f, 0.0f, 17}, {12.6f, -1.2f, 26}, {9.4f, -2.8f, 34.5f}, TIP}, 3.75f);
            shoulder();
            engine();
            spines();
        }
        side = 1;
        return arrays();
    }

private:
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
    void spines() { // Four long spines that sweep up, out and back.
        for (int i = 0; i < 4; ++i) {
            const float k = float(i), length = 13.5f - 1.2f * k;
            const Vector3 root{9.2f + 0.7f * k, 2.3f - 0.75f * k, -6.8f + 1.3f * k};
            const Vector3 out = Vector3Normalize({0.50f + 0.20f * k, 0.78f - 0.24f * k, -0.35f});
            horn({root, add(root, mul(out, length * 0.33f)), add(root, add(mul(out, length * 0.55f), {0, 0.3f, -length * 0.30f})), add(root, add(mul(out, length * 0.66f), {0, 0.9f, -length * 0.78f}))}, 0.95f - 0.06f * k, 1.15f - 0.06f * k);
        }
        bundle({{6.0f, 0.9f, -9.5f}, {8.6f, 1.2f, -7.5f}, {10.8f, 0.6f, -4.0f}}, 0, 1, 7, 0.4f, [](float) { return 1.35f; }, 0.4f);
    }
};

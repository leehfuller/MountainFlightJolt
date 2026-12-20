// Shapes that machines in orbit and on the moon share: antennas, lamps, screens, girders and rings. OrbitalBuilder and LunarBuilder put
// them together.
#pragma once
#include "industrial_builder.h"

#include <utility>

class MachineBuilder : protected IndustrialBuilder {
public:
    static constexpr float MATERIALS = 32; // machine_shaders.h divides by the same number.
    enum MoreMaterials { BRIDGE = NAV_GREEN + 1, GRATE, PORTHOLE, BELT, ORE, DECKING, RUNNING };
    // A light that glows in the dark. It belongs to a part. It blinks if `blink` is above 0, and if it is below 0 it is one of a row in
    // which the light runs along.
    struct Light { int part; Vector3 at, color; float size, blink; };
    std::vector<Light> lights;
    Mesh upload() const { return IndustrialBuilder::upload(MATERIALS); }

protected:
    static constexpr Vector3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    static constexpr Vector3 RED_LIGHT{1.0f, 0.10f, 0.05f}, GREEN_LIGHT{0.08f, 1.0f, 0.25f}, WHITE_LIGHT{1.0f, 0.86f, 0.62f}, TEAL{0.08f, 0.95f, 0.85f};
    int now = 0; // The part that is being built.

    // ------------------------------------------------------------------------------------------ Shapes that several share
    static std::pair<Vector3, Vector3> around(Vector3 axis, float angle) { // Outwards and sideways.
        Vector3 side, up;
        frame(axis, side, up);
        return {side * std::cos(angle) + up * std::sin(angle), up * std::cos(angle) - side * std::sin(angle)};
    }
    static float angleOf(Vector3 out) { return std::atan2(Vector3DotProduct(out, around(Z, PI / 2).first), Vector3DotProduct(out, around(Z, 0).first)); }
    static Ring octagon(Vector3 at, Vector3 axis, float radius) {
        Ring ring{};
        for (size_t i = 0; i < 8; ++i) ring[i] = at + around(axis, (float(i) + 0.5f) * PI / 4).first * radius;
        return ring;
    }
    void light(Vector3 at, Vector3 color, float size, float blink = 0) { lights.push_back({now, at, color, size, blink}); }
    void beacon(Vector3 foot, float height, Vector3 up = Y) {
        rod(foot, foot + up * height, 0.11f, DARK, 8);
        collar(foot + up * (height * 0.6f), up, 0.14f);
        lathe(foot + up * height, up, {{0.18f, 0}, {0.18f, 0.35f}, {0.1f, 0.5f}, {0, 0.52f}}, 10, BEACON);
        light(foot + up * (height + 0.3f), RED_LIGHT, 4, 0.8f);
    }
    void antenna(Vector3 foot, float height, Vector3 up = Y) {
        rod(foot, foot + up * (height * 0.35f), 0.07f, DARK, 6);
        rod(foot + up * (height * 0.35f), foot + up * height, 0.035f, DARK, 5);
    }
    void radome(Vector3 foot, float radius) {
        rod(foot, foot + Y * (radius * 1.1f), radius * 0.5f, DARK, 12);
        dome(foot + Y * (radius * 1.1f), radius, WHITE_DOME);
    }
    void sphere(Vector3 at, float radius, int material, int sides = 32) {
        std::vector<Vector2> profile;
        for (int i = 0; i <= 16; ++i) { const float a = PI * (float(i) / 16 - 0.5f); profile.push_back({radius * std::cos(a), radius * std::sin(a)}); }
        lathe(at, Y, profile, sides, material);
    }
    void hoop(Vector3 at, Vector3 axis, float radius, float thick, int material, int steps = 40) { // A ring of round bar.
        for (int i = 0; i < steps; ++i)
            rod(at + around(axis, 2 * PI * float(i) / float(steps)).first * radius, at + around(axis, 2 * PI * (float(i) + 1.06f) / float(steps)).first * radius, thick, material, 7);
    }
    void band(Vector3 at, Vector3 axis, float inner, float outer, float wide, int material, int sides = 40) { // A flat ring around something round.
        lathe(at, axis, {{inner, -wide}, {outer, -wide}, {outer, wide}, {inner, wide}}, sides, material);
    }
    void loop(Vector3 at, Vector3 out) { // A yellow eye to tie ropes to.
        Vector3 side, up;
        frame(out, side, up);
        for (float s : {-1.0f, 1.0f}) rod(at + side * (0.4f * s), at + side * (0.4f * s) + out * 0.6f, 0.11f, PAINT, 7);
        for (int i = 0; i < 6; ++i) {
            const auto p = [&](int k) { const float a = PI * float(k) / 6; return at + out * (0.6f + 0.4f * std::sin(a)) + side * (0.4f * std::cos(a)); };
            rod(p(i), p(i + 1), 0.11f, PAINT, 7);
        }
        orientedBox(at, side * 0.65f, up * 0.3f, out * 0.12f, RUST);
    }
    void panel(Vector3 at, Vector3 u, Vector3 v, Vector3 out, int material, float thick = 0.14f) { orientedBox(at, u, v, out * thick, material); }
    void screen(Vector3 at, Vector3 u, Vector3 v, Vector3 out) { // Lit from behind, in a dark frame.
        orientedBox(at, u * 1.15f, v * 1.2f, out * 0.12f, DARK);
        orientedBox(at + out * 0.08f, u, v, out * 0.08f, SCREEN);
    }
    void flood(Vector3 at, Vector3 u, Vector3 v, Vector3 out, float size = 5) { // A pair of warm lamps.
        orientedBox(at, u, v, out * 0.25f, DARK);
        for (float s : {-0.48f, 0.48f}) orientedBox(at + u * s + out * 0.26f, u * 0.36f, v * 0.62f, out * 0.05f, LAMP);
        light(at + out * 0.6f, WHITE_LIGHT, size);
    }
    void truss(Vector3 from, Vector3 to, Vector3 side, Vector3 up, float begin, float end, int bays, float thick, int material = GIRDER) { // A girder of four bars.
        const auto corner = [&](int i, int k) {
            const float t = float(i) / float(bays), w = Lerp(begin, end, t);
            return Vector3Lerp(from, to, t) + side * (k == 0 || k == 3 ? w : -w) + up * (k < 2 ? w : -w);
        };
        for (int k = 0; k < 4; ++k) beam(corner(0, k), corner(bays, k), thick, material);
        for (int i = 0; i < bays; ++i) for (int k = 0; k < 4; ++k) {
            const int next = (k + 1) % 4;
            beam(corner(i, (i + k) % 2 ? k : next), corner(i + 1, (i + k) % 2 ? next : k), thick * 0.7f, material);
            beam(corner(i, k), corner(i, next), thick * 0.75f, i % 3 ? material : int(RUST));
        }
        for (int k = 0; k < 4; ++k) beam(corner(bays, k), corner(bays, (k + 1) % 4), thick * 0.9f, RUST);
    }
    void rivets(Vector3 at, Vector3 axis, float radius, int count, float size, int material = RUST) {
        for (int i = 0; i < count; ++i) { const auto [out, side] = around(axis, 2 * PI * float(i) / float(count)); orientedBox(at + out * radius, out * (size * 0.6f), side * size, axis * size, material); }
    }
    void bolted(int count, Vector3 axis, float radius, float low, float high, float large) { // Plates and boxes around a drum.
        for (int i = 0; i < count; ++i) {
            const auto [out, side] = around(axis, random(0, 2 * PI));
            const float luck = random();
            orientedBox(out * radius + axis * random(low, high), out * random(0.08f, 0.3f), side * random(0.2f, large), axis * random(0.2f, large), luck < 0.5f ? HULL : luck < 0.66f ? RUST : luck < 0.8f ? PIPE : DARK);
        }
    }

};

// Builds the pieces of the colonies on the moon, in the style of the ship. Corridors, buildings and platforms all have the same round
// ports, so colony.cpp can put them together in any order. A port is TUBE wide with a yellow FLANGE, and its middle is MID above the
// ground. The ground is y = 0, +Y is up, and one unit is a metre. Moving parts have the origin where they turn.
#pragma once
#include "machine_builder.h"

class LunarBuilder : public MachineBuilder {
public:
    enum Part {
        COMMAND, RADAR, HABITAT, PLATFORM, CRANE, CRANE_ARM, REFINERY, STRAIGHT, CURVE, JUNCTION, AIRLOCK,
        SOLAR_BASE, SOLAR_HEAD, DISH_BASE, DISH_YOKE, DISH_BOWL, FIELD, MAST, STORES, ROVER, WHEEL,
        PARTS
    };
    static constexpr float TUBE = 3.0f, FLANGE = 3.7f, MID = 4.8f;
    static constexpr float STRAIGHT_LENGTH = 16, CURVE_RADIUS = 13, JUNCTION_ARM = 10, AIRLOCK_LENGTH = 16;
    static constexpr float COMMAND_PORT = 30, HABITAT_PORT = 19.5f, PLATFORM_PORT = 39, REFINERY_PORT = 39;
    static constexpr float DECK = 9.4f; // Height of the landing platform.
    static constexpr Vector3 RADAR_PIVOT{-5, 23.4f, 3}, CRANE_FOOT{17, DECK, -27}, CRANE_ELBOW{0, 15, 0}, SOLAR_PIVOT{0, 12.5f, 0}, DISH_PIVOT{0, 6.2f, 0}, BOWL_PIVOT{0, 3.4f, 0};

    // A simple shape for the physics: a box along the axes of the part.
    struct Solid { Vector3 at, half; };
    std::vector<Solid> solids;
    float reach() const { // Of a ball around the origin that holds the part.
        float most = 0;
        for (const Vertex& v : vertices) most = std::max(most, Vector3Length(v.p));
        return most;
    }

    void build(Part part) {
        now = part;
        state = 8123u + 619u * uint32_t(part);
        switch (part) {
        case COMMAND: command(); break;
        case RADAR: bowl(4.6f, 1.2f, 10, 1.2f); break;
        case HABITAT: habitat(); break;
        case PLATFORM: platform(); break;
        case CRANE: crane(); break;
        case CRANE_ARM: craneArm(); break;
        case REFINERY: refinery(); break;
        case STRAIGHT: straight(); break;
        case CURVE: curve(); break;
        case JUNCTION: junction(); break;
        case AIRLOCK: airlock(); break;
        case SOLAR_BASE: solarBase(); break;
        case SOLAR_HEAD: solarHead(); break;
        case DISH_BASE: dishBase(); break;
        case DISH_YOKE: dishYoke(); break;
        case DISH_BOWL: bowl(11, 2.8f, 14, 2.2f); break;
        case FIELD: field(); break;
        case MAST: mast(); break;
        case STORES: stores(); break;
        case ROVER: rover(); break;
        default: wheel(); break;
        }
        shade(part == WHEEL || part == ROVER ? 0.2f : 0.36f, 4.5f);
    }

private:
    // ------------------------------------------------------------------------------------------ The standard port and tube
    void port(Vector3 at, Vector3 out, float depth = 5) { // The lit inside of a tube behind a yellow flange. `at` is the middle of its face.
        lathe(at, out, {{TUBE - 0.1f, -1.0f}, {FLANGE - 0.15f, -1.0f}, {FLANGE, -0.85f}, {FLANGE, -0.15f}, {FLANGE - 0.15f, 0}, {2.55f, 0}, {2.5f, -0.5f}}, 32, PAINT);
        lathe(at, out, {{2.5f, -0.5f}, {2.5f, -depth}}, 28, PIPE);
        lathe(at - out * depth, out, {{0, 0}, {2.5f, 0}}, 28, DARK);
        for (float d = 1.2f; d < depth; d += 1.5f) band(at - out * d, out, 2.36f, 2.48f, 0.1f, SCREEN, 28);
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(Y, out));
        orientedBox(at - out * (depth * 0.5f) - Y * 1.9f, side * 1.5f, Y * 0.08f, out * (depth * 0.48f), GRATE);
        for (float s : {-1.0f, 1.0f}) orientedBox(at - out * (depth * 0.5f) + side * (1.1f * s) + Y * 1.9f, side * 0.14f, Y * 0.08f, out * (depth * 0.4f), SCREEN);
        rivets(at - out * 0.1f, out, (FLANGE + 2.55f) / 2, 16, 0.17f, DARK);
        for (int i = 0; i < 8; ++i) { const auto [o, s] = around(out, (float(i) + 0.5f) * PI / 4); orientedBox(at + o * FLANGE - out * 0.5f, o * 0.22f, s * 0.35f, out * 0.6f, i % 2 ? DARK : RUST); }
    }
    void leg(Vector3 top, float wide = 0.45f) { // Down to the ground, on a heavy foot.
        beam(top, {top.x, 1.0f, top.z}, wide * 2, GIRDER);
        rod({top.x, 0.5f, top.z}, {top.x, 2.0f, top.z}, wide * 0.7f, PIPE, 10);
        lathe({top.x, -0.6f, top.z}, Y, {{0, 0}, {wide * 3.2f, 0}, {wide * 3.2f, 0.85f}, {wide * 2.2f, 1.25f}, {wide * 1.2f, 1.4f}, {0, 1.4f}}, 8, HULL, false);
        rivets({top.x, 0.45f, top.z}, Y, wide * 2.7f, 8, 0.11f, PAINT);
    }
    void tube(Vector3 from, Vector3 to, int ribs) { // Plates, ribs, pipes and boxes between two ports.
        const Vector3 along = to - from, dir = Vector3Normalize(along), side = Vector3Normalize(Vector3CrossProduct(Y, dir));
        const float length = Vector3Length(along);
        for (int i = 0; i < ribs; ++i) {
            marking = random() < 0.6f ? 0.4f : 0.0f;
            lathe(from + dir * (length * float(i) / float(ribs)), dir, {{TUBE, 0}, {TUBE, length / float(ribs)}}, 16, HULL, false);
            marking = 0;
            if (i) { band(from + dir * (length * float(i) / float(ribs)), dir, TUBE - 0.1f, TUBE + 0.2f, 0.16f, i % 2 ? GIRDER : RUST, 24); rivets(from + dir * (length * float(i) / float(ribs)), dir, TUBE + 0.2f, 14, 0.09f, DARK); }
        }
        const auto at = [&](float t, float s, float y) { return from + along * t + side * s + Y * y; };
        for (float s : {-1.0f, 1.0f}) {
            pipe({at(0.12f, s * 2.2f, -0.6f), at(0.12f, s * 3.4f, -0.6f), at(0.48f, s * 3.4f, -0.6f), at(0.48f, s * 3.4f, 0.4f), at(0.86f, s * 3.4f, 0.4f), at(0.86f, s * 2.2f, 0.4f)}, 0.3f, PIPE, 10);
            beam(at(0.04f, s * 2.75f, 1.5f), at(0.96f, s * 2.75f, 1.5f), 0.28f, GIRDER);
            beam(at(0.04f, s * 2.75f, -1.5f), at(0.96f, s * 2.75f, -1.5f), 0.28f, GIRDER);
            orientedBox(at(0.18f, s * 3.2f, 0.7f), dir * 0.5f, Y * 0.75f, side * 0.35f, DARK);
            screen(at(0.18f, s * 3.6f, 0.8f), dir * 0.3f, Y * 0.4f, side * s);
            pipe({at(0.10f, s * 0.9f, 2.8f), at(0.10f, s * 0.9f, 3.6f), at(0.40f, s * 0.9f, 3.6f), at(0.40f, s * 0.9f, 2.8f)}, 0.08f, PAINT, 6);
            pipe({at(0.60f, s * 0.9f, 2.8f), at(0.60f, s * 0.9f, 3.6f), at(0.90f, s * 0.9f, 3.6f), at(0.90f, s * 0.9f, 2.8f)}, 0.08f, PAINT, 6);
        }
        orientedBox(at(0.5f, 0, 3.1f), dir * (length * 0.42f), side * 0.6f, Y * 0.2f, GRATE);
    }
    void roofBox(Vector3 at, Vector3 dir) {
        const Vector3 side = Vector3CrossProduct(Y, dir);
        orientedBox(at + Y * 0.6f, dir * 1.1f, side * 0.9f, Y * 0.6f, DARK);
        orientedBox(at + Y * 1.3f, dir * 1.2f, side * 1.0f, Y * 0.12f, HULL);
        for (float s : {-1.0f, 1.0f}) screen(at + Y * 0.65f + side * (0.95f * s), dir * 0.7f, Y * 0.28f, side * s);
    }
    void solid(Vector3 at, Vector3 half) { solids.push_back({at, half}); }
    void steps(Vector3 top, Vector3 out, float wide, float drop) { // A staircase with railings. `top` is the middle of its upper edge.
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(Y, out));
        const int count = std::max(int(drop / 0.35f), 2);
        for (int i = 0; i < count; ++i) orientedBox(top + out * (0.45f * (float(i) + 0.5f)) - Y * (drop * (float(i) + 0.5f) / float(count)), side * wide, out * 0.26f, Y * 0.05f, GRATE);
        const Vector3 foot = top + out * (0.45f * float(count)) - Y * drop;
        for (float s : {-1.0f, 1.0f}) {
            beam(top + side * (wide * s), foot + side * (wide * s), 0.22f, GIRDER);
            for (float h : {0.6f, 1.2f}) rod(top + side * (wide * s) + Y * h, foot + side * (wide * s) + Y * h, 0.06f, PAINT, 6);
            for (float t : {0.0f, 0.5f, 1.0f}) { const Vector3 p = Vector3Lerp(top, foot, t) + side * (wide * s); rod(p, p + Y * 1.2f, 0.06f, PAINT, 6); }
        }
    }
    void ramp(Vector3 top, Vector3 out, float wide, float drop, float length) {
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(Y, out)), slope = Vector3Normalize(out * length - Y * drop), up = Vector3CrossProduct(slope, side) * (Vector3CrossProduct(slope, side).y < 0 ? -1.0f : 1.0f);
        const float full = std::hypot(length, drop);
        orientedBox(top + slope * (full / 2) - up * 0.25f, side * wide, slope * (full / 2), up * 0.15f, GRATE);
        marking = 1;
        orientedBox(top + slope * (full * 0.95f) - up * 0.2f, side * wide, slope * (full * 0.05f), up * 0.15f, HULL);
        for (float s : {-1.0f, 1.0f}) orientedBox(top + slope * (full / 2) + side * ((wide - 0.35f) * s) - up * 0.2f, side * 0.35f, slope * (full * 0.5f), up * 0.15f, HULL);
        marking = 0;
        for (float s : {-1.0f, 1.0f}) {
            beam(top + side * (wide * s) - Y * 0.3f, top + slope * full + side * (wide * s) - Y * 0.3f, 0.5f, GIRDER);
            for (float h : {0.7f, 1.3f}) rod(top + side * (wide * s) + Y * h, top + slope * full + side * (wide * s) + Y * h, 0.07f, PAINT, 6);
            const int posts = int(full / 2.2f);
            for (int i = 0; i <= posts; ++i) { const Vector3 p = top + slope * (full * float(i) / float(posts)) + side * (wide * s); rod(p, p + Y * 1.3f, 0.07f, PAINT, 6); if (i % 3 == 1) screen(p + Y * 0.15f + side * (0.15f * s), slope * 0.45f, up * 0.1f, side * s); }
            for (float t : {0.2f, 0.45f}) beam(top + slope * (full * t) + side * (wide * 0.9f * s) - Y * 0.4f, Vector3{(top + slope * (full * t)).x, 0.2f, (top + slope * (full * t)).z} + side * (wide * 0.9f * s), 0.35f, GIRDER);
        }
    }

    // ------------------------------------------------------------------------------------------ Corridors
    void straight() { // Along z.
        constexpr float L = STRAIGHT_LENGTH / 2;
        tube({0, MID, -L + 0.9f}, {0, MID, L - 0.9f}, 5);
        for (float s : {-1.0f, 1.0f}) { port({0, MID, s * L}, Z * s, 4); for (float x : {-1.8f, 1.8f}) leg({x, MID - 2.2f, s * 5.0f}); orientedBox({0, MID - 2.6f, s * 5.0f}, X * 2.4f, Y * 0.5f, Z * 0.5f, DARK); }
        roofBox({0, MID + 3.1f, 0.5f}, Z);
        flood({3.1f, MID + 1.9f, 3.5f}, Z * 0.5f, Y * 0.22f, Vector3Normalize({1, -0.3f, 0}), 3);
        solid({0, MID, 0}, {3.2f, 3.4f, L});
        solid({0, 1.2f, 0}, {2.2f, 1.2f, 5.6f});
    }
    void curve() { // From a port facing -z at {0, MID, 0} to one facing +x. It bends around {R, MID, 0}.
        constexpr float R = CURVE_RADIUS;
        constexpr int STEPS = 14, SIDES = 16;
        const auto middle = [](float t) { const float a = t * PI / 2; return Vector3{R - R * std::cos(a), MID, R * std::sin(a)}; };
        const auto outer = [](float t) { const float a = t * PI / 2; return Vector3{-std::cos(a), 0, std::sin(a)}; };
        const auto at = [&](float t, float turn, float r) { return middle(t) + outer(t) * (std::cos(turn) * r) + Y * (std::sin(turn) * r); };
        for (int i = 0; i < STEPS; ++i) {
            const float a = 0.04f + 0.92f * float(i) / STEPS, b = 0.04f + 0.92f * float(i + 1) / STEPS;
            marking = i % 4 == 2 ? 0.4f : 0;
            for (int k = 0; k < SIDES; ++k) {
                partRandom = random();
                const float p = 2 * PI * float(k) / SIDES, q = 2 * PI * float(k + 1) / SIDES;
                face(at(a, p, TUBE), at(b, p, TUBE), at(b, q, TUBE), at(a, q, TUBE), middle((a + b) / 2), HULL);
            }
            marking = 0;
            if (i % 3 == 0 && i) { const float a2 = a * PI / 2; const Vector3 dir{std::sin(a2), 0, std::cos(a2)}; band(middle(a), dir, TUBE - 0.1f, TUBE + 0.2f, 0.16f, i % 2 ? GIRDER : RUST, 24); rivets(middle(a), dir, TUBE + 0.2f, 14, 0.09f, DARK); }
        }
        port({0, MID, 0}, Z * -1.0f, 3.5f);
        port({R, MID, R}, X, 3.5f);
        for (float t : {0.2f, 0.8f}) for (float s : {-1.7f, 1.7f}) { const Vector3 p = middle(t) + outer(t) * s; leg({p.x, MID - 2.2f, p.z}); }
        std::vector<Vector3> low, high, rail;
        for (int i = 0; i <= 6; ++i) { const float t = 0.14f + 0.72f * float(i) / 6; low.push_back(at(t, PI - 0.15f, 3.35f)); high.push_back(at(t, PI - 0.5f, 3.35f)); rail.push_back(at(t, PI / 2 + 0.35f, 3.5f)); }
        for (size_t i = 0; i < 6; ++i) { rod(low[i], low[i + 1], 0.3f, PIPE, 10); rod(high[i], high[i + 1], 0.2f, DARK, 8); rod(rail[i], rail[i + 1], 0.09f, PAINT, 6); collar(low[i], Vector3Normalize(low[i + 1] - low[i]), 0.3f); }
        roofBox(middle(0.5f) + Y * 3.0f, Vector3Normalize({1, 0, 1}));
        for (float t : {0.17f, 0.5f, 0.83f}) solid(middle(t), {3.4f, 3.4f, 3.4f});
        solid({R / 2 - 2, 1.2f, R / 2 + 2}, {4, 1.2f, 4});
    }
    void junction() { // Four arms, along x and z.
        for (const Vector3& out : {X, X * -1.0f, Z, Z * -1.0f}) {
            tube({out.x * 3.6f, MID, out.z * 3.6f}, {out.x * 9.1f, MID, out.z * 9.1f}, 2);
            port({out.x * JUNCTION_ARM, MID, out.z * JUNCTION_ARM}, out, 4);
            const Vector3 side{out.z, 0, -out.x};
            leg(Vector3{out.x * 7.6f, MID - 2.2f, out.z * 7.6f} + side * 1.6f);
            leg(Vector3{out.x * 7.6f, MID - 2.2f, out.z * 7.6f} - side * 1.6f);
            orientedBox(Vector3{0, MID, 0} + Vector3Normalize(out + side) * 4.4f, Vector3Normalize(out + side) * 0.5f, Vector3Normalize(side - out) * 1.0f, Y * 2.6f, GIRDER);
        }
        loft({octagon({0, MID - 3.4f, 0}, Y, 4.2f), octagon({0, MID - 2.4f, 0}, Y, 5.3f), octagon({0, MID + 2.4f, 0}, Y, 5.3f), octagon({0, MID + 3.7f, 0}, Y, 3.6f), octagon({0, MID + 4.0f, 0}, Y, 3.4f)}, HULL);
        lathe({0, MID + 4.0f, 0}, Y, {{2.9f, 0}, {2.9f, 0.3f}, {2.6f, 0.3f}, {2.6f, 1.2f}}, 24, DARK);
        band({0, MID + 4.75f, 0}, Y, 2.5f, 2.68f, 0.34f, SCREEN, 24);
        lathe({0, MID + 5.2f, 0}, Y, {{2.95f, 0}, {2.95f, 0.4f}, {1.9f, 1.0f}, {0, 1.0f}}, 8, HULL, false);
        beacon({0.5f, MID + 6.2f, 0}, 2.0f);
        solid({0, MID + 0.5f, 0}, {9.8f, 3.4f, 3.2f}); solid({0, MID + 0.5f, 0}, {3.2f, 3.4f, 9.8f}); solid({0, MID + 1, 0}, {3.8f, 5.4f, 3.8f});
        solid({0, 1.2f, 0}, {8, 1.2f, 2}); solid({0, 1.2f, 0}, {2, 1.2f, 8});
    }
    void doors(Vector3 foot, Vector3 out, float wide, float high) { // A pair of heavy doors in a frame. `foot` is the middle of the sill.
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(Y, out));
        for (float s : {-1.0f, 1.0f}) {
            orientedBox(foot + side * (wide * 0.5f * s) + Y * (high / 2) + out * 0.1f, side * (wide * 0.47f), Y * (high / 2), out * 0.15f, HULL);
            marking = 1;
            orientedBox(foot + side * (wide * 0.5f * s) + Y * (high * 0.18f) + out * 0.2f, side * (wide * 0.42f), Y * (high * 0.13f), out * 0.12f, HULL);
            marking = 0;
            screen(foot + side * (wide * 0.5f * s) + Y * (high * 0.62f) + out * 0.3f, side * 0.3f, Y * (high * 0.17f), out);
            orientedBox(foot + side * ((wide + 0.45f) * s) + Y * (high / 2) + out * 0.3f, side * 0.45f, Y * (high / 2 + 0.3f), out * 0.6f, HULL);
            screen(foot + side * ((wide + 0.45f) * s) + Y * (high * 0.5f) + out * 0.95f, side * 0.12f, Y * (high * 0.3f), out);
        }
        orientedBox(foot + Y * (high + 0.5f) + out * 0.35f, side * (wide + 1.0f), Y * 0.5f, out * 0.75f, HULL);
        flood(foot + Y * (high + 0.5f) + out * 1.1f, side * 1.5f, Y * 0.3f, Vector3Normalize(out - Y * 0.4f), 5);
    }
    void airlock() { // Ports along z, doors towards +x.
        constexpr float L = AIRLOCK_LENGTH / 2;
        tube({0, MID, -L + 0.9f}, {0, MID, L - 0.9f}, 4);
        for (float s : {-1.0f, 1.0f}) { port({0, MID, s * L}, Z * s, 4); for (float x : {-1.8f, 1.8f}) leg({x, MID - 2.2f, s * 6.0f}); orientedBox({4.0f, MID - 1.3f, s * 4.6f}, X * 0.8f, Y * 1.1f, Z * 0.7f, DARK); panel({4.85f, MID - 1.3f, s * 4.6f}, Z * 0.5f, Y * 0.7f, X, GRILLE); }
        orientedBox({2.0f, MID - 0.2f, 0}, X * 2.8f, Y * 3.2f, Z * 3.6f, HULL);
        orientedBox({1.6f, MID + 3.3f, 0}, X * 2.8f, Y * 0.4f, Z * 3.0f, HULL);
        doors({4.8f, MID - 3.0f, 0}, X, 2.2f, 4.8f);
        ramp({5.2f, MID - 2.9f, 0}, X, 2.6f, MID - 2.9f, 6.5f);
        pipe({{-0.6f, MID + 2.6f, -4.5f}, {-0.6f, MID + 4.2f, -4.0f}, {-0.6f, MID + 4.2f, 2.0f}, {-0.6f, MID + 2.6f, 3.0f}}, 0.45f, PIPE, 12);
        roofBox({1.4f, MID + 3.6f, -1.2f}, Z);
        radome({1.6f, MID + 3.7f, 1.9f}, 0.7f);
        beacon({0.4f, MID + 3.6f, -3.2f}, 2.4f);
        solid({1.2f, MID, 0}, {3.8f, 4.0f, L}); solid({7, 1.2f, 0}, {4, 1.0f, 2.6f}); solid({0, 1.2f, 0}, {2.2f, 1.2f, 6.6f});
    }

    // ------------------------------------------------------------------------------------------ Command centre, with ports on four sides
    void glassRing(float y0, float r0, float y1, float r1, Vector3 at) { // Panoramic windows that lean outwards, between posts.
        const Ring low = octagon(at + Y * y0, Y, r0), high = octagon(at + Y * y1, Y, r1);
        for (size_t i = 0; i < 8; ++i) {
            const size_t n = (i + 1) % 8;
            partRandom = random();
            face(low[i], low[n], high[n], high[i], at + Y * ((y0 + y1) / 2), BRIDGE);
            beam(low[i], high[i], 0.55f, GIRDER);
            for (float t : {0.333f, 0.667f}) beam(Vector3Lerp(low[i], low[n], t), Vector3Lerp(high[i], high[n], t), 0.2f, DARK);
            beam(low[i], low[n], 0.45f, HULL);
            beam(high[i], high[n], 0.5f, HULL);
        }
    }
    void command() {
        constexpr float R = 24;
        loft({octagon({0, 2.6f, 0}, Y, 19), octagon({0, 3.6f, 0}, Y, 22.5f), octagon({0, 4.2f, 0}, Y, 23)}, DARK);
        loft({octagon({0, 4.2f, 0}, Y, 23), octagon({0, 10.6f, 0}, Y, 23)}, DARK);
        marking = 0.4f;
        loft({octagon({0, 10.6f, 0}, Y, R + 0.8f), octagon({0, 11.2f, 0}, Y, R + 0.8f), octagon({0, 12.0f, 0}, Y, 17.5f), octagon({0, 14.2f, 0}, Y, 15.6f), octagon({0, 14.6f, 0}, Y, 13.4f), octagon({0, 16.6f, 0}, Y, 12.2f)}, HULL);
        marking = 0;
        glassRing(16.7f, 12.2f, 21.0f, 15.6f, {0, 0, 0});
        loft({octagon({0, 21.0f, 0}, Y, 16.6f), octagon({0, 21.6f, 0}, Y, 16.8f), octagon({0, 23.0f, 0}, Y, 11.5f), octagon({0, 23.2f, 0}, Y, 11)}, HULL);
        for (int i = 0; i < 8; ++i) {
            const auto [out, side] = around(Y, float(i) * PI / 4);
            const auto [edge, along] = around(Y, (float(i) + 0.5f) * PI / 4);
            const auto at = [out = out, side = side](float u, float y, float d) { return side * u + Y * y + out * d; };
            constexpr float WALL = 21.25f; // From the middle to the sides.
            beam(edge * 23.2f + Y * 3.6f, edge * 23.2f + Y * 10.8f, 0.9f, GIRDER);
            // Eight legs with wide feet.
            for (float s : {-0.7f, 0.7f}) beam(edge * 21 + along * s + Y * 4.4f, edge * 28.5f + along * (s * 1.4f) + Y * 1.4f, 0.6f, GIRDER);
            rod(edge * 20 + Y * 3.2f, edge * 28 + Y * 1.2f, 0.35f, CHROME, 10);
            lathe(edge * 29 - Y * 0.5f, Y, {{0, 0}, {4.0f, 0}, {4.0f, 0.8f}, {2.6f, 1.8f}, {0, 1.9f}}, 8, HULL, false);
            marking = 1; lathe(edge * 29 + Y * 0.35f, Y, {{4.05f, 0}, {4.05f, 0.2f}, {3.85f, 0.25f}}, 8, HULL, false); marking = 0;
            screen(edge * 32.4f + Y * 0.75f, along * 0.8f, Vector3Normalize(Y * 1.4f - edge) * 0.2f, Vector3Normalize(edge + Y * 1.4f));
            if (i % 2 == 0) {
                tube(out * 22 + Y * MID, out * (COMMAND_PORT - 0.9f) + Y * MID, 2);
                port(out * COMMAND_PORT + Y * MID, out, 7);
                for (float s : {-1.0f, 1.0f}) pipe({at(s * 4.4f, 9.6f, WALL), at(s * 4.4f, 9.6f, WALL + 1.0f), at(s * 4.4f, 5.4f, WALL + 1.0f), at(s * 6.8f, 5.4f, WALL + 1.0f), at(s * 6.8f, 4.2f, WALL)}, 0.42f, PIPE, 12);
                flood(at(0, 9.6f, WALL + 0.4f), side * 1.0f, Y * 0.35f, out, 4);
            } else if (i == 1) { // The front door with its stairs.
                doors(at(0, 5.4f, WALL + 0.2f), out, 1.5f, 3.8f);
                panel(at(0, 5.2f, WALL + 1.8f), side * 4.5f, out * 1.6f, Y, GRATE, 0.12f);
                railing({at(-4.5f, 5.3f, WALL + 3.4f), at(-1.6f, 5.3f, WALL + 3.4f)}, 1.2f);
                railing({at(1.6f, 5.3f, WALL + 3.4f), at(4.5f, 5.3f, WALL + 3.4f)}, 1.2f);
                steps(at(0, 5.2f, WALL + 3.4f), out, 1.5f, 5.1f);
            } else {
                for (float s : {-1.0f, 1.0f}) beam(at(s * 7.2f, 4.4f, WALL + 0.4f), at(0, 10.2f, WALL + 0.4f), 0.4f, GIRDER);
                panel(at(0, 6.8f, WALL + 0.3f), side * 1.8f, Y * 1.8f, out, HULL);
                panel(at(0, 6.4f, WALL + 0.6f), side * 1.1f, Y * 0.8f, out, GRILLE);
                for (float s : {-1.0f, 1.0f}) lathe(at(s * 5.4f, 4.6f, WALL + 0.8f), Y, {{0, 0}, {0.8f, 0}, {0.95f, 0.2f}, {0.95f, 2.8f}, {0.6f, 3.2f}, {0, 3.3f}}, 14, s > 0 ? PAINT : PIPE);
            }
            for (float s : {-1.0f, 1.0f}) screen(at(s * 6.4f, 9.2f, WALL + 0.3f), side * 0.9f, Y * 0.35f, out);
            beam(at(-8.8f, 10.6f, WALL + 0.9f), at(8.8f, 10.6f, WALL + 0.9f), 0.4f, RUST);
            // On the roof: a walkway, boxes and lamps.
            railing({at(-9.1f, 11.3f, 22.3f), at(0, 11.3f, 22.3f), at(9.1f, 11.3f, 22.3f)}, 1.5f);
            railing({at(-6.9f, 11.95f, 16.9f), at(0, 11.95f, 16.9f)}, 1.3f);
            beam(edge * 24.6f + Y * 11.3f, edge * 17.6f + Y * 12.1f, 0.5f, RUST);
            beam(edge * 17.4f + Y * 12.1f, edge * 12.6f + Y * 16.6f, 0.5f, GIRDER);
            const Vector3 slope = Vector3Normalize(Y * 0.8f - out * 6.7f), up = Vector3Normalize(Y * 6.7f + out * 0.8f);
            for (const float s : {-1.0f, 1.0f}) { marking = s * (i % 2 ? 1.0f : -1.0f) > 0 ? 1.0f : 0.4f; orientedBox(at(s * 4.4f, 11.62f, 19.6f), side * 3.1f, slope * 2.1f, up * 0.14f, HULL); marking = 0; }
            if (i % 2) { orientedBox(at(0, 12.3f, 19.4f), side * 0.9f, slope * 1.4f, up * 0.6f, DARK); orientedBox(at(0, 12.6f, 19.6f), side * 0.7f, slope * 1.0f, up * 0.5f, GRILLE); }
            else for (const float s : {-0.6f, 0.6f}) pipe({at(s, 11.6f, 21.4f), at(s, 12.3f, 20.8f), at(s, 12.8f, 17.6f), at(s, 14.2f, 14.6f)}, 0.28f, PIPE, 10);
            for (int k = 0; k < 4; ++k) { // Cupboards and fans along the wall of the upper floor.
                const float u = -5.4f + 3.6f * float(k) + random(-0.5f, 0.5f), tall = random(0.5f, 1.0f);
                orientedBox(at(u, 12.0f + tall, 16.0f), side * random(0.5f, 1.0f), Y * tall, out * 0.7f, random() < 0.3f ? PAINT : random() < 0.5f ? HULL : DARK);
            }
            for (const float s : {-1.0f, 1.0f}) panel(at(s * 3.2f, 14.0f, 14.6f), side * 2.4f, Vector3Normalize(Y * 2.2f - out * 1.9f) * 1.0f, Vector3Normalize(Y * 1.9f + out * 2.2f), s > 0 ? DARK : HULL, 0.2f);
            flood(at(7.4f, 12.9f, 20.6f), side * 0.8f, Y * 0.35f, Vector3Normalize(out - Y * 0.5f), 6);
            rod(at(7.4f, 11.4f, 20.6f), at(7.4f, 12.8f, 20.6f), 0.14f, DARK, 8);
            for (int k = 0; k < 4; ++k) orientedBox(at(random(-5, 5), 14.9f, random(13.0f, 14.2f)), side * random(0.3f, 0.9f), Y * random(0.2f, 0.7f), out * random(0.2f, 0.5f), random() < 0.4f ? PIPE : DARK);
            orientedBox(at(random(-3, 3), 22.4f, 13.4f), side * 1.2f, slope * 0.9f, up * 0.25f, random() < 0.5f ? DARK : HULL);
        }
        // The roof of the control room.
        box({-5, 23.3f, 3}, {1.6f, 0.4f, 1.6f}, DARK);
        box({3.2f, 23.6f, 1.5f}, {2.2f, 0.5f, 1.6f}, DARK);
        radome({3.2f, 24.0f, 1.5f}, 1.5f);
        beacon({6.6f, 23.2f, -2.5f}, 6.5f);
        truss({6.6f, 23.0f, -2.5f}, {6.6f, 27.5f, -2.5f}, X, Z, 0.6f, 0.3f, 5, 0.12f);
        for (const Vector3& p : {Vector3{-1.5f, 23.2f, -5.5f}, {1.5f, 23.2f, -6.5f}, {8.2f, 23.2f, 2.5f}}) antenna(p, random(4.5f, 8));
        for (int k = 0; k < 14; ++k) box({random(-7, 7), 23.35f, random(-7, 7)}, {random(0.3f, 1.2f), random(0.15f, 0.5f), random(0.3f, 1.0f)}, random() < 0.5f ? HULL : DARK);
        light({16, 22.4f, 0}, GREEN_LIGHT, 4, 0.5f);
        light({-16, 22.4f, 0}, RED_LIGHT, 4, 0.5f);
        solid({0, 8.5f, 0}, {22, 6, 11}); solid({0, 8.5f, 0}, {11, 6, 22}); solid({0, 8.5f, 0}, {17, 6, 17}); solid({0, 19, 0}, {12.5f, 4.6f, 12.5f});
        solid({0, 1.5f, 0}, {28, 1.8f, 12}); solid({0, 1.5f, 0}, {12, 1.8f, 28}); solid({0, MID, 0}, {29, 3.4f, 3.4f}); solid({0, MID, 0}, {3.4f, 3.4f, 29});
    }
    void bowl(float radius, float deep, int ribs, float foot) { // A dish that looks along +Y, with its receiver on three legs. `foot` is the way to the hinge.
        std::vector<Vector2> inner, outer;
        const auto high = [&](float r) { return foot + deep * (r / radius) * (r / radius); };
        for (int i = 0; i <= 10; ++i) { const float r = radius * float(i) / 10; inner.push_back({r, high(r)}); outer.push_back({r, high(r) - 0.18f}); }
        marking = 0.4f;
        lathe({0, 0, 0}, Y, inner, 40, HULL);
        marking = 0;
        lathe({0, 0, 0}, Y, outer, 40, DARK);
        band({0, high(radius), 0}, Y, radius - 0.1f, radius + 0.15f, 0.22f, PAINT, 40);
        for (int i = 0; i < ribs; ++i) {
            const Vector3 out = around(Y, 2 * PI * float(i) / float(ribs)).first;
            for (int k = 0; k < 4; ++k) { const float a = radius * (0.12f + 0.22f * float(k)), b = radius * (0.12f + 0.22f * float(k + 1)); beam(out * a + Y * (high(a) - 0.35f), out * b + Y * (high(b) - 0.35f), radius * 0.025f, GIRDER); }
            orientedBox(out * (radius + 0.1f) + Y * high(radius), out * 0.2f, around(Y, 2 * PI * float(i) / float(ribs)).second * 0.35f, Y * 0.4f, i % 3 ? DARK : RUST);
        }
        lathe({0, 0, 0}, Y, {{0, 0}, {radius * 0.14f, 0}, {radius * 0.18f, foot * 0.5f}, {radius * 0.18f, foot}}, 18, DARK);
        const float top = foot + deep + radius * 0.55f;
        for (int i = 0; i < 3; ++i) { const Vector3 out = around(Y, 2 * PI * (float(i) + 0.25f) / 3).first; rod(out * (radius * 0.62f) + Y * high(radius * 0.62f), out * (radius * 0.05f) + Y * top, radius * 0.018f, DARK, 8); }
        lathe({0, top - radius * 0.16f, 0}, Y, {{0, 0}, {radius * 0.07f, 0}, {radius * 0.10f, radius * 0.06f}, {radius * 0.10f, radius * 0.2f}, {radius * 0.06f, radius * 0.24f}, {0, radius * 0.24f}}, 18, HULL);
        band({0, top - radius * 0.1f, 0}, Y, radius * 0.09f, radius * 0.105f, radius * 0.02f, SCREEN, 18);
        rod({0, foot, 0}, {0, foot + radius * 0.22f, 0}, radius * 0.06f, SCREEN, 14);
        light({0, top - radius * 0.2f, 0}, TEAL, radius * 0.25f);
    }

    // ------------------------------------------------------------------------------------------ Habitat: two long halls along z with ports on both sides
    void habitat() {
        constexpr float R = 6.2f, A = 12.4f, Y0 = 8.6f; // Radius, distance of the halls from the middle, and height of their axis.
        for (float s : {-1.0f, 1.0f}) {
            const Vector3 c{s * A, Y0, 0};
            const auto drum = [&](float from, float to, float r, float mark) { marking = mark; lathe(c, Z, {{r, from}, {r, to}}, 24, HULL, false); marking = 0; };
            drum(-27, -18, R, 0.4f); drum(-17.5f, -5, R + 0.1f, 0.4f); drum(-4.5f, 7, R + 0.1f, 0); drum(7.5f, 19, R - 0.3f, 0); drum(19.5f, 27, R, 0.4f);
            for (float z : {-27.0f, -17.8f, -4.8f, 7.2f, 19.2f, 27.0f}) { band(c + Z * z, Z, R - 0.4f, R + 0.45f, 0.35f, z == 7.2f || z == -17.8f ? RUST : GIRDER, 32); rivets(c + Z * z, Z, R + 0.42f, 26, 0.14f, z == 27.0f ? PAINT : RUST); }
            lathe(c, Z, {{R, 27}, {R - 0.4f, 28.6f}, {R - 1.8f, 30.2f}, {R - 2.4f, 30.5f}, {0, 30.5f}}, 24, HULL, false); // The far end has teal windows around it.
            for (int i = 0; i < 18; ++i) { const auto [out, side] = around(Z, 2 * PI * (float(i) + 0.5f) / 18); const Vector3 tilt = Vector3Normalize(out * 1.5f + Z * 1.4f); screen(c + out * (R - 1.0f) + Z * 29.45f, side * 0.55f, Vector3CrossProduct(tilt, side) * 0.55f, tilt); }
            lathe(c, Z, {{0, -31.5f}, {2.2f, -31.5f}, {4.4f, -30.2f}, {5.8f, -28.2f}, {R, -27}}, 16, HULL, false);
            for (float z : {-22.0f, -8.0f, 8.0f, 22.0f}) for (float t : {-1.0f, 1.0f}) {
                const Vector3 hip = c + Vector3{t * 4.6f, -4.6f, z};
                orientedBox(hip, {0.8f, 0, 0}, {0, 0.9f, 0}, {0, 0, 0.9f}, PAINT);
                beam(hip, {hip.x + t * 0.7f, 1.0f, z}, 0.8f, GIRDER);
                rod(hip + Vector3{0, -0.6f, 0.7f}, {hip.x + t * 0.7f, 0.9f, z + 0.4f}, 0.22f, CHROME, 8);
                lathe({hip.x + t * 0.7f, -0.5f, z}, Y, {{0, 0}, {1.6f, 0}, {1.6f, 0.75f}, {1.0f, 1.3f}, {0, 1.4f}}, 8, HULL, false);
                rivets({hip.x + t * 0.7f, 0.35f, z}, Y, 1.5f, 8, 0.14f, PAINT);
            }
            for (float side : {-1.0f, 1.0f}) { // Portholes, a radiator and pipes on both flanks.
                if (side * s > 0 || side * s < 0) for (int i = 0; i < 6; ++i) {
                    const Vector3 p = c + Vector3{side * (R + 0.05f), 1.0f, -15.5f + 1.9f * float(i)}, out = X * side;
                    lathe(p - out * 0.5f, out, {{0.75f, 0}, {0.75f, 0.6f}, {0.5f, 0.7f}, {0.5f, 0.5f}}, 16, DARK);
                    lathe(p, out, {{0, 0.05f}, {0.5f, 0.05f}}, 14, PORTHOLE);
                }
                if (side * s > 0) {
                    const Vector3 p = c + Vector3{side * (R + 0.3f), -0.4f, 13.2f};
                    orientedBox(p, X * 0.5f, Y * 2.2f, Z * 5.0f, HULL);
                    for (int i = 0; i < 22; ++i) orientedBox(p + X * (side * 0.65f) + Z * (-4.2f + 0.4f * float(i)), X * 0.35f, Y * 1.7f, Z * 0.08f, GRILLE);
                    for (float z : {-4.6f, 4.6f}) for (float y : {-1.7f, 1.7f}) screen(p + Vector3{side * 0.6f, y, z}, Z * 0.3f, Y * 0.16f, X * side);
                    for (float z : {-17.0f, 6.4f}) { // Ladders.
                        for (float w : {-0.45f, 0.45f}) rod(c + Vector3{side * (R + 0.9f), -4.5f, z + w}, c + Vector3{side * (R * 0.55f), R * 0.9f, z + w}, 0.07f, PAINT, 6);
                        for (int i = 0; i < 12; ++i) { const float t = (float(i) + 0.5f) / 12; const Vector3 q = Vector3Lerp(c + Vector3{side * (R + 0.9f), -4.5f, z}, c + Vector3{side * (R * 0.55f), R * 0.9f, z}, t); rod(q - Z * 0.45f, q + Z * 0.45f, 0.05f, PAINT, 5); }
                    }
                }
            }
            for (int k = 0; k < 2; ++k) pipe({c + Vector3{-1.2f + 1.7f * float(k), R - 0.4f, -14.0f}, c + Vector3{-1.2f + 1.7f * float(k), R + 1.0f, -13.4f}, c + Vector3{-1.2f + 1.7f * float(k), R + 1.0f, 3.4f + 2.0f * float(k)}, c + Vector3{-1.2f + 1.7f * float(k), R - 0.4f, 4.4f + 2.0f * float(k)}}, 0.55f, PIPE, 14);
            truss(c + Vector3{2.6f * s, R + 0.1f, 7.5f}, c + Vector3{2.6f * s, R + 0.1f, 19}, X, Y, 0.5f, 0.5f, 7, 0.16f);
            for (int k = 0; k < 2; ++k) roofBox(c + Vector3{-0.6f, R + 0.1f, 10.4f + 4.6f * float(k)}, Z);
            radome(c + Vector3{0, R + 0.1f, 21.5f}, 1.0f);
            beacon(c + Vector3{1.4f, R, 24}, 2.6f);
            antenna(c + Vector3{-1.5f, R, 20.5f}, 4);
            railing({c + Vector3{-2.2f, R - 0.2f, 18.2f}, c + Vector3{-2.2f, R - 0.2f, 24.4f}, c + Vector3{2.2f, R - 0.2f, 24.4f}}, 1.1f);
            for (float z : {-25.0f, 25.0f}) loop(c + Y * (R + 0.3f) + Z * z, Y);
            for (int k = 0; k < 26; ++k) { const auto [out, side] = around(Z, random(-0.3f, PI + 0.3f)); orientedBox(c + out * (R + 0.1f) + Z * random(-26, 26), out * random(0.06f, 0.25f), side * random(0.2f, 0.8f), Z * random(0.2f, 0.9f), random() < 0.5f ? HULL : random() < 0.5f ? RUST : DARK); }
            solid(c, {5.4f, 5.2f, 28.5f}); solid(c, {4, 6.4f, 27}); solid({c.x, 2, 0}, {6.2f, 2, 23.5f});
        }
        // The connection between the halls, and the ports on the outside that join it to the colony.
        lathe({0, Y0, -2}, X, {{3.1f, -6.6f}, {3.1f, 6.6f}}, 20, HULL, false);
        for (float s : {-1.0f, 1.0f}) {
            band({s * 5.6f, Y0, -2}, X, 3.0f, 3.9f, 0.5f, PAINT, 28);
            rivets({s * 5.1f, Y0, -2}, X, 3.5f, 16, 0.16f, DARK);
            for (int i = 0; i < 3; ++i) orientedBox({-1.8f + 1.8f * float(i), Y0 + 0.2f, -2 + s * 3.1f}, X * 0.65f, Y * 0.45f, Z * 0.06f, PORTHOLE);
        }
        railing({{-3.5f, Y0 + 3.1f, -3.4f}, {3.5f, Y0 + 3.1f, -3.4f}}, 1.2f);
        railing({{-3.5f, Y0 + 3.1f, -0.6f}, {3.5f, Y0 + 3.1f, -0.6f}}, 1.2f);
        truss({-9.5f, Y0 + R, 6}, {9.5f, Y0 + R, 6}, Z, Y, 0.8f, 0.8f, 9, 0.22f);
        solid({0, Y0, -2}, {8, 3.2f, 3.2f});
        for (float s : {-1.0f, 1.0f}) {
            orientedBox({s * (A + 4.4f), MID + 0.4f, 0}, X * 1.4f, Y * 3.6f, Z * 4.0f, HULL);
            port({s * HABITAT_PORT, MID, 0}, X * s, 4.5f);
            lathe({s * HABITAT_PORT, MID, 0}, X * s, {{TUBE, -3}, {TUBE, -0.9f}}, 16, HULL, false);
        }
        // The front door, at the near end of one hall.
        const Vector3 front{A, Y0 - 1.4f, -31};
        lathe(front, Z * -1.0f, {{3.6f, -1.5f}, {3.6f, 0.8f}, {3.3f, 1.2f}, {2.7f, 1.2f}, {2.6f, 0.9f}}, 28, PAINT);
        lathe(front, Z * -1.0f, {{0, 0.9f}, {2.6f, 0.9f}}, 24, DARK);
        loft({octagon(front + Z * -0.9f, Z, 2.2f), octagon(front + Z * -1.3f, Z, 2.1f)}, HULL);
        panel(front + Vector3{0, 0.4f, -1.4f}, X * 0.3f, Y * 0.3f, Z * -1.0f, DARK);
        rivets(front + Z * -1.1f, Z, 3.1f, 18, 0.17f, DARK);
        flood(front + Vector3{0, 2.9f, -1.3f}, X * 0.8f, Y * 0.26f, Vector3Normalize({0, -0.4f, -1}), 4);
        for (float s : {-1.0f, 1.0f}) { box(front + Vector3{s * 4.1f, 0.2f, -0.6f}, {0.7f, 1.1f, 0.7f}, DARK); orientedBox(front + Vector3{s * 4.1f, 0.2f, -1.35f}, X * 0.45f, Y * 0.75f, Z * 0.06f, s > 0 ? SCREEN : PORTHOLE); }
        panel(front + Vector3{0, -2.5f, -2.4f}, X * 1.9f, Z * 1.4f, Y, GRATE, 0.12f);
        for (float s : {-1.0f, 1.0f}) railing({front + Vector3{s * 1.9f, -2.4f, -1.2f}, front + Vector3{s * 1.9f, -2.4f, -3.8f}}, 1.2f);
        steps(front + Vector3{0, -2.5f, -3.8f}, Z * -1.0f, 1.9f, front.y - 2.6f);
    }

    // ------------------------------------------------------------------------------------------ Landing platform: ramps along x, ports along z
    void platform() {
        constexpr float R = 40; // To the corners.
        const float flat = R * std::cos(PI / 8);
        const Ring deck = octagon({0, DECK, 0}, Y, R);
        for (size_t i = 0; i < 8; ++i) { partRandom = random(); for (int k = 0; k < 4; ++k) { const float a = float(k) / 4, b = float(k + 1) / 4; const Vector3 m{0, DECK, 0}; face(Vector3Lerp(m, deck[i], a), Vector3Lerp(m, deck[(i + 1) % 8], a), Vector3Lerp(m, deck[(i + 1) % 8], b), Vector3Lerp(m, deck[i], b), {0, 0, 0}, DECKING); } }
        loft({octagon({0, DECK - 1.6f, 0}, Y, R - 1.5f), octagon({0, DECK - 0.1f, 0}, Y, R - 0.1f)}, DARK);
        for (int i = 0; i < 8; ++i) {
            const auto [out, side] = around(Y, float(i) * PI / 4);
            const auto [edge, along] = around(Y, (float(i) + 0.5f) * PI / 4);
            const auto at = [out = out, side = side](float u, float y, float d) { return side * u + Y * y + out * d; };
            const float half = R * std::sin(PI / 8);
            const bool way = std::fabs(out.x) > 0.9f, door = std::fabs(out.z) > 0.9f;
            beam(at(-half, DECK - 0.4f, flat), at(half, DECK - 0.4f, flat), 0.9f, HULL);
            beam(at(-half + 0.6f, 3.0f, flat - 2), at(half - 0.6f, 3.0f, flat - 2), 0.6f, GIRDER);
            for (int k = 0; k < 6; ++k) { const float u = -half + 1 + (2 * half - 2) * float(k) / 6, w = u + (2 * half - 2) / 6; if (door && std::fabs((u + w) / 2) < 4.5f) continue; beam(at(u, k % 2 ? 3.0f : DECK - 0.8f, flat - 1.6f), at(w, k % 2 ? DECK - 0.8f : 3.0f, flat - 1.6f), 0.36f, GIRDER); }
            // Teal and running landing lights around the edge.
            for (float u : {-0.62f, 0.0f, 0.62f}) if (!(way && u == 0.0f)) { orientedBox(at(half * u, DECK + 0.12f, flat - 0.5f), side * 1.9f, Y * 0.16f, out * 0.35f, DARK); orientedBox(at(half * u, DECK + 0.26f, flat - 0.5f), side * 1.6f, Y * 0.08f, out * 0.2f, SCREEN); light(at(half * u, DECK + 0.6f, flat - 0.5f), TEAL, 3.4f); }
            for (int k = 0; k < 2; ++k) { const Vector3 p = around(Y, (float(i) + 0.5f * float(k)) * PI / 4).first * 30 + Y * (DECK + 0.1f); lathe(p, Y, {{0.45f, 0}, {0.35f, 0.15f}, {0, 0.18f}}, 10, RUNNING); lights.push_back({now, p + Y * 0.3f, WHITE_LIGHT, 4.5f, -(float(i) + 0.5f * float(k)) / 8 - 0.001f}); }
            if (!way) for (float s : {-1.0f, 1.0f}) railing({at(s * 3.0f, DECK, flat - 0.1f), at(s * (half - 1), DECK, flat - 0.1f)}, 1.2f);
            // Legs.
            for (const auto& [p, o] : {std::pair{edge * (R - 4), edge}, {at(0, 0, flat - 5), out}}) {
                if (door && o.x == out.x && o.z == out.z) continue;
                beam({p.x, DECK - 1.2f, p.z}, {p.x, 1.4f, p.z}, 1.3f, GIRDER);
                beam(Vector3{p.x, 1.8f, p.z}, Vector3{p.x, DECK - 1.4f, p.z} - o * 7.0f, 0.5f, GIRDER);
                lathe({p.x, -0.5f, p.z}, Y, {{0, 0}, {2.5f, 0}, {2.5f, 0.8f}, {1.4f, 2.0f}, {0, 2.2f}}, 8, HULL, false);
                rivets({p.x, 0.35f, p.z}, Y, 2.4f, 10, 0.18f, PAINT);
            }
            (void)along;
            if (way) ramp(at(0, DECK, flat), out, 5.2f, DECK - 0.2f, 17);
            else if (door) {
                port(at(0, MID, PLATFORM_PORT), out, 6);
                lathe(at(0, MID, 0), out, {{TUBE, PLATFORM_PORT - 9}, {TUBE, PLATFORM_PORT - 0.9f}}, 16, HULL, false);
            } else for (float y : {4.4f, 6.6f}) pipe({at(-half + 3, y, flat - 5), at(-half + 3, y, flat - 1.0f), at(1.0f, y, flat - 1.0f), at(1.0f, y - 0.9f, flat - 1.0f), at(half - 3, y - 0.9f, flat - 1.0f), at(half - 3, y - 0.9f, flat - 5)}, y > 5 ? 0.6f : 0.4f, y > 5 ? PIPE : DARK, 12);
            if (!door) { panel(at(half - 5, 5.6f, flat - 0.9f), side * 1.7f, Y * 1.5f, out, HULL); screen(at(-half + 4, DECK - 1.6f, flat - 0.2f), side * 1.2f, Y * 0.25f, out); }
        }
        // The control cabin with the tanks, next to the crane.
        const Vector3 c{26, DECK, -20};
        lathe(c, Y, {{3.6f, 0}, {3.6f, 2.4f}, {3.2f, 2.6f}}, 8, HULL, false);
        glassRing(2.7f, 3.2f, 5.2f, 4.3f, c);
        loft({octagon(c + Y * 5.2f, Y, 4.6f), octagon(c + Y * 5.6f, Y, 4.6f), octagon(c + Y * 6.2f, Y, 2.8f)}, HULL);
        radome(c + Vector3{-0.6f, 6.2f, 0}, 0.9f);
        antenna(c + Vector3{1.4f, 6.1f, 0.8f}, 4);
        beacon(c + Vector3{1.2f, 6.1f, -1.2f}, 3);
        lathe(c + Vector3{-3.2f, 1.9f, -6.6f}, X, {{0, 0}, {1.2f, 0.1f}, {1.6f, 0.7f}, {1.6f, 5.6f}, {1.2f, 6.2f}, {0, 6.3f}}, 20, PIPE);
        for (float x : {-1.6f, 1.4f}) { band(c + Vector3{x, 1.9f, -6.6f}, X, 1.5f, 1.72f, 0.14f, PAINT, 20); box(c + Vector3{x, 0.4f, -6.6f}, {0.2f, 0.5f, 1.4f}, GIRDER); }
        railing({c + Vector3{-4.4f, 0, 4.4f}, c + Vector3{4.0f, 0, 4.4f}}, 1.2f);
        solid({0, DECK / 2 + 0.6f, 0}, {37, DECK / 2 - 0.6f, 15.3f}); solid({0, DECK / 2 + 0.6f, 0}, {15.3f, DECK / 2 - 0.6f, 37}); solid({0, DECK / 2 + 0.6f, 0}, {26.5f, DECK / 2 - 0.6f, 26.5f});
        solid(c + Y * 3, {3.8f, 3.2f, 3.8f}); solid(c + Vector3{0, 2, -6.6f}, {3.2f, 2, 1.7f});
        for (float s : {-1.0f, 1.0f}) for (int k = 0; k < 4; ++k) solid({s * (flat + 2 + 4.2f * float(k)), (DECK - 2.3f * float(k)) / 2 - 0.6f, 0}, {2.1f, (DECK - 2.3f * float(k)) / 2 - 0.6f, 5.2f});
    }
    void crane() { // Turns around y. The arm is hinged at CRANE_ELBOW.
        lathe({0, 0, 0}, Y, {{2.6f, 0}, {2.6f, 1.0f}, {2.0f, 1.2f}, {0, 1.2f}}, 24, HULL);
        band({0, 0.7f, 0}, Y, 2.5f, 2.75f, 0.2f, PAINT, 24);
        truss({0, 1.2f, 0}, {0, 13.6f, 0}, X, Z, 1.6f, 1.1f, 6, 0.4f);
        box({0, 7, 0}, {0.9f, 5.5f, 0.9f}, DARK);
        for (float s : {-1.0f, 1.0f}) { orientedBox({s * 1.3f, 14.6f, 0}, X * 0.35f, Y * 1.6f, Z * 1.5f, PAINT); lathe({s * 1.6f, 15, 0}, X * s, {{1.0f, 0}, {1.0f, 0.3f}, {0, 0.3f}}, 16, DARK); pipe({{s * 1.8f, 1.2f, 1.2f}, {s * 1.8f, 10, 1.2f}, {s * 1.4f, 13, 1.0f}}, 0.2f, PIPE, 8); }
        solid({0, 7, 0}, {1.8f, 7, 1.8f});
    }
    void craneArm() { // Reaches along +Z, with a hose and grabs at the end.
        orientedBox({0, 0.4f, 5}, X * 0.75f, Y * 0.85f, Z * 6.6f, PAINT);
        orientedBox({0, 0.2f, 15.5f}, X * 0.55f, Y * 0.6f, Z * 4.8f, PAINT);
        box({0, 0.2f, -2.6f}, {1.3f, 1.2f, 1.6f}, DARK);
        for (float s : {-0.95f, 0.95f}) { rod({s, 1.0f, -1.5f}, {s, 1.2f, 11.0f}, 0.2f, PIPE, 10); rod({s * 0.8f, 0.9f, 10.5f}, {s * 0.8f, 0.6f, 19}, 0.13f, CHROME, 8); }
        for (float z : {0.0f, 11.4f, 20.0f}) lathe({-1.0f, 0.2f, z}, X, {{0, 0}, {0.95f, 0}, {0.95f, 2.0f}, {0, 2.0f}}, 18, z == 0.0f ? DARK : RUST);
        for (int i = 0; i < 3; ++i) {
            const float x = -0.6f + 0.6f * float(i), low = -5.2f - 0.7f * float(i % 2);
            rod({x, -0.4f, 20}, {x, low, 20}, 0.11f, DARK, 8);
            lathe({x, low - 1.2f, 20}, Y, {{0, 0}, {0.16f, 0.1f}, {0.3f, 0.6f}, {0.3f, 1.1f}, {0.15f, 1.3f}}, 10, i == 1 ? PAINT : PIPE);
        }
        pipe({{0.4f, 0.8f, 12}, {0.4f, 1.4f, 14}, {0.4f, 0.4f, 21.2f}, {0.4f, -4.0f, 21.0f}, {0.2f, -5.2f, 20.4f}}, 0.18f, DARK, 8);
        flood({0, -0.6f, 18.5f}, X * 0.6f, Z * 0.3f, Y * -1.0f, 5);
        light({0, 1.4f, 20.4f}, RED_LIGHT, 3, 0.8f);
    }

    // ------------------------------------------------------------------------------------------ Refinery: ore arrives at -x and is worked up towards +x
    void refinery() {
        // The floor on its girders.
        box({8, 3.0f, 0}, {27, 0.25f, 15}, GRATE);
        for (float z : {-15.0f, -5.0f, 5.0f, 15.0f}) { truss({-19, 2.2f, z}, {35, 2.2f, z}, Z, Y, 0.35f, 0.7f, 18, 0.22f); for (float x : {-17.0f, -4.0f, 9.0f, 22.0f, 33.0f}) { box({x, 0.5f, z}, {1.3f, 1.0f, 1.3f}, HULL); box({x, 1.6f, z}, {0.8f, 0.3f, 0.8f}, PAINT); } }
        railing({{-5, 3.3f, 14.8f}, {35, 3.3f, 14.8f}, {35, 3.3f, 4.4f}}, 1.2f);
        railing({{35, 3.3f, -4.4f}, {35, 3.3f, -14.8f}, {-19, 3.3f, -14.8f}, {-19, 3.3f, -4}}, 1.2f);
        steps({-9, 3.1f, 15}, Z, 1.6f, 3.0f);
        // The hopper full of ore.
        const Vector3 h{-30, 0, 0};
        for (float x : {-5.0f, 5.0f}) for (float z : {-4.6f, 4.6f}) { beam(h + Vector3{x, 0.6f, z}, h + Vector3{x, 12, z}, 0.9f, GIRDER); box(h + Vector3{x, 0.4f, z}, {1.4f, 0.9f, 1.4f}, HULL); loop(h + Vector3{x, 1.2f, z}, Z * (z > 0 ? 1.0f : -1.0f)); }
        for (float z : {-4.6f, 4.6f}) { beam(h + Vector3{-5, 9, z}, h + Vector3{5, 9.0f, z}, 0.5f, GIRDER); beam(h + Vector3{-5, 2, z}, h + Vector3{5, 9, z}, 0.4f, GIRDER); }
        const auto square = [&](float y, float x, float z) { const float c = 0.4f; return Ring{h + Vector3{x - c, y, z}, h + Vector3{x, y, z - c}, h + Vector3{x, y, -z + c}, h + Vector3{x - c, y, -z}, h + Vector3{-x + c, y, -z}, h + Vector3{-x, y, -z + c}, h + Vector3{-x, y, z - c}, h + Vector3{-x + c, y, z}}; };
        marking = 1;
        for (const auto& [low, high] : {std::pair{square(9.5f, 2.6f, 2.4f), square(17, 8.6f, 7.4f)}, {square(17, 8.6f, 7.4f), square(17.8f, 8.8f, 7.6f)}}) for (size_t i = 0; i < 8; ++i) { partRandom = random(); face(low[i], low[(i + 1) % 8], high[(i + 1) % 8], high[i], h + Y * 13, HULL); }
        marking = 0;
        for (int i = 0; i < 70; ++i) { const float x = random(-7.4f, 7.4f), z = random(-6.2f, 6.2f), top = 18.4f - 0.16f * (std::fabs(x) + std::fabs(z)); lump(h + Vector3{x, top, z}, random(0.6f, 1.5f), ORE); }
        for (size_t i = 0; i < 8; ++i) { const Ring fill = square(16.6f, 8.2f, 7.0f); face(fill[i], fill[(i + 1) % 8], h + Y * 18, h + Y * 18, h, ORE); }
        box(h + Vector3{1.5f, 8, 0}, {2.4f, 1.6f, 2.2f}, DARK);
        flood(h + Vector3{0, 8.6f, 5.0f}, X * 0.9f, Y * 0.35f, Z, 5);
        solid(h + Vector3{0, 13.5f, 0}, {7.6f, 4.6f, 6.6f}); solid(h + Vector3{0, 5, 0}, {5.6f, 5, 5.2f});
        // The conveyor belt. The shader moves what lies on it.
        const Vector3 a{-27, 8.6f, -2}, b{-5, 19.2f, -2}, along = Vector3Normalize(b - a), lift = Vector3Normalize(Vector3CrossProduct(Z, along));
        const float run = Vector3Distance(a, b);
        orientedBox((a + b) * 0.5f, along * (run / 2), Z * 1.5f, lift * 0.14f, BELT);
        for (Vertex& v : vertices) if (v.material == BELT) v.uv = {Vector3DotProduct(v.p - a, along), v.p.z - a.z};
        for (float s : {-1.0f, 1.0f}) {
            truss(a + Z * (1.9f * s) - lift * 0.5f, b + Z * (1.9f * s) - lift * 0.5f, Z, lift, 0.2f, 0.7f, 14, 0.2f);
            for (float o : {0.8f, 1.4f}) rod(a + Z * (2.2f * s) + Y * o, b + Z * (2.2f * s) + Y * o, 0.07f, PAINT, 6);
            for (int i = 0; i < 9; ++i) { const Vector3 p = Vector3Lerp(a, b, float(i) / 8) + Z * (2.2f * s); rod(p, p + Y * 1.4f, 0.07f, PAINT, 6); }
            for (float t : {0.35f, 0.75f}) { const Vector3 p = Vector3Lerp(a, b, t) + Z * (1.9f * s); beam(p, {p.x, 0.5f, p.z}, 0.6f, GIRDER); box({p.x, 0.4f, p.z}, {1.1f, 0.8f, 1.1f}, HULL); }
        }
        for (int i = 0; i <= 12; ++i) rod(Vector3Lerp(a, b, float(i) / 12) - Z * 1.8f - lift * 0.35f, Vector3Lerp(a, b, float(i) / 12) + Z * 1.8f - lift * 0.35f, 0.2f, PIPE, 8);
        for (int i = 0; i < 4; ++i) solid(Vector3Lerp(a, b, (float(i) + 0.5f) / 4), {3.0f, 2.0f, 2.2f});
        // The control tower above the crusher.
        const Vector3 t{1, 0, -6};
        box(t + Y * 11, {6.4f, 7.6f, 5.4f}, DARK);
        for (float x : {-6.6f, 6.6f}) for (float z : {-5.6f, 5.6f}) beam(t + Vector3{x, 3.2f, z}, t + Vector3{x, 19, z}, 0.7f, GIRDER);
        for (float y : {8.0f, 13.5f}) for (float z : {-5.6f, 5.6f}) { beam(t + Vector3{-6.6f, y, z}, t + Vector3{6.6f, y, z}, 0.5f, GIRDER); beam(t + Vector3{-6.6f, y, z}, t + Vector3{6.6f, y + 5.2f, z}, 0.35f, GIRDER); }
        box(t + Y * 18.9f, {8.4f, 0.3f, 7.4f}, GRATE);
        railing({t + Vector3{-8.2f, 19.2f, 7.2f}, t + Vector3{8.2f, 19.2f, 7.2f}, t + Vector3{8.2f, 19.2f, -7.2f}}, 1.2f);
        loft({octagon(t + Y * 19.2f, Y, 5.4f), octagon(t + Y * 21.4f, Y, 5.4f)}, HULL);
        glassRing(21.4f, 5.4f, 24.6f, 7.6f, t);
        loft({octagon(t + Y * 24.6f, Y, 8.2f), octagon(t + Y * 25.2f, Y, 8.2f), octagon(t + Y * 26.2f, Y, 5.6f)}, HULL);
        railing({t + Vector3{-4.5f, 26.0f, 4.5f}, t + Vector3{4.5f, 26.0f, 4.5f}, t + Vector3{4.5f, 26.0f, -4.5f}, t + Vector3{-4.5f, 26.0f, -4.5f}, t + Vector3{-4.5f, 26.0f, 4.5f}}, 1.1f);
        radome(t + Vector3{0, 26.2f, 0}, 1.6f);
        beacon(t + Vector3{-3.4f, 26.1f, 1}, 5);
        antenna(t + Vector3{3.2f, 26.1f, 1.5f}, 5.5f);
        for (float s : {-1.0f, 1.0f}) flood(t + Vector3{s * 6.6f, 25.8f, 4.0f}, X * 0.9f, Y * 0.35f, Vector3Normalize({0, -0.5f, 1}), 6);
        solid(t + Y * 12.5f, {7.4f, 10, 6.6f}); solid(t + Y * 23.5f, {6.4f, 3, 6.4f});
        // The furnace in front: a low hall with a fat pipe, and glowing slots to cool it.
        const Vector3 f{12, 3.2f, 7};
        const auto hall = [&](float y, float x, float z) { const float c = std::min(x, z) * 0.35f; return Ring{f + Vector3{x - c, y, z}, f + Vector3{x, y, z - c}, f + Vector3{x, y, -z + c}, f + Vector3{x - c, y, -z}, f + Vector3{-x + c, y, -z}, f + Vector3{-x, y, -z + c}, f + Vector3{-x, y, z - c}, f + Vector3{-x + c, y, z}}; };
        marking = 0.4f;
        loft({hall(0, 9.2f, 6.2f), hall(4.4f, 9.2f, 6.2f), hall(8.0f, 5.6f, 3.4f), hall(8.4f, 5.2f, 3.0f)}, HULL);
        marking = 0;
        for (int i = 0; i < 9; ++i) { box(f + Vector3{2.0f + 0.62f * float(i), 2.6f, 6.6f}, {0.12f, 1.9f, 0.6f}, HULL); if (i < 8) box(f + Vector3{2.31f + 0.62f * float(i), 2.6f, 6.3f}, {0.16f, 1.7f, 0.2f}, SCREEN); }
        screen(f + Vector3{-4.0f, 3.4f, 6.25f}, X * 2.0f, Y * 0.3f, Z);
        flood(f + Vector3{-2.0f, 1.6f, 6.3f}, X * 0.8f, Y * 0.3f, Z, 4);
        pipe({f + Vector3{-4.0f, 5.0f, 0}, f + Vector3{-4.0f, 11.4f, 0}, f + Vector3{5.2f, 11.4f, 0}, f + Vector3{5.2f, 9.5f, -8}, f + Vector3{5.2f, 4.0f, -10}}, 1.35f, PIPE, 20);
        band(f + Vector3{-1.0f, 11.4f, 0}, X, 1.3f, 1.75f, 0.3f, PAINT, 24); band(f + Vector3{2.0f, 11.4f, 0}, X, 1.3f, 1.75f, 0.3f, PAINT, 24);
        solid(f + Y * 4, {9, 4.6f, 6}); solid(f + Y * 10, {6, 2.8f, 2});
        // Two big oxygen tanks and a tower of teal pipes.
        for (float x : {21.5f, 30.0f}) {
            marking = 0;
            lathe({x, 4.6f, -8}, Y, {{0, 0}, {3.0f, 0.3f}, {3.9f, 1.6f}, {3.9f, 18.0f}, {3.3f, 19.6f}, {2.0f, 20.5f}, {0, 20.8f}}, 36, PIPE);
            marking = 1; lathe({x, 10.4f, -8}, Y, {{3.93f, 0}, {3.95f, 2.4f}}, 36, HULL); marking = 0;
            for (float y : {6.4f, 14.5f, 21.8f}) band({x, y, -8}, Y, 3.8f, 4.12f, 0.16f, y > 20 ? PAINT : DARK, 36);
            for (int i = 0; i < 6; ++i) { const Vector3 out = around(Y, float(i) * PI / 3).first; beam(Vector3{x, 3.2f, -8} + out * 3.7f, Vector3{x, 7.0f, -8} + out * 3.9f, 0.5f, GIRDER); }
            pipe({{x, 25.0f, -8}, {x, 27.4f, -8}, {x - 5.2f, 27.4f, -8}, {x - 5.2f, 16, -8.5f}, {x - 5.2f, 4, -8.5f}}, 0.5f, PIPE, 14);
            for (int i = 0; i < 16; ++i) { const float p = 2 * PI * float(i) / 16, q = 2 * PI * float(i + 1) / 16; const Vector3 c{x, 24.0f, -8}; rod(c + Vector3{std::cos(p) * 3, 0.9f, std::sin(p) * 3}, c + Vector3{std::cos(q) * 3, 0.9f, std::sin(q) * 3}, 0.07f, PAINT, 5); rod(c + Vector3{std::cos(p) * 3, -0.3f, std::sin(p) * 3}, c + Vector3{std::cos(p) * 3, 0.9f, std::sin(p) * 3}, 0.06f, PAINT, 5); }
            solid({x, 14, -8}, {3.6f, 11, 3.6f});
        }
        rod({25.7f, 3.2f, -5.2f}, {25.7f, 20, -5.2f}, 0.4f, SCREEN, 12);
        truss({13.5f, 3.2f, -10}, {13.5f, 21, -10}, X, Z, 2.0f, 2.0f, 9, 0.3f);
        lathe({13.5f, 4, -10}, Y, {{0, 0}, {1.2f, 0}, {1.2f, 17.5f}, {0.7f, 18.6f}, {0, 18.6f}}, 18, PIPE);
        band({13.5f, 15, -10}, Y, 1.1f, 1.32f, 2.2f, SCREEN, 18);
        for (float y : {12.0f, 18.5f}) { box({13.5f, y, -10}, {3.0f, 0.12f, 3.0f}, GRATE); railing({{10.6f, y, -7.1f}, {16.4f, y, -7.1f}, {16.4f, y, -12.9f}, {10.6f, y, -12.9f}, {10.6f, y, -7.1f}}, 1.1f); }
        solid({13.5f, 12, -10}, {2.4f, 9, 2.4f});
        // Vessels, valves and a tangle of pipes.
        for (float x : {-3.5f, -0.5f}) { lathe({x, 5, 3.5f}, Y, {{0, 0}, {0.5f, 0.2f}, {1.2f, 1.6f}, {1.2f, 5.0f}, {0.8f, 5.7f}, {0, 5.8f}}, 18, PIPE); band({x, 10.2f, 3.5f}, Y, 1.0f, 1.3f, 0.12f, PAINT, 18); rod({x, 3.2f, 3.5f}, {x, 5.2f, 3.5f}, 0.3f, DARK, 8); }
        lathe({-5.5f, 4.8f, 9.5f}, X, {{0, 0}, {1.2f, 0.2f}, {1.5f, 0.8f}, {1.5f, 5.6f}, {1.2f, 6.2f}, {0, 6.4f}}, 20, PIPE);
        lathe({24, 5.0f, 9.0f}, X, {{0, 0}, {1.3f, 0.2f}, {1.7f, 0.9f}, {1.7f, 7.0f}, {1.3f, 7.7f}, {0, 7.9f}}, 20, PIPE);
        for (float x : {-4.4f, -0.6f, 25.5f, 30.2f}) box({x, 3.6f, x < 10 ? 9.5f : 9.0f}, {0.2f, 0.6f, 1.3f}, GIRDER);
        for (int k = 0; k < 6; ++k) {
            const float y = 4.6f + 1.5f * float(k), z = -1.2f + 0.8f * float(k % 3), r = k % 2 ? 0.34f : 0.5f;
            pipe({{8.5f, y, z - 4}, {8.5f, y, z}, {19 + float(k % 4) * 3, y, z}, {19 + float(k % 4) * 3, y + (k % 2 ? 3.0f : -1.2f), z}, {33.5f, y + (k % 2 ? 3.0f : -1.2f), z}, {33.5f, 3.2f, z}}, r, k == 2 ? PAINT : PIPE, 12);
            if (k % 2 == 0) { hoop({21 + 2 * float(k), y + 1.2f, z + 1.0f}, Z, 0.6f, 0.09f, PAINT, 14); rod({21 + 2 * float(k), y + 1.2f, z}, {21 + 2 * float(k), y + 1.2f, z + 1.0f}, 0.12f, DARK, 8); }
        }
        pipe({{-6, 14, 0.5f}, {-6, 14, 3}, {-6, 7, 3}, {-6, 7, 8}, {-6, 4, 8}}, 0.45f, PIPE, 12);
        pipe({{5, 17, -0.5f}, {5, 17, 1.6f}, {8, 17, 1.6f}, {8, 12, 1.6f}}, 0.6f, PIPE, 14);
        for (int k = 0; k < 60; ++k) { const float x = random(-16, 34), z = random(-13.5f, 13.5f); box({x, random(3.4f, 5.5f), z}, {random(0.2f, 1.0f), random(0.2f, 1.0f), random(0.2f, 0.9f)}, random() < 0.3f ? PIPE : random() < 0.2f ? PAINT : DARK); }
        for (const Vector3& p : {Vector3{-17, 3.2f, 14}, {34, 3.2f, 14}, {34, 3.2f, -14}, {-12, 3.2f, -14}}) { rod(p, p + Y * 9, 0.16f, DARK, 8); flood(p + Y * 9, X * 0.9f, Y * 0.3f, Vector3Normalize(Vector3{8 - p.x, -9, -p.z}), 6); }
        solid({8, 1.8f, 0}, {27.5f, 1.8f, 15.5f}); solid({26, 6, 9}, {5, 2.2f, 2.4f}); solid({-2, 6.5f, 5}, {5, 3.6f, 6});
        // Ports at both ends.
        for (float s : {-1.0f, 1.0f}) {
            port({s * REFINERY_PORT, MID, 0}, X * s, 4.5f);
            lathe({0, MID, 0}, X * s, {{TUBE, s > 0 ? 34.0f : 32.5f}, {TUBE, REFINERY_PORT - 0.9f}}, 16, HULL, false);
            box({s * (REFINERY_PORT - 3), 1.0f, 0}, {1.0f, 1.2f, 2.0f}, DARK);
        }
    }
    void lump(Vector3 at, float size, int material) { // A rough stone.
        const Vector3 x = Vector3Normalize({random(-1, 1), random(-1, 1), random(-1, 1)});
        const auto [out, side] = around(x, random(0, 6));
        orientedBox(at, x * (size * 0.6f), out * (size * random(0.4f, 0.6f)), side * (size * random(0.4f, 0.6f)), material);
    }

    // ------------------------------------------------------------------------------------------ Utilities
    void footing(float r) { // A low platform on four feet.
        loft({octagon({0, 1.0f, 0}, Y, r * 0.9f), octagon({0, 1.5f, 0}, Y, r), octagon({0, 2.4f, 0}, Y, r), octagon({0, 2.8f, 0}, Y, r * 0.85f)}, HULL);
        for (int i = 0; i < 4; ++i) {
            const auto [out, side] = around(Y, (float(i) + 0.5f) * PI / 2);
            beam(out * (r * 0.8f) + Y * 2.0f, out * (r * 1.5f) + Y * 1.6f, 0.8f, PAINT);
            beam(out * (r * 1.5f) + Y * 1.8f, out * (r * 1.5f) + Y * 0.5f, 0.6f, GIRDER);
            lathe(out * (r * 1.5f) - Y * 0.5f, Y, {{0, 0}, {1.2f, 0}, {1.2f, 0.7f}, {0.6f, 1.2f}, {0, 1.2f}}, 8, HULL, false);
            const auto [o, s] = around(Y, float(i) * PI / 2);
            orientedBox(o * (r * 0.72f) + Y * 3.5f, o * 0.9f, s * 1.2f, Y * 0.9f, i % 2 ? DARK : HULL);
            if (i % 2) panel(o * (r * 0.72f + 1.0f) + Y * 3.5f, s * 0.8f, Y * 0.6f, o, GRILLE); else screen(o * (r * 0.72f + 1.0f) + Y * 3.5f, s * 0.6f, Y * 0.35f, o);
            (void)side;
        }
    }
    void solarBase() {
        footing(3.6f);
        lathe({0, 2.8f, 0}, Y, {{1.7f, 0}, {1.5f, 1.0f}, {1.3f, 5.4f}, {1.6f, 5.8f}, {1.6f, 6.6f}, {0, 6.6f}}, 20, HULL);
        band({0, 8.9f, 0}, Y, 1.5f, 1.68f, 0.16f, SCREEN, 20);
        for (int i = 0; i < 4; ++i) { const Vector3 out = around(Y, (float(i) + 0.5f) * PI / 2).first; beam(out * 3.0f + Y * 2.6f, out * 1.4f + Y * 7.4f, 0.45f, GIRDER); }
        pipe({{2.4f, 3.0f, 1}, {2.4f, 4.4f, 1}, {1.2f, 5.4f, 0.6f}}, 0.3f, PIPE, 10);
        orientedBox({0, 11.0f, 0}, X * 0.8f, Y * 1.7f, Z * 0.7f, PAINT);
        lathe({-1.3f, 12.5f, 0}, X, {{0, 0}, {1.0f, 0}, {1.0f, 2.6f}, {0, 2.6f}}, 20, DARK);
        solid({0, 2, 0}, {4, 2, 4}); solid({0, 8, 0}, {1.6f, 5, 1.6f});
    }
    void solarHead() { // Two panels on an axle along x. Their face is +Y.
        rod({-3.2f, 0, 0}, {3.2f, 0, 0}, 0.4f, PIPE, 12);
        for (float s : {-1.0f, 1.0f}) table({s * 7.6f, 0.5f, 0}, 4.4f, 5.6f, 2, 2);
    }
    void table(Vector3 at, float x, float z, int nx, int nz) { // Solar cells in a yellow frame.
        box(at - Y * 0.15f, {x, 0.14f, z}, DARK);
        for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) box(at + Vector3{(float(i) + 0.5f) * 2 * x / float(nx) - x, 0.05f, (float(j) + 0.5f) * 2 * z / float(nz) - z}, {x / float(nx) - 0.12f, 0.06f, z / float(nz) - 0.12f}, SOLAR);
        for (float s : {-1.0f, 1.0f}) { beam(at + Vector3{-x, 0, s * z}, at + Vector3{x, 0, s * z}, 0.3f, PAINT); beam(at + Vector3{s * x, 0, -z}, at + Vector3{s * x, 0, z}, 0.3f, PAINT); beam(at + Vector3{s * x * 0.5f, -0.5f, -z * 0.9f}, at + Vector3{s * x * 0.5f, -0.5f, z * 0.9f}, 0.25f, GIRDER); }
    }
    void field() { // A long row of fixed panels that lean towards +z.
        for (int i = 0; i < 4; ++i) {
            const size_t first = vertices.size();
            table({0, 0, 0}, 6.4f, 4.4f, 5, 2);
            const float c = std::cos(0.5f), s = std::sin(0.5f), x = -19.8f + 13.2f * float(i);
            for (size_t k = first; k < vertices.size(); ++k) { Vertex& v = vertices[k]; v.p = {v.p.x + x, v.p.y * c - v.p.z * s + 3.6f, v.p.y * s + v.p.z * c}; v.n = {v.n.x, v.n.y * c - v.n.z * s, v.n.y * s + v.n.z * c}; }
            for (float u : {-5.0f, 5.0f}) { beam({x + u, 5.2f, -3.4f}, {x + u, 0.4f, -3.8f}, 0.35f, GIRDER); beam({x + u, 2.0f, 3.2f}, {x + u, 0.4f, 3.4f}, 0.35f, GIRDER); beam({x + u, 0.5f, -3.8f}, {x + u, 0.5f, 3.4f}, 0.3f, GIRDER); for (float z : {-3.8f, 3.4f}) box({x + u, 0.1f, z}, {0.7f, 0.35f, 0.7f}, PAINT); }
            screen({x, 0.9f, 3.6f}, X * 0.7f, Y * 0.2f, Z);
        }
        pipe({{-26, 0.5f, -4.4f}, {26, 0.5f, -4.4f}}, 0.22f, DARK, 8);
        light({26.4f, 5.4f, -3.6f}, RED_LIGHT, 2.5f, 0.5f);
        solid({0, 2.8f, 0}, {26.4f, 2.6f, 4});
    }
    void dishBase() {
        footing(4.4f);
        lathe({0, 2.8f, 0}, Y, {{3.0f, 0}, {2.6f, 1.6f}, {2.6f, 2.6f}, {2.9f, 2.8f}, {2.9f, 3.3f}, {0, 3.3f}}, 24, HULL);
        band({0, 5.2f, 0}, Y, 2.5f, 2.72f, 0.2f, SCREEN, 24);
        beacon({3.4f, 4.3f, -2.6f}, 3.0f);
        solid({0, 2.8f, 0}, {5, 2.8f, 5});
    }
    void dishYoke() { // Turns around y, and carries the hinge of the bowl.
        lathe({0, 0, 0}, Y, {{2.4f, 0}, {2.4f, 0.8f}, {0, 0.8f}}, 24, DARK);
        for (float s : {-1.0f, 1.0f}) { orientedBox({s * 1.9f, 2.2f, 0}, X * 0.4f, Y * 1.9f, Z * 1.1f, PAINT); lathe({s * 2.1f, 3.4f, 0}, X * s, {{1.0f, 0}, {1.0f, 0.5f}, {0, 0.5f}}, 18, RUST); }
        rod({-2, 3.4f, 0}, {2, 3.4f, 0}, 0.5f, PIPE, 12);
        box({0, 1.6f, -1.6f}, {1.1f, 0.8f, 0.8f}, DARK);
        flood({0, 1.7f, 1.4f}, X * 0.7f, Y * 0.25f, Z, 3);
    }
    void mast() { // A lamp on a pole.
        box({0, 0.3f, 0}, {0.8f, 0.6f, 0.8f}, PAINT);
        rod({0, 0.6f, 0}, {0, 11, 0}, 0.18f, DARK, 8);
        box({0, 1.8f, 0.4f}, {0.5f, 0.7f, 0.3f}, HULL);
        for (int i = 0; i < 4; ++i) { const auto [out, side] = around(Y, float(i) * PI / 2); flood(out * 0.5f + Y * 11.2f, side * 0.55f, Y * 0.3f, Vector3Normalize(out - Y * 0.7f), i ? 3.0f : 8.0f); }
        solid({0, 5, 0}, {0.6f, 5.5f, 0.6f});
    }
    void stores() { // Crates, barrels and a small tank.
        for (int i = 0; i < 5; ++i) { const Vector3 p{-5.0f + 2.7f * float(i), 1.3f, i % 2 ? 1.4f : -0.6f}; box(p, {1.2f, 1.2f, 1.1f}, i % 3 == 1 ? PAINT : HULL); box(p + Y * 1.25f, {1.25f, 0.1f, 1.15f}, DARK); if (i % 2) screen(p + Z * 1.15f, X * 0.5f, Y * 0.2f, Z); else panel(p + Z * 1.15f, X * 0.7f, Y * 0.6f, Z, GRILLE); }
        box({-3.6f, 3.6f, 0.2f}, {1.1f, 1.0f, 1.0f}, HULL);
        lathe({-3, 1.8f, -3.6f}, X, {{0, 0}, {1.0f, 0.1f}, {1.4f, 0.7f}, {1.4f, 5.2f}, {1.0f, 5.8f}, {0, 5.9f}}, 18, PIPE);
        for (float x : {-1.6f, 1.6f}) box({x, 0.4f, -3.6f}, {0.2f, 0.5f, 1.2f}, GIRDER);
        for (int i = 0; i < 6; ++i) lathe({5.0f + 1.1f * float(i % 3), 0, -2.8f + 1.2f * float(i / 3)}, Y, {{0, 0}, {0.5f, 0}, {0.5f, 1.5f}, {0, 1.5f}}, 12, i % 3 ? PAINT : PIPE);
        solid({1, 1.5f, -1}, {7, 1.5f, 4});
    }
    void rover() { // Drives towards +Z on six wheels.
        box({0, 1.5f, 0}, {1.3f, 0.35f, 2.9f}, DARK);
        marking = 0.6f; box({0, 2.1f, -1.0f}, {1.4f, 0.35f, 1.8f}, HULL); marking = 0;
        loft({slab({0, 1.9f, 1.8f}, 1.3f, 1.2f), slab({0, 3.1f, 1.6f}, 1.1f, 0.8f)}, BRIDGE);
        box({0, 3.2f, 1.5f}, {1.2f, 0.12f, 1.0f}, HULL);
        for (int i = 0; i < 3; ++i) box({-0.8f + 0.8f * float(i), 2.8f, -1.2f - 0.6f * float(i % 2)}, {0.36f, 0.4f, 0.6f}, i == 1 ? PAINT : DARK);
        for (float s : {-1.0f, 1.0f}) { orientedBox({s * 0.8f, 1.7f, 3.0f}, X * 0.25f, Y * 0.16f, Z * 0.06f, LAMP); beam({s * 1.6f, 1.2f, -2}, {s * 1.6f, 1.2f, 2}, 0.2f, GIRDER); light({s * 0.8f, 1.7f, 3.3f}, WHITE_LIGHT, 3); }
        beacon({0.8f, 3.3f, 1.1f}, 0.9f);
        antenna({-0.9f, 2.4f, -2.4f}, 3);
    }
    void wheel() { // Turns around x.
        lathe({-0.35f, 0, 0}, X, {{0, 0.1f}, {0.35f, 0}, {0.62f, 0}, {0.72f, 0.1f}, {0.72f, 0.6f}, {0.62f, 0.7f}, {0.35f, 0.7f}, {0, 0.6f}}, 18, DARK);
        for (int i = 0; i < 14; ++i) { const auto [out, side] = around(X, 2 * PI * float(i) / 14); orientedBox(out * 0.74f, out * 0.06f, side * 0.07f, X * 0.36f, GIRDER); }
        for (float s : {-0.38f, 0.38f}) lathe({s, 0, 0}, X * (s > 0 ? 1.0f : -1.0f), {{0.3f, 0}, {0.3f, 0.06f}, {0, 0.06f}}, 12, PAINT);
    }
    static Ring slab(Vector3 at, float x, float z) {
        const float c = 0.2f;
        return {at + Vector3{x - c, 0, z}, at + Vector3{x, 0, z - c}, at + Vector3{x, 0, -z + c}, at + Vector3{x - c, 0, -z}, at + Vector3{-x + c, 0, -z}, at + Vector3{-x, 0, -z + c}, at + Vector3{-x, 0, z - c}, at + Vector3{-x + c, 0, z}};
    }
};

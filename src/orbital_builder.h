// Builds four satellites and a space station in the style of the ship. Each is made of parts that can move on their own; where a part
// goes is worked out in satellites.cpp. Every part has the origin where it turns. +Y is up, and one unit is a metre before scaling.
#pragma once
#include "machine_builder.h"

class OrbitalBuilder : public MachineBuilder {
public:
    enum Part {
        ATLAS_BODY, ATLAS_MOUNT, ATLAS_DISH, ATLAS_PANEL,
        ARGUS_BODY, ARGUS_LENS, ARGUS_RING, ARGUS_RADIATOR, ARGUS_CAMERA,
        VULCAN_BODY, VULCAN_SHOULDER, VULCAN_UPPER, VULCAN_FORE, VULCAN_HAND, VULCAN_CLAW, VULCAN_EYES,
        PIONEER_BODY, PIONEER_BOOM_1, PIONEER_BOOM_2, PIONEER_BOOM_3,
        HORIZON_SPINDLE, HORIZON_RING, HORIZON_SPOKES, HORIZON_COLLAR,
        PARTS
    };

    // Where the joints are.
    static constexpr Vector3 ATLAS_PIVOT{0, 9.4f, 0}, ATLAS_WING{11.6f, 0.2f, 0}, VULCAN_ARM{8.6f, 0.4f, 5.4f}, ARGUS_HINGE{0, 7.6f, -3};
    static constexpr float UPPER_ARM = 7.5f, FORE_ARM = 6.5f, BOOM_START = 7.6f, BOOM = 7.0f;
    static constexpr float RING_RADIUS = 37.5f, SPINDLE = 41, COLLAR_Z = 5.1f;

    // Everything except sending it to the graphics card, so that it can run on any thread.
    void build(Part part) {
        now = part;
        state = 4711u + 977u * uint32_t(part);
        switch (part) {
        case ATLAS_BODY: atlasBody(); break;
        case ATLAS_MOUNT: atlasMount(); break;
        case ATLAS_DISH: atlasDish(); break;
        case ATLAS_PANEL: atlasPanel(); break;
        case ARGUS_BODY: argusBody(); break;
        case ARGUS_LENS: argusLens(); break;
        case ARGUS_RING: argusRing(); break;
        case ARGUS_RADIATOR: argusRadiator(); break;
        case ARGUS_CAMERA: argusCamera(); break;
        case VULCAN_BODY: vulcanBody(); break;
        case VULCAN_SHOULDER: shoulder(); break;
        case VULCAN_UPPER: armPiece(UPPER_ARM, 1.0f); break;
        case VULCAN_FORE: armPiece(FORE_ARM, 0.8f); break;
        case VULCAN_HAND: hand(); break;
        case VULCAN_CLAW: claw(); break;
        case VULCAN_EYES: eyes(); break;
        case PIONEER_BODY: pioneerBody(); break;
        case PIONEER_BOOM_1: boom(0); break;
        case PIONEER_BOOM_2: boom(1); break;
        case PIONEER_BOOM_3: boom(2); break;
        case HORIZON_SPINDLE: horizonSpindle(); break;
        case HORIZON_RING: horizonRing(); break;
        case HORIZON_SPOKES: horizonSpokes(); break;
        default: horizonCollar(); break;
        }
        shade(part >= HORIZON_SPINDLE ? 0.42f : 0.3f, 4.2f);
    }

private:
    // ------------------------------------------------------------------------------------------ Atlas, for radio
    void atlasBody() {
        loft({octagon({0, -7.6f, 0}, Y, 4.2f), octagon({0, -6.0f, 0}, Y, 7.6f), octagon({0, -4.4f, 0}, Y, 9.3f), octagon({0, 3.0f, 0}, Y, 9.3f), octagon({0, 4.0f, 0}, Y, 9.0f)}, DARK);
        for (int i = 0; i < 8; ++i) {
            const auto [out, side] = around(Y, float(i) * PI / 4);
            const auto [edge, ignored] = around(Y, (float(i) + 0.5f) * PI / 4);
            const auto at = [out = out, side = side](float u, float y, float d) { return side * u + Y * y + out * d; };
            beam(edge * 10.6f + Y * -4.2f, edge * 10.6f + Y * 3.2f, 0.75f, GIRDER);
            beam(edge * 10.6f + Y * -4.2f, edge * 5.4f + Y * -7.4f, 0.6f, GIRDER);
            for (float y : {-4.2f, 3.2f}) { orientedBox(edge * 10.75f + Y * y, edge * 0.35f, around(Y, (float(i) + 0.5f) * PI / 4).second * 0.65f, Y * 0.65f, RUST); beam(at(-4.1f, y, 9.75f), at(4.1f, y, 9.75f), 0.55f, i % 2 ? GIRDER : HULL); }
            if (i % 2 == 0) { // Closed sides with instruments.
                panel(at(0, -0.5f, 9.7f), side * 3.0f, Y * 3.5f, out, HULL, 0.45f);
                orientedBox(at(0, -5.6f, 8.3f), side * 2.4f, Vector3Normalize(Y * 3.0f + out * 3.4f) * 1.7f, Vector3Normalize(out * 3.0f - Y * 3.4f) * 0.35f, HULL);
                if (i % 4 == 0) { // Here the solar panels are mounted.
                    lathe(at(0, ATLAS_WING.y, 9.9f), out, {{2.3f, 0}, {2.3f, 0.5f}, {1.8f, 0.7f}, {1.8f, 1.2f}, {1.3f, 1.3f}, {1.3f, 1.9f}, {0, 1.9f}}, 24, DARK);
                    rivets(at(0, ATLAS_WING.y, 10.5f), out, 2.1f, 10, 0.16f);
                } else {
                    for (int row = 0; row < 4; ++row) screen(at(0, 2.0f - 1.15f * float(row), 10.2f), side * (row ? 0.75f : 1.3f), Y * 0.36f, out);
                    panel(at(1.9f, -2.9f, 10.2f), side * 0.6f, Y * 0.8f, out, DARK);
                }
                screen(at(0, -4.0f, 10.1f), side * 1.3f, Y * 0.25f, out);
                loop(at(2.2f, -5.0f, 9.5f), Vector3Normalize(out - Y));
            } else { // Open sides full of pipes.
                for (int k = 0; k < 4; ++k) {
                    const float y = 2.2f - 1.25f * float(k);
                    pipe({at(-3.6f, y, 9.0f), at(-3.2f, y, 9.9f), at(k % 2 ? 1.0f : 3.0f, y, 9.9f), at(k % 2 ? 1.0f : 3.4f, y - 0.9f, 9.9f), at(3.7f, y - 0.9f, 9.2f)}, k % 2 ? 0.26f : 0.38f, k == 2 ? PAINT : PIPE, 12);
                }
                if (i % 4 == 1) {
                    beam(at(-3.6f, -3.8f, 10.0f), at(3.6f, 2.8f, 10.0f), 0.32f, GIRDER);
                    beam(at(3.6f, -3.8f, 10.0f), at(-3.6f, 2.8f, 10.0f), 0.32f, GIRDER);
                    panel(at(0, -0.5f, 10.1f), side * 0.6f, Y * 0.6f, out, RUST);
                }
                lathe(at(-2.4f, -3.2f, 9.8f), side, {{0, 0}, {0.6f, 0}, {0.85f, 0.25f}, {0.85f, 4.4f}, {0.6f, 4.65f}, {0, 4.65f}}, 20, PAINT);
                for (float u : {-1.6f, 0.0f, 1.6f}) band(at(u, -3.2f, 9.8f), side, 0.8f, 0.92f, 0.1f, DARK, 20);
                for (int k = 0; k < 9; ++k) orientedBox(at(random(-3.6f, 3.6f), random(-3.8f, 2.8f), 9.1f), side * random(0.2f, 0.7f), Y * random(0.2f, 0.6f), out * random(0.2f, 0.5f), random() < 0.3f ? PIPE : DARK);
            }
            // The walkway on top.
            panel(at(0, 4.1f, 8.3f), side * 4.0f, out * 1.6f, Y, DARK, 0.15f);
            railing({at(-4.1f, 4.2f, 9.9f), at(4.1f, 4.2f, 9.9f)}, 1.1f);
        }
        lathe({0, -8.6f, 0}, Y, {{0, 0}, {2.9f, 0}, {3.9f, 0.5f}, {4.2f, 1.2f}}, 32, DARK);
        band({0, -8.1f, 0}, Y, 3.0f, 4.1f, 0.22f, SCREEN);
        light({0, -9.0f, 0}, TEAL, 7);
        lathe({0, 4.0f, 0}, Y, {{6.2f, 0}, {6.2f, 0.9f}, {5.0f, 1.0f}, {5.0f, 1.8f}, {0, 1.8f}}, 36, DARK);
        rivets({0, 4.5f, 0}, Y, 6.2f, 24, 0.2f);
        beacon({-7.0f, 4.2f, 6.2f}, 5.5f);
        antenna({-7.8f, 4.2f, 4.6f}, 8);
        antenna({7.6f, 4.2f, -5.4f}, 7);
        antenna({6.4f, 4.2f, 6.8f}, 5);
        radome({-5.6f, 4.2f, 7.4f}, 0.7f);
        radome({7.8f, 4.2f, 4.6f}, 0.6f);
        light({10.9f, 3.4f, 0}, GREEN_LIGHT, 3, 0.5f);
        light({-10.9f, 3.4f, 0}, RED_LIGHT, 3, 0.5f);
    }
    void atlasMount() { // Turns the dish to the sides. The origin is in the middle of the axle.
        lathe({0, -3.6f, 0}, Y, {{4.6f, 0}, {4.6f, 0.8f}, {3.9f, 1.0f}, {0, 1.0f}}, 36, HULL);
        band({0, -3.2f, 0}, Y, 4.5f, 4.75f, 0.14f, PAINT);
        for (float s : {-1.0f, 1.0f}) {
            beam({s * 2.9f, -2.7f, -1.6f}, {s * 2.9f, 0, 0}, 0.8f, GIRDER);
            beam({s * 2.9f, -2.7f, 1.6f}, {s * 2.9f, 0, 0}, 0.8f, GIRDER);
            lathe({s * 2.4f, 0, 0}, X * s, {{0, 0}, {1.1f, 0}, {1.1f, 1.0f}, {0.7f, 1.2f}, {0, 1.2f}}, 20, RUST);
            pipe({{s * 1.4f, -2.7f, 2.4f}, {s * 1.4f, -1.3f, 2.4f}, {s * 1.4f, -0.4f, 1.2f}}, 0.22f, PIPE, 10);
        }
        rod({-3.4f, 0, 0}, {3.4f, 0, 0}, 0.55f, PIPE, 16);
        box({0, -2.1f, -2.2f}, {1.2f, 0.6f, 0.8f}, HULL);
    }
    static float dishAt(float r) { return 1.6f + 6.4f * (r / 19) * (r / 19); }
    void atlasDish() {
        std::vector<Vector2> bowl;
        for (int i = 0; i <= 20; ++i) { const float r = 19 * float(i) / 20; bowl.push_back({r, dishAt(r)}); }
        lathe({0, 0, 0}, Y, bowl, 72, DISH);
        marking = 1;
        lathe({0, 0, 0}, Y, {{18.9f, dishAt(19) - 0.7f}, {19.4f, dishAt(19) - 0.7f}, {19.4f, dishAt(19) + 0.7f}, {18.9f, dishAt(19) + 0.7f}, {18.9f, dishAt(19) - 0.7f}}, 72, HULL);
        marking = 0;
        constexpr int RIBS = 18;
        for (int i = 0; i < RIBS; ++i) { // The frame below, and thin ribs inside.
            const auto point = [&](int k, float r, float below) { return around(Y, 2 * PI * float(k) / RIBS).first * r + Y * (dishAt(r) - below); };
            const float stops[] = {2.0f, 7.0f, 12.0f, 16.0f, 19.2f}, deep[] = {1.5f, 1.9f, 1.8f, 1.3f, 0.3f};
            for (int k = 0; k < 4; ++k) {
                beam(point(i, stops[k], deep[k]), point(i, stops[k + 1], deep[k + 1]), 0.24f, GIRDER);
                rod(point(i, stops[k], -0.05f), point(i, stops[k + 1], -0.05f), 0.07f, RUST, 5);
                if (k) { beam(point(i, stops[k], deep[k]), point(i + 1, stops[k], deep[k]), 0.2f, GIRDER); beam(point(i, stops[k], deep[k]), point(i, stops[k] + 1.5f, 0.1f), 0.16f, GIRDER); }
                if (k > 1) beam(point(i, stops[k], deep[k]), point(i + 1, stops[k + 1], deep[k + 1]), 0.14f, GIRDER);
            }
            if (i % 2 == 0) { const auto [out, side] = around(Y, 2 * PI * float(i) / RIBS); orientedBox(out * 19.4f + Y * dishAt(19), out * 0.3f, side * 0.45f, Y * 0.95f, i % 4 ? DARK : RUST); }
        }
        lathe({0, 0, 0}, Y, {{0, -0.6f}, {2.4f, -0.6f}, {3.0f, 0.4f}, {3.0f, 1.4f}}, 28, DARK);
        lathe({0, 0, 0}, Y, {{3.2f, 1.7f}, {3.2f, 2.2f}, {2.2f, 2.5f}, {1.2f, 2.6f}, {1.0f, 3.4f}, {0, 3.4f}}, 28, DARK);
        rivets({0, 2.3f, 0}, Y, 2.7f, 12, 0.18f);
        for (int i = 0; i < 3; ++i) { // The receiver stands on three legs.
            const Vector3 out = around(Y, 2 * PI * (float(i) + 0.25f) / 3).first, foot = out * 11.5f + Y * dishAt(11.5f), top = out * 1.5f + Y * 14.5f;
            rod(foot, top, 0.34f, DARK, 10);
            for (float t : {0.14f, 0.5f, 0.86f}) lathe(Vector3Lerp(foot, top, t), Vector3Normalize(top - foot), {{0.3f, -0.7f}, {0.48f, -0.7f}, {0.48f, 0.7f}, {0.3f, 0.7f}}, 12, t == 0.5f ? PAINT : RUST);
            lathe(foot - Y * 0.2f, Y, {{1.0f, 0}, {1.0f, 0.4f}, {0.6f, 0.9f}, {0, 0.9f}}, 14, DARK);
        }
        lathe({0, 12.6f, 0}, Y, {{0, 0}, {1.2f, 0}, {1.5f, 0.5f}, {1.5f, 1.0f}, {2.0f, 1.3f}, {2.0f, 2.9f}, {1.6f, 3.2f}, {1.6f, 3.9f}, {1.0f, 4.1f}, {0.9f, 4.7f}, {0, 4.7f}}, 28, HULL);
        band({0, 13.1f, 0}, Y, 1.3f, 1.56f, 0.2f, SCREEN);
        band({0, 14.7f, 0}, Y, 1.9f, 2.15f, 0.12f, PAINT);
        dome({0, 17.2f, 0}, 0.75f, WHITE_DOME);
        for (float s : {-1.0f, 1.0f}) antenna({s * 1.3f, 16.4f, 0}, 2.2f);
        light({0, 12.2f, 0}, TEAL, 6);
        light({0, dishAt(19) + 0.8f, 19.4f}, RED_LIGHT, 3, 0.8f);
        light({0, dishAt(19) + 0.8f, -19.4f}, RED_LIGHT, 3, 0.8f);
    }
    void atlasPanel() { // Reaches along +X from the joint.
        rod({0, 0, 0}, {3.0f, 0, 0}, 0.55f, DARK, 14);
        box({2.6f, 0, 0}, {0.4f, 0.4f, 2.0f}, RUST);
        box({9.4f, -0.12f, 0}, {6.6f, 0.2f, 4.6f}, DARK);
        for (int i = 0; i < 3; ++i) for (float s : {-1.0f, 1.0f}) box({5.0f + 4.4f * float(i), 0.14f, s * 2.3f}, {2.1f, 0.08f, 2.15f}, SOLAR);
        for (float s : {-1.0f, 0.0f, 1.0f}) beam({2.8f, 0.12f, s * 4.6f}, {16.0f, 0.12f, s * 4.6f}, s == 0 ? 0.22f : 0.42f, PIPE);
        for (int i = 0; i < 4; ++i) beam({2.8f + 4.4f * float(i), 0.12f, -4.6f}, {2.8f + 4.4f * float(i), 0.12f, 4.6f}, i % 3 ? 0.22f : 0.42f, i % 3 ? PIPE : GIRDER);
        for (int i = 0; i < 4; ++i) for (float s : {-1.0f, 0.0f, 1.0f}) box({2.8f + 4.4f * float(i), 0.15f, s * 4.6f}, {0.3f, 0.26f, 0.3f}, RUST);
        for (float s : {-1.0f, 1.0f}) { beam({3.0f, -0.5f, s * 0.8f}, {15.6f, -0.5f, s * 3.6f}, 0.26f, GIRDER); box({16.4f, 0, s * 2.4f}, {0.4f, 0.4f, 1.1f}, PAINT); screen({16.85f, 0, s * 2.4f}, Z * 0.5f, Y * 0.2f, X); }
        light({16.8f, 0, 4.4f}, WHITE_LIGHT, 2.5f, 0.5f);
    }

    // ------------------------------------------------------------------------------------------ Argus, the telescope. It looks along +Z.
    void plateArc(float from, float to, float begin, float end, float radius, int material) { // A curved plate on the barrel.
        const int steps = std::max(int((end - begin) * radius / 0.9f), 2);
        for (int i = 0; i < steps; ++i) {
            const Vector3 a = around(Z, Lerp(begin, end, float(i) / float(steps))).first * radius, b = around(Z, Lerp(begin, end, float(i + 1) / float(steps))).first * radius;
            face(a + Z * from, b + Z * from, b + Z * to, a + Z * to, {0, 0, (from + to) / 2}, material);
        }
        partRandom = random();
        for (float z : {from, to}) beam(around(Z, begin).first * radius + Z * z, around(Z, end).first * radius + Z * z, 0.05f, DARK);
    }
    void argusBody() {
        // The shade around the opening.
        marking = 0.4f;
        lathe({0, 0, 0}, Z, {{7.6f, 10.5f}, {7.9f, 13.0f}, {8.9f, 19.0f}, {9.0f, 19.4f}}, 48, HULL, false);
        marking = 0;
        lathe({0, 0, 0}, Z, {{9.0f, 19.4f}, {8.7f, 19.4f}, {8.4f, 17.0f}, {7.7f, 16.8f}}, 48, HULL);
        lathe({0, 0, 0}, Z, {{7.8f, 17.2f}, {7.5f, 17.2f}, {7.1f, 14.2f}, {6.6f, 14.0f}}, 48, HULL);
        lathe({0, 0, 0}, Z, {{6.8f, 14.6f}, {6.5f, 14.6f}, {6.2f, 11.0f}, {6.0f, 7.0f}}, 48, DARK);
        for (int i = 0; i < 24; ++i) { const auto [out, side] = around(Z, 2 * PI * float(i) / 24); beam(out * 8.35f + Z * 17.0f, out * 8.75f + Z * 19.3f, 0.12f, RUST); (void)side; }
        for (int i = 0; i < 4; ++i) {
            const auto [out, side] = around(Z, PI / 4 + float(i) * PI / 2);
            orientedBox(out * 8.2f + Z * 18.2f, side * 0.7f, Z * 0.5f, out * 0.2f, DARK);
            for (float s : {-0.35f, 0.35f}) orientedBox(out * 7.98f + side * s + Z * 18.2f, side * 0.25f, Z * 0.3f, out * 0.05f, LAMP);
            light(out * 7.4f + Z * 18.4f, WHITE_LIGHT, 3.5f);
        }
        // The barrel.
        lathe({0, 0, 0}, Z, {{6.4f, 10.5f}, {6.4f, 5.2f}, {6.1f, 5.0f}, {6.1f, -13.8f}}, 48, DARK);
        plateArc(8.2f, 10.2f, 0, 2 * PI, 6.75f, FOIL);
        for (float s : {-1.0f, 1.0f}) { // Gold foil high on both flanks.
            const float gold = angleOf({s * 0.8f, 0.6f, 0}), other = angleOf({s * 0.8f, -0.6f, 0});
            plateArc(-0.2f, 4.4f, gold - 0.55f, gold + 0.55f, 6.6f, FOIL);
            plateArc(-0.2f, 4.4f, other - 0.95f, other + 0.60f, 6.5f, HULL);
        }
        marking = 1;
        plateArc(-12.0f, -5.6f, -0.65f, 0.65f, 6.55f, HULL);
        plateArc(-12.0f, -5.6f, PI - 0.65f, PI + 0.65f, 6.55f, HULL);
        marking = 0;
        plateArc(-12.0f, -5.6f, 0.65f, PI - 0.65f, 6.5f, HULL);
        plateArc(-12.0f, -5.6f, PI + 0.65f, 2 * PI - 0.65f, 6.5f, HULL);
        for (float z : {-12.2f, -5.4f, -0.4f, 4.6f}) { band({0, 0, z}, Z, 6.2f, 6.95f, 0.24f, GIRDER, 48); rivets({0, 0, z}, Z, 6.95f, 28, 0.14f); }
        // Two heavy hoops with bars between them hold the shade.
        for (float z : {5.6f, 13.6f}) {
            const float r = z > 10 ? 8.6f : 7.5f;
            band({0, 0, z}, Z, r - 0.5f, r, 0.35f, GIRDER, 48);
            for (int i = 0; i < 8; ++i) { const auto [out, side] = around(Z, (float(i) + 0.5f) * PI / 4); orientedBox(out * r + Z * z, side * 0.8f, Z * 0.6f, out * 0.35f, RUST); }
        }
        for (int i = 0; i < 8; ++i) {
            const auto at = [&](float turn, float r, float z) { return around(Z, (turn + 0.5f) * PI / 4).first * r + Z * z; };
            beam(at(float(i), 7.5f, 5.6f), at(float(i), 8.6f, 13.6f), 0.42f, GIRDER);
            if (i % 2) beam(at(float(i), 7.5f, 5.6f), at(float(i) + 1, 8.4f, 13.4f), 0.26f, GIRDER);
        }
        for (int i = 0; i < 4; ++i) { const Vector3 out = around(Z, float(i) * PI / 2).first; loop(out * 8.5f + Z * 13.6f, out); loop(out * 7.4f + Z * 5.6f, out); }
        // Machinery in the gap between the plates.
        for (int i = 0; i < 10; ++i) {
            const auto [out, side] = around(Z, 2 * PI * (float(i) + 0.3f) / 10);
            lathe(out * 6.5f + Z * -5.2f, Z, {{0, 0}, {0.4f, 0}, {0.5f, 0.2f}, {0.5f, 4.2f}, {0.4f, 4.4f}, {0, 4.4f}}, 12, i % 4 == 1 ? PAINT : i % 4 == 3 ? DARK : PIPE);
            if (i % 3 == 0) { beam(out * 7.0f + side * -1.6f + Z * -5.0f, out * 7.0f + side * 1.6f + Z * -0.8f, 0.24f, GIRDER); beam(out * 7.0f + side * 1.6f + Z * -5.0f, out * 7.0f + side * -1.6f + Z * -0.8f, 0.24f, GIRDER); }
        }
        for (float s : {-1.0f, 1.0f}) { // Bent pipes, a tank and a box on both flanks.
            pipe({{s * 6.2f, 1.6f, 5.0f}, {s * 7.3f, 1.6f, 4.6f}, {s * 7.3f, 1.6f, 2.4f}, {s * 7.3f, -0.6f, 2.4f}, {s * 7.3f, -0.6f, -1.6f}, {s * 7.2f, 1.2f, -1.6f}, {s * 6.2f, 1.2f, -2.0f}}, 0.36f, PIPE, 14);
            pipe({{s * 6.9f, -1.8f, 5.0f}, {s * 6.9f, -1.8f, -8.0f}, {s * 6.4f, -1.8f, -13.0f}}, 0.17f, PAINT, 8);
            pipe({{s * 6.6f, 2.6f, 5.0f}, {s * 6.6f, 2.6f, -13.0f}}, 0.22f, DARK, 8);
            box({s * 6.9f, 0.8f, 0.6f}, {0.6f, 1.0f, 1.2f}, HULL);
            lathe({s * 6.95f, -1.0f, -5.0f}, Z, {{0, 0}, {0.45f, 0}, {0.62f, 0.2f}, {0.62f, 2.8f}, {0.45f, 3.0f}, {0, 3.0f}}, 16, PAINT);
            panel({s * 6.75f, 0.9f, -8.0f}, Z * 1.2f, Y * 0.45f, X * s, GRILLE);
            screen({s * 6.75f, 1.6f, -3.2f}, Z * 0.5f, Y * 0.2f, X * s);
            pipe({{s * 6.4f, 2.0f, -11.8f}, {s * 8.0f, 2.0f, -12.4f}, {s * 8.0f, 2.0f, -14.8f}, {s * 7.0f, 2.0f, -15.4f}}, 0.45f, PIPE, 14);
            pipe({{s * 6.4f, -2.6f, -11.8f}, {s * 7.8f, -2.6f, -12.4f}, {s * 7.8f, -2.6f, -14.8f}, {s * 7.0f, -2.6f, -15.4f}}, 0.38f, PIPE, 14);
        }
        // The service module at the back.
        lathe({0, 0, 0}, Z, {{6.0f, -13.4f}, {5.4f, -14.0f}, {5.4f, -14.8f}}, 40, DARK);
        loft({octagon({0, 0, -14.6f}, Z, 7.4f), octagon({0, 0, -15.6f}, Z, 8.2f), octagon({0, 0, -20.0f}, Z, 8.2f), octagon({0, 0, -21.6f}, Z, 6.6f)}, HULL);
        for (int i = 0; i < 8; ++i) {
            const auto [out, side] = around(Z, float(i) * PI / 4);
            const float d = 7.65f;
            beam(out * 7.7f + side * 3.1f + Z * -15.6f, out * 7.7f + side * 3.1f + Z * -20.0f, 0.3f, RUST);
            if (i % 2 == 0) { screen(out * d + side * -1.6f + Z * -17.0f, side * 0.5f, Z * 0.6f, out); flood(out * d + side * 1.4f + Z * -18.6f, side * 0.7f, Z * 0.45f, out, 3.5f); }
            else panel(out * d + Z * -17.8f, side * 1.4f, Z * 1.3f, out, i % 4 == 1 ? DARK : HULL);
        }
        for (float s : {-1.0f, 1.0f}) { loop({s * 6.4f, 0, -21.0f}, Vector3Normalize({s, 0, -0.7f})); for (float y : {-0.9f, 0.0f, 0.9f}) rod({s * 8.5f, y, -15.4f}, {s * 8.5f, y, -13.2f}, 0.08f, PAINT, 6); for (float z : {-15.4f, -14.3f, -13.2f}) rod({s * 8.5f, -0.9f, z}, {s * 8.5f, 0.9f, z}, 0.08f, PAINT, 6); }
        lathe({0, 0, -21.5f}, Z * -1.0f, {{2.6f, 0}, {2.6f, 0.5f}, {1.8f, 0.7f}, {1.5f, 0.3f}, {0, 0.3f}}, 28, DARK);
        lathe({0, 0, -21.85f}, Z * -1.0f, {{0, 0}, {1.4f, 0}}, 24, SCREEN);
        light({0, 0, -22.6f}, TEAL, 5);
        box({0, 7.9f, -15.9f}, {2.6f, 0.4f, 0.9f}, DARK);
        beacon({0.9f, 7.6f, -19.4f}, 3.2f);
        radome({-1.6f, 7.6f, -19.2f}, 0.7f);
        light({8.6f, 0, -20}, GREEN_LIGHT, 3, 0.5f);
        light({-8.6f, 0, -20}, RED_LIGHT, 3, 0.5f);
        bolted(50, Z, 6.55f, -11.8f, -5.8f, 0.5f);
    }
    void argusLens() { // Slides to and fro to focus.
        lathe({0, 0, 0}, Z, {{6.0f, 8.6f}, {6.0f, 11.2f}, {5.6f, 11.6f}, {5.3f, 11.4f}, {5.2f, 10.6f}}, 48, DARK);
        band({0, 0, 11.3f}, Z, 5.4f, 5.75f, 0.1f, SCREEN, 48);
        std::vector<Vector2> glass;
        for (int i = 0; i <= 10; ++i) { const float r = 5.25f * float(i) / 10; glass.push_back({r, 11.7f - 1.1f * (r / 5.25f) * (r / 5.25f)}); }
        lathe({0, 0, 0}, Z, glass, 48, LENS);
    }
    void argusRing() { // Filters and instruments that turn around the barrel.
        band({0, 0, 7.1f}, Z, 6.3f, 7.0f, 0.55f, PIPE, 48);
        for (int i = 0; i < 12; ++i) {
            const auto [out, side] = around(Z, 2 * PI * float(i) / 12);
            orientedBox(out * 7.0f + Z * 7.1f, side * (i % 3 ? 0.5f : 1.0f), Z * 0.5f, out * (i % 3 ? 0.3f : 0.55f), i % 3 == 0 ? HULL : i % 3 == 1 ? DARK : RUST);
            if (i % 3 == 0) screen(out * 7.6f + Z * 7.1f, side * 0.5f, Z * 0.2f, out);
        }
    }
    void argusRadiator() { // On top, hinged at its front edge. The one below is the same, turned over.
        box({0, 0.75f, 0}, {3.3f, 0.12f, 6.6f}, DARK);
        for (int i = 0; i < 17; ++i) box({-3.2f + 0.4f * float(i), 1.0f, 0}, {0.07f, 0.28f, 6.5f}, GRILLE);
        for (float s : {-1.0f, 1.0f}) { beam({s * 3.5f, 0.9f, -6.8f}, {s * 3.5f, 0.9f, 6.8f}, 0.42f, PIPE); rod({s * 3.5f, 0.9f, 6.2f}, {s * 2.2f, -0.6f, 8.0f}, 0.26f, PAINT, 10); rod({s * 3.5f, 0.9f, -6.2f}, {s * 2.2f, -0.6f, -7.6f}, 0.2f, PIPE, 10); box({s * 3.5f, 0.9f, 6.8f}, {0.4f, 0.4f, 0.4f}, RUST); box({s * 3.5f, 0.9f, -6.8f}, {0.4f, 0.4f, 0.4f}, RUST); }
        for (float z : {-6.8f, -2.3f, 2.3f, 6.8f}) beam({-3.5f, 1.15f, z}, {3.5f, 1.15f, z}, 0.3f, std::fabs(z) > 5 ? PAINT : GIRDER);
    }
    void argusCamera() { // A small camera that looks around.
        rod({0, 0, 0}, {0, 0.7f, 0}, 0.5f, DARK, 14);
        box({0, 1.4f, 0}, {1.1f, 0.75f, 1.0f}, DARK);
        screen({0, 1.5f, 1.05f}, X * 0.8f, Y * 0.35f, Z);
        box({0, 2.25f, 0}, {1.25f, 0.14f, 1.1f}, HULL);
        flood({0, 2.6f, 0.5f}, X * 0.7f, Y * 0.2f, Z, 3);
        railing({{-1.4f, 0.1f, 1.4f}, {1.4f, 0.1f, 1.4f}, {1.4f, 0.1f, -1.2f}, {-1.4f, 0.1f, -1.2f}, {-1.4f, 0.1f, 1.4f}}, 0.9f);
    }

    // ------------------------------------------------------------------------------------------ Vulcan, the repair machine. It works towards +Z.
    void vulcanBody() {
        constexpr float L = 10.5f, H = 4.2f, D = 4.0f;
        for (float y : {-H, H}) for (float z : {-D, D}) beam({-L, y, z}, {L, y, z}, 0.75f, GIRDER);
        for (float x : {-L, 0.0f, L}) {
            for (float z : {-D, D}) beam({x, -H, z}, {x, H, z}, 0.7f, GIRDER);
            for (float y : {-H, H}) { beam({x, y, -D}, {x, y, D}, 0.6f, GIRDER); for (float z : {-D, D}) { box({x, y, z}, {0.75f, 0.75f, 0.5f}, RUST); for (float u : {-0.45f, 0.45f}) for (float v : {-0.45f, 0.45f}) box({x + u, y + v, z + (z > 0 ? 0.5f : -0.5f)}, {0.11f, 0.11f, 0.1f}, DARK); } }
        }
        beam({0.4f, H - 0.4f, D}, {L * 0.5f, -H + 0.4f, D}, 0.6f, GIRDER);
        beam({L * 0.5f, -H + 0.4f, D}, {L - 0.4f, H - 0.4f, D}, 0.6f, GIRDER);
        for (float s : {-1.0f, 1.0f}) { beam({s * 0.4f, H - 0.4f, -D}, {s * (L - 0.4f), -H + 0.4f, -D}, 0.5f, GIRDER); beam({s * 0.4f, -H + 0.4f, -D}, {s * (L - 0.4f), H - 0.4f, -D}, 0.5f, GIRDER); }
        box({0, 0, -1.4f}, {L - 0.6f, H - 0.6f, 1.3f}, DARK);
        // Shelves with tools and crates on the left, a winch on the right.
        box({-L * 0.48f, 0.2f, 1.6f}, {4.6f, 0.12f, 1.9f}, DARK);
        box({-L * 0.48f, -3.0f, 1.6f}, {4.6f, 0.12f, 1.9f}, DARK);
        railing({{-9.4f, 0.3f, 3.5f}, {-0.9f, 0.3f, 3.5f}}, 0.8f);
        box({-6.3f, 1.4f, 1.8f}, {1.6f, 1.0f, 1.0f}, HULL);
        box({-6.3f, 2.5f, 1.8f}, {1.65f, 0.14f, 1.05f}, DARK);
        for (int i = 0; i < 4; ++i) { // Spanners.
            const float x = -3.9f + 0.75f * float(i);
            box({x, 1.7f, 1.2f}, {0.13f, 1.0f, 0.08f}, PIPE);
            for (float s : {-1.0f, 1.0f}) box({x + s * 0.18f, 2.85f, 1.2f}, {0.09f, 0.26f, 0.08f}, PIPE);
            box({x, 2.6f, 1.2f}, {0.26f, 0.12f, 0.08f}, PIPE);
        }
        for (int i = 0; i < 2; ++i) { const float x = -3.2f + 2.1f * float(i); box({x, -2.1f, 2.2f}, {0.9f, 0.75f, 0.8f}, PAINT); box({x, -1.3f, 2.2f}, {0.95f, 0.1f, 0.85f}, DARK); box({x, -1.9f, 3.05f}, {0.2f, 0.15f, 0.08f}, DARK); }
        for (float x : {-8.4f, -7.0f, -5.6f}) lathe({x, -2.8f, 2.2f}, Y, {{0, 0}, {0.6f, 0}, {0.6f, 1.6f}, {0.4f, 2.1f}, {0.2f, 2.3f}, {0, 2.3f}}, 14, x == -7.0f ? PAINT : PIPE);
        lathe({3.0f, 1.2f, 2.0f}, X, {{0, 0}, {1.7f, 0}, {1.7f, 0.2f}, {1.15f, 0.2f}, {1.3f, 1.5f}, {1.15f, 2.8f}, {1.7f, 2.8f}, {1.7f, 3.0f}, {0, 3.0f}}, 26, PIPE);
        for (int i = 0; i < 9; ++i) band({3.35f + 0.29f * float(i), 1.2f, 2.0f}, X, 1.2f, 1.42f, 0.09f, i % 2 ? RUST : PAINT, 22);
        pipe({{2.0f, -2.6f, 2.0f}, {2.0f, -2.6f, 3.2f}, {7.0f, -2.6f, 3.2f}, {7.0f, -0.6f, 3.0f}, {8.4f, -0.6f, 2.0f}}, 0.32f, PIPE, 12);
        pipe({{1.4f, 3.2f, 1.0f}, {1.4f, 3.2f, 2.6f}, {8.6f, 3.2f, 2.6f}}, 0.28f, DARK, 12);
        for (int k = 0; k < 46; ++k) box({random(-9.6f, 9.6f), random(-3.6f, 3.6f), random(-3.4f, 0.4f)}, {random(0.2f, 0.9f), random(0.2f, 0.7f), random(0.2f, 0.6f)}, random() < 0.25f ? PIPE : random() < 0.3f ? RUST : DARK);
        // Roof and floor.
        box({0, H - 0.1f, -0.2f}, {L - 0.8f, 0.14f, D - 0.6f}, HULL);
        box({0, -H + 0.1f, -0.2f}, {L - 0.8f, 0.14f, D - 0.6f}, DARK);
        for (int i = 0; i < 3; ++i) box({-6.0f + 5.6f * float(i), H + 0.45f, -0.8f}, {1.7f, 0.4f, 1.3f}, i == 1 ? DARK : HULL);
        pipe({{-9.2f, H + 0.5f, 2.2f}, {-9.2f, H + 1.0f, 2.2f}, {-1.5f, H + 1.0f, 2.2f}, {-1.5f, H + 0.2f, 2.2f}}, 0.3f, PIPE, 12);
        pipe({{1.2f, H + 0.2f, 2.0f}, {1.2f, H + 0.8f, 2.0f}, {8.5f, H + 0.8f, 2.0f}, {8.5f, H + 0.2f, 2.0f}}, 0.22f, PAINT, 10);
        railing({{-3.0f, H + 0.2f, 3.2f}, {3.0f, H + 0.2f, 3.2f}}, 1.0f);
        beacon({5.6f, H + 0.3f, -1.6f}, 4.0f);
        antenna({3.4f, H + 0.3f, -2.2f}, 5.5f);
        radome({-0.4f, H + 0.8f, -1.0f}, 0.8f);
        for (float s : {-1.0f, 1.0f}) {
            flood({s * 8.2f, H + 1.3f, 1.6f}, X * 0.9f, Y * 0.4f, Z, 6);
            rod({s * 8.2f, H, 1.4f}, {s * 8.2f, H + 1.0f, 1.4f}, 0.2f, DARK, 8);
            flood({s * 4.6f, -H - 0.4f, D}, X * 0.9f, Y * 0.28f, Vector3Normalize({0, -0.6f, 0.8f}), 4);
            loop({s * 4.0f, -H - 0.3f, 1.0f}, Y * -1.0f);
            // The ends: a striped block between two round tanks, with thrusters.
            marking = 1;
            box({s * 13.0f, 0, 0}, {2.4f, 1.5f, 3.2f}, HULL);
            marking = 0;
            box({s * 11.0f, 0, 0}, {0.7f, 2.6f, 3.0f}, DARK);
            railing({{s * 11.2f, 1.5f, 3.1f}, {s * 15.2f, 1.5f, 3.1f}, {s * 15.2f, 1.5f, -3.1f}}, 1.0f);
            for (float y : {-1.0f, 1.0f}) {
                const Vector3 tank{s * 13.4f, y * 4.9f, -1.0f};
                sphere(tank, 3.0f, PIPE);
                marking = 1;
                lathe(tank, Y, {{2.92f, -0.75f}, {3.06f, -0.4f}, {3.08f, 0}, {3.06f, 0.4f}, {2.92f, 0.75f}}, 32, HULL);
                marking = 0;
                hoop(tank, X, 3.15f, 0.13f, PAINT, 28);
                beam({s * 11.0f, y * 2.4f, -1.0f}, {s * 12.6f, y * 2.6f, -1.0f}, 0.6f, RUST);
                beam({s * L, y * H, -1.0f}, {s * 11.6f, y * 4.6f, -1.0f}, 0.5f, GIRDER);
                screen(tank + Y * (y * 3.1f), X * 0.6f, Z * 0.3f, Y * y);
                for (float z : {-1.4f, 1.4f}) { // Nozzles point away from the middle.
                    lathe({s * 15.4f, y * 0.6f, z}, X * s, {{0.3f, 0}, {0.35f, 0.5f}, {0.62f, 1.4f}, {0.55f, 1.4f}, {0.25f, 0.6f}, {0, 0.6f}}, 16, DARK);
                    lathe({s * 16.1f, y * 0.6f, z}, X * s, {{0, 0}, {0.36f, 0}}, 14, LAMP);
                }
            }
            lathe({s * VULCAN_ARM.x, VULCAN_ARM.y, D - 0.4f}, Z, {{2.6f, 0}, {2.6f, 0.9f}, {2.2f, 1.1f}, {2.2f, 1.5f}, {0, 1.5f}}, 28, DARK);
            rivets({s * VULCAN_ARM.x, VULCAN_ARM.y, D + 0.4f}, Z, 2.6f, 14, 0.18f);
            light({s * 15.6f, 1.8f, 3.2f}, s > 0 ? GREEN_LIGHT : RED_LIGHT, 3, 0.5f);
        }
    }
    void shoulder() { // Turns around Z. The elbow of the upper arm is at {0, 0, 1.6}.
        lathe({0, 0, 0}, Z, {{2.1f, 0}, {2.1f, 0.7f}, {1.7f, 0.9f}, {0, 0.9f}}, 24, PAINT);
        for (float s : {-1.0f, 1.0f}) { box({s * 1.15f, 0, 1.4f}, {0.3f, 1.1f, 1.3f}, PAINT); lathe({s * 1.3f, 0, 1.6f}, X * s, {{1.2f, 0}, {1.2f, 0.3f}, {0.7f, 0.4f}, {0.7f, 0.6f}, {0, 0.6f}}, 20, DARK); }
    }
    void armPiece(float length, float size) { // From one joint at the origin to the next along +Y.
        lathe({-0.9f * size, 0, 0}, X, {{0, 0}, {1.15f * size, 0}, {1.15f * size, 1.8f * size}, {0, 1.8f * size}}, 22, PAINT);
        loft({slab(0.3f, 0.85f * size, 0.95f * size), slab(length * 0.3f, 0.75f * size, 0.85f * size), slab(length - 1.0f, 0.6f * size, 0.65f * size)}, PAINT);
        for (float s : {-1.0f, 1.0f}) {
            box({s * 0.72f * size, length * 0.5f, 0}, {0.1f, length * 0.24f, 0.3f * size}, DARK);
            box({s * 0.62f * size, length - 0.4f, 0}, {0.18f, 0.8f, 0.55f * size}, PAINT);
            lathe({s * 0.75f * size, length, 0}, X * s, {{0.8f * size, 0}, {0.8f * size, 0.25f}, {0, 0.25f}}, 18, DARK);
            lathe({s * 0.9f * size, 0, 0}, X * s, {{0.75f * size, 0}, {0.75f * size, 0.16f}, {0, 0.16f}}, 18, RUST);
        }
        rod({0, 0.9f, -1.05f * size}, {0, length * 0.55f, -0.95f * size}, 0.3f * size, PIPE, 12); // The ram,
        rod({0, length * 0.5f, -0.95f * size}, {0, length - 0.6f, -0.7f * size}, 0.17f * size, CHROME, 10);
        for (int i = 0; i < 3; ++i) { const float x = (float(i) - 1) * 0.3f; pipe({{x, -0.3f, 1.1f * size}, {x, length * 0.25f, 1.5f * size}, {x, length * 0.7f, 1.3f * size}, {x, length + 0.2f, 0.7f * size}}, 0.12f, DARK, 7); } // and its cables.
    }
    static Ring slab(float y, float x, float z) {
        const float c = 0.22f;
        return {Vector3{x - c, y, z}, {x, y, z - c}, {x, y, -z + c}, {x - c, y, -z}, {-x + c, y, -z}, {-x, y, -z + c}, {-x, y, z - c}, {-x + c, y, z}};
    }
    void hand() {
        lathe({0, 0, 0}, Y, {{0.75f, -0.2f}, {0.75f, 0.4f}, {0.55f, 0.5f}, {0.55f, 1.0f}, {0.85f, 1.1f}, {0.85f, 1.6f}, {0.6f, 1.8f}, {0, 1.8f}}, 20, DARK);
        band({0, 0.2f, 0}, Y, 0.7f, 0.82f, 0.12f, PAINT, 18);
        band({0, 1.35f, 0}, Y, 0.8f, 0.9f, 0.08f, SCREEN, 18);
        box({0, 1.9f, 0}, {1.0f, 0.3f, 0.5f}, PIPE);
        light({0, 1.4f, 1.0f}, TEAL, 2);
    }
    void claw() { // One finger, bent like a C. It turns around Z at the origin.
        const Vector2 bend[] = {{0, 0}, {0.8f, 0.6f}, {1.15f, 1.5f}, {0.95f, 2.3f}, {0.25f, 3.0f}};
        for (int i = 0; i < 4; ++i) {
            const Vector3 a{bend[i].x, bend[i].y, 0}, b{bend[i + 1].x, bend[i + 1].y, 0}, along = (b - a) * 0.5f, side = Vector3Normalize(Vector3CrossProduct(along, Z));
            orientedBox((a + b) * 0.5f, along * 1.12f, side * (0.34f - 0.05f * float(i)), Z * (0.42f - 0.05f * float(i)), i == 3 ? DARK : PIPE);
            if (i < 3) lathe(b - Z * 0.46f, Z, {{0, 0}, {0.3f, 0}, {0.3f, 0.92f}, {0, 0.92f}}, 12, i ? DARK : RUST);
        }
        for (int i = 0; i < 4; ++i) { const float t = float(i) / 4; box({Lerp(0.85f, 0.2f, t) - 0.22f, Lerp(2.25f, 2.85f, t), 0}, {0.09f, 0.09f, 0.28f}, PIPE); } // Teeth.
    }
    void eyes() { // Two cameras that look around.
        box({0, 0, 0}, {1.9f, 0.95f, 0.8f}, HULL);
        box({0, 1.0f, 0.1f}, {1.6f, 0.15f, 0.9f}, DARK);
        for (float s : {-1.0f, 1.0f}) {
            lathe({s * 0.85f, 0, 0.7f}, Z, {{0.72f, 0}, {0.72f, 0.5f}, {0.58f, 0.5f}, {0.55f, 0.2f}}, 20, DARK);
            lathe({s * 0.85f, 0, 0.95f}, Z, {{0, 0}, {0.56f, 0}}, 20, SCREEN);
            light({s * 0.85f, 0, 1.5f}, TEAL, 2.6f);
        }
        rod({0, 0.9f, -0.2f}, {0, 1.8f, -0.4f}, 0.4f, DARK, 12);
    }

    // ------------------------------------------------------------------------------------------ Pioneer, for research
    void pioneerBody() {
        sphere({0, 0, 0}, 6.8f, HULL, 40);
        constexpr float CAGE = 7.45f;
        const auto on = [](float up, float turn, float r) { return Vector3{std::cos(up) * std::sin(turn), std::sin(up), std::cos(up) * std::cos(turn)} * r; };
        const float rows[] = {-0.95f, -0.5f, 0.0f, 0.5f, 0.95f};
        for (int i = 0; i < 8; ++i) {
            const float turn = float(i) * PI / 4;
            for (int k = 0; k < 4; ++k) rod(on(rows[k], turn, CAGE), on(rows[k + 1], turn, CAGE), 0.28f, PAINT, 12);
            for (float up : rows) {
                if (up != -0.5f && up != 0.5f) for (int k = 0; k < 3; ++k) rod(on(up, turn + float(k) * PI / 12, CAGE), on(up, turn + float(k + 1) * PI / 12, CAGE), 0.28f, PAINT, 12);
                const Vector3 at = on(up, turn, CAGE), out = Vector3Normalize(at), side = Vector3Normalize(Vector3CrossProduct(Y, out)), along = Vector3CrossProduct(out, side);
                orientedBox(at, out * 0.36f, side * 0.5f, along * 0.5f, up == 0.0f ? RUST : PAINT);
                rod(at, out * 6.6f, 0.16f, DARK, 6);
                for (float u : {-0.3f, 0.3f}) for (float v : {-0.3f, 0.3f}) orientedBox(at + side * u + along * v, out * 0.42f, side * 0.07f, along * 0.07f, DARK);
            }
            // Between the bars: solar cells, stripes, hatches and pipes.
            const float mid = turn + PI / 8;
            const auto plate = [&](float up, float wide, float high, int material, float lift) {
                const Vector3 out = on(up, mid, 1), side = Vector3Normalize(Vector3CrossProduct(Y, out)), along = Vector3CrossProduct(out, side);
                orientedBox(out * (6.75f + lift), side * wide, along * high, out * 0.12f, material);
                if (material == SOLAR) { orientedBox(out * (6.72f + lift), side * (wide + 0.12f), along * (high + 0.12f), out * 0.1f, DARK); rod(out * 6.4f, out * (6.7f + lift), 0.5f, DARK, 8); }
            };
            if (i % 2 == 0) plate(0.62f, 1.45f, 1.2f, SOLAR, 0.35f);
            else { marking = 1; plate(0.5f, 1.4f, 0.9f, HULL, 0.1f); marking = 0; }
            if (i % 4 == 1) plate(-0.32f, 1.6f, 1.5f, SOLAR, 0.35f);
            else if (i % 4 == 3) {
                const Vector3 a = on(-0.1f, mid - 0.2f, 7.1f), b = on(-0.45f, mid - 0.2f, 7.1f), c = on(-0.45f, mid + 0.25f, 7.1f);
                pipe({on(0.2f, mid - 0.2f, 6.6f), a, b, c, on(-0.75f, mid + 0.25f, 6.6f)}, 0.32f, PIPE, 12);
                const Vector3 tank = on(-0.68f, mid - 0.25f, 7.0f), side = Vector3Normalize(Vector3CrossProduct(Y, tank));
                lathe(tank, side, {{0, 0}, {0.45f, 0}, {0.65f, 0.2f}, {0.65f, 2.2f}, {0.45f, 2.4f}, {0, 2.4f}}, 16, PAINT);
            } else {
                plate(-0.2f, 1.0f, 1.0f, DARK, 0.08f);
                const Vector3 out = on(-0.2f, mid, 1), side = Vector3Normalize(Vector3CrossProduct(Y, out));
                screen(out * 7.0f, side * 0.6f, Vector3CrossProduct(out, side) * 0.3f, out);
            }
            for (int k = 0; k < 7; ++k) { const Vector3 p = on(random(-0.9f, 0.9f), random(0, 2 * PI), 1), side = Vector3Normalize(Vector3CrossProduct(Y, p)); orientedBox(p * 6.8f, side * random(0.2f, 0.7f), Vector3CrossProduct(p, side) * random(0.2f, 0.6f), p * random(0.06f, 0.2f), random() < 0.4f ? RUST : HULL); }
        }
        for (int i = 0; i < 4; ++i) { // Housings that the booms slide out of.
            const float turn = PI / 4 + float(i) * PI / 2 + PI / 8 * 0;
            const Vector3 out{std::cos(turn), 0, std::sin(turn)}, side{-out.z, 0, out.x};
            orientedBox(out * 7.4f, out * 1.1f, side * 1.5f, Y * 1.7f, HULL);
            for (float s : {-1.0f, 1.0f}) { orientedBox(out * 8.2f + side * (1.35f * s), out * 0.5f, side * 0.25f, Y * 1.6f, RUST); screen(out * 7.6f + side * (1.55f * s), out * 0.5f, Y * 0.4f, side * s); }
            for (float s : {-1.0f, 1.0f}) orientedBox(out * 8.2f + Y * (1.5f * s), out * 0.5f, side * 1.5f, Y * 0.25f, DARK);
        }
        lathe({0, -8.6f, 0}, Y, {{0, 0}, {1.6f, 0}, {1.9f, 0.5f}, {1.9f, 1.1f}, {2.8f, 1.4f}, {2.8f, 2.4f}, {3.6f, 2.8f}}, 24, DARK);
        band({0, -7.85f, 0}, Y, 1.7f, 2.0f, 0.22f, SCREEN, 24);
        light({0, -8.8f, 0}, TEAL, 5);
        lathe({0, 6.4f, 0}, Y, {{3.2f, 0}, {3.2f, 0.8f}, {2.5f, 1.0f}, {0, 1.0f}}, 24, DARK);
        band({0, 6.9f, 0}, Y, 3.1f, 3.3f, 0.14f, SCREEN, 24);
        radome({0, 7.3f, 0}, 0.95f);
        beacon({1.9f, 7.3f, 0.6f}, 2.4f);
        antenna({-1.5f, 7.3f, 1.4f}, 3.6f);
        box({-1.9f, 7.9f, -0.6f}, {0.7f, 0.7f, 0.9f}, HULL);
        box({0.6f, 7.7f, -1.9f}, {0.9f, 0.5f, 0.5f}, DARK);
    }
    void boom(int k) { // Along +X. Each section slides into the one before it.
        const float w = 0.95f - 0.24f * float(k), thick = 0.2f - 0.035f * float(k);
        truss({0, 0, 0}, {BOOM, 0, 0}, Z, Y, w, w * 0.94f, 5, thick);
        pipe({{0, w, 0.3f}, {BOOM, w, 0.2f}}, 0.07f, PAINT, 6);
        box({BOOM - 0.2f, w + 0.15f, 0}, {0.45f, 0.2f, 0.3f}, HULL);
        screen({BOOM - 0.2f, 0, w + 0.1f}, X * 0.25f, Y * 0.15f, Z);
        if (k < 2) return;
        lathe({BOOM, 0, 0}, X, {{0.55f, -0.2f}, {0.55f, 0.5f}, {0.35f, 0.7f}, {0.35f, 1.3f}, {0.7f, 1.5f}, {0.7f, 1.9f}}, 16, DARK);
        band({BOOM + 1.6f, 0, 0}, X, 0.6f, 0.85f, 0.14f, RUST, 16);
        sphere({BOOM + 3.1f, 0, 0}, 1.6f, CHROME);
        light({BOOM + 0.3f, 0.8f, 0}, RED_LIGHT, 2.5f, 0.8f);
    }

    // ------------------------------------------------------------------------------------------ Horizon, the station. It turns around Z.
    void horizonSpindle() {
        lathe({0, 0, 0}, Z, {{2.5f, -SPINDLE + 2}, {2.5f, SPINDLE - 2}}, 32, DARK);
        for (float s : {-1.0f, 1.0f}) {
            const auto drum = [&](float from, float to, float r, int material, float mark = 0) {
                marking = mark;
                lathe({0, 0, 0}, Z * s, {{r - 0.6f, from}, {r, from + 0.15f}, {r, to - 0.15f}, {r - 0.6f, to}}, 32, material, false);
                marking = 0;
            };
            drum(5.6f, 9.0f, 3.7f, HULL); drum(9.6f, 14.5f, 3.2f, HULL); drum(20.5f, 23.6f, 3.4f, HULL, 0.4f); drum(26.5f, 35.5f, 3.5f, HULL, 1.0f);
            for (float z : {9.3f, 14.8f, 17.6f, 20.2f, 24.2f, 26.2f, 31.0f, 35.8f}) { band({0, 0, s * z}, Z, 2.5f, 3.75f, 0.2f, z == 17.6f ? PAINT : int(z) % 2 ? RUST : GIRDER, 32); rivets({0, 0, s * z}, Z, 3.75f, 18, 0.12f); }
            // The dock: rings that step down to a lit opening.
            lathe({0, 0, 0}, Z * s, {{3.2f, 36.2f}, {3.9f, 36.4f}, {3.9f, 37.6f}, {3.4f, 37.8f}, {3.4f, 38.6f}, {3.7f, 38.7f}, {3.7f, 39.6f}, {3.1f, 39.9f}, {3.1f, 40.6f}, {2.8f, 40.8f}, {2.3f, 40.8f}, {2.2f, 39.4f}, {0, 39.2f}}, 36, DARK);
            lathe({0, 0, 0}, Z * s, {{2.15f, 39.5f}, {2.25f, 40.7f}}, 36, SCREEN);
            lathe({0, 0, 39.3f * s}, Z * s, {{0, 0}, {1.0f, 0}}, 24, SCREEN);
            rivets({0, 0, 38.2f * s}, Z, 3.5f, 16, 0.2f, DARK);
            for (int i = 0; i < 12; ++i) { const auto [out, side] = around(Z, 2 * PI * float(i) / 12); orientedBox(out * 2.75f + Z * (40.85f * s), out * 0.18f, side * 0.28f, Z * 0.08f, i % 3 ? SCREEN : LAMP); }
            light({0, 0, 41.2f * s}, TEAL, 5);
            for (int i = 0; i < 9; ++i) { // Pipes along it.
                const float a = 2 * PI * (float(i) + 0.4f) / 9;
                const Vector3 out = around(Z, a).first, next = around(Z, a + 0.35f).first;
                const float r = i % 2 ? 3.15f : 2.95f, end = i % 3 == 0 ? 25.8f : 20.0f;
                pipe({out * 2.4f + Z * (14.9f * s), out * r + Z * (15.2f * s), out * r + Z * (17.0f * s), next * r + Z * (17.9f * s), next * r + Z * (end * s), next * 2.4f + Z * ((end + 0.4f) * s)}, i % 3 ? 0.26f : 0.36f, i % 4 == 2 ? PAINT : PIPE, 10);
                if (i % 3 == 0) pipe({out * 3.5f + Z * (9.0f * s), out * 4.1f + Z * (9.6f * s), out * 4.1f + Z * (14.0f * s), out * 3.2f + Z * (14.6f * s)}, 0.24f, PIPE, 10);
            }
            for (int i = 0; i < 40; ++i) {
                const auto [out, side] = around(Z, random(0, 2 * PI));
                const float z = random(6.0f, 35.0f), luck = random();
                orientedBox(out * 3.4f + Z * (z * s), out * random(0.15f, 0.45f), side * random(0.2f, 0.8f), Z * random(0.2f, 1.0f), luck < 0.4f ? HULL : luck < 0.6f ? DARK : luck < 0.8f ? PIPE : RUST);
            }
            for (int i = 0; i < 6; ++i) { const auto [out, side] = around(Z, 2 * PI * (float(i) + 0.5f) / 6); screen(out * 3.6f + Z * (22.0f * s), side * 0.5f, Z * 0.3f, out); orientedBox(out * 3.55f + Z * (29.0f * s), side * 1.2f, Z * 1.4f, out * 0.06f, WINDOWS); }
            const auto [out, side] = around(Z, PI / 2); // Upwards: aerials and lights.
            beacon(out * 3.4f + Z * (12.0f * s), 2.4f, out);
            antenna(out * 3.4f + side * 0.8f + Z * (13.2f * s), 4.5f, out);
            for (int k = 0; k < 2; ++k) { const Vector3 up = out * (k ? -1.0f : 1.0f); rod(up * 3.2f + Z * (23.0f * s), up * 4.6f + Z * (23.0f * s), 0.16f, DARK, 8); orientedBox(up * 4.7f + Z * (23.0f * s), side * 0.9f, up * 0.2f, Z * 0.25f, DARK); light(up * 5.0f + Z * (23.0f * s), k ? GREEN_LIGHT : RED_LIGHT, 3, 0.5f); }
        }
    }
    void horizonSpokes() { // The hub and the six arms that carry the ring.
        for (float s : {-1.0f, 1.0f}) lathe({0, 0, 0}, Z * s, {{6.1f, 0}, {6.1f, 1.4f}, {5.7f, 1.7f}, {5.7f, 3.2f}, {5.2f, 3.5f}, {5.2f, 4.2f}, {4.3f, 4.4f}, {3.9f, 4.4f}, {3.9f, 0}}, 48, HULL);
        marking = 0.6f;
        band({0, 0, 1.0f}, Z, 5.9f, 6.35f, 0.4f, HULL, 48);
        band({0, 0, -1.0f}, Z, 5.9f, 6.35f, 0.4f, HULL, 48);
        marking = 0;
        rivets({0, 0, 2.4f}, Z, 5.75f, 24, 0.26f, DARK);
        rivets({0, 0, -2.4f}, Z, 5.75f, 24, 0.26f, DARK);
        for (int i = 0; i < 6; ++i) {
            const auto [out, side] = around(Z, 2 * PI * float(i) / 6);
            const float end = RING_RADIUS - 4.6f;
            truss(out * 5.8f, out * end, side, Z, 1.9f, 1.9f, 9, 0.36f);
            pipe({out * 5.6f + side * 0.6f, out * 12.0f + side * 0.6f, out * 14.0f + side * -0.3f, out * end + side * -0.3f}, 0.75f, PIPE, 14);
            pipe({out * 5.6f + side * -0.9f + Z * 0.8f, out * 17.0f + side * -0.9f + Z * 0.8f, out * 18.5f + side * 0.8f + Z * 0.8f, out * end + side * 0.8f + Z * 0.8f}, 0.4f, DARK, 10);
            pipe({out * 5.6f + side * 0.9f - Z * 0.9f, out * end + side * 0.9f - Z * 0.9f}, 0.3f, i % 2 ? PAINT : PIPE, 10);
            for (float r : {10.0f, 17.0f, 24.0f, 30.0f}) lathe(out * r, out, {{0.8f, -0.5f}, {1.05f, -0.5f}, {1.05f, 0.5f}, {0.8f, 0.5f}}, 16, r == 17.0f ? PAINT : RUST);
            for (float s : {-1.0f, 1.0f}) {
                orientedBox(out * 6.6f + Z * (1.9f * s), out * 0.9f, side * 2.3f, Z * 0.35f, HULL);
                orientedBox(out * (end - 0.7f) + Z * (1.9f * s), out * 1.0f, side * 2.4f, Z * 0.45f, HULL);
                screen(out * 26.8f + Z * (2.15f * s), side * 0.3f, out * 1.0f, Z * s);
                panel(out * 20.5f + Z * (1.95f * s), out * 1.8f, side * 1.5f, Z * s, HULL);
            }
            for (int k = 0; k < 10; ++k) orientedBox(out * random(8.0f, 31.0f) + side * random(-1.4f, 1.4f) + Z * random(-1.4f, 1.4f), out * random(0.2f, 0.9f), side * random(0.2f, 0.5f), Z * random(0.2f, 0.5f), random() < 0.4f ? PIPE : DARK);
        }
    }
    void horizonCollar() { // The rollers between the spindle, which stands still, and the hub. It turns at half the speed.
        lathe({0, 0, 0}, Z, {{3.75f, -0.5f}, {4.9f, -0.5f}, {5.1f, -0.25f}, {5.1f, 0.25f}, {4.9f, 0.5f}, {3.75f, 0.5f}}, 48, PIPE);
        for (int i = 0; i < 20; ++i) {
            const auto [out, side] = around(Z, 2 * PI * float(i) / 20);
            rod(out * 4.3f + Z * -0.75f, out * 4.3f + Z * 0.75f, 0.42f, i % 5 ? CHROME : RUST, 14);
            orientedBox(out * 5.1f, out * 0.16f, side * 0.35f, Z * 0.3f, i % 5 ? DARK : PAINT);
        }
    }
    void horizonRing() {
        // Half of the cross-section, from the middle of the inside over the side to the middle of the outside: distance from the middle
        // of the tube towards the rim, and along Z.
        struct Strip { Vector2 from, to; int material; };
        const Strip strips[] = {{{-4.7f, 0}, {-4.7f, 0.9f}, HULL}, {{-4.7f, 0.9f}, {-4.3f, 2.5f}, WINDOWS}, {{-4.3f, 2.5f}, {-3.0f, 4.1f}, WINDOWS}, {{-3.0f, 4.1f}, {-1.0f, 5.0f}, HULL}, {{-1.0f, 5.0f}, {1.4f, 5.1f}, HULL},
                                {{1.4f, 5.1f}, {3.2f, 4.3f}, WINDOWS}, {{3.2f, 4.3f}, {4.4f, 3.0f}, WINDOWS}, {{4.4f, 3.0f}, {4.9f, 1.6f}, HULL}, {{4.9f, 1.6f}, {4.9f, 0}, DARK}};
        constexpr int SEGMENTS = 36, FINE = 3;
        for (int i = 0; i < SEGMENTS; ++i) {
            const bool yellow = i % 3 == 1;
            for (float s : {-1.0f, 1.0f}) {
                float along = 0;
                for (const Strip& strip : strips) {
                    const float wide = Vector2Distance(strip.from, strip.to);
                    partRandom = random();
                    const int material = strip.material == WINDOWS && i % 6 == 4 && strip.from.x > 0 ? int(DARK) : strip.material; // Pipes climb over the side here.
                    const float mark = yellow && material == HULL && strip.from.x < 2 && strip.from.x > -4 ? 0.6f : 0.0f;
                    const Vector2 slope = Vector2Normalize({strip.to.y - strip.from.y, strip.from.x - strip.to.x});
                    const int across = std::max(int(wide / 0.9f), 1);
                    const auto at = [&](int k, int j) {
                        const float a = 2 * PI * (float(i) + float(k) / FINE) / SEGMENTS, t = float(j) / float(across), r = Lerp(strip.from.x, strip.to.x, t), z = Lerp(strip.from.y, strip.to.y, t);
                        const Vector3 out = around(Z, a).first;
                        return Vertex{out * (RING_RADIUS + r) + Z * (z * s), Vector3Normalize(out * -slope.x + Z * (slope.y * -s)), {a * RING_RADIUS / PLATE_TILE, (along + wide * t) / PLATE_TILE}, 1, partRandom, mark, material};
                    };
                    for (int j = 0; j < across; ++j) for (int k = 0; k < FINE; ++k)
                        for (const Vertex& v : {at(k, j), at(k + 1, j), at(k + 1, j + 1), at(k, j), at(k + 1, j + 1), at(k, j + 1)}) vertices.push_back(v);
                    along += wide;
                }
            }
            // A frame between two sections, following the same outline.
            const auto [out, side] = around(Z, 2 * PI * float(i) / SEGMENTS);
            for (float s : {-1.0f, 1.0f}) for (const Strip& strip : strips) {
                const auto point = [out = out, s](Vector2 p) { return out * (RING_RADIUS + p.x * 1.03f) + Z * (p.y * s * 1.03f); };
                beam(point(strip.from), point(strip.to), i % 3 ? 0.34f : 0.5f, i % 3 ? GIRDER : RUST);
            }
            for (float s : {-1.0f, 1.0f}) for (float r : {-3.0f, 1.4f, 4.4f}) orientedBox(out * (RING_RADIUS + r) + Z * ((r < 0 ? 4.1f : r < 2 ? 5.1f : 3.0f) * s), out * 0.3f, side * 0.34f, Z * 0.26f, RUST);
            // Pipes around the rim, with collars.
            const auto [next, unused] = around(Z, 2 * PI * float(i + 1) / SEGMENTS);
            const int lanes = 5;
            for (int k = 0; k < lanes; ++k) {
                if ((i * 7 + k * 5) % 11 == 0) continue;
                const float z = (float(k) - 2) * 0.72f, r = RING_RADIUS + 5.35f + 0.12f * float(k % 2);
                const auto [half, none] = around(Z, 2 * PI * (float(i) + 0.5f) / SEGMENTS);
                rod(out * r + Z * z, half * r + Z * z, 0.28f, k == 3 ? PAINT : k % 2 ? DARK : PIPE, 9);
                rod(half * r + Z * z, next * r + Z * z, 0.28f, k == 3 ? PAINT : k % 2 ? DARK : PIPE, 9);
                collar(out * r + Z * z, side, 0.28f);
            }
            if (i % 6 == 4) for (float s : {-1.0f, 1.0f}) { // Where pipes come up from the rim.
                const auto [a, x1] = around(Z, 2 * PI * (float(i) + 0.3f) / SEGMENTS); const auto [b, x2] = around(Z, 2 * PI * (float(i) + 0.7f) / SEGMENTS);
                for (const Vector3& o : {a, b}) pipe({o * (RING_RADIUS + 5.3f) + Z * (1.4f * s), o * (RING_RADIUS + 5.2f) + Z * (3.6f * s), o * (RING_RADIUS + 3.0f) + Z * (5.4f * s), o * (RING_RADIUS + 0.6f) + Z * (5.6f * s), o * (RING_RADIUS + 0.4f) + Z * (4.8f * s)}, 0.42f, PIPE, 12);
            }
            const auto [mid, across] = around(Z, 2 * PI * (float(i) + 0.5f) / SEGMENTS);
            for (int k = 0; k < 5; ++k) { // Boxes on the sides and the rim.
                const float s = k % 2 ? -1.0f : 1.0f, luck = random();
                if (k < 3) orientedBox(mid * (RING_RADIUS + random(-1.2f, 1.2f)) + across * random(-2.2f, 2.2f) + Z * (5.1f * s), mid * random(0.15f, 0.5f), across * random(0.2f, 0.8f), Z * random(0.08f, 0.22f), luck < 0.5f ? HULL : luck < 0.75f ? DARK : RUST);
                else orientedBox(mid * (RING_RADIUS + 5.5f) + across * random(-2.2f, 2.2f) + Z * random(-1.6f, 1.6f), mid * random(0.2f, 0.5f), across * random(0.3f, 0.9f), Z * random(0.2f, 0.6f), luck < 0.4f ? HULL : PIPE);
            }
            if (i % 9 == 0) for (float s : {-1.0f, 1.0f}) { light(out * (RING_RADIUS + 1) + Z * (5.8f * s), s > 0 ? GREEN_LIGHT : RED_LIGHT, 4, 0.5f); orientedBox(out * (RING_RADIUS + 1) + Z * (5.4f * s), out * 0.25f, side * 0.25f, Z * 0.2f, s > 0 ? NAV_GREEN : NAV_RED); }
            if (i % 6 == 0) screen(out * (RING_RADIUS - 4.75f) + side * 2.6f, side * 0.5f, Z * 0.3f, out * -1.0f);
        }
    }
};

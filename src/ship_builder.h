// Builds the ship's shape from simple parts. +Z is forward, +Y is up, one unit is a metre, and the ship is centred on
// the origin. It is 38 m long and 18 m wide. Most parts come in pairs, so `s` is +1 or -1 for the side.
#pragma once
#include "industrial_builder.h"

class ShipBuilder : IndustrialBuilder {
public:
    // Parts of the hull that stay together when it breaks. The corners of one follow each other.
    struct Piece { int first = 0, count = 0; Vector3 middle{}, half{}; };

    void build() {
        spine(); cut(-7); // The first one is the largest, and the camera follows it.
        nose(); cut(11);
        bridge(); cut(-99);
        for (float side : {-1.0f, 1.0f}) {
            flank(side); cut(-99);
            truss(side); cut(-4.5f);
            engine(side); cut(-14);
        }
        railings(); cut(-99);
        shade(0.3f, 4.2f);
        sortPieces();
    }
    const std::vector<Piece>& pieces() const { return broken; }
    // Bent plates and bits of girder, one after the other.
    void buildScrap(int kinds) {
        for (int k = 0; k < kinds; ++k) {
            if (k % 2 == 0) { orientedBox({0, 0, 0}, {1.3f, 0.2f, 0}, {0, 0.07f, 0}, {0.1f, 0, 0.8f + 0.2f * float(k)}, HULL); orientedBox({1.5f, 0.5f, 0.1f}, {0.45f, 0.4f, 0}, {-0.05f, 0.06f, 0}, {0, 0, 0.7f}, HULL); }
            else { beam({-1.5f, 0, 0}, {1.5f, 0.2f, 0.2f}, 0.34f, GIRDER); rod({-0.8f, 0.2f, 0}, {0.9f, 0.7f, 0.5f}, 0.14f, PIPE); box({0.6f, 0, 0.1f}, {0.35f, 0.3f, 0.3f}, RUST); }
            cut(-99);
        }
        sortPieces();
    }
    void buildStrut() { // A leg, one metre long. It is stretched to the length that it needs.
        lathe({0, 0, 0}, {0, 1, 0}, {{0.26f, 0}, {0.26f, 0.5f}, {0.40f, 0.5f}, {0.40f, 1}}, 14, PIPE);
        for (float s : {-1.0f, 1.0f}) rod({s * 0.55f, 0.25f, 0.3f}, {s * 0.42f, 1, 0.2f}, 0.09f, PAINT, 8);
    }
    void buildPad() {
        lathe({0, 0, 0}, {0, 1, 0}, {{0, 0}, {1.35f, 0}, {1.45f, 0.12f}, {1.2f, 0.34f}, {0.5f, 0.55f}, {0.4f, 0.95f}, {0, 0.95f}}, 18, DARK);
        for (int i = 0; i < 4; ++i) { const float a = PI / 4 + float(i) * PI / 2; beam({std::cos(a) * 0.4f, 0.75f, std::sin(a) * 0.4f}, {std::cos(a) * 1.25f, 0.25f, std::sin(a) * 1.25f}, 0.16f, PAINT); }
    }
    void buildRamp(float length) { // From its hinge at the front to the back.
        box({0, 0, -length / 2}, {1.5f, 0.09f, length / 2}, HULL);
        for (float s : {-1.0f, 1.0f}) {
            box({s * 1.55f, 0.08f, -length / 2}, {0.10f, 0.16f, length / 2}, PAINT);
            for (float z : {-0.8f, -length * 0.5f, -length + 0.6f}) rod({s * 1.55f, 0.1f, z}, {s * 1.55f, 1.05f, z}, 0.04f, PAINT, 6);
            rod({s * 1.55f, 1.05f, -0.8f}, {s * 1.55f, 1.05f, -length + 0.6f}, 0.045f, PAINT, 6);
            for (float z = -1; z > -length; z -= 2.2f) box({s * 1.35f, 0.13f, z}, {0.05f, 0.03f, 0.18f}, LAMP);
        }
        for (float z = -0.4f; z > -length; z -= 0.55f) box({0, 0.12f, z}, {1.35f, 0.035f, 0.05f}, DARK); // Something to step on.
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

    using IndustrialBuilder::upload;

private:
    static constexpr float ENGINE_X = 5.3f;
    std::vector<Piece> broken;
    std::vector<int> owner;    // The piece of every triangle,
    int made = 0;              // and how many there are.
    void cut(float z) { // Everything since the last cut is a piece of its own, or two: in front of and behind z.
        const size_t from = owner.size(), to = vertices.size() / 3;
        bool ahead = false, behind = false;
        for (size_t t = from; t < to; ++t) {
            const bool front = (vertices[t * 3].p.z + vertices[t * 3 + 1].p.z + vertices[t * 3 + 2].p.z) / 3 > z;
            (front ? ahead : behind) = true;
            owner.push_back(made + (front ? 0 : 1));
        }
        made += ahead && behind ? 2 : 1;
    }
    void sortPieces() {
        std::vector<Vertex> sorted;
        sorted.reserve(vertices.size());
        for (int k = 0; k < made; ++k) {
            Piece piece;
            piece.first = int(sorted.size());
            Vector3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
            for (size_t t = 0; t < owner.size(); ++t) if (owner[t] == k) for (size_t i = t * 3; i < t * 3 + 3; ++i) { sorted.push_back(vertices[i]); low = Vector3Min(low, vertices[i].p); high = Vector3Max(high, vertices[i].p); }
            piece.count = int(sorted.size()) - piece.first;
            piece.middle = (low + high) * 0.5f;
            piece.half = (high - low) * 0.5f;
            if (piece.count) broken.push_back(piece);
        }
        vertices = std::move(sorted);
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
};

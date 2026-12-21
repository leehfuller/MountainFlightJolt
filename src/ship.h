// The salvage ship: an armoured nose, a glazed bridge, an open truss full of pipes and two big round engines.
#pragma once
#include "raylib.h"
#include "atmosphere_renderer.h"

#include <vector>

// Which way the ship points. The three vectors are unit length and at right angles.
struct ShipAxes {
    Vector3 right, up, forward;
};

// The landing legs and the ramp, in metres from the middle of the ship. +X is its left.
struct Gear {
    static constexpr int LEGS = 4;
    static constexpr Vector3 FEET[LEGS] = {{3.4f, 0, 7.5f}, {-3.4f, 0, 7.5f}, {4.4f, 0, -6.2f}, {-4.4f, 0, -6.2f}};
    static constexpr Vector3 HINGE{0, -4.9f, -0.6f};
    static constexpr float RAMP_REACH = 10.5f; // From the hinge to the foot, measured along the ship.
    float out = 0, ramp = 0;                   // How far they are out, 0 to 1.
    float reach[LEGS] = {12, 12, 12, 12};      // How far the ground is below the middle of the ship at each foot.
    float slope = 0.6f;                        // Of the ramp when it is down, in radians.
};

class ShipModel {
    friend class Arrival;
public:
    ShipModel(); // Needs an open window and assets/hull.png next to the program. Throws std::runtime_error on failure.
    ~ShipModel();
    ShipModel(const ShipModel&) = delete;
    ShipModel& operator=(const ShipModel&) = delete;

    // Draws the ship as the sun sees it, for its own shadows and the one on the ground, and adds the result to `view`.
    // `position` is relative to the camera. Call before drawing the scene starts.
    void castShadow(SceneView& view, Vector3 position, const ShipAxes& axes, const Gear& gear, bool whole = true); // Not `whole`: no shadow at all.
    // sunlight is 0 in the shadow of a mountain and 1 in the sun, and thrust is 0 to 1. The flames are see-through, so they
    // are drawn on their own, after the sky.
    void draw(const SceneView& view, const AtmosphereRenderer& air, Vector3 position, const ShipAxes& axes, float sunlight, float thrust, const Gear& gear, bool flamesOnly, bool inTransit = false) const;

    // The hull in pieces, after an explosion. The last SCRAP_SHAPES are small bits of plates and girders.
    static constexpr int SCRAP_SHAPES = 4;
    struct Piece { Vector3 middle, half; }; // In metres along the axes of the ship.
    std::vector<Piece> pieces() const;
    void beginPieces(const SceneView& view, const AtmosphereRenderer& air, float sunlight) const;
    void drawPiece(int piece, Vector3 middle, Vector3 x, Vector3 y, Vector3 z, float heat) const;
    void endPieces() const;

private:
    struct Range { int first, count; Vector3 middle, half; bool scrap; };
    struct GearPart { const Mesh* mesh; Vector3 at; Matrix turn; }; // Relative to the ship, along its own axes.
    std::vector<GearPart> gearParts(const Gear& gear) const;
    std::vector<Range> ranges;
    Mesh hull{}, flames{}, scrap{}, strut{}, pad{}, ramp{};
    Texture2D plates{};
    GpuShader shader, shadowShader;
    unsigned int shadowBuffer = 0, shadowMap = 0;
    Matrix shadow{}; // From metres relative to the ship to the shadow map.
};

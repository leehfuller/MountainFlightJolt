// The salvage ship: an armoured nose, a glazed bridge, an open truss full of pipes and two big round engines.
#pragma once
#include "raylib.h"
#include "terrain.h"

// Which way the ship points. The three vectors are unit length and at right angles.
struct ShipAxes {
    Vector3 right, up, forward;
};

class ShipModel {
public:
    ShipModel(); // Needs an open window and assets/hull.png next to the program. Throws std::runtime_error on failure.
    ~ShipModel();
    ShipModel(const ShipModel&) = delete;
    ShipModel& operator=(const ShipModel&) = delete;

    // Draws the ship as the sun sees it, for its own shadows and the one on the ground, and adds the result to `air`.
    // Call before drawing to the screen starts.
    void castShadow(const Camera3D& camera, Vector3 position, const ShipAxes& axes, Atmosphere& air);
    // Call inside BeginMode3D. sunlight is 0 in the shadow of a mountain and 1 in the sun, and thrust is 0 to 1.
    void draw(const Camera3D& camera, Vector3 position, const ShipAxes& axes, const Atmosphere& air, float sunlight, float thrust) const;

private:
    Mesh hull{}, flames{};
    Texture2D plates{};
    Shader shader{}, shadowShader{};
    unsigned int shadowBuffer = 0, shadowMap = 0;
    Matrix shadow{}; // From metres relative to the ship to the shadow map.
};

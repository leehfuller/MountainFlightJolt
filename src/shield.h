// The energy shield around the ship. It takes the force out of plasma and crashes, and fills up again after a while.
#pragma once
#include "atmosphere_renderer.h"
#include "ship.h"

class Shield {
public:
    static constexpr float WAIT = 5, RECHARGE = 0.055f; // Seconds after a hit before it fills up, and how much per second.

    float power = 1;     // 0 to 1.
    float protect = 0;   // Seconds during which nothing can harm the ship.

    void fill(float safeFor) { *this = {}; protect = safeFor; }
    // `towards` points from the ship to where it was hit, along the ship's left, up and forward. Returns false if the ship does not survive:
    // when the shield was already down, or the blow was far too hard for what was left of it.
    bool hit(float damage, Vector3 towards) {
        if (protect > 0 || damage <= 0) return true;
        const bool survives = power > 0.001f && damage < power + 0.30f;
        power = std::max(power - damage, 0.0f);
        quiet = 0;
        if (power <= 0.001f) collapse = 1;
        for (int i = HITS - 1; i > 0; --i) hits[i] = hits[i - 1];
        hits[0] = {towards.x, towards.y, towards.z, 0};
        return survives;
    }
    void update(float dt) {
        protect = std::max(protect - dt, 0.0f);
        quiet += dt;
        if (quiet > WAIT) power = std::min(power + RECHARGE * dt, 1.0f);
        collapse *= std::exp(-2.5f * dt);
        for (Vector4& h : hits) h.w += dt;
    }
    bool filling() const { return quiet > WAIT && power < 1; }
    static constexpr int HITS = 4;
    Vector4 hits[HITS] = {{0, 0, 1, 99}, {0, 0, 1, 99}, {0, 0, 1, 99}, {0, 0, 1, 99}}; // Directions, and seconds since then.
    float collapse = 0;

private:
    float quiet = 99;
};

class ShieldModel {
public:
    ShieldModel(); // Needs an open window. Throws std::runtime_error on failure.
    ~ShieldModel();
    ShieldModel(const ShieldModel&) = delete;
    ShieldModel& operator=(const ShieldModel&) = delete;
    void draw(const Shield& shield, const SceneView& view, const AtmosphereRenderer& air, Vector3 ship, const ShipAxes& axes) const; // After the sky.

private:
    GpuShader shader;
    Mesh bubble{};
};

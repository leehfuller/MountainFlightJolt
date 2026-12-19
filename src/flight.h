// Mouse flying: the mouse tilts the ship and its buttons set the speed. Keyboard turning also goes through here.
// The chase camera at the end follows the ship.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

struct FlightControls {
    static constexpr float START_SPEED = 120.0f;  // m/s
    static constexpr float MAX_SPEED = 6000.0f; // Also the limit of the physics body.
    static constexpr float ACCELERATION = 220.0f; // m/s per second while a mouse button is held...
    static constexpr float ACCELERATION_GAIN = 0.7f; // ...plus this share of the current speed, so high speeds come quickly.
    static constexpr float ROLL_SENSITIVITY = 0.0016f;  // Radians per mouse count.
    static constexpr float PITCH_SENSITIVITY = 0.0012f;
    static constexpr float MAX_ROLL = 80.0f * DEG2RAD;
    static constexpr float MAX_PITCH = 1.48f;
    static constexpr float TURN_RATE = 0.9f;      // Radians per second at a full bank.

    // Yaw increases to the right, pitch upwards, and roll as the right wing drops.
    float yaw = 0.72f, pitch = -0.05f, roll = 0.0f, speed = START_SPEED;

    // Mouse: +x is right, +y is towards the player. turn and climb are the keyboard inputs, -1 to 1.
    void update(Vector2 mouse, bool faster, bool slower, float turn, float climb, float dt) {
        speed = std::clamp(speed + (float(faster) - float(slower)) * (ACCELERATION + ACCELERATION_GAIN * speed) * dt, 0.0f, MAX_SPEED);
        roll = std::clamp(roll + mouse.x * ROLL_SENSITIVITY, -MAX_ROLL, MAX_ROLL);
        // Settle back to level from a very small bank, so flying straight is easy.
        if (mouse.x == 0 && std::fabs(roll) < 4 * DEG2RAD) roll *= std::exp(-3 * dt);
        // Pulling back lifts the nose towards the top of the plane, which tightens the turn when banked.
        const float pull = mouse.y * PITCH_SENSITIVITY;
        pitch += pull * std::cos(roll) + climb * 1.3f * dt;
        yaw += pull * std::sin(roll) / std::max(std::cos(pitch), 0.2f) + turn * 1.3f * dt;
        yaw += std::sin(roll) * TURN_RATE * dt; // A banked plane turns.
        pitch = std::clamp(pitch, -MAX_PITCH, MAX_PITCH);
    }
    // With +Y up, facing +Z puts the right-hand side at -X.
    Vector3 forward() const {
        return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    }
    Vector3 levelRight() const { return {-std::cos(yaw), 0, -std::sin(yaw)}; }
    Vector3 up() const { // Top of the plane, including the roll.
        const Vector3 levelUp = Vector3CrossProduct(levelRight(), forward());
        return Vector3Add(Vector3Scale(levelUp, std::cos(roll)), Vector3Scale(levelRight(), std::sin(roll)));
    }
};

// Follows behind the ship. It turns a little later than the ship does, which makes turns and climbs visible, and it
// works with directions instead of positions, so it never falls behind at high speed.
struct ChaseCamera {
    static constexpr float DISTANCE = 52.0f;      // Metres behind the ship...
    static constexpr float SPEED_DISTANCE = 12.0f; // ...and how much more at top speed.
    static constexpr float HEIGHT = 19.0f;
    static constexpr float FOLLOW = 5.5f;         // How quickly it turns after the ship.
    static constexpr float FOV = 62.0f, SPEED_FOV = 14.0f;

    Vector3 forward{0, 0, 1}, up{0, 1, 0};
    float speed = 0, lift = 0; // Smoothed share of the top speed, and metres added to see over the ground.

    void snap(const FlightControls& flight) { forward = flight.forward(); up = flight.up(); speed = flight.speed / FlightControls::MAX_SPEED; lift = 0; }

    // heightAt(x, z) is the ground height. Keeps the ground from coming between the camera and the ship.
    template <class HeightAt>
    Camera3D update(const FlightControls& flight, Vector3 ship, float shipSpeed, float dt, const HeightAt& heightAt) {
        const float follow = 1 - std::exp(-FOLLOW * dt), slow = 1 - std::exp(-1.8f * dt);
        forward = Vector3Normalize(Vector3Lerp(forward, flight.forward(), follow));
        up = Vector3Lerp(up, flight.up(), follow);
        up = Vector3Normalize(Vector3Subtract(up, Vector3Scale(forward, Vector3DotProduct(up, forward))));
        speed += (std::sqrt(std::clamp(shipSpeed / FlightControls::MAX_SPEED, 0.0f, 1.0f)) - speed) * slow;

        const float distance = DISTANCE + SPEED_DISTANCE * speed;
        Vector3 at = Vector3Add(ship, Vector3Add(Vector3Scale(forward, -distance), Vector3Scale(up, HEIGHT)));
        float needed = 0;
        for (int i = 2; i <= 8; ++i) {
            const float part = float(i) / 8;
            const Vector3 p = Vector3Lerp(ship, at, part);
            needed = std::max(needed, (heightAt(p.x, p.z) + 5 - p.y) / part);
        }
        lift += (needed - lift) * (1 - std::exp(-(needed > lift ? 14.0f : 2.5f) * dt));
        at.y = std::max(at.y + lift, heightAt(at.x, at.z) + 4);

        Camera3D camera{};
        camera.position = at;
        camera.target = Vector3Add(ship, Vector3Add(Vector3Scale(forward, 60), Vector3Scale(up, 1.5f)));
        camera.up = up;
        camera.fovy = FOV + SPEED_FOV * speed;
        camera.projection = CAMERA_PERSPECTIVE;
        return camera;
    }
};

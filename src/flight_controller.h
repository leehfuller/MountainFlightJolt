// Flying: the mouse tilts the ship and its buttons set the speed. FlightController keeps the ship level with the curve of
// the planet, and the chase camera at the end follows it.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include "geometry.h"

#include <algorithm>
#include <cmath>

class FlightController {
public:
    static constexpr float START_SPEED = 120.0f;  // m/s
    static constexpr float MAX_SPEED = 6000.0f; // Also the limit of the physics body.
    static constexpr float CRUISE = 10.0f;      // Far from everything, the ship flies up to this many times faster.
    static constexpr float WATER_SPEED = 420.0f; // The sea slows the ship down to this.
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
    void drag(float dt) { if (speed > WATER_SPEED) speed += (WATER_SPEED - speed) * (1 - std::exp(-6 * dt)); } // While under water.
    // With +Y up, facing +Z puts the right-hand side at -X.
    Vector3 forward() const {
        return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    }
    Vector3 levelRight() const { return {-std::cos(yaw), 0, -std::sin(yaw)}; }
    Vector3 up() const { // Top of the plane, including the roll.
        const Vector3 levelUp = Vector3CrossProduct(levelRight(), forward());
        return Vector3Add(Vector3Scale(levelUp, std::cos(roll)), Vector3Scale(levelRight(), std::sin(roll)));
    }
    // Axes that stay level at the ship. They are carried along as it moves, so a straight course stays straight.
    LocalFrame frame;
    void start(Vec3d position, Vec3d heading) {
        *this = {};
        frame = LocalFrame::at(upFrom(position), heading);
        yaw = 0;
    }
    // How many times faster the ship flies here than its speed says. It is 1 near the planet and the moon, so it slows down by itself.
    static double cruise(Vec3d place) {
        const double away = std::min(altitudeOf(place), heightOverMoon(place));
        return std::clamp(1 + (away - 100000) * 0.2 / MAX_SPEED, 1.0, double(CRUISE));
    }
    // Keeps the axes level as the ship moves. Between the planet and the moon nothing is level, and the axes slowly follow the nose instead,
    // so that it is never stuck straight up or down. Wherever the axes have to turn, the nose keeps its direction and the wings level out.
    void level(Vec3d place, float dt) {
        const bool overMoon = heightOverMoon(place) < 50000, bound = overMoon || altitudeOf(place) < 130000;
        const Vec3d up = bound ? overMoon ? normalize(place - MOON_PLACE) : normalize(place) : frame.toPlanet(Vector3CrossProduct(levelRight(), forward()));
        const double off = std::acos(std::clamp(dot(up, frame.y), -1.0, 1.0)), most = (bound ? 0.8 : 0.35) * dt;
        if (bound && off < 0.02) { frame.moveTo(up); return; }
        if (off < 1e-4) return;
        const Vec3d nose = frame.toPlanet(forward());
        const double part = std::min(most / off, 1.0);
        Vec3d next = frame.y * (1 - part) + up * part;
        if (length(next) < 0.1) next = frame.y + frame.x * 0.1;
        Vec3d ahead = nose - normalize(next) * dot(nose, normalize(next));
        if (length(ahead) < 1e-3) ahead = frame.z;
        frame.z = ahead;
        frame.moveTo(next);
        yaw = 0;
        pitch = std::clamp(float(std::asin(std::clamp(dot(nose, frame.y), -1.0, 1.0))), -MAX_PITCH, MAX_PITCH);
    }
    // Speed and direction from the mouse, plus the keyboard thrusters (right, up and forward, -1 to 1), in level axes.
    Vector3 velocity(Vector3 thrusters, bool boosted, bool underWater) const {
        Vector3 push = Vector3Add(Vector3Add(Vector3Scale(levelRight(), thrusters.x), Vector3{0, thrusters.y, 0}), Vector3Scale(forward(), thrusters.z));
        if (Vector3LengthSqr(push) > 0) push = Vector3Scale(Vector3Normalize(push), boosted ? 1500.0f : 245.0f);
        return Vector3ClampValue(Vector3Add(push, Vector3Scale(forward(), speed)), 0, underWater ? std::max(speed, WATER_SPEED * 1.25f) : MAX_SPEED);
    }
    // Where the nose points on a compass, 0 to 360 degrees.
    float heading() const {
        const Vec3d north = northAt(frame.y), east = cross(north, frame.y), nose = frame.toPlanet({-std::sin(yaw), 0, std::cos(yaw)});
        const double angle = std::atan2(dot(nose, east), dot(nose, north)) * RAD2DEG;
        return float(angle < 0 ? angle + 360 : angle);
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
    float close = 0;           // 1 while the ship stands on the ground. Then the camera comes nearer,
    float around = 0.6f, above = 0.12f; // and the mouse turns it around the ship. Radians from behind, and from level.

    void snap(const FlightController& flight) { forward = flight.forward(); up = flight.up(); speed = flight.speed / FlightController::MAX_SPEED; lift = 0; }

    void look(Vector2 mouse) { around = std::remainder(around + mouse.x * 0.0025f, 2 * PI); above = std::clamp(above + mouse.y * 0.002f, -0.05f, 1.2f); }

    // The angles in this file are for screens from 16:10 to 16:9. Wider screens see more at the sides, but with a smaller angle up
    // and down, or everything at the edges would be stretched. Narrow ones get a larger angle, or the ship would not fit.
    static float fitted(float fovy, float aspect) {
        const float change = aspect > 1.78f ? std::pow(1.78f / aspect, 0.4f) : aspect < 1.6f ? std::pow(1.6f / aspect, 0.6f) : 1.0f;
        return std::min(2 * std::atan(std::tan(fovy * DEG2RAD / 2) * change) * RAD2DEG, 110.0f);
    }

    // heightAt(x, z) is the height of the ground or the sea floor. Keeps the ground from coming between the camera and the ship.
    template <class HeightAt>
    Camera3D update(const FlightController& flight, Vector3 ship, float shipSpeed, bool landed, float dt, const HeightAt& heightAt) {
        const float follow = 1 - std::exp(-FOLLOW * dt), slow = 1 - std::exp(-1.8f * dt);
        forward = Vector3Normalize(Vector3Lerp(forward, flight.forward(), follow));
        up = Vector3Lerp(up, flight.up(), follow);
        up = Vector3Normalize(Vector3Subtract(up, Vector3Scale(forward, Vector3DotProduct(up, forward))));
        speed += (std::sqrt(std::clamp(shipSpeed / FlightController::MAX_SPEED, 0.0f, 1.0f)) - speed) * slow;

        close += (float(landed) - close) * (1 - std::exp(-1.2f * dt));
        const float distance = Lerp(DISTANCE + SPEED_DISTANCE * speed, 34, close);
        if (!landed && close < 0.02f) { around = 0.6f; above = 0.12f; }
        // Where it looks, and how high it is over that line.
        const Vector3 ahead = Vector3RotateByAxisAngle(Vector3RotateByAxisAngle(forward, Vector3CrossProduct(forward, up), -above * close), up, around * close);
        Vector3 at = Vector3Add(ship, Vector3Add(Vector3Scale(ahead, -distance), Vector3Scale(up, Lerp(HEIGHT, 0, close))));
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
        camera.target = Vector3Add(ship, Vector3Add(Vector3Scale(ahead, Lerp(60, 4, close)), Vector3Scale(up, Lerp(1.5f, -3.5f, close))));
        camera.up = up;
        camera.fovy = FOV + SPEED_FOV * speed;
        camera.projection = CAMERA_PERSPECTIVE;
        return camera;
    }
};

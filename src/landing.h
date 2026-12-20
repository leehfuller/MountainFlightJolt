// Landing: the ship settles on the ground by itself, puts out its legs and lowers a ramp, and climbs away again.
#pragma once
#include "flight_controller.h"
#include "ground.h"
#include "physics_world.h"
#include "scientists.h"
#include "ship.h"

class Lander {
public:
    enum class State { Flying, Descending, Landed };
    static constexpr double HIGHEST = 450;   // Metres above the ground from which it can land,
    static constexpr float FASTEST = 260;    // and how fast it may be. It brakes on the way down.

    State state = State::Flying;
    Gear gear;

    void reset() { *this = {}; }
    bool flying() const { return state == State::Flying; }
    bool landed() const { return state == State::Landed; }
    // Whether the ship could stand here. `why` says what is wrong.
    static bool possible(const Ground& ground, Vec3d ship, const char*& why) {
        why = "TOO HIGH TO LAND";
        if (ground.above(ship) > HIGHEST || (!nearMoon(ship) && altitudeOf(ship) < 0)) return false;
        why = "NO DRY LAND BELOW";
        if (!ground.dry(ship)) return false;
        why = "NO ROOM TO LAND HERE";
        if (!nearMoon(ship) && ground.terrain.clearAt(ship) > ground.terrain.heightAt(ship) + 1) return false;
        why = "TOO STEEP TO LAND HERE";
        return ground.slope(ship, 22) < 0.45;
    }
    void land() { state = State::Descending; still = 0; }
    void takeOff(FlightController& flight) {
        if (state == State::Flying) return;
        state = State::Flying;
        rising = 1.8f;
        flight.speed = std::max(flight.speed, 55.0f);
        flight.pitch = std::max(flight.pitch, 0.10f);
    }
    bool rested() const { return rising <= -6; } // A few seconds after the last start, it may land by itself again.

    // Takes over from the pilot. Returns the velocity that the ship should have, along its level axes.
    Vector3 steer(FlightController& flight, const Ground& ground, Vec3d ship, Vector3 wanted, float dt) {
        rising -= dt;
        if (state == State::Flying) return rising > 0 ? Vector3Add(wanted, {0, 30, 0}) : wanted;
        flight.speed *= std::exp(-2.4f * dt);
        if (flight.speed < 1) flight.speed = 0;
        // It leans with the ground that it stands on.
        const Vector3 slope = flight.frame.toLocal(ground.normal(ship, 22)), ahead{-std::sin(flight.yaw), 0, std::cos(flight.yaw)};
        const double left = ground.above(ship) - PhysicsWorld::SHIP_RADIUS;
        const float near = std::clamp(float(1 - left / 60), 0.0f, 1.0f), follow = 1 - std::exp(-2.2f * dt);
        flight.pitch += (-std::atan(Vector3DotProduct(slope, ahead)) * near - flight.pitch) * follow;
        flight.roll += (std::atan(Vector3DotProduct(slope, flight.levelRight())) * near - flight.roll) * follow;
        const float down = std::clamp(float(left) * 0.75f, 0.0f, 48.0f);
        if (state == State::Descending) {
            still = left < 1.2 || length(ship - last) < 0.02 ? still + dt : 0;
            last = ship;
            if (still > 0.35f && flight.speed < 2) { state = State::Landed; flight.speed = 0; }
        }
        return Vector3Add(Vector3Scale(ahead, flight.speed), {0, -down, 0});
    }
    // Moves the legs and the ramp. Each leg reaches for the ground below it.
    Ramp update(const Ground& ground, Vec3d ship, const FlightController& flight, float dt) {
        const bool low = state != State::Flying && ground.above(ship) < 90;
        gear.out = std::clamp(gear.out + (low ? dt / 1.1f : -dt / 0.9f), 0.0f, 1.0f);
        gear.ramp = std::clamp(gear.ramp + (landed() && gear.out >= 1 ? dt / 1.3f : -dt / 0.7f), 0.0f, 1.0f);
        Ramp ramp;
        if (gear.out <= 0) return ramp;
        const Vector3 up = flight.up(), nose = flight.forward(), left = Vector3CrossProduct(up, nose);
        const auto at = [&](Vector3 p) { return ship + flight.frame.toPlanet(left * p.x + up * p.y + nose * p.z); };
        // How far below a point of the ship the ground is, along the ship's own down.
        const auto drop = [&](Vector3 p) { return float(ground.above(at(p))) / std::max(up.y, 0.5f); };
        for (int i = 0; i < Gear::LEGS; ++i) gear.reach[i] = std::clamp(drop({Gear::FEET[i].x, -12, Gear::FEET[i].z}) + 12, 8.5f, 15.0f);
        const Vector3 foot{0, -12, Gear::HINGE.z - Gear::RAMP_REACH};
        const float below = std::clamp(drop(foot) + 12, 8.0f, 15.5f);
        gear.slope = std::atan2(below + Gear::HINGE.y, Gear::RAMP_REACH);
        ramp.down = gear.ramp >= 1;
        ramp.top = at({0, Gear::HINGE.y + 0.1f, Gear::HINGE.z});
        ramp.foot = ground.on(at(foot));
        return ramp;
    }

private:
    float still = 0, rising = -10;
    Vec3d last;
};

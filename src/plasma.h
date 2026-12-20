// The plasma that the Reapers shoot at the ship, and what they know about their prey.
#pragma once
#include "ground.h"

#include <random>
#include <utility>

// The ship, as its hunters see it.
struct Prey {
    Vec3d place, velocity;
    bool there = true; // False while there is nothing to shoot at.
};

struct PlasmaBolt {
    Vec3d place;
    Vector3 velocity; // In planet space.
    float damage = 0.1f, size = 1, age = 0;
    bool wet = false; // Whether it started under water.
};

class PlasmaFire {
public:
    PlasmaFire(const Ground& ground, uint32_t seed) : ground(ground), random(seed + 311) {}

    // All of them take turns, or the ship would not stand a chance. Nobody starts to gather plasma while this is false.
    bool mayCharge() const { return pause <= 0; }
    void charged() { pause = 0.9f + 1.2f * part(); }
    void holdFire(float seconds) { pause = std::max(pause, seconds); }
    // Where to aim for a moving ship. They are good at it, but not perfect.
    Vec3d aim(Vec3d from, const Prey& prey, double boltSpeed) {
        double t = 0;
        for (int i = 0; i < 4; ++i) t = length(prey.place + prey.velocity * t - from) / boltSpeed;
        const double error = 5 + 0.016 * length(prey.place - from) + 0.045 * length(prey.velocity);
        const auto off = [&] { return double(part() + part() - 1) * error * 1.5; };
        return prey.place + prey.velocity * t + Vec3d{off(), off(), off()};
    }
    void fire(Vec3d from, Vec3d at, double speed, float damage, float size) {
        flying.push_back({from, toFloat(normalize(at - from) * speed), damage, size, 0, !nearMoon(from) && altitudeOf(from) < 0});
    }
    void step(const Prey& prey, float dt) {
        pause -= dt;
        std::erase_if(flying, [&](PlasmaBolt& b) {
            constexpr int PARTS = 4; // Short steps, so that it does not skip a ridge.
            for (int i = 0; i < PARTS; ++i) {
                const Vec3d way = toDouble(b.velocity) * double(dt / PARTS);
                // The ship moves as well, so what counts is how they pass each other.
                const Vec3d off = prey.place - b.place, pass = way - prey.velocity * double(dt / PARTS);
                const double t = std::clamp(dot(off, pass) / std::max(dot(pass, pass), 1e-6), 0.0, 1.0);
                if (prey.there && length(off - pass * t) < 13 + b.size) { strikes.push_back({b.place + way * t, b.velocity, b.damage}); return true; }
                b.place = b.place + way;
                if (low(b.place) && (b.wet ? altitudeOf(b.place) < ground.terrain.floorAt(b.place) : ground.above(b.place) < 0)) { hits.push_back(b.place); return true; }
            }
            return (b.age += dt) > LIFE;
        });
    }
    struct Strike { Vec3d place; Vector3 velocity; float damage; };
    const std::vector<PlasmaBolt>& bolts() const { return flying; }
    void clear() { flying.clear(); }
    std::vector<Vec3d> takeHits() { return std::exchange(hits, {}); }        // Where plasma has hit the ground since the last call,
    std::vector<Strike> takeStrikes() { return std::exchange(strikes, {}); } // and where it has hit the ship.
    float part() { return std::uniform_real_distribution<float>(0, 1)(random); }

private:
    static constexpr float LIFE = 5;
    static bool low(Vec3d p) { return nearMoon(p) ? heightOverMoon(p) < 6000 : altitudeOf(p) < 4500; }
    Ground ground;
    std::mt19937 random;
    std::vector<PlasmaBolt> flying;
    std::vector<Vec3d> hits;
    std::vector<Strike> strikes;
    float pause = 0;
};

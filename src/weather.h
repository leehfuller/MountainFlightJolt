// The weather: storms that grow, drift, flash and fade all over the planet, and the rain around the viewer.
//
// The clouds themselves are drawn by AtmosphereRenderer, which turns the storms into a map of the whole sky. That map
// turns slowly around the planet with the wind, and so do the storms in here.
#pragma once
#include "atmosphere_renderer.h"
#include "terrain_system.h"

#include <random>

struct Storm {
    Vec3d middle;      // A direction that turns with the wind. See WeatherSystem::fromClouds().
    float radius;      // Metres, out to the edge of its highest clouds.
    float power;       // At its strongest, 0 to 1.
    float age, life;   // Seconds.
    float strength() const;
};
struct Lightning {
    Vec3d from, to;    // From inside the cloud to the ground.
    bool strikes;      // False if it stays inside the cloud.
    float age;
    uint32_t seed;
    float power() const; // It flickers.
};

class WeatherSystem {
public:
    static constexpr int STORMS = 48, CYCLONES = 10;
    static constexpr double WIND = 28; // Metres per second at the equator, towards the east.

    // Some distance ahead of the starting place there is always a storm.
    WeatherSystem(uint32_t seed, Vec3d start, Vec3d heading);
    void update(const TerrainSystem& terrain, Vec3d viewer, float dt);

    double stormAt(Vec3d place) const; // 0 to 1.
    float rainAt(Vec3d place) const;   // 0 to 1, below the clouds.
    Vec3d fromClouds(Vec3d direction) const;
    Vec3d toClouds(Vec3d direction) const;

    const std::vector<Storm>& storms() const { return all; }
    const std::vector<Vector4>& cyclones() const { return whirls; } // Direction that turns with the wind, and radius. Negative if it turns the other way.
    const std::vector<Lightning>& lightning() const { return flashes; }
    double turned() const { return angle; } // Radians since the start.
    double time() const { return seconds; }

private:
    Storm newStorm();
    std::mt19937 random;
    std::vector<Storm> all;
    std::vector<Vector4> whirls;
    std::vector<Lightning> flashes;
    double angle = 0, seconds = 0;
};

// Raindrops or snowflakes close to the viewer, and bolts of lightning. Draw after the sky.
class RainRenderer {
public:
    RainRenderer(); // Needs an open window. Throws std::runtime_error on failure.
    void draw(const WeatherSystem& weather, const SceneView& view, const AtmosphereRenderer& air, Vec3d velocity, float dt);

private:
    GpuShader drops, bolt;
    Vec3d fallen; // How far the drops have come down.
};

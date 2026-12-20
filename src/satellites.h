// What people have left in orbit: the satellites Atlas, Argus, Vulcan and Pioneer, and the space station Horizon. SatelliteModel draws
// them, and Satellites moves them. Each consists of parts that move on their own, see OrbitalBuilder.
#pragma once
#include "atmosphere_renderer.h"
#include "orbital_builder.h"
#include "physics_world.h"
#include "placing.h"

#include <random>

enum class Craft { Atlas, Argus, Vulcan, Pioneer, Horizon };

struct Satellite {
    Craft craft = Craft::Atlas;
    Vec3d place;
    LocalFrame frame;              // Level axes where it is. It moves along z.
    float speed = 20, height = 80000;
    float yaw = 0, pitch = 0, roll = 0;
    double clock = 0;              // Seconds. All its motions follow from this, except the dish.
    float dishTurn = 0, dishTilt = 0.4f; // Where Atlas points.
    std::vector<int> bodies;       // In the physics, while the ship is near.
    float size() const;            // Metres for one unit of the model.
    float radius() const;          // Of a ball around it, in metres.
    const char* name() const;
    Placing axes() const;          // From the model to level axes, without the size.
    Vec3d at(Vector3 model) const; // A point of the model in planet space.
    struct Piece { OrbitalBuilder::Part part; Placing where; };
    std::vector<Piece> pieces() const; // Where all its parts are now.
    std::vector<Vector4> balls() const; // Its shape for the physics: places in the model, and radius in units of the model.
};

class SatelliteModel {
public:
    SatelliteModel(); // Needs an open window and assets/hull.png. Throws std::runtime_error on failure.
    ~SatelliteModel();
    SatelliteModel(const SatelliteModel&) = delete;
    SatelliteModel& operator=(const SatelliteModel&) = delete;
    void castShadow(const std::vector<Satellite>& all, const SceneView& view); // The nearest one gets shadows. Call before drawing starts.
    void draw(const std::vector<Satellite>& all, const SceneView& view, const AtmosphereRenderer& air) const;
    void drawGlow(const std::vector<Satellite>& all, const SceneView& view, const AtmosphereRenderer& air) const; // Lights and thrusters, after the sky.

private:
    Mesh parts[OrbitalBuilder::PARTS]{}, card{};
    std::vector<OrbitalBuilder::Light> lights;
    Texture2D plates{};
    GpuShader shader, halo, shadowShader;
    unsigned shadowBuffer = 0, shadowMap = 0;
    Matrix shadow{};
    const Satellite* shadowed = nullptr;
};

class Satellites {
public:
    static constexpr double HEIGHT = 80000;
    Satellites(uint32_t seed, Vec3d start, Vec3d heading);
    void step(PhysicsWorld& physics, Vec3d ship, float dt); // One physics step.
    void meet(PhysicsWorld& physics, Vec3d ship, Vec3d heading); // The ship has jumped to orbit and arrives near the station.
    const std::vector<Satellite>& all() const { return crafts; }
    std::vector<Satellite> between(double t) const; // Between the last two steps, for smooth drawing.

private:
    static void letGo(Satellite& s, PhysicsWorld& physics);
    std::vector<Satellite> crafts, before; // The first one of each kind comes first, in the order of Craft.
};

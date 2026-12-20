// The scientists who wait to be rescued, on the planet and on the moon. They wander around near their camp, wave at the ship, crouch when
// a Reaper comes near, and run to the ship and climb its ramp once it has landed.
#pragma once
#include "atmosphere_renderer.h"
#include "ground.h"
#include "scientist_builder.h"

#include <random>

struct Scientist {
    enum class Act { Look, Walk, Wave, Run, Climb, Crouch };
    bool geologist = false;
    Vec3d home, place;        // Of their camp, and of their feet.
    LocalFrame frame;         // Level axes there.
    float yaw = 0, speed = 0; // Yaw as in FlightController.
    Act act = Act::Look;
    float left = 2;           // Seconds until they think of something else.
    float stride = 0;         // How far through a step they are, in radians.
    float climbed = 0;        // 0 at the foot of the ramp and 1 at the top.
    float sunlight = 1, phase = 0;
    Vec3d goal;
    Quaternion turns[BONES]{}; // How each joint is bent. It follows what they do with a little delay.
    bool posed = false;
    Vec3d beacon() const { return place + frame.y * 2.0; }
};

// What the ship offers: a ramp, if it has landed.
struct Ramp {
    bool down = false;
    Vec3d foot, top;
};

class ScientistModel {
public:
    ScientistModel(); // Needs an open window. Throws std::runtime_error on failure.
    ~ScientistModel();
    ScientistModel(const ScientistModel&) = delete;
    ScientistModel& operator=(const ScientistModel&) = delete;
    void draw(const std::vector<Scientist>& people, const SceneView& view, const AtmosphereRenderer& air) const;
    void drawGlass(const std::vector<Scientist>& people, const SceneView& view, const AtmosphereRenderer& air) const; // The helmets, after the sky.

private:
    void show(const Scientist& s, const Mesh& mesh, const SceneView& view, bool glass) const;
    GpuShader shader;
    Mesh field{}, geologist{}, bubble{};
};

class Expedition {
public:
    Expedition(const Ground& ground, uint32_t seed) : ground(ground), random(seed + 99) {}
    void place(Vec3d start, Vec3d heading); // The first one is ahead of the starting place.
    // Call once per frame. `dangers` are the Reapers. Returns how many have just come on board.
    int update(Vec3d ship, float shipSpeed, const Ramp& ramp, const std::vector<Vec3d>& dangers, float dt);

    const std::vector<Scientist>& people() const { return waiting; }
    const Scientist* nearest(Vec3d ship) const; // On the same side of space: the moon or the planet.
    int rescued() const { return saved; }
    std::vector<Vec3d> takeNewCamps() { return std::exchange(camps, {}); } // Where people were placed since the last call.

    static constexpr double RUN_RANGE = 220; // Metres from the ship at which they run for it.

private:
    Scientist someone(Vec3d near, double closest, double furthest);
    Scientist onTheMoon(size_t colony);
    void settle(Scientist& s);
    void walk(Scientist& s, Vec3d to, float speed, float dt);

    Ground ground;
    std::mt19937 random;
    std::vector<Scientist> waiting;
    std::vector<Vec3d> camps;
    int saved = 0, made = 0;
};

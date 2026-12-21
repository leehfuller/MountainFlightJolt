// MountainFlight: C++20 / raylib 6.2 / Jolt Physics 5.6
// Fly a salvage ship around a whole planet and its moon, rescue the scientists, and stay clear of the Reapers.
#include "city_renderer.h"
#include "frame_timer.h"
#include "ground_forces.h"
#include "hud.h"
#include "landing.h"
#include "moon_renderer.h"
#include "physics_world.h"
#include "planet_renderer.h"
#include "satellites.h"
#include "scientists.h"
#include "sea_life.h"
#include "shield.h"
#include "ship.h"
#include "weather.h"
#include "wreckage.h"
#include "arrival.h"

#include <cstdio>
#include <cstring>
#include <utility>

#if defined(_WIN32)
// Ask laptops with two GPUs to run the game on the fast one (NVIDIA Optimus / AMD PowerXpress).
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {
constexpr double START_HEIGHT = 340, ORBIT_HEIGHT = 80000;

struct Start { Vec3d position, heading; };
// Looks for a place by daylight with a clear way ahead, something tall in view, and both land and sea. If it can, it lets the ship fly
// towards a city.
Start findStart(const TerrainSystem& terrain, uint32_t seed) {
    std::mt19937 random(seed + 5);
    std::uniform_real_distribution<double> part(0, 1);
    Start best{};
    double bestScore = -1e9;
    const auto consider = [&](Vec3d up, Vec3d heading, double bonus) {
        const double altitude = terrain.roughHeightAt(up) + START_HEIGHT;
        const Vec3d right = cross(up, heading);
        double tallest = -1, sea = 0, blocked = 0;
        for (int ray = -3; ray <= 3; ++ray) {
            const Vec3d ahead = heading * std::cos(ray * 0.14) + right * std::sin(ray * 0.14);
            for (double d = 400; d < 12000; d += 600) {
                const double h = terrain.roughHeightAt(up + ahead * (d / PLANET_RADIUS));
                if (d > 2500) { tallest = std::max(tallest, (h - altitude) / d); if (h <= 0) sea += 1 / (7 * 16.0); }
                else if (std::abs(ray) < 2) blocked = std::max(blocked, h + 150 - altitude);
            }
        }
        const double score = std::min(tallest, 0.20) * 6 + sea * (1 - sea) * 4 - blocked * 0.05 + bonus;
        if (score > bestScore) { bestScore = score; best = {up, heading}; }
    };
    for (const City& c : terrain.cities().all()) {
        const double sun = dot(c.up, SUN_DIRECTION);
        if (c.radius < 2000 || sun < 0.26 || sun > 0.85) continue;
        const double bonus = 3 + 1.2 * part(random);
        for (int k = 0; k < 16; ++k) {
            const double angle = k * 2 * PI / 16, far = (c.radius + 5200) / PLANET_RADIUS;
            const Vec3d up = normalize(c.up + (c.x * std::cos(angle) + c.z * std::sin(angle)) * far), to = c.up - up * dot(c.up, up);
            // The skyline should not be behind a mountain.
            const double from = terrain.roughHeightAt(up) + START_HEIGHT, top = c.level + c.highest * 0.4;
            double hidden = 0;
            for (double t = 0.05; t < 0.6; t += 0.05) hidden = std::max(hidden, terrain.roughHeightAt(up + (c.up - up) * t) - (from + (top - from) * t));
            consider(up, normalize(to), bonus - std::min(hidden * 0.02, 4.0));
        }
    }
    for (int i = 0; i < 700; ++i) {
        const double y = part(random) * 2 - 1, turn = part(random) * 2 * PI, ring = std::sqrt(1 - y * y);
        const Vec3d up{ring * std::sin(turn), y, ring * std::cos(turn)};
        const double sun = dot(up, SUN_DIRECTION);
        if (sun < 0.34 || sun > 0.80 || std::fabs(y) > 0.85) continue; // The sun 20 to 53 degrees high, and not at the poles.
        const LocalFrame f = LocalFrame::at(up, northAt(up));
        for (int k = 0; k < 10; ++k) {
            const double angle = (k + part(random)) * 2 * PI / 10;
            consider(up, f.z * std::cos(angle) + f.x * std::sin(angle), 0);
        }
    }
    return best;
}

// Everything that is made again for a new world.
struct World {
    TerrainSystem terrain;
    Moon moon;
    Ground ground;
    Start start;
    PhysicsWorld physics;
    WorldObjects objects;
    ReaperPack reapers;
    PlasmaFire fire;
    Expedition people;
    GroundForces forces;
    Satellites satellites;
    WeatherSystem weather;
    World(uint32_t seed, TerrainSystem::TilePool& pool, const TerrainSystem::Progress& progress) : terrain(seed, pool, progress), moon(seed), ground{terrain, moon}, start(findStart(terrain, seed)), physics(terrain, moon.shape), objects(terrain, seed), reapers(terrain, seed, start.position, start.heading), fire(ground, seed), people(ground, seed), forces(ground, seed), satellites(seed, start.position, start.heading), weather(seed, start.position, start.heading) {
        terrain.prepare(start.position * (PLANET_RADIUS + START_HEIGHT + 600), [&](float part) { progress(0.76f + 0.24f * part); });
        // The small details are known now, so the height can be exact: over the highest ground of the first kilometre.
        double high = 0;
        for (double d = 0; d < 1200; d += 50) high = std::max(high, terrain.heightAt(start.position + start.heading * (d / PLANET_RADIUS)) - d * 0.08);
        start.position = start.position * (PLANET_RADIUS + high + START_HEIGHT);
        people.place(start.position, start.heading);
        bool first = true;
        for (const Vec3d& camp : people.takeNewCamps()) forces.guard(camp, std::exchange(first, false));
        forces.patrol(start.position, start.heading);
    }
};

// Between full screen and a window that fits the screen.
void toggleFullScreen() {
    ToggleBorderlessWindowed();
    const int monitor = GetCurrentMonitor(), w = GetMonitorWidth(monitor), h = GetMonitorHeight(monitor);
    if (w > 0 && h > 0 && !IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE)) {
        const int high = h * 3 / 4, wide = std::min(high * 16 / 9, w * 9 / 10);
        const Vector2 corner = GetMonitorPosition(monitor);
        SetWindowSize(wide, high);
        SetWindowPosition(int(corner.x) + (w - wide) / 2, int(corner.y) + (h - high) / 2);
    }
    // More frames than the screen can show only make it warm, and motion uneven.
    const int rate = GetMonitorRefreshRate(monitor);
    SetTargetFPS(rate >= 50 && rate < 120 ? rate : 120);
}

class Game {
public:
    Game(Arrival& intro, ShipModel& model) : arrival(intro), ship(model) {
        newWorld();
    }
    ~Game() { moonRenderer.show(nullptr); } // Its threads still read the moon of this world, which goes first.
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    bool closed() const { return closing; }
    void frame() {
        if (IsWindowMinimized()) { // Nothing to see, so let the computer rest. The flight goes on afterwards.
            BeginDrawing();
            EndDrawing();
            WaitTime(0.05);
            settling = 3;
            return;
        }
        const float dt = std::min(GetFrameTime(), 0.05f);
        timer.begin();
        if (arrival.remaining > 0) {
            arrival.remaining = std::max(0.0f, arrival.remaining - dt);
            flight.pitch = arrival.pitch();
            settling = 3;
        } else keys();
        timer.mark("keys");
        fly(dt);
        events(dt);
        timer.mark("things");
        draw(dt);
        timer.end();
        for (float ms; timer.gpuTime(ms);) sharpness.update(ms, GetTime());
    }

private:
    TerrainSystem::TilePool tilePool;
    Arrival& arrival;
    AtmosphereRenderer air;
    PlanetRenderer planet = arrival.beginStage<PlanetRenderer>(0.06f);
    CityRenderer cities;
    MoonRenderer moonRenderer = arrival.beginStage<MoonRenderer>(0.11f);
    ShipModel& ship;
    ReaperModel reaperModel = arrival.beginStage<ReaperModel>(0.15f);
    GroundForcesModel forcesModel;
    ScientistModel scientistModel;
    ShieldModel shieldModel;
    SatelliteModel satelliteModel = arrival.beginStage<SatelliteModel>(0.20f);
    RainRenderer rain;
    SeaLife seaLife;
    WaterEffects water;
    uint32_t worldSeed = 0;
    std::unique_ptr<World> world;
    FlightController flight;
    ChaseCamera chase;
    Hud hud;
    Lander lander;
    Shield shield;
    Wreckage wreck;
    bool destroyed = false;
    float untilNext = 0; // Seconds until there is another ship.
    Vec3d lastPlace, lastCourse; // Where the ship was destroyed, and which way it flew.
    FrameTimer timer;
    Sharpness sharpness;
    std::random_device randomSeed;
    const City* visited = nullptr; // The last one that the ship flew into.
    const Satellite* passed = nullptr; // The last one that it came close to.
    const Colony* solidColony = nullptr; // The one whose buildings the ship can hit,
    int colonyBody = 0;                  // and what they are in the physics.
    const Colony* landed = nullptr;      // The last one that the ship reached.
    float untilDust = 0;
    const World* drawnWorld = nullptr; // Whose weather the clouds show.
    bool closing = false; // The window was closed while a world was loading.
    bool covered = false; // By the loading screen.
    bool warm = false;    // Whether the graphics driver has seen everything.
    bool fromBridge = false, showHelp = true, boosted = false;
    int settling = 3; // Ignore mouse jumps while the window opens or changes size.
    double accumulator = 0;
    float shipSpeed = 0, sunlight = 1, thrust = 0;
    float shake = 0, flash = 0, sinceImpact = 1; // After an impact.

    void goTo(Vec3d place, Vec3d heading) {
        if (arrival.independent()) world->terrain.prepare(place, [this](float) { loadingFrame(); });
        else world->terrain.prepare(place);
        moonRenderer.prepare(place);
        flight.start(place, heading);
        world->physics.moveShip(place);
        world->physics.ghost(false);
        destroyed = false;
        lander.reset();
        shield.fill(6);
        world->fire.clear();
        world->fire.holdFire(14);
        streamColony();
        for (int i = 0; i < 40; ++i) world->physics.streamCity(world->terrain.cities().near(place, 1500), {});
        world->physics.settle();
        chase.snap(flight);
        accumulator = 0;
        shake = flash = 0;
        water.clear();
    }
    // A view of a colony from some way off, with the sun on its front.
    void goToMoon(const Colony& c) {
        const Vec3d up = c.frame.y, from = c.place + c.frame.z * 1650 + c.frame.x * -350;
        Vec3d place = MOON_PLACE + normalize(from - MOON_PLACE) * (length(c.place - MOON_PLACE) + 430);
        place = place + up * std::max(260 - world->moon.above(place), 0.0);
        goTo(place, normalize(c.place - place));
        flight.pitch = -0.20f;
        flight.speed = 110;
        chase.snap(flight);
        sunlight = world->moon.sunlightAt(place);
        landed = nullptr;
    }
    void damage(float amount, Vec3d from) {
        if (destroyed) return;
        const Vector3 to = flight.frame.toLocal(from - world->physics.ship()), nose = flight.forward(), up = flight.up();
        if (!shield.hit(amount, {Vector3DotProduct(to, Vector3CrossProduct(up, nose)), Vector3DotProduct(to, up), Vector3DotProduct(to, nose)})) destroy();
    }
    void destroy() {
        destroyed = true;
        untilNext = 8;
        lastPlace = world->physics.ship();
        lastCourse = flight.frame.toPlanet({-std::sin(flight.yaw), 0, std::cos(flight.yaw)});
        const Vector3 nose = flight.forward(), up = flight.up(), left = Vector3CrossProduct(up, nose);
        const Vector3 x = toFloat(flight.frame.toPlanet(left)), y = toFloat(flight.frame.toPlanet(up)), z = toFloat(flight.frame.toPlanet(nose));
        const Quaternion turn = QuaternionFromMatrix({x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1});
        world->physics.ghost(true);
        wreck.explode(world->physics, world->objects, ship, lastPlace, {lastPlace, turn}, flight.frame.toPlanet(flight.velocity({}, false, altitudeOf(lastPlace) < 0)), randomSeed());
        lander.reset();
        flight.speed = 0;
        shake = flash = 1;
        hud.say("", WHITE);
    }
    // A new one, a little way back from where the last one was lost, so that its wreck lies ahead.
    void nextShip() {
        const Ground& ground = world->ground;
        const Vec3d up = upFrom(lastPlace);
        const bool high = ground.above(lastPlace) > 5000;
        Vec3d place = lastPlace;
        if (!high) {
            place = ground.on(lastPlace - lastCourse * 1600 + up * 300);
            double top = ground.above(place); // Zero here, and then how much higher the ground on the way is.
            for (int i = 0; i <= 12; ++i) { const Vec3d p = lastPlace - lastCourse * (1600.0 - 160 * i); top = std::max(top, length(ground.on(p) - (nearMoon(p) ? MOON_PLACE : Vec3d{})) - length(place - (nearMoon(p) ? MOON_PLACE : Vec3d{}))); }
            place = ground.on(place, top + 260);
        }
        goTo(place, lastCourse);
        if (!high) flight.pitch = -0.12f;
        chase.snap(flight);
        sunlight = ground.sunlight(place);
        hud.say("SHIELD AT FULL POWER", {110, 220, 255, 255});
    }
    void streamColony() { // Makes the buildings of a colony solid when the ship comes near.
        const Vec3d at = world->physics.ship();
        if (solidColony && length(solidColony->place - at) > 14000) { world->physics.remove(colonyBody); solidColony = nullptr; }
        const Colony* c = world->moon.nearest(at);
        if (solidColony || !c || length(c->place - at) > 9000) return;
        std::vector<PhysicsWorld::Block> blocks;
        for (const LunarBuilder::Solid& s : moonRenderer.solids(*c)) blocks.push_back({s.at, s.half});
        colonyBody = world->physics.addBuilding(c->place, c->frame, blocks);
        solidColony = c;
    }
    void loadingFrame() {
        if (closing) return;
        if (arrival.independent()) {
            PollInputEvents();
            closing = WindowShouldClose();
            return;
        }
        BeginDrawing();
        arrival.draw(ship, air);
        EndDrawing();
        closing = WindowShouldClose();
    }
    void newWorld() {
        if (!arrival.independent()) arrival.start(ship);
        const float beginWorld = warm ? 0.04f : 0.24f, endWorld = warm ? 0.89f : 0.74f;
        arrival.advance(beginWorld);
        loadingFrame();
        const double began = GetTime();
        const uint32_t seed = worldSeed = randomSeed();
        seaLife.clear();
        cities.clear();
        visited = nullptr;
        passed = nullptr;
        drawnWorld = nullptr;
        solidColony = landed = nullptr;
        moonRenderer.show(nullptr);
        wreck.forget();
        world.reset(); // First free the old world: two of them may not fit in graphics memory.
        world = std::make_unique<World>(seed, tilePool, [&](float part) {
            arrival.advance(Lerp(beginWorld, endWorld, part));
            loadingFrame();
        });
        arrival.advance(endWorld);
        moonRenderer.show(&world->moon);
        if (!std::exchange(warm, true)) warmUpEverywhere();
        arrival.advance(0.94f);
        fromBridge = false;
        // Begin below the station and satellite traffic on the 80 km orbit.
        goTo(normalize(world->start.position) * (PLANET_RADIUS + 65000), world->start.heading);
        flight.pitch = 0.36f;
        shipSpeed = flight.speed = Arrival::SPEED;
        sunlight = 1;
        thrust = 0.7f;
        chase = {};
        Arrival::lockCamera(chase, flight);
        arrival.advance(0.98f);
        warmUp(4);
        arrival.finish();
        settling = 3;
        TraceLog(LOG_INFO, "LOADING: World %u ready after %.1f s", seed, GetTime() - began);
    }
    // Draws behind the loading screen until frames are quick. New shaders run up to fifty times slower until the graphics driver has
    // finished improving them in the background. It stores the result, so this only takes long at the very first start.
    void warmUp(double mostSeconds) {
        covered = true;
        const double began = GetTime();
        for (int quick = 0, i = 0; i < 4 || (quick < 3 && GetTime() - began < mostSeconds); ++i) {
            const double before = GetTime();
            draw(0);
            glFinish();
            // Leave room for the compositor between hidden views.
            if (arrival.independent()) WaitTime(0.006);
            closing = closing || WindowShouldClose(); // raylib forgets this with the next frame.
            quick = GetTime() - before < 0.06 ? quick + 1 : 0;
        }
        covered = false;
        for (float ms; timer.gpuTime(ms);) {} // These frames say nothing about the speed of the game.
    }
    // The sea, the night, space and the moon each use other shaders, or use them in another way.
    void warmUpEverywhere() {
        const TerrainSystem& terrain = world->terrain;
        const Vec3d heading = world->start.heading;
        Vec3d sea = world->start.position;
        for (int i = 0; i < 3000 && terrain.roughFloorAt(sea) > -60; ++i) sea = normalize(sea + heading * 0.002);
        std::vector<Vec3d> places{sea * (PLANET_RADIUS - 25), sea * (PLANET_RADIUS + 60), sea * (PLANET_RADIUS + ORBIT_HEIGHT)};
        for (const City& c : terrain.cities().all()) if (dot(c.up, SUN_DIRECTION) < -0.2 && c.radius > 1500) { places.push_back(c.place(0, 0, c.highest + 80)); break; }
        const auto enemies = world->reapers.all();
        int done = 0, total = int(places.size()) + 2;
        for (const Reaper& r : enemies) if (r.breed != Breed::Interceptor) ++total;
        const auto look = [&](Vec3d place, Vec3d way, float pitch) {
            // No physics steps run in these views. Let draw() stream visible
            // tiles without building collision meshes for a temporary camera.
            flight.start(place, way);
            world->physics.moveShip(place);
            accumulator = 0;
            water.clear();
            flight.pitch = pitch;
            chase.snap(flight);
            warmUp(4);
            arrival.advance(0.74f + 0.19f * float(++done) / float(total));
        };
        for (const Vec3d& place : places) look(place, northAt(place), -0.4f);
        for (const Reaper& r : enemies) if (r.breed != Breed::Interceptor) look(r.at({0, 14, -190}), r.frame.toPlanet(r.forward()), -0.05f);
        const Satellite station = world->satellites.all()[size_t(Craft::Horizon)];
        look(station.at({0, 30, -70}), station.frame.toPlanet(station.axes().z), -0.3f);
        // Point the camera at the moon from planetary orbit. This uses the
        // already streamed distant tiles without requesting landing detail.
        const Vec3d toMoon = normalize(MOON_PLACE);
        look(toMoon * (PLANET_RADIUS + ORBIT_HEIGHT), northAt(toMoon), 1.42f);
    }
    void restart() { goTo(world->start.position, world->start.heading); sunlight = world->terrain.sunlightAt(world->start.position); }

    void keys() {
        if (IsKeyPressed(KEY_F1)) showHelp = !showHelp;
        if (IsKeyPressed(KEY_F11)) { toggleFullScreen(); settling = 3; }
        if (IsKeyPressed(KEY_L) && !destroyed) {
            const char* why = "";
            if (!lander.flying()) lander.takeOff(flight);
            else if (Lander::possible(world->ground, world->physics.ship(), why)) lander.land();
            else hud.say(why, {255, 206, 84, 255});
        }
        if (IsKeyPressed(KEY_V)) fromBridge = !fromBridge;
        if (IsKeyPressed(KEY_R)) restart();
        if (IsKeyPressed(KEY_T)) {
            const bool back = nearMoon(world->physics.ship());
            goTo(normalize(back ? world->start.position : world->physics.ship()) * (PLANET_RADIUS + ORBIT_HEIGHT), back ? world->start.heading : flight.frame.toPlanet({-std::sin(flight.yaw), 0, std::cos(flight.yaw)}));
            flight.pitch = -0.62f;
            flight.speed = 220;
            world->reapers.meet(world->physics, world->physics.ship(), flight.frame.toPlanet(flight.forward()));
            world->satellites.meet(world->physics, world->physics.ship(), flight.frame.toPlanet(flight.forward()));
            chase.snap(flight);
        }
        if (IsKeyPressed(KEY_M)) { // To the moon, and from there to the next colony.
            const std::vector<Colony>& all = world->moon.colonies;
            const Colony* near = world->moon.nearest(world->physics.ship());
            goToMoon(near ? all[size_t(near - all.data() + 1) % all.size()] : all.front());
        }
        if (IsKeyPressed(KEY_TAB) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) { // Alt+Tab only switches windows.
            newWorld();
        }
    }

    void fly(float dt) {
        const auto held = [](int a, int b) { return float(IsKeyDown(a) || IsKeyDown(b)); };
        const auto pair = [](int plus, int minus) { return float(IsKeyDown(plus)) - float(IsKeyDown(minus)); };
        Vector2 mouse = GetMouseDelta();
        if (!IsWindowFocused()) settling = 3;
        if (settling > 0) { --settling; mouse = {}; }
        if (!lander.flying() && (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_SPACE))) lander.takeOff(flight);
        const bool steered = !destroyed && lander.flying();
        if (!lander.flying()) chase.look(mouse);
        if (steered && arrival.remaining <= 0) flight.update(mouse, IsMouseButtonDown(MOUSE_BUTTON_LEFT), IsMouseButtonDown(MOUSE_BUTTON_RIGHT), held(KEY_D, KEY_RIGHT) - held(KEY_A, KEY_LEFT), pair(KEY_UP, KEY_DOWN), dt);
        boosted = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        PhysicsWorld& physics = world->physics;
        const bool underWater = altitudeOf(physics.ship()) < 0;
        if (underWater) flight.drag(dt);
        Vector3 wanted = !steered ? Vector3{} : flight.velocity({pair(KEY_E, KEY_Q), pair(KEY_SPACE, KEY_C), pair(KEY_W, KEY_S)}, boosted, underWater);
        if (arrival.remaining > 0) wanted = Vector3Scale(flight.forward(), flight.speed);
        if (destroyed) { // There is nobody to steer, so the view follows what is left.
            const Vec3d to = wreck.empty() ? Vec3d{} : wreck.middle(physics) - physics.ship();
            wanted = Vector3ClampValue(flight.frame.toLocal(to * 3), 0, 900);
            flight.roll *= std::exp(-1.5f * dt);
            flight.pitch += (-0.30f - flight.pitch) * (1 - std::exp(-0.8f * dt));
            untilNext -= dt;
        } else {
            // Slow and low beside somebody who waits, the ship lands by itself.
            const Scientist* person = world->people.nearest(physics.ship());
            const char* why = "";
            if (lander.flying() && lander.rested() && Vector3Length(wanted) < 35 && world->ground.above(physics.ship()) < 80 && person && length(person->place - physics.ship()) < 500 && Lander::possible(world->ground, physics.ship(), why)) lander.land();
            wanted = lander.steer(flight, world->ground, physics.ship(), wanted, dt);
        }
        shipSpeed = Vector3Length(wanted);
        const float cruise = float(FlightController::cruise(physics.ship())); // Far out, the same speed carries it further.
        const Vec3d course = flight.frame.toPlanet(wanted) * cruise;
        streamColony();

        timer.mark("steering");
        physics.stream(course);
        physics.streamCity(world->terrain.cities().near(physics.ship(), 2500 + shipSpeed), flight.frame.toPlanet(wanted));
        timer.mark("new ground");
        for (accumulator = std::min(accumulator + dt, 0.2); accumulator >= PhysicsWorld::STEP; accumulator -= PhysicsWorld::STEP) {
            const Prey prey{physics.ship(), course, !destroyed};
            world->reapers.step(physics, world->fire, prey, float(PhysicsWorld::STEP));
            world->forces.step(physics, world->fire, prey, float(PhysicsWorld::STEP));
            world->fire.step(prey, float(PhysicsWorld::STEP));
            world->satellites.step(physics, physics.ship(), float(PhysicsWorld::STEP));
            physics.step(course);
            flight.level(physics.ship(), float(PhysicsWorld::STEP));
        }
        timer.mark("physics");
        if (destroyed && untilNext <= 0) { nextShip(); return; }
        shake = std::max(shake, 0.55f * water.update(world->terrain, physics.ship(), flight.frame.toPlanet(wanted), flight.frame.toPlanet(flight.forward()), dt));
    }

    void events(float dt) {
        sinceImpact += dt;
        shake *= std::exp(-3.5f * dt);
        flash *= std::exp(-3 * dt);
        if (!destroyed) shield.update(dt);
        for (const Impact& hit : world->physics.takeImpacts()) {
            const bool withShip = hit.a == Thing::Ship || hit.b == Thing::Ship;
            const float strength = std::clamp(hit.speed / (withShip ? 220.0f : 40.0f), 0.05f, 1.0f);
            if (withShip) {
                if (destroyed || (!lander.flying() && hit.speed < 60)) continue;
                if (sinceImpact < 0.2f) continue; // Sliding along the ground is one long impact.
                sinceImpact = 0;
                shake = std::max(shake, strength);
                flash = std::max(flash, strength - 0.1f);
                flight.speed *= 1 - 0.55f * strength;
                damage(std::clamp((hit.speed - 20) / 300, 0.0f, 1.2f), hit.place);
            } else if (length(hit.place - world->physics.ship()) > 1500) continue;
            world->objects.burst(hit, withShip ? strength : strength * 0.35f);
        }
        for (const PlasmaFire::Strike& hit : world->fire.takeStrikes()) {
            world->objects.burst({Thing::Ship, Thing::Enemy, hit.place, {}, 200}, 0.6f);
            shake = std::max(shake, 0.35f + hit.damage * 2);
            flash = std::max(flash, 0.12f + hit.damage);
            damage(hit.damage, hit.place);
        }
        wreck.update(world->physics, world->objects, world->physics.ship(), dt);
        for (const GroundForces::Dust& d : world->forces.takeDust()) world->objects.trail(d.place, d.velocity);
        for (const Vec3d& place : world->fire.takeHits()) {
            const double away = length(place - world->physics.ship());
            if (!nearMoon(place) && world->terrain.floorAt(place) < -1) { if (away < 6000) water.splash(place, {}, 0.6f); continue; }
            world->objects.burst({Thing::Enemy, Thing::Ground, place, {}, 200}, 1);
            world->objects.burst({Thing::Enemy, Thing::Crate, place, {}, 200}, 1);
            if (away < 600) shake = std::max(shake, float(0.5 * (1 - away / 600)));
        }
        for (const ReaperPack::Plunge& p : world->reapers.takePlunges())
            if (length(p.place - world->physics.ship()) < 6000) water.splash(p.place, p.velocity, p.strength);
        for (const Satellite& s : world->satellites.all()) {
            const double away = length(s.place - world->physics.ship());
            if (&s == passed && away > s.radius() * 4 + 2000) passed = nullptr;
            if (&s == passed || away > s.radius() + 260) continue;
            passed = &s;
            hud.say(s.name(), {150, 240, 255, 255});
        }
        const Vec3d here = world->physics.ship();
        if (const Colony* c = world->moon.nearest(here); !c) landed = nullptr;
        else if (c != landed && length(c->place - here) < 2600) {
            landed = c;
            hud.say("WELCOME TO " + c->name, {255, 226, 160, 255});
        }
        // Low over the moon, the engines blow the dust away.
        untilDust -= dt;
        const bool landing = lander.state == Lander::State::Descending;
        if (const double above = heightOverMoon(here) < 5000 ? world->moon.above(here) : landing ? world->ground.above(here) : 1e9; above < 75 && untilDust <= 0 && !lander.landed() && !destroyed) {
            untilDust = 0.018f;
            const Vec3d up = upFrom(here);
            world->objects.blow(here - up * above, flight.frame.z, float(1 - above / 80) * std::min(0.35f + shipSpeed / 400, 1.0f));
        }
        if (const City* city = world->terrain.cities().near(world->physics.ship(), 0); city && city != visited && altitudeOf(world->physics.ship()) < 3000) {
            visited = city;
            hud.say("WELCOME TO " + city->name, {255, 226, 160, 255});
        }
        world->objects.update(world->physics, here, shipSpeed, dt);
        const Ramp ramp = lander.update(world->ground, here, flight, dt);
        std::vector<Vec3d> dangers;
        for (const Reaper& r : world->reapers.all()) if (r.breed == Breed::Interceptor && length(r.place - here) < 4000) dangers.push_back(r.place);
        for (const GroundUnit& u : world->forces.all()) if (length(u.place - here) < 4000) dangers.push_back(u.place);
        if (world->people.update(here, shipSpeed, ramp, dangers, dt) > 0) hud.say(TextFormat("RESCUED!  %d SAFE ON BOARD", world->people.rescued()), {70, 255, 170, 255});
        for (const Vec3d& camp : world->people.takeNewCamps()) world->forces.guard(camp, false);
    }

    void draw(float dt) {
        const TerrainSystem& terrain = world->terrain;
        timer.beginGpu();
        const double between = accumulator / PhysicsWorld::STEP;
        const Vec3d place = world->physics.shipBetween(between);
        const LocalFrame frame = LocalFrame(flight.frame);
        const Moon& moon = world->moon;
        const double altitude = altitudeOf(place);
        const bool onMoon = heightOverMoon(place) < 15000;
        const Vector3 nose = flight.forward(), top = flight.up();
        const ShipAxes axes{Vector3CrossProduct(nose, top), top, nose};

        // The camera works in metres relative to the ship.
        if (arrival.remaining > 0) Arrival::lockCamera(chase, flight);
        Camera3D camera = chase.update(flight, {0, 0, 0}, shipSpeed, !lander.flying(), dt, [&](float x, float z) {
            const Vec3d p = place + frame.x * x + frame.z * z;
            if (onMoon) return float(moon.heightAt(p) - length(place - MOON_PLACE));
            return altitude > 30000 ? -30000.0f : float(terrain.floorAt(p) - altitude);
        });
        if (fromBridge && !destroyed) { // On the roof of the bridge, looking over the nose.
            camera.position = Vector3Add(Vector3Scale(nose, 8.0f), Vector3Scale(top, 6.2f));
            camera.target = Vector3Add(camera.position, nose);
            camera.up = top;
            camera.fovy = 65;
        }
        camera.fovy = ChaseCamera::fitted(camera.fovy, float(GetRenderWidth()) / float(std::max(GetRenderHeight(), 1)));
        if (shake > 0.004f) {
            const float t = float(std::fmod(GetTime(), 100.0));
            const Vector3 jolt{std::sin(t * 71) + std::sin(t * 43), std::sin(t * 83 + 1) + std::sin(t * 37), std::sin(t * 61 + 2)};
            camera.target = Vector3Add(camera.target, Vector3Scale(jolt, shake * Vector3Distance(camera.target, camera.position) * 0.012f));
            camera.position = Vector3Add(camera.position, Vector3Scale(jolt, shake * (fromBridge ? 0.1f : 0.7f)));
        }
        // Once the ship has dived, the camera follows it under the waves.
        if (altitude < -4) camera.position.y = std::min(camera.position.y, Lerp(16.0f, -2.2f, std::clamp(float(-4 - altitude) / 9, 0.0f, 1.0f)) - float(altitude));
        // Waves break over a camera that is right on the surface, so it always stays a little above or below.
        if (const double height = altitude + camera.position.y; std::fabs(height) < 2.2 && terrain.floorAt(place + frame.toPlanet(camera.position)) < -4) camera.position.y += float((height < 0 ? -2.2 : 2.2) - height);
        sunlight += ((nearMoon(place) ? moon.sunlightAt(place) : terrain.sunlightAt(place)) - sunlight) * (1 - std::exp(-6 * dt));
        thrust += (std::sqrt(std::clamp(shipSpeed / FlightController::MAX_SPEED, 0.0f, 1.0f)) - thrust) * (1 - std::exp(-3 * dt));

        const Vec3d eye = place + frame.toPlanet(camera.position);
        world->terrain.update(eye, frame.toPlanet(Vector3Scale(nose, shipSpeed)), 6);
        timer.mark("terrain");
        // Exercise the same shaders with fewer pixels while the loading scene is visible.
        const float scale = covered && arrival.independent() ? std::min(sharpness.scale(), 0.5f) : sharpness.scale();
        SceneView view = SceneView::make(eye, frame, camera, GetRenderWidth(), GetRenderHeight(), scale, float(std::fmod(GetTime(), 3600.0)));
        const Vector3 at = view.relative(place);
        const std::vector<Reaper> reapers = world->reapers.between(between);
        const std::vector<Satellite> satellites = world->satellites.between(between);
        std::vector<Vector4> shadows = world->objects.shadows(world->physics, view, between);
        for (const Reaper& r : reapers) {
            const Vector3 p = view.relative(r.place);
            if (r.breed == Breed::Interceptor && Vector3Length(p) < 3000) shadows.insert(shadows.begin(), {p.x, p.y, p.z, 13});
        }
        const std::vector<Scientist>& people = world->people.people();
        for (const GroundUnit& u : world->forces.all()) if (const Vector3 p = view.relative(u.place + u.frame.y * double(u.radius() * 0.35f)); Vector3Length(p) < 1200) shadows.insert(shadows.begin(), {p.x, p.y, p.z, u.radius() * 0.8f});
        for (const Scientist& s : people) if (const Vector3 p = view.relative(s.place + s.frame.y * 0.9); Vector3Length(p) < 400) shadows.insert(shadows.begin(), {p.x, p.y, p.z, 0.7f});
        std::vector<Vec3d> beacons;
        for (const Scientist& s : people) if (length(s.place - place) < 60000) beacons.push_back(s.beacon());
        std::vector<Swimmer> swimmers;
        for (const Reaper& r : reapers) if (r.breed == Breed::Leviathan) swimmers.push_back(r.swimmer());
        water.follow(std::move(swimmers), eye, dt);
        ReaperModel::bendLight(reapers, view);
        ship.castShadow(view, at, axes, lander.gear, !destroyed);
        satelliteModel.castShadow(satellites, view);
        // The searchlight comes on where the sun does not reach.
        view.lampAt = Vector3Add(at, Vector3Add(Vector3Scale(nose, 17), Vector3Scale(top, -2)));
        view.lampDir = Vector3Normalize(Vector3Subtract(nose, Vector3Scale(top, 0.10f)));
        const float day = std::clamp(float(dot(normalize(place), SUN_DIRECTION)) * 3 + 0.3f, 0.0f, 1.0f);
        view.lampPower = altitude < 0 ? 6.0f * std::clamp(float(-altitude) / 260 + (1 - day) * 0.8f - 0.10f, 0.0f, 1.0f) : onMoon ? 2.4f * std::clamp(0.6f - 2 * sunlight, 0.0f, 1.0f) * std::clamp(float(2 - heightOverMoon(place) / 3000), 0.0f, 1.0f) : 0.0f;
        moonRenderer.update(view, frame.toPlanet(Vector3Scale(nose, shipSpeed)), place, GetTime());
        world->weather.update(terrain, eye, dt);
        air.setWeather(world->weather, view, drawnWorld != world.get());
        drawnWorld = world.get();
        if (covered) glFinish();
        timer.mark("weather");

        BeginDrawing();
        cities.prepare(terrain, view);
        timer.mark("cities");
        air.begin(view);
        if (!destroyed) ship.draw(view, air, at, axes, sunlight, thrust, lander.gear, false);
        wreck.draw(world->physics, ship, view, air, sunlight, between);
        for (const Reaper& r : reapers) reaperModel.draw(r, view, air);
        forcesModel.draw(world->forces.all(), reaperModel, view, air);
        scientistModel.draw(people, view, air);
        satelliteModel.draw(satellites, view, air);
        world->objects.draw(world->physics, view, air, planet.rockTexture(), between);
        timer.mark("drawing things");
        seaLife.draw(terrain, worldSeed, view, air, place, GetTime());
        cities.draw(terrain, view, air, planet.rockTexture());
        if (covered) glFinish();
        timer.mark("drawing cities");
        moonRenderer.draw(view, air);
        if (covered) glFinish();
        timer.mark("drawing the moon");
        planet.draw(terrain, view, air, shadows);
        planet.drawWater(terrain, view, air, water.foam(view));
        if (covered) glFinish();
        timer.mark("drawing ground");
        air.drawSky(view);
        if (covered) glFinish();
        timer.mark("drawing sky");
        cities.drawLights(view, air);
        moonRenderer.drawGlow(view, air);
        scientistModel.drawGlass(people, view, air);
        world->objects.drawGlow(beacons, view, air);
        satelliteModel.drawGlow(satellites, view, air);
        GroundForcesModel::drawGlow(world->forces.all(), reaperModel, view, air);
        reaperModel.drawGlow(reapers, world->fire.bolts(), view, air);
        if (!destroyed) {
            ship.draw(view, air, at, axes, sunlight, thrust, lander.gear, true);
            shieldModel.draw(shield, view, air, at, axes);
        }
        rain.draw(world->weather, view, air, frame.toPlanet(Vector3Scale(nose, shipSpeed)), dt);
        water.draw(view, air, dt);
        const bool offscreen = covered && arrival.independent();
        // Without a native overlay, draw the moving foreground into the window
        // first, then blend the live orbit render over it.
        const float foreground = !covered && !arrival.independent() ? arrival.foreground() : 0;
        if (foreground > 0) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glDepthMask(GL_TRUE);
            arrival.draw(ship, air);
        }
        air.finish(view, flash, water.wet(), offscreen, 1 - foreground);
        if (covered) {
            if (!offscreen) arrival.draw(ship, air);
        }
        else if (arrival.remaining <= 0) hud.draw({view, flight, world->people, world->forces.all(), shield, lander, world->weather, reapers, satellites, terrain.cities(), moon, terrain.map(), place, shipSpeed, float(FlightController::cruise(place)), nearMoon(place) ? float(moon.above(place)) : float(altitude - terrain.floorAt(place)), showHelp, boosted, destroyed}, dt);
        rlDrawRenderBatchActive();
        timer.endGpu();
        timer.mark("drawing the rest");
        if (offscreen) PollInputEvents();
        else EndDrawing();
        if (!covered && arrival.remaining > 0) arrival.presented();
        timer.mark("showing");
    }
};
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1440, 900, "MountainFlight | raylib + Jolt Physics");
    SetWindowMinSize(480, 360);
    toggleFullScreen();         // Full screen by default. F11 switches to a normal window and back.
    DisableCursor();            // The mouse flies the ship.
    int result = 0;
    try {
        ShipModel ship;
        Arrival intro;
        intro.reset();
        BeginDrawing();
        ClearBackground({2, 4, 13, 255});
        intro.sky();
        EndDrawing();
        intro.start(ship);
        Game game(intro, ship);
        while (!game.closed() && !WindowShouldClose()) game.frame();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Fatal error: %s\n", error.what());
        result = 1;
    }
    CloseWindow();
    return result;
}

// MountainFlight: C++20 / raylib 6.2 / Jolt Physics 5.6
// Fly a salvage ship around a whole planet, rescue people, and keep an eye on the Reapers.
#include "city_renderer.h"
#include "hud.h"
#include "physics_world.h"
#include "planet_renderer.h"
#include "sea_life.h"
#include "ship.h"
#include "weather.h"

#include <cstdio>
#include <cstring>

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
    Start start;
    PhysicsWorld physics;
    WorldObjects objects;
    ReaperPack reapers;
    WeatherSystem weather;
    explicit World(uint32_t seed) : terrain(seed), start(findStart(terrain, seed)), physics(terrain), objects(terrain, seed), reapers(terrain, seed, start.position, start.heading), weather(seed, start.position, start.heading) {
        terrain.prepare(start.position * (PLANET_RADIUS + START_HEIGHT + 600));
        // The small details are known now, so the height can be exact: over the highest ground of the first kilometre.
        double ground = 0;
        for (double d = 0; d < 1200; d += 50) ground = std::max(ground, terrain.heightAt(start.position + start.heading * (d / PLANET_RADIUS)) - d * 0.08);
        start.position = start.position * (PLANET_RADIUS + ground + START_HEIGHT);
        objects.placeSurvivors(start.position, start.heading);
    }
};

void loadingScreen(const char* text) {
    for (int i = 0; i < 3; ++i) { // A few times, so that it also shows after the switch to full screen.
        BeginDrawing();
        ClearBackground({14, 25, 40, 255});
        const int size = GetScreenHeight() / 24;
        DrawText(text, (GetScreenWidth() - MeasureText(text, size)) / 2, (GetScreenHeight() - size) / 2, size, {143, 244, 219, 255});
        EndDrawing();
    }
}

class Game {
public:
    Game() {
        newWorld();
    }
    void frame() {
        const float dt = std::min(GetFrameTime(), 0.05f);
        keys();
        fly(dt);
        events(dt);
        draw(dt);
    }

private:
    AtmosphereRenderer air;
    PlanetRenderer planet;
    CityRenderer cities;
    ShipModel ship;
    ReaperModel reaperModel;
    RainRenderer rain;
    SeaLife seaLife;
    WaterEffects water;
    uint32_t worldSeed = 0;
    std::unique_ptr<World> world;
    FlightController flight;
    ChaseCamera chase;
    Hud hud;
    std::random_device randomSeed;
    const City* visited = nullptr; // The last one that the ship flew into.
    const World* drawnWorld = nullptr; // Whose weather the clouds show.
    bool fromBridge = false, showHelp = true, boosted = false;
    int settling = 3; // Ignore mouse jumps while the window opens or changes size.
    double accumulator = 0;
    float shipSpeed = 0, sunlight = 1, thrust = 0;
    float shake = 0, flash = 0, sinceImpact = 1; // After an impact.

    void goTo(Vec3d place, Vec3d heading) {
        world->terrain.prepare(place);
        flight.start(place, heading);
        world->physics.moveShip(place);
        for (int i = 0; i < 40; ++i) world->physics.streamCity(world->terrain.cities().near(place, 1500), {});
        world->physics.settle();
        chase.snap(flight);
        accumulator = 0;
        shake = flash = 0;
        water.clear();
    }
    void newWorld() { // A different one every time.
        const double began = GetTime();
        const uint32_t seed = worldSeed = randomSeed();
        seaLife.clear();
        cities.clear();
        visited = nullptr;
        drawnWorld = nullptr;
        world.reset(); // First free the old world: two of them may not fit in graphics memory.
        world = std::make_unique<World>(seed);
        restart();
        settling = 3;
        TraceLog(LOG_INFO, "LOADING: World %u ready after %.1f s", seed, GetTime() - began);
    }
    void restart() { goTo(world->start.position, world->start.heading); sunlight = world->terrain.sunlightAt(world->start.position); }

    void keys() {
        if (IsKeyPressed(KEY_F1)) showHelp = !showHelp;
        if (IsKeyPressed(KEY_F11)) { ToggleBorderlessWindowed(); settling = 3; }
        if (IsKeyPressed(KEY_V)) fromBridge = !fromBridge;
        if (IsKeyPressed(KEY_R)) restart();
        if (IsKeyPressed(KEY_T)) {
            goTo(normalize(world->physics.ship()) * (PLANET_RADIUS + ORBIT_HEIGHT), flight.frame.toPlanet({-std::sin(flight.yaw), 0, std::cos(flight.yaw)}));
            flight.pitch = -0.62f;
            flight.speed = 900;
            chase.snap(flight);
        }
        if (IsKeyPressed(KEY_TAB) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) { // Alt+Tab only switches windows.
            loadingScreen("Creating a new world...");
            newWorld();
        }
    }

    void fly(float dt) {
        const auto held = [](int a, int b) { return float(IsKeyDown(a) || IsKeyDown(b)); };
        const auto pair = [](int plus, int minus) { return float(IsKeyDown(plus)) - float(IsKeyDown(minus)); };
        Vector2 mouse = GetMouseDelta();
        if (!IsWindowFocused()) settling = 3;
        if (settling > 0) { --settling; mouse = {}; }
        flight.update(mouse, IsMouseButtonDown(MOUSE_BUTTON_LEFT), IsMouseButtonDown(MOUSE_BUTTON_RIGHT), held(KEY_D, KEY_RIGHT) - held(KEY_A, KEY_LEFT), pair(KEY_UP, KEY_DOWN), dt);
        boosted = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        PhysicsWorld& physics = world->physics;
        const bool underWater = altitudeOf(physics.ship()) < 0;
        if (underWater) flight.drag(dt);
        const Vector3 wanted = flight.velocity({pair(KEY_E, KEY_Q), pair(KEY_SPACE, KEY_C), pair(KEY_W, KEY_S)}, boosted, underWater);
        shipSpeed = Vector3Length(wanted);

        physics.stream(flight.frame.toPlanet(wanted));
        physics.streamCity(world->terrain.cities().near(physics.ship(), 2500 + shipSpeed), flight.frame.toPlanet(wanted));
        for (accumulator = std::min(accumulator + dt, 0.2); accumulator >= PhysicsWorld::STEP; accumulator -= PhysicsWorld::STEP) {
            world->reapers.step(physics, physics.ship(), float(PhysicsWorld::STEP));
            physics.step(flight.frame.toPlanet(wanted));
            flight.frame.moveTo(physics.ship());
        }
        shake = std::max(shake, 0.55f * water.update(world->terrain, physics.ship(), flight.frame.toPlanet(wanted), flight.frame.toPlanet(flight.forward()), dt));
    }

    void events(float dt) {
        sinceImpact += dt;
        shake *= std::exp(-3.5f * dt);
        flash *= std::exp(-3 * dt);
        for (const Impact& hit : world->physics.takeImpacts()) {
            const bool withShip = hit.a == Thing::Ship || hit.b == Thing::Ship;
            const float strength = std::clamp(hit.speed / (withShip ? 220.0f : 40.0f), 0.05f, 1.0f);
            if (withShip) {
                if (sinceImpact < 0.2f) continue; // Sliding along the ground is one long impact.
                sinceImpact = 0;
                shake = std::max(shake, strength);
                flash = std::max(flash, strength - 0.1f);
                flight.speed *= 1 - 0.55f * strength;
            } else if (length(hit.place - world->physics.ship()) > 1500) continue;
            world->objects.burst(hit, withShip ? strength : strength * 0.35f);
        }
        for (const Vec3d& place : world->reapers.takeHits()) {
            const double away = length(place - world->physics.ship());
            if (world->terrain.floorAt(place) < -1) { if (away < 6000) water.splash(place, {}, 0.6f); continue; }
            world->objects.burst({Thing::Enemy, Thing::Ground, place, {}, 200}, 1);
            world->objects.burst({Thing::Enemy, Thing::Crate, place, {}, 200}, 1);
            if (away < 600) shake = std::max(shake, float(0.5 * (1 - away / 600)));
        }
        if (const City* city = world->terrain.cities().near(world->physics.ship(), 0); city && city != visited && altitudeOf(world->physics.ship()) < 3000) {
            visited = city;
            hud.say("WELCOME TO " + city->name, {255, 226, 160, 255});
        }
        if (world->objects.update(world->physics, world->physics.ship(), shipSpeed, dt)) hud.say(TextFormat("RESCUED!  %d SAFE ON BOARD", world->objects.rescued()), {70, 255, 170, 255});
    }

    void draw(float dt) {
        const TerrainSystem& terrain = world->terrain;
        const double between = accumulator / PhysicsWorld::STEP;
        const Vec3d place = world->physics.shipBetween(between);
        const LocalFrame frame = LocalFrame(flight.frame);
        const double altitude = altitudeOf(place);
        const Vector3 nose = flight.forward(), top = flight.up();
        const ShipAxes axes{Vector3CrossProduct(nose, top), top, nose};

        // The camera works in metres relative to the ship.
        Camera3D camera = chase.update(flight, {0, 0, 0}, shipSpeed, dt, [&](float x, float z) { return float(terrain.floorAt(place + frame.x * x + frame.z * z) - altitude); });
        if (fromBridge) { // On the roof of the bridge, looking over the nose.
            camera.position = Vector3Add(Vector3Scale(nose, 8.0f), Vector3Scale(top, 6.2f));
            camera.target = Vector3Add(camera.position, nose);
            camera.up = top;
            camera.fovy = 65;
        }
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
        sunlight += (terrain.sunlightAt(place) - sunlight) * (1 - std::exp(-6 * dt));
        thrust += (std::sqrt(std::clamp(shipSpeed / FlightController::MAX_SPEED, 0.0f, 1.0f)) - thrust) * (1 - std::exp(-3 * dt));

        const Vec3d eye = place + frame.toPlanet(camera.position);
        world->terrain.update(eye, frame.toPlanet(Vector3Scale(nose, shipSpeed)), 6);
        SceneView view = SceneView::make(eye, frame, camera, GetRenderWidth(), GetRenderHeight(), float(std::fmod(GetTime(), 3600.0)));
        const Vector3 at = view.relative(place);
        const std::vector<Reaper> reapers = world->reapers.between(between);
        std::vector<Vector4> shadows = world->objects.shadows(world->physics, view, between);
        for (const Reaper& r : reapers) {
            const Vector3 p = view.relative(r.place);
            if (Vector3Length(p) < 3000) shadows.insert(shadows.begin(), {p.x, p.y, p.z, 13});
        }
        ship.castShadow(view, at, axes);
        // The searchlight comes on where the sun does not reach.
        view.lampAt = Vector3Add(at, Vector3Add(Vector3Scale(nose, 17), Vector3Scale(top, -2)));
        view.lampDir = Vector3Normalize(Vector3Subtract(nose, Vector3Scale(top, 0.10f)));
        const float day = std::clamp(float(dot(normalize(place), SUN_DIRECTION)) * 3 + 0.3f, 0.0f, 1.0f);
        view.lampPower = altitude < 0 ? 6.0f * std::clamp(float(-altitude) / 260 + (1 - day) * 0.8f - 0.10f, 0.0f, 1.0f) : 0.0f;
        world->weather.update(terrain, eye, dt);
        air.setWeather(world->weather, view, drawnWorld != world.get());
        drawnWorld = world.get();

        BeginDrawing();
        cities.prepare(terrain, view);
        air.begin(view);
        ship.draw(view, air, at, axes, sunlight, thrust, false);
        for (const Reaper& r : reapers) reaperModel.draw(r, view, air);
        world->objects.draw(world->physics, view, air, planet.rockTexture(), between);
        seaLife.draw(terrain, worldSeed, view, air, place, GetTime());
        cities.draw(terrain, view, air, planet.rockTexture());
        planet.draw(terrain, view, air, shadows);
        planet.drawWater(terrain, view, air, water.foam(view));
        air.drawSky(view);
        cities.drawLights(view, air);
        world->objects.drawGlow(world->physics, view, air, between);
        reaperModel.drawGlow(reapers, world->reapers.bolts(), view, air);
        ship.draw(view, air, at, axes, sunlight, thrust, true);
        rain.draw(world->weather, view, air, frame.toPlanet(Vector3Scale(nose, shipSpeed)), dt);
        water.draw(view, air, dt);
        air.finish(view, flash, water.wet());
        hud.draw({view, flight, world->objects, world->weather, reapers, terrain.cities(), terrain.map(), place, shipSpeed, float(altitude - terrain.floorAt(place)), showHelp, boosted}, dt);
        EndDrawing();
    }
};
} // namespace

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1440, 900, "MountainFlight | raylib + Jolt Physics");
    ToggleBorderlessWindowed(); // Full screen by default. F11 switches to a normal window and back.
    DisableCursor();            // The mouse flies the ship.
    SetTargetFPS(120);
    loadingScreen("Creating the world...");
    int result = 0;
    try {
        Game game;
        while (!WindowShouldClose()) game.frame();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Fatal error: %s\n", error.what());
        result = 1;
    }
    CloseWindow();
    return result;
}

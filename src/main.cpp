// MountainFlight: C++20 / raylib 6.2 / Jolt Physics 5.6
// Fly a salvage ship around a whole planet, rescue people, and keep an eye on the Reapers.
#include "city_renderer.h"
#include "frame_timer.h"
#include "hud.h"
#include "physics_world.h"
#include "planet_renderer.h"
#include "sea_life.h"
#include "ship.h"
#include "weather.h"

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

constexpr const char* LOADING = "Creating a new world...";
void drawLoading() {
    ClearBackground({14, 25, 40, 255});
    const int size = std::max(std::min(GetScreenHeight(), GetScreenWidth()) / 24, 10);
    DrawText(LOADING, (GetScreenWidth() - MeasureText(LOADING, size)) / 2, (GetScreenHeight() - size) / 2, size, {143, 244, 219, 255});
}
void loadingScreen() {
    for (int i = 0; i < 3; ++i) { // A few times, so that it also shows after the switch to full screen.
        BeginDrawing();
        drawLoading();
        EndDrawing();
    }
}

class Game {
public:
    Game() {
        newWorld();
    }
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
        keys();
        timer.mark("keys");
        fly(dt);
        events(dt);
        timer.mark("things");
        draw(dt);
        timer.end();
        for (float ms; timer.gpuTime(ms);) sharpness.update(ms, GetTime());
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
    FrameTimer timer;
    Sharpness sharpness;
    std::random_device randomSeed;
    const City* visited = nullptr; // The last one that the ship flew into.
    const World* drawnWorld = nullptr; // Whose weather the clouds show.
    bool covered = false; // By the loading screen.
    bool warm = false;    // Whether the graphics driver has seen everything.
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
        if (!std::exchange(warm, true)) warmUpEverywhere();
        restart();
        warmUp(4);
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
            quick = GetTime() - before < 0.06 ? quick + 1 : 0;
        }
        covered = false;
        for (float ms; timer.gpuTime(ms);) {} // These frames say nothing about the speed of the game.
    }
    // The sea, the night and space each use other shaders, or use them in another way.
    void warmUpEverywhere() {
        const TerrainSystem& terrain = world->terrain;
        const Vec3d heading = world->start.heading;
        Vec3d sea = world->start.position;
        for (int i = 0; i < 3000 && terrain.roughFloorAt(sea) > -60; ++i) sea = normalize(sea + heading * 0.002);
        std::vector<Vec3d> places{sea * (PLANET_RADIUS - 25), sea * (PLANET_RADIUS + 60), sea * (PLANET_RADIUS + ORBIT_HEIGHT)};
        for (const City& c : terrain.cities().all()) if (dot(c.up, SUN_DIRECTION) < -0.2 && c.radius > 1500) { places.push_back(c.place(0, 0, c.highest + 80)); break; }
        for (const Vec3d& place : places) {
            goTo(place, northAt(place));
            flight.pitch = -0.4f;
            chase.snap(flight);
            warmUp(4);
        }
    }
    void restart() { goTo(world->start.position, world->start.heading); sunlight = world->terrain.sunlightAt(world->start.position); }

    void keys() {
        if (IsKeyPressed(KEY_F1)) showHelp = !showHelp;
        if (IsKeyPressed(KEY_F11)) { toggleFullScreen(); settling = 3; }
        if (IsKeyPressed(KEY_V)) fromBridge = !fromBridge;
        if (IsKeyPressed(KEY_R)) restart();
        if (IsKeyPressed(KEY_T)) {
            goTo(normalize(world->physics.ship()) * (PLANET_RADIUS + ORBIT_HEIGHT), flight.frame.toPlanet({-std::sin(flight.yaw), 0, std::cos(flight.yaw)}));
            flight.pitch = -0.62f;
            flight.speed = 900;
            chase.snap(flight);
        }
        if (IsKeyPressed(KEY_TAB) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) { // Alt+Tab only switches windows.
            loadingScreen();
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

        timer.mark("steering");
        physics.stream(flight.frame.toPlanet(wanted));
        physics.streamCity(world->terrain.cities().near(physics.ship(), 2500 + shipSpeed), flight.frame.toPlanet(wanted));
        timer.mark("new ground");
        for (accumulator = std::min(accumulator + dt, 0.2); accumulator >= PhysicsWorld::STEP; accumulator -= PhysicsWorld::STEP) {
            world->reapers.step(physics, physics.ship(), float(PhysicsWorld::STEP));
            physics.step(flight.frame.toPlanet(wanted));
            flight.frame.moveTo(physics.ship());
        }
        timer.mark("physics");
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
        timer.beginGpu();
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
        sunlight += (terrain.sunlightAt(place) - sunlight) * (1 - std::exp(-6 * dt));
        thrust += (std::sqrt(std::clamp(shipSpeed / FlightController::MAX_SPEED, 0.0f, 1.0f)) - thrust) * (1 - std::exp(-3 * dt));

        const Vec3d eye = place + frame.toPlanet(camera.position);
        world->terrain.update(eye, frame.toPlanet(Vector3Scale(nose, shipSpeed)), 6);
        timer.mark("terrain");
        SceneView view = SceneView::make(eye, frame, camera, GetRenderWidth(), GetRenderHeight(), sharpness.scale(), float(std::fmod(GetTime(), 3600.0)));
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
        timer.mark("weather");

        BeginDrawing();
        cities.prepare(terrain, view);
        timer.mark("cities");
        air.begin(view);
        ship.draw(view, air, at, axes, sunlight, thrust, false);
        for (const Reaper& r : reapers) reaperModel.draw(r, view, air);
        world->objects.draw(world->physics, view, air, planet.rockTexture(), between);
        timer.mark("drawing things");
        seaLife.draw(terrain, worldSeed, view, air, place, GetTime());
        cities.draw(terrain, view, air, planet.rockTexture());
        timer.mark("drawing cities");
        planet.draw(terrain, view, air, shadows);
        planet.drawWater(terrain, view, air, water.foam(view));
        timer.mark("drawing ground");
        air.drawSky(view);
        timer.mark("drawing sky");
        cities.drawLights(view, air);
        world->objects.drawGlow(world->physics, view, air, between);
        reaperModel.drawGlow(reapers, world->reapers.bolts(), view, air);
        ship.draw(view, air, at, axes, sunlight, thrust, true);
        rain.draw(world->weather, view, air, frame.toPlanet(Vector3Scale(nose, shipSpeed)), dt);
        water.draw(view, air, dt);
        air.finish(view, flash, water.wet());
        hud.draw({view, flight, world->objects, world->weather, reapers, terrain.cities(), terrain.map(), place, shipSpeed, float(altitude - terrain.floorAt(place)), showHelp, boosted}, dt);
        if (covered) drawLoading();
        rlDrawRenderBatchActive();
        timer.endGpu();
        timer.mark("drawing the rest");
        EndDrawing();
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
    loadingScreen();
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

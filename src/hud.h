// The instruments: flight data, the mini map of the planet, the map of the surroundings, and marks for what matters.
#pragma once
#include "ground_forces.h"
#include "landing.h"
#include "moon_renderer.h"
#include "reaper.h"
#include "satellites.h"
#include "shield.h"
#include "rlgl.h"
#include "weather.h"

#include <string>

class Hud {
public:
    struct State {
        const SceneView& view;
        const FlightController& flight;
        const Expedition& people;
        const std::vector<GroundUnit>& units;
        const Shield& shield;
        const Lander& lander;
        const WeatherSystem& weather;
        const std::vector<Reaper>& reapers;
        const std::vector<Satellite>& satellites;
        const Cities& cities;
        const Moon& moon;
        Texture2D map;
        Vec3d ship;
        float shipSpeed, cruise, floor; // `cruise` is how many times faster the ship really is. `floor` is how far below the ship the ground is.
        bool help, boosted;
        bool destroyed;
    };
    void say(std::string text, Color color) { message = std::move(text); messageColor = color; messageTime = 4; }

    void draw(const State& s, float dt) {
        // Laid out for a window of at least 900 x 900 and scaled to the real one.
        const int w = s.view.windowWidth, h = s.view.windowHeight;
        scale = float(std::min(w, h)) / 900.0f;
        perPixel = float(h) / (scale * float(s.view.height));
        width = int(float(w) / scale);
        height = int(float(h) / scale);
        edge = std::max((width - MOST_WIDTH) / 2, 0);
        BeginMode2D({{0, 0}, {0, 0}, 0.0f, scale});
        marks(s);
        aim(s);
        instruments(s);
        planetMap(s, width - edge - PLANET_WIDTH - 19, 19);
        if (nearMoon(s.ship) || altitudeOf(s.ship) < 130000) nearbyMap(s, width - edge - NEARBY_SIZE - 19, 19 + PLANET_WIDTH / 2 + 12);
        if (s.help) help();
        if (s.destroyed) {
            centred("SHIP DESTROYED", height * 2 / 5, 52, ENEMY);
            centred("ANOTHER SHIP IS ON ITS WAY", height * 2 / 5 + 62, 20, RAYWHITE);
        }
        if ((messageTime -= dt) > 0) centred(message, height / 4, 26, Fade(messageColor, std::min(messageTime, 1.0f)));
        EndMode2D();
    }

private:
    static constexpr Color BRIGHT{143, 244, 219, 225}, ENEMY{255, 48, 40, 255}, ORBITER{150, 240, 255, 255}, RESCUE{70, 255, 170, 255}, CITY{255, 226, 160, 255}, MOON{214, 218, 230, 255}, PANEL{5, 15, 24, 165};
    static constexpr int PLANET_WIDTH = 320, NEARBY_SIZE = 190;
    static constexpr double NEARBY_REACH = 12000; // Metres from the ship to the edge of the second map.
    static constexpr int MOST_WIDTH = 2150; // On ultra-wide screens the panels stay where the eyes can reach them.
    float scale = 1, perPixel = 1, messageTime = 0; // `perPixel` turns pixels of the scene into places in this layout.
    int width = 0, height = 0, edge = 0;            // `edge` is how far the panels are from the sides.
    std::string message;
    Color messageColor = WHITE;

    void centred(const std::string& text, int y, int size, Color color) const { DrawText(text.c_str(), (width - MeasureText(text.c_str(), size)) / 2, y, size, color); }
    static const char* distance(double metres) { return metres < 1000 ? TextFormat("%.0f m", metres) : TextFormat("%.1f km", metres / 1000); }

    void aim(const State& s) const {
        Vector2 p;
        if (s.destroyed || !s.lander.flying()) return;
        if (!s.view.onScreen(Vector3Add(s.view.relative(s.ship), Vector3Scale(s.flight.forward(), 3000)), p)) return;
        const int x = int(p.x * perPixel), y = int(p.y * perPixel);
        DrawLine(x - 16, y, x - 5, y, BRIGHT);
        DrawLine(x + 5, y, x + 16, y, BRIGHT);
        DrawLine(x, y - 15, x, y - 6, BRIGHT);
        DrawCircleLines(x, y, 23, Fade(BRIGHT, 0.35f));
    }
    void instruments(const State& s) const {
        DrawRectangle(edge + 15, 15, 430, 212, PANEL);
        DrawText("MOUNTAIN FLIGHT  /  JOLT + RAYLIB", edge + 27, 25, 20, BRIGHT);
        const double altitude = altitudeOf(s.ship);
        const bool moon = nearMoon(s.ship);
        const double high = moon ? double(s.floor) : altitude, speed = double(s.flight.speed) * s.cruise;
        const char* lines[] = {altitude < 0 ? "DEPTH     %6.0f m" : high < 20000 ? "ALTITUDE  %6.0f m" : "ALTITUDE  %6.1f km", "HEADING   %6.0f deg", "PITCH     %+6.1f deg", "BANK      %+6.1f deg", speed < 10000 ? "SPEED     %6.0f m/s" : "SPEED     %6.1f km/s", "RESCUED   %6.0f"};
        const double values[] = {altitude < 0 ? -altitude : high < 20000 ? high : high / 1000, s.flight.heading(), s.flight.pitch * RAD2DEG, s.flight.roll * RAD2DEG, speed < 10000 ? speed : speed / 1000, double(s.people.rescued())};
        for (int i = 0; i < 6; ++i) DrawText(TextFormat(lines[i], values[i]), edge + 27, 55 + i * 22, 18, i == 5 ? RESCUE : RAYWHITE);
        // The shield, from red over yellow to cyan.
        const float power = s.shield.power;
        const Color color = power > 0.55f ? Color{110, 220, 255, 255} : power > 0.25f ? Color{255, 206, 84, 255} : ENEMY;
        DrawText("SHIELD", edge + 27, 188, 18, power > 0.25f ? RAYWHITE : Fade(ENEMY, 0.4f + 0.6f * beat()));
        DrawRectangle(edge + 130, 190, 250, 13, {40, 56, 70, 200});
        DrawRectangle(edge + 130, 190, int(250 * power), 13, s.shield.filling() ? ColorBrightness(color, 0.25f * beat()) : color);
        DrawText(TextFormat("%.0f%%", power * 100), edge + 388, 188, 18, color);
        if (altitude < 0) DrawText(TextFormat("SEA FLOOR %.0f m", s.floor), edge + 262, 55, 18, {120, 200, 255, 255});
        if (moon) DrawText("OVER THE MOON", edge + 262, 55, 18, MOON);
        else if (altitude > 130000) DrawText("DEEP SPACE", edge + 262, 55, 18, MOON);
        if (s.boosted) DrawText("BOOST", edge + 360, 143, 18, {254, 212, 102, 255});
    }
    void help() const {
        const char* lines[] = {"M  fly to the moon, then to the next colony", "L  land and take off", "Mouse: bank, dive and climb", "Left button faster, right slower", "A/D yaw    Q/E strafe    W/S thrust", "V view    R reset    T go to orbit", "F1 help    F11 window    ESC quit"};
        const int top = height - 233;
        DrawRectangle(edge + 15, top, 430, 218, PANEL);
        DrawText("TAB  re-create the world", edge + 27, top + 12, 18, BRIGHT);
        for (int i = 0; i < 7; ++i) DrawText(lines[i], edge + 27, top + 37 + i * 25, 18, RAYWHITE);
    }

    // A mark at a place in the world. Places out of sight get an arrow at the edge of the screen.
    void mark(const State& s, Vec3d place, Color color, const char* label, bool arrow) const {
        const Vector3 at = s.view.relative(place);
        const std::string text = std::string(label) + distance(length(place - s.ship));
        Vector2 p{};
        const bool ahead = s.view.onScreen(at, p);
        p = Vector2Scale(p, perPixel);
        const float margin = 46;
        if (ahead && p.x > margin && p.y > margin && p.x < float(width) - margin && p.y < float(height) - margin) {
            const float r = 15;
            for (const float a : {-1.0f, 1.0f}) for (const float b : {-1.0f, 1.0f}) { // Four corners.
                DrawLineEx({p.x + a * r, p.y + b * r}, {p.x + a * r * 0.45f, p.y + b * r}, 2, color);
                DrawLineEx({p.x + a * r, p.y + b * r}, {p.x + a * r, p.y + b * r * 0.45f}, 2, color);
            }
            DrawText(text.c_str(), int(p.x) - MeasureText(text.c_str(), 16) / 2, int(p.y) + 21, 16, color);
            return;
        }
        if (!arrow) return;
        const Vector2 d = Vector2Normalize({Vector3DotProduct(at, s.view.right), -Vector3DotProduct(at, s.view.up)}), middle{float(width) / 2, float(height) / 2};
        const float reach = std::min((middle.x - 60) / std::max(std::fabs(d.x), 0.01f), (middle.y - 60) / std::max(std::fabs(d.y), 0.01f));
        const Vector2 tip = Vector2Add(middle, Vector2Scale(d, std::min(reach, middle.y * 0.8f))), side{-d.y, d.x}, back = Vector2Subtract(tip, Vector2Scale(d, 20));
        DrawTriangle(tip, Vector2Subtract(back, Vector2Scale(side, 9)), Vector2Add(back, Vector2Scale(side, 9)), color);
        DrawText(text.c_str(), int(back.x - d.x * 22) - MeasureText(text.c_str(), 16) / 2, int(back.y - d.y * 16) - 8, 16, color);
    }
    void rescue(const State& s) const {
        const Scientist* person = s.people.nearest(s.ship);
        if (!person || s.destroyed) return;
        const double away = length(person->place - s.ship);
        if (away > 60) mark(s, person->beacon(), RESCUE, person->geologist ? "GEOLOGIST  " : "SCIENTIST  ", true);
        if (away > 1500) return;
        const char* hint = !s.lander.flying() ? person->act == Scientist::Act::Climb ? "CLIMBING ABOARD" : away < Expedition::RUN_RANGE ? "WAIT FOR THE SCIENTIST TO COME ABOARD" : "TOO FAR AWAY. LAND CLOSER TO THE SCIENTIST"
                         : away < Expedition::RUN_RANGE * 1.6 ? "PRESS L TO LAND" : "FLY TO THE SCIENTIST AND LAND WITHIN 200 m";
        centred(hint, height / 3, 18, RESCUE);
    }
    void marks(const State& s) const {
        for (const GroundUnit& u : s.units) if (const double away = length(u.place - s.ship); away > 60 && away < 3200) mark(s, u.place + u.frame.y * double(u.radius() * 0.6f), ENEMY, (std::string(u.name()) + "  ").c_str(), false);
        for (const Satellite& c : s.satellites) if (const double away = length(c.place - s.ship); away > c.radius() * 3 && away < (c.craft == Craft::Horizon ? 60000 : 12000)) mark(s, c.place, ORBITER, (std::string(c.name()) + "  ").c_str(), false);
        for (const Reaper& r : s.reapers) {
            const double away = length(r.place - s.ship);
            if (away > (r.breed == Breed::Eclipse ? 1200 : 350) && away < (r.breed == Breed::Eclipse ? 60000 : 9000)) mark(s, r.place, ENEMY, (std::string(r.name()) + "  ").c_str(), r.breed == Breed::Eclipse);
        }
        if (nearMoon(s.ship)) {
            if (heightOverMoon(s.ship) < 20000) rescue(s);
            for (const Colony& c : s.moon.colonies) if (const double away = length(c.place - s.ship); away > 2000 && (&c == s.moon.nearest(s.ship) || dot(normalize(s.ship - MOON_PLACE), c.frame.y) > MOON_RADIUS / length(s.ship - MOON_PLACE) - 0.01)) mark(s, c.at({0, 30, 0}), CITY, (c.name + "  ").c_str(), &c == s.moon.nearest(s.ship));
            return;
        }
        if (altitudeOf(s.ship) > 40000) mark(s, MOON_PLACE, MOON, "MOON  ", altitudeOf(s.ship) > 130000);
        if (altitudeOf(s.ship) > 20000) return;
        rescue(s);
        for (const City& c : s.cities.all()) if (const double away = length(c.middle() - s.ship); away > c.radius * 1.3 && away < c.radius * 4 + 14000) mark(s, c.place(0, 0, c.highest + 60), CITY, (c.name + "  ").c_str(), false);
    }

    static Vector2 onMap(Vec3d place) { // 0 to 1 across and down the map of the planet.
        const Vec3d d = normalize(place);
        return {float(std::atan2(d.x, d.z) / (2 * PI) + 0.5), float(0.5 - std::asin(std::clamp(d.y, -1.0, 1.0)) / PI)};
    }
    static void dot2(Vector2 p, float r, Color color) { DrawCircleV(p, r + 1.5f, {10, 5, 5, 220}); DrawCircleV(p, r, color); }
    static void arrow(Vector2 at, float angle) { // 0 is up.
        const auto point = [&](float a, float d) { return Vector2{at.x + std::sin(angle + a) * d, at.y - std::cos(angle + a) * d}; };
        DrawTriangle(point(0, 11), point(-2.5f, 9), point(2.5f, 9), {20, 20, 20, 255});
        DrawTriangle(point(0, 8), point(-2.5f, 6), point(2.5f, 6), {255, 214, 70, 255});
    }
    static float beat() { return 0.5f + 0.5f * std::sin(float(std::fmod(GetTime(), 100.0)) * 5); }

    // Draws a grid of squares, each corner with its own place on the map and shade.
    template <class Corner>
    static void grid(int nx, int ny, unsigned texture, const Corner& corner) {
        rlSetTexture(texture);
        rlBegin(RL_QUADS);
        for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) for (const auto& [a, b] : {std::pair{0, 0}, {0, 1}, {1, 1}, {1, 0}}) corner(float(i + a) / float(nx), float(j + b) / float(ny));
        rlEnd();
        rlSetTexture(0);
    }
    static unsigned char daylight(Vec3d direction) { return static_cast<unsigned char>(255 * std::clamp(0.62 + dot(direction, SUN_DIRECTION) * 3.0, 0.36, 1.0)); }

    // The whole planet with north at the top. The dark half is where it is night.
    void planetMap(const State& s, int left, int top) const {
        const int w = PLANET_WIDTH, h = PLANET_WIDTH / 2;
        DrawRectangle(left - 4, top - 4, w + 8, h + 8, {5, 15, 24, 190});
        const bool moon = nearMoon(s.ship);
        grid(48, 24, moon ? s.moon.map.id : s.map.id, [&](float x, float y) {
            const double lon = (x - 0.5) * 2 * PI, lat = (0.5 - y) * PI;
            const unsigned char c = daylight({std::sin(lon) * std::cos(lat), std::sin(lat), std::cos(lon) * std::cos(lat)});
            rlColor4ub(c, c, static_cast<unsigned char>(std::min(255, c + 14)), 240);
            rlTexCoord2f(x, y);
            rlVertex2f(float(left) + x * float(w), float(top) + y * float(h));
        });
        const auto at = [&](Vec3d place) { const Vector2 p = onMap(place); return Vector2{float(left) + p.x * float(w), float(top) + p.y * float(h)}; };
        if (moon) {
            for (const Colony& c : s.moon.colonies) DrawRectangleV(Vector2Subtract(at(c.place - MOON_PLACE), {2, 2}), {4, 4}, CITY);
            for (const Scientist& v : s.people.people()) if (nearMoon(v.place)) dot2(at(v.place - MOON_PLACE), 1.8f, RESCUE);
            arrow(at(s.ship - MOON_PLACE), s.flight.heading() * DEG2RAD);
            DrawRectangleLines(left - 1, top - 1, w + 2, h + 2, Fade(BRIGHT, 0.6f));
            DrawText("MOON", left + 5, top + 3, 14, RAYWHITE);
            return;
        }
        for (const Storm& storm : s.weather.storms()) if (storm.strength() > 0.3f) DrawCircleV(at(s.weather.fromClouds(storm.middle)), storm.radius * 0.6f / float(4 * FACE_SIZE) * float(w), {225, 228, 240, 150});
        for (const City& c : s.cities.all()) if (c.radius > 1300) DrawRectangleV(Vector2Subtract(at(c.up), {1.5f, 1.5f}), {3, 3}, CITY);
        for (const Scientist& v : s.people.people()) if (!nearMoon(v.place)) dot2(at(v.place), 1.8f, RESCUE);
        arrow(at(s.ship), s.flight.heading() * DEG2RAD);
        for (const Reaper& r : s.reapers) dot2(at(r.place), 2.2f, ENEMY);
        DrawRectangleLines(left - 1, top - 1, w + 2, h + 2, Fade(BRIGHT, 0.6f));
        DrawText("N", left + w / 2 - 4, top + 3, 14, RAYWHITE);
    }
    // The land around the ship. Up is where the nose points.
    void nearbyMap(const State& s, int left, int top) const {
        const float size = float(NEARBY_SIZE), half = size / 2, middleX = float(left) + half, middleY = float(top) + half;
        DrawRectangle(left - 4, top - 4, NEARBY_SIZE + 8, NEARBY_SIZE + 8, {5, 15, 24, 190});
        const bool moon = nearMoon(s.ship);
        const double radius = moon ? MOON_RADIUS : PLANET_RADIUS;
        const Vec3d up = upFrom(s.ship), ahead = s.flight.frame.toPlanet({-std::sin(s.flight.yaw), 0, std::cos(s.flight.yaw)}), right = cross(ahead, up);
        const float here = onMap(up).x;
        grid(16, 16, moon ? s.moon.map.id : s.map.id, [&](float x, float y) {
            const Vec3d d = normalize(up + right * ((x * 2 - 1) * NEARBY_REACH / radius) + ahead * ((1 - y * 2) * NEARBY_REACH / radius));
            Vector2 p = onMap(d);
            p.x -= std::round(p.x - here); // No seam where the map ends.
            const unsigned char c = daylight(d);
            rlColor4ub(c, c, c, 240);
            rlTexCoord2f(p.x, p.y);
            rlVertex2f(float(left) + x * size, float(top) + y * size);
        });
        const auto show = [&](Vec3d place, float r, Color color, bool keep) {
            const Vec3d off = place - s.ship;
            Vector2 p{float(dot(off, right) / NEARBY_REACH), float(-dot(off, ahead) / NEARBY_REACH)};
            const float far = std::max(std::fabs(p.x), std::fabs(p.y));
            if (far > 1 && (!keep || dot(upFrom(place), up) < 0.5)) return;
            if (far > 0.96f) { p = Vector2Scale(p, 0.96f / far); r *= 0.7f; }
            dot2({middleX + p.x * half, middleY + p.y * half}, r, color);
        };
        const auto onFoot = [&] {
            for (const GroundUnit& u : s.units) if (nearMoon(u.place) == moon) show(u.place, 2.6f, ENEMY, false);
            const Scientist* nearest = s.people.nearest(s.ship);
            for (const Scientist& v : s.people.people()) if (nearMoon(v.place) == moon) show(v.place, 3, RESCUE, &v == nearest);
        };
        if (moon) {
            for (const Colony& c : s.moon.colonies) if (length(c.place - s.ship) < 50000) show(c.place, 3.5f, CITY, true);
            onFoot();
            arrow({middleX, middleY}, 0);
            DrawRectangleLines(left - 1, top - 1, NEARBY_SIZE + 2, NEARBY_SIZE + 2, Fade(BRIGHT, 0.6f));
            DrawText(TextFormat("%.0f km", NEARBY_REACH / 1000), left + 5, top + NEARBY_SIZE - 18, 14, RAYWHITE);
            return;
        }
        BeginScissorMode(int(float(left) * scale), int(float(top) * scale), int(size * scale), int(size * scale));
        for (const Storm& storm : s.weather.storms()) if (storm.strength() > 0.3f) {
            const Vec3d off = s.weather.fromClouds(storm.middle) * PLANET_RADIUS - up * PLANET_RADIUS;
            if (length(off) < 40000) DrawCircleGradient({middleX + float(dot(off, right) / NEARBY_REACH) * half, middleY - float(dot(off, ahead) / NEARBY_REACH) * half}, float(storm.radius * 0.75 / NEARBY_REACH) * half, {225, 228, 240, 190}, {190, 196, 215, 50});
        }
        for (const City& c : s.cities.all()) {
            const Vec3d off = c.middle() - s.ship;
            if (length(off) < 2.2 * NEARBY_REACH) DrawCircleLinesV({middleX + float(dot(off, right) / NEARBY_REACH) * half, middleY - float(dot(off, ahead) / NEARBY_REACH) * half}, float(c.radius / NEARBY_REACH) * half, CITY);
        }
        EndScissorMode();
        onFoot();
        for (const Satellite& c : s.satellites) if (std::fabs(altitudeOf(c.place) - altitudeOf(s.ship)) < 30000) show(c.place, c.craft == Craft::Horizon ? 4.5f : 3.0f, ORBITER, c.craft == Craft::Horizon);
        for (const Reaper& r : s.reapers) if (std::fabs(altitudeOf(r.place) - altitudeOf(s.ship)) < 30000) show(r.place, 3.4f + 1.2f * beat(), ENEMY, true);
        arrow({middleX, middleY}, 0);
        DrawRectangleLines(left - 1, top - 1, NEARBY_SIZE + 2, NEARBY_SIZE + 2, Fade(BRIGHT, 0.6f));
        DrawText(TextFormat("%.0f km", NEARBY_REACH / 1000), left + 5, top + NEARBY_SIZE - 18, 14, RAYWHITE);
    }
};

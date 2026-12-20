#include "weather.h"
#include "sky_shaders.h"

namespace {
constexpr double BOX = 72;        // Drops fill a cube of this size around the viewer, again and again.
constexpr int MOST_DROPS = 9000;
constexpr float FLASH_TIME = 0.55f;

double smooth(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
Vec3d turn(Vec3d d, double angle) { const double c = std::cos(angle), s = std::sin(angle); return {c * d.x + s * d.z, d.y, c * d.z - s * d.x}; }

const char* const DROP_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
uniform vec3 shift;    // Where the pattern of drops is, in planet axes.
uniform vec3 streak;   // The way a drop moves across the picture while it is being taken, in scene axes.
uniform float box, snow;
out vec2 at;
out float fade;
out vec3 worldPos;
uint bits(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
void main() {
    uint id = uint(gl_InstanceID) * 3u; vec3 r = vec3(bits(id + 1u) >> 8, bits(id + 2u) >> 8, bits(id + 3u) >> 8) / 16777216.0;
    vec3 p = transpose(toPlanet) * (mod(r * box + shift, box) - box * 0.5);
    vec2 corner = vec2(gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0);
    float dist = length(p);
    vec3 along = streak * 0.5, side = cross(along, p); side = normalize(side + vec3(1e-5));
    float wide = max(mix(0.011, 0.032, snow), dist * 0.0008);
    if (snow > 0.5) along += normalize(cross(side, p)) * wide; // Flakes are round when they hardly move.
    at = corner; worldPos = p + along * corner.y + side * wide * corner.x;
    fade = smoothstep(box * 0.5, box * 0.30, dist) * smoothstep(1.5, 5.0, dist);
    gl_Position = project(worldPos);
}
)";
const char* const DROP_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec2 at;
in float fade;
in vec3 worldPos;
uniform float snow, strength;
out vec4 finalColor;
void main() {
    lightAt(camRadius, dot(camUp, sunDir)); underClouds(vec3(0.0));
    float shape = snow > 0.5 ? smoothstep(1.0, 0.3, length(at)) : (1.0 - at.x * at.x) * (1.0 - at.y * at.y);
    float a = shape * fade * strength * mix(0.34, 0.85, snow);
    finalColor = vec4(tone(skyTint * mix(1.9, 2.1, snow) + sunTint * 0.12) * a, a);
}
)";
const char* const BOLT_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
uniform vec3 from, to;
uniform float wide;
out float across;
out vec3 worldPos;
void main() {
    vec2 corner = vec2(gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : 0.0);
    vec3 p = mix(from, to, corner.y), side = normalize(cross(to - from, p));
    across = corner.x; worldPos = p + side * corner.x * max(wide, length(p) * 0.006);
    gl_Position = project(worldPos);
}
)";
const char* const BOLT_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in float across;
in vec3 worldPos;
uniform float power;
out vec4 finalColor;
void main() {
    float x = abs(across);
    finalColor = finishGlow((vec3(6.0, 6.4, 8.0) * exp(-x * x * 90.0) + vec3(0.45, 0.55, 1.3) * exp(-x * 5.0) * (1.0 - x)) * power, worldPos);
}
)";
} // namespace

float Storm::strength() const { return power * float(smooth(0, 0.25, age / life) * smooth(1, 0.75, age / life)); }
float Lightning::power() const {
    const float t = age / FLASH_TIME;
    return std::max(1 - t, 0.0f) * (0.45f + 0.55f * std::sin(age * 70 + float(seed % 7)) * std::sin(age * 43));
}

Vec3d WeatherSystem::fromClouds(Vec3d d) const { return turn(d, angle); }
Vec3d WeatherSystem::toClouds(Vec3d d) const { return turn(d, -angle); }

WeatherSystem::WeatherSystem(uint32_t seed, Vec3d start, Vec3d heading) : random(seed + 909) {
    const Vec3d up = normalize(start), side = cross(heading, up);
    all.push_back({normalize(up + (heading * 19000 + side * 9000) * (1 / PLANET_RADIUS)), 11500, 1.0f, 300, 1500});
    std::uniform_real_distribution<float> part(0, 1);
    while (int(all.size()) < STORMS) {
        Storm s = newStorm();
        if (dot(s.middle, up) > std::cos(27000 / PLANET_RADIUS)) continue; // Fair weather at the start.
        s.age = part(random) * s.life;
        all.push_back(s);
    }
    for (int tries = 0; int(whirls.size()) < CYCLONES && tries < 4000; ++tries) { // Away from the equator, where they cannot turn, and from each other.
        const double y = part(random) * 1.7 - 0.85, a = part(random) * 2 * PI, ring = std::sqrt(1 - y * y);
        const Vec3d d{ring * std::sin(a), y, ring * std::cos(a)};
        bool free = std::fabs(y) > 0.22 && dot(d, up) < std::cos(60000 / PLANET_RADIUS);
        for (const Vector4& w : whirls) free = free && dot(Vec3d{w.x, w.y, w.z}, d) < std::cos(85000 / PLANET_RADIUS);
        if (free) whirls.push_back({float(d.x), float(d.y), float(d.z), (y > 0 ? 1.0f : -1.0f) * (30000 + 28000 * part(random))});
    }
    whirls.resize(CYCLONES, {0, 1, 0, 1});
}

Storm WeatherSystem::newStorm() {
    std::uniform_real_distribution<float> part(0, 1);
    Vec3d d;
    for (int i = 0; i < 30; ++i) {
        const double y = part(random) * 1.8 - 0.9, a = part(random) * 2 * PI, ring = std::sqrt(1 - y * y);
        d = {ring * std::sin(a), y, ring * std::cos(a)};
        bool free = true;
        for (const Storm& s : all) free = free && dot(s.middle, d) < std::cos(29000 / PLANET_RADIUS);
        if (free) break;
    }
    return {d, 7000 + 10000 * part(random), 0.62f + 0.38f * part(random), 0, 420 + 700 * part(random)};
}

void WeatherSystem::update(const TerrainSystem& terrain, Vec3d viewer, float dt) {
    seconds += dt;
    angle += WIND / PLANET_RADIUS * dt;
    std::uniform_real_distribution<float> part(0, 1);
    for (Storm& s : all) {
        if ((s.age += dt) >= s.life) { s = newStorm(); continue; }
        const Vec3d middle = fromClouds(s.middle);
        if (s.strength() < 0.5f || flashes.size() >= 6 || length(middle * PLANET_RADIUS - viewer) > 300000 || part(random) > 0.30f * s.strength() * dt) continue;
        const LocalFrame f = LocalFrame::at(middle, northAt(middle));
        const double a = part(random) * 2 * PI, far = s.radius * 0.45 * std::sqrt(part(random));
        const Vec3d up = normalize(middle + (f.x * std::sin(a) + f.z * std::cos(a)) * (far / PLANET_RADIUS));
        const bool strikes = part(random) < 0.5f;
        flashes.push_back({up * (PLANET_RADIUS + (strikes ? 4500 : 5300 + 4500 * part(random))), up * (PLANET_RADIUS + terrain.heightAt(up)), strikes, 0, random()});
    }
    for (Lightning& l : flashes) l.age += dt;
    std::erase_if(flashes, [](const Lightning& l) { return l.age > FLASH_TIME; });
}

double WeatherSystem::stormAt(Vec3d place) const {
    const Vec3d d = toClouds(normalize(place));
    double most = 0;
    for (const Storm& s : all) most = std::max(most, s.strength() * smooth(1, 0.25, length(d - s.middle) * PLANET_RADIUS / s.radius));
    return most;
}
float WeatherSystem::rainAt(Vec3d place) const { return float(smooth(0.36, 0.66, stormAt(place)) * smooth(4900, 4100, altitudeOf(place))); }

RainRenderer::RainRenderer() : drops(DROP_VERTEX_SHADER, DROP_FRAGMENT_SHADER, "rain"), bolt(BOLT_VERTEX_SHADER, BOLT_FRAGMENT_SHADER, "lightning") {}

void RainRenderer::draw(const WeatherSystem& weather, const SceneView& view, const AtmosphereRenderer& air, Vec3d velocity, float dt) {
    if (view.underSea()) return;
    static unsigned empty = 0; // The shaders make all the corners themselves.
    if (!empty) glGenVertexArrays(1, &empty);
    glDisable(GL_CULL_FACE);
    const Vec3d up = normalize(view.eye);
    if (const float rain = weather.rainAt(view.eye); rain > 0.01f) {
        const bool snow = std::fabs(up.y) > 0.82 || altitudeOf(view.eye) > 2600;
        const Vec3d fall = up * (snow ? -2.5 : -11.0) + cross(northAt(view.eye), up) * -4.0;
        fallen = fallen + fall * dt;
        const auto wrapped = [](double x) { return float(x - std::floor(x / BOX) * BOX); };
        const Vec3d shift = fallen - view.eye;
        Vector3 streak = view.frame.toLocal((fall - velocity) * (snow ? 1.0 / 150 : 1.0 / 55));
        if (const float size = Vector3Length(streak); size > 5) streak = Vector3Scale(streak, 5 / size);
        air.apply(drops, view);
        drops.set("shift", Vector3{wrapped(shift.x), wrapped(shift.y), wrapped(shift.z)});
        drops.set("streak", streak);
        drops.set("box", float(BOX));
        drops.set("snow", snow ? 1.0f : 0.0f);
        drops.set("strength", std::min(rain * 1.5f, 1.0f));
        glBindVertexArray(empty);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, int(float(MOST_DROPS) * (0.3f + 0.7f * rain)));
    }
    bool ready = false;
    for (const Lightning& l : weather.lightning()) {
        if (!l.strikes || l.power() < 0.03f) continue;
        if (!ready) { air.apply(bolt, view); glBindVertexArray(empty); ready = true; }
        bolt.set("power", l.power() * 1.6f);
        std::mt19937 luck(l.seed);
        std::uniform_real_distribution<double> part(-1, 1);
        const auto line = [&](Vec3d from, Vec3d to, int pieces, double jump, float wide) {
            Vec3d last = from;
            std::vector<Vec3d> points;
            for (int i = 1; i <= pieces; ++i) {
                Vec3d next = from + (to - from) * (double(i) / pieces);
                if (i < pieces) next = next + Vec3d{part(luck), part(luck), part(luck)} * jump;
                bolt.set("from", view.relative(last));
                bolt.set("to", view.relative(next));
                bolt.set("wide", wide);
                glDrawArrays(GL_TRIANGLES, 0, 6);
                points.push_back(last = next);
            }
            return points;
        };
        const std::vector<Vec3d> trunk = line(l.from, l.to, 26, 95, 28);
        const Vec3d down = l.to - l.from;
        for (const int i : {6, 11, 16}) line(trunk[size_t(i)], trunk[size_t(i)] + down * 0.25 + Vec3d{part(luck), part(luck), part(luck)} * 420, 6, 40, 13);
    }
    glBindVertexArray(0);
}

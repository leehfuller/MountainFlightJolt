#include "water_effects.h"
#include "sky_shaders.h"

#include <algorithm>
#include <utility>

namespace {
constexpr size_t MOST_BURSTS = 330, MOST_FOAM = 40;
constexpr double SPECK_BOX = 90; // Specks fill a cube of this size around the viewer, again and again.
constexpr int SPECKS = 3200;
constexpr double SHIP_REACH = 13; // About half the height of the ship.
constexpr double TOUCH = 6;       // The nose and the engines touch the water before the middle of the ship does.

// Every drop works out its own path from its number, so nothing has to be stored for it.
const char* const DROP_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
uniform vec3 start, carry;    // Where it all began, relative to the camera, and the speed of what caused it.
uniform mat3 level;           // Level axes at that place. The second one points up.
uniform float startHeight;    // Above the sea.
uniform float age, life, strength, seed;
uniform int kind;             // 0 a splash, 1 spray, 2 bubbles, 3 water thrown aside by a hull.
out vec2 at;
out vec3 worldPos;
flat out vec4 look;           // Opacity, how soft, random value, kind.
flat out vec3 light;
uint bits(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
vec3 luck(uint n) { uint id = uint(gl_InstanceID) * 7u + n + uint(seed * 65536.0) * 911u; return vec3(bits(id * 3u + 1u) >> 8, bits(id * 3u + 2u) >> 8, bits(id * 3u + 3u) >> 8) / 16777216.0; }
void main() {
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0); at = vec2(0.0); worldPos = vec3(0.0); look = vec4(0.0); light = vec3(0.0);
    vec3 r = luck(0u), q = luck(1u);
    float turn = r.x * 6.2831853, size, soft = 0.0, alpha = 1.0, t = age; vec3 out_ = vec3(cos(turn), 0.0, sin(turn)), v, p; // p and v are level.
    vec3 push = transpose(level) * carry; float G = 11.0;
    if (kind == 0) {
        float s = strength, part = fract(q.z * 7.3);
        if (part < 0.50) { // The crown: a wall of water thrown outwards.
            float row = fract(q.z * 31.0);
            v = out_ * mix(8.0, 20.0, row) * s + vec3(0.0, mix(40.0, 15.0, row) * (0.65 + 0.35 * q.x) * sqrt(s), 0.0) + push * 0.06 * vec3(1.0, 0.0, 1.0);
            p = out_ * (5.0 + 7.0 * r.y) * s; size = mix(0.25, 1.9, q.y * q.y * q.y) * (0.6 + 0.5 * s);
        } else if (part < 0.72) { // The jet that shoots up when the hole closes.
            t -= 0.10 + 0.55 * r.y;
            v = out_ * 5.0 * r.z * s + vec3(0.0, mix(22.0, 58.0, q.x * q.x) * sqrt(s), 0.0) + push * 0.10 * vec3(1.0, 0.0, 1.0);
            p = out_ * 3.0 * q.y * s; size = mix(0.25, 2.1, q.y * q.y * q.y) * (0.6 + 0.5 * s);
        } else { // Mist that hangs in the air.
            t -= 0.25 * r.y; G = 3.0; soft = 1.0;
            v = out_ * 11.0 * r.z * s + vec3(0.0, mix(6.0, 20.0, q.x) * sqrt(s), 0.0) + push * 0.05 * vec3(1.0, 0.0, 1.0);
            p = out_ * 9.0 * q.y * s; size = (3.5 + 6.5 * r.y) * s * (0.6 + 0.55 * max(t, 0.0)); alpha = 0.20 * smoothstep(4.4, 0.6, t) * smoothstep(0.0, 0.25, t);
        }
    } else if (kind == 1) {
        v = push * (0.35 + 0.45 * r.y) + out_ * 7.0 * r.z * strength + vec3(0.0, (2.0 + 15.0 * q.x) * strength, 0.0);
        p = out_ * 9.0 * q.y; p.y += startHeight > 2.0 ? (q.z - 0.5) * 10.0 : 0.0; size = mix(0.14, 1.2, q.y * q.y * q.y) * (0.5 + 0.5 * strength); alpha = 0.60;
        if (q.z > 0.85) { soft = 1.0; size *= 3.5; alpha = 0.16; }
    } else if (kind == 3) {
        vec3 way = normalize(vec3(push.x, 0.0, push.z) + vec3(1e-4, 0.0, 0.0)), aside = vec3(way.z, 0.0, -way.x) * (r.x < 0.5 ? -1.0 : 1.0);
        vec3 outwards = vec3(way.z, 0.0, -way.x) * (seed < 1.0 ? -1.0 : 1.0); // The hull behind its tip bends that way.
        float back = r.y * r.y; t -= 0.1 * r.z;
        v = push * (0.30 + 0.35 * q.z) + aside * mix(3.0, 12.0, r.z) * strength + vec3(0.0, mix(4.0, 19.0, q.x * q.x) * strength * (1.0 - 0.5 * back), 0.0);
        p = -way * 44.0 * back + outwards * 12.0 * back * (2.0 - back) + aside * (0.6 + 7.0 * sqrt(back)) + push * 0.1 * r.z; size = mix(0.16, 1.5, q.y * q.y * q.y) * (0.6 + 0.5 * strength); alpha = 0.85;
        if (fract(q.z * 9.1) > 0.86) { soft = 1.0; size = (1.6 + 3.0 * q.y) * (0.6 + 0.6 * t); alpha = 0.20 * smoothstep(2.2, 0.3, t); }
    } else {
        float rise = 2.5 + 5.0 * r.y, slow = (1.0 - exp(-2.2 * t)) / 2.2;
        v = push * 0.30 * exp(-2.2 * t) + vec3(0.0, rise, 0.0);
        p = out_ * (3.0 + 9.0 * strength) * sqrt(r.z) + vec3(0.0, (q.x - 0.5) * 12.0 * strength, 0.0) + push * 0.30 * (0.3 + 0.7 * q.y) * slow + vec3(sin(age * 5.0 + turn), 0.0, cos(age * 4.0 + turn)) * 0.35 + vec3(0.0, rise * t, 0.0);
        size = mix(0.10, 0.75, q.y * q.y * q.y) * (0.7 + 0.5 * strength); alpha = smoothstep(life, life * 0.6, age + r.x);
    }
    if (t <= 0.0) return;
    if (kind != 2) { float drag = soft > 0.0 ? 1.4 : 0.25; p += v * (1.0 - exp(-drag * t)) / drag; p.y -= 0.5 * G * t * t; v = v * exp(-drag * t); v.y -= G * t; }
    float height = startHeight + p.y;
    if (kind == 2 ? height > -0.4 : height < -0.5 - size * soft) return; // Back in the sea, or out of it.
    vec3 centre = start + level * p, along = level * v * 0.035, side;
    if (soft > 0.0 || kind == 2) along = vec3(0.0);
    vec3 eye = normalize(centre); along -= eye * dot(along, eye);
    if (length(along) > size * 2.5) along *= size * 2.5 / length(along);
    vec3 up = length(along) > 0.01 ? normalize(along) : normalize(level[1] - eye * dot(level[1], eye)); side = cross(eye, up);
    vec2 corner = vec2(gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0);
    at = corner; worldPos = centre + side * corner.x * size + up * corner.y * (size + length(along));
    lightAt(radiusAt(centre), dot(upAt(centre), sunDir)); underClouds(centre);
    light = skyTint * 0.95 + sunTint * (0.36 + 0.5 * pow(max(dot(eye, sunDir), 0.0), 6.0));
    look = vec4(alpha * smoothstep(1.5, 8.0, length(centre)), soft, r.x, kind == 2 ? 2.0 : 0.0);
    gl_Position = project(worldPos);
}
)";
const char* const DROP_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec2 at;
in vec3 worldPos;
flat in vec4 look;
flat in vec3 light;
out vec4 finalColor;
void main() {
    float d = dot(at, at); if (d > 1.0) discard;
    if (look.w > 1.5) { // A bubble: a bright rim and a glint.
        float rim = smoothstep(0.35, 0.95, d) * smoothstep(1.0, 0.92, d), glint = smoothstep(0.10, 0.0, length(at - vec2(-0.35, 0.40)) - 0.08);
        float a = (0.10 + 0.55 * rim + 0.8 * glint) * look.x;
        finalColor = vec4(finish(vec3(0.75, 0.95, 1.0) * light * 1.3, worldPos).rgb * a, a);
        return;
    }
    float fine = textureLod(cloudNoise, vec3(at * 0.55 + look.z * 3.0, look.z * 5.0), 0.0).g;
    float ragged = textureLod(cloudNoise, vec3(at * (look.y > 0.0 ? 0.11 : 0.16) + look.z * 7.0, look.z), 0.0).g;
    float a = look.y > 0.0 ? (1.0 - d) * (1.0 - d) * (0.5 + ragged) : smoothstep(0.52, 0.95, ragged * 0.55 + fine * 0.55 + 0.45 * (1.0 - d)) * (1.0 - d * d) * 0.9;
    a = clamp(a * look.x, 0.0, 1.0); if (a < 0.004) discard;
    finalColor = vec4(finish(vec3(0.84, 0.91, 0.95) * light * (0.50 + 0.28 * look.z + 0.30 * at.y * (1.0 - look.y) + 0.45 * fine), worldPos).rgb * a, a);
}
)";
// Specks that drift in the sea. They show how fast the ship moves where there is nothing else to see.
const char* const SPECK_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
uniform vec3 shift, streak;
uniform float box;
out vec2 at;
out float fade;
out vec3 worldPos;
uint bits(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
void main() {
    uint id = uint(gl_InstanceID) * 3u; vec3 r = vec3(bits(id + 1u) >> 8, bits(id + 2u) >> 8, bits(id + 3u) >> 8) / 16777216.0;
    vec3 p = transpose(toPlanet) * (mod(r * box + shift, box) - box * 0.5);
    vec2 corner = vec2(gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0);
    float dist = length(p), wide = max(0.018 + 0.030 * r.x * r.y, dist * 0.0009);
    vec3 eye = p / dist, along = streak * 0.5; along -= eye * dot(along, eye);
    vec3 up = normalize(along + vec3(0.0, 1e-4, 1e-5)), side = normalize(cross(eye, up));
    at = corner; worldPos = p + (up * wide + along) * corner.y + side * wide * corner.x;
    fade = smoothstep(box * 0.5, box * 0.25, dist) * smoothstep(1.5, 5.0, dist) * wide / (wide + length(along) * 0.35) * smoothstep(0.0, 1.0, PLANET - radiusAt(p));
    gl_Position = project(worldPos);
}
)";
const char* const SPECK_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec2 at;
in float fade;
in vec3 worldPos;
out vec4 finalColor;
void main() {
    lightAt(camRadius, dot(camUp, sunDir)); underClouds(vec3(0.0));
    float a = smoothstep(1.0, 0.1, dot(at, at)) * fade * 0.55;
    finalColor = vec4(tone((skyTint * 1.5 + sunTint * 0.3 + lampOn(worldPos, vec3(0.0), lampAt - worldPos) * 1.5) * vec3(0.75, 0.95, 0.95)) * a, a);
}
)";
} // namespace

WaterEffects::WaterEffects() : drops(DROP_VERTEX_SHADER, DROP_FRAGMENT_SHADER, "splashes"), specks(SPECK_VERTEX_SHADER, SPECK_FRAGMENT_SHADER, "specks in the sea") {}
WaterEffects::~WaterEffects() = default;

void WaterEffects::clear() {
    bursts.clear(); foams.clear(); swimmers.clear();
    known = cameraWasUnder = false;
    wetness = dripping = waiting = 0;
}

void WaterEffects::add(Kind kind, Vec3d place, Vec3d velocity, float strength, int count) {
    if (bursts.size() >= MOST_BURSTS) bursts.erase(bursts.begin());
    const float life = kind == Kind::Splash ? 8.5f * std::max(std::sqrt(strength), 0.6f) : kind == Kind::Spray ? 3.2f : kind == Kind::Bow ? 2.6f : 4.0f + 3.0f * strength;
    bursts.push_back({kind, place, velocity, 0, life, strength, count, std::uniform_real_distribution<float>(0, 1)(random)});
}

void WaterEffects::splash(Vec3d place, Vec3d velocity, float strength) {
    const Vec3d surface = normalize(place) * PLANET_RADIUS;
    add(Kind::Splash, surface, velocity, strength, int(1500 + 5500 * strength));
    add(Kind::Bubbles, surface * (1 - 9 * strength / PLANET_RADIUS), velocity * 0.6, strength, int(300 + 1500 * strength));
    if (foams.size() >= MOST_FOAM) foams.erase(foams.begin());
    foams.push_back({surface, 0, 15 * strength, 1, 0.16f});
}

float WaterEffects::update(const TerrainSystem& terrain, Vec3d ship, Vec3d velocity, Vec3d nose, float dt) {
    for (Burst& b : bursts) b.age += dt;
    for (Foam& f : foams) f.age += dt;
    std::erase_if(bursts, [](const Burst& b) { return b.age > b.life; });
    std::erase_if(foams, [](const Foam& f) { return f.age * f.fade > 4; });
    dripping -= dt; waiting -= dt;

    float hit = 0;
    const double height = altitudeOf(ship), was = known ? altitudeOf(before) : height, speed = length(velocity);
    const bool sea = height < 60 && terrain.floorAt(ship) < -2;
    if (known && (height < TOUCH) != (was < TOUCH) && length(ship - before) < 1000) {
        const Vec3d place = before + (ship - before) * ((was - TOUCH) / (was - height));
        if (terrain.floorAt(place) < -1) {
            const double steep = std::fabs(dot(velocity, normalize(ship))) / std::max(speed, 1.0);
            hit = float(std::clamp(speed / 260, 0.25, 1.35) * (0.55 + 0.45 * steep));
            splash(place, velocity, hit);
            if (height > was) dripping = 3;
        }
    }
    const Vec3d up = normalize(ship), surface = up * PLANET_RADIUS;
    if (sea && height > -SHIP_REACH && height < 48 && speed > 25) { // Through the waves, or so low that the engines whip them up.
        const bool through = height < SHIP_REACH;
        const float strength = float((through ? 1 : 1 - (height - SHIP_REACH) / (48 - SHIP_REACH)) * std::clamp(speed / 220, 0.2, 1.0));
        if (length(ship - lastFoam) > std::max(18.0, speed * 0.05)) {
            lastFoam = ship;
            if (foams.size() >= MOST_FOAM) foams.erase(foams.begin());
            foams.push_back({surface, 0, (through ? 9.0f : 5.0f) + 4 * strength, through ? 0.5f : 0.0f, 0.42f});
        }
        if (waiting <= 0) { waiting = 0.04f; add(Kind::Spray, surface - nose * 8, velocity, 0.35f + 0.75f * strength, int(30 + 120 * strength)); }
    } else if (height < -SHIP_REACH && speed > 12 && waiting <= 0) { // The engines boil the water.
        waiting = 0.055f;
        add(Kind::Bubbles, ship - nose * 17, velocity * -0.15, 0.22f, int(14 + 40 * std::min(speed / 250, 1.0)));
    }
    if (dripping > 0 && height > 0 && height < 2500 && speed < 1500) add(Kind::Spray, ship - nose * 4, velocity * 1.15, 0.45f * dripping / 3 + 0.1f, int(26 * dripping / 3) + 4);
    before = ship; known = true;
    return std::min(hit, 1.0f);
}

void WaterEffects::follow(std::vector<Swimmer> all, Vec3d viewer, float dt) {
    swimmers = std::move(all);
    std::sort(swimmers.begin(), swimmers.end(), [&](const Swimmer& a, const Swimmer& b) { return length(a.middle - viewer) < length(b.middle - viewer); });
    if ((churning -= dt) > 0 || swimmers.empty() || dt <= 0 || length(swimmers[0].middle - viewer) > 4000) return;
    churning = 0.1f;
    const Swimmer& s = swimmers[0];
    const float fast = std::clamp(float(length(s.velocity)) / 100, 0.15f, 1.2f);
    const auto onWater = [](Vec3d p) { return normalize(p) * PLANET_RADIUS; };
    std::uniform_real_distribution<double> part(0, 1);
    for (int i = 0; i < 2; ++i) {
        if (altitudeOf(s.middle) > -6) {
            add(Kind::Bow, onWater(s.bows[i]), s.velocity, 0.55f + 0.55f * fast, int(130 + 200 * fast));
            bursts.back().seed += float(i); // Tells the shader which hull it is.
            add(Kind::Spray, onWater(s.jets[i]), s.velocity * 0.35, 0.60f + 0.60f * fast, int(70 + 100 * fast));
        } else {
            add(Kind::Bubbles, s.jets[i], s.velocity * -0.2, 0.40f, int(30 + 60 * fast));
            if (part(random) < 0.4) add(Kind::Bubbles, s.shoulders[i], s.velocity * 0.3, 0.30f, 20);
        }
    }
}

FoamSpots WaterEffects::foam(const SceneView& view) const {
    FoamSpots spots;
    for (const Swimmer& s : swimmers) {
        const Vector3 p = view.relative(s.middle), f = view.frame.toLocal(s.forward);
        const float strength = std::clamp(float(altitudeOf(s.middle) + 11) / 9, 0.0f, 1.0f) * std::clamp(float(length(s.velocity)) / 45, 0.3f, 1.0f);
        if (Vector3Length(p) > 6000 || strength <= 0) continue;
        spots.wakeAt.push_back({p.x, p.y, p.z, strength});
        spots.wakeWay.push_back({f.x, f.y, f.z, s.curve});
    }
    for (const Foam& f : foams) {
        const Vector3 p = view.relative(f.place);
        if (Vector3Length(p) > 4000) continue;
        spots.at.push_back({p.x, p.y, p.z, f.age});
        spots.size.push_back({f.size, f.ring, f.fade, 0});
    }
    return spots;
}

void WaterEffects::draw(const SceneView& view, const AtmosphereRenderer& air, float dt) {
    const bool under = view.underSea();
    if (cameraWasUnder && !under) wetness = 1;
    cameraWasUnder = under;
    wetness = under ? 0 : std::max(wetness - dt / 3.2f, 0.0f);
    static unsigned empty = 0; // The shaders make all the corners themselves.
    if (!empty) glGenVertexArrays(1, &empty);
    glDisable(GL_CULL_FACE);
    if (under) {
        drift = drift + cross(northAt(view.eye), normalize(view.eye)) * (0.5 * dt) + normalize(view.eye) * (-0.25 * dt);
        const auto wrapped = [](double x) { return float(x - std::floor(x / SPECK_BOX) * SPECK_BOX); };
        const Vec3d shift = drift - view.eye;
        Vector3 streak{};
        if (known) streak = view.frame.toLocal((seen - view.eye) * (dt > 0 ? 1.0 / (60.0 * dt) : 0.0));
        if (const float size = Vector3Length(streak); size > 3) streak = Vector3Scale(streak, 3 / size);
        air.apply(specks, view);
        specks.set("shift", Vector3{wrapped(shift.x), wrapped(shift.y), wrapped(shift.z)});
        specks.set("streak", streak);
        specks.set("box", float(SPECK_BOX));
        glBindVertexArray(empty);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, SPECKS);
    }
    seen = view.eye;
    bool ready = false;
    for (const Burst& b : bursts) {
        const Vector3 start = view.relative(b.place);
        if (Vector3Length(start) > 6000 || (under && (b.kind == Kind::Spray || b.kind == Kind::Bow)) || (!under && b.kind == Kind::Bubbles)) continue;
        if (!ready) { air.apply(drops, view); glBindVertexArray(empty); ready = true; }
        const LocalFrame level = LocalFrame::at(b.place, northAt(b.place));
        drops.set("start", start);
        drops.set("carry", view.frame.toLocal(b.velocity));
        drops.set("level", view.frame.toLocal(level.x), view.frame.toLocal(level.y), view.frame.toLocal(level.z));
        drops.set("startHeight", float(altitudeOf(b.place)));
        drops.set("age", b.age); drops.set("life", b.life); drops.set("strength", b.strength); drops.set("seed", b.seed);
        drops.set("kind", int(b.kind));
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, b.count);
    }
    glBindVertexArray(0);
}

#include "reaper.h"
#include "props.h"
#include "reaper_builder.h"
#include "sky_shaders.h"

#include <string>
#include <utility>

namespace {
constexpr double ROAM = 16000;         // How far from home they wander.
constexpr float CLEARANCE = 260;       // Metres above the highest ground ahead.
constexpr float TURN_RATE = 0.34f;     // Radians per second.
constexpr float CHARGE_TIME = 3.2f, BOLT_SPEED = 1400, BOLT_LIFE = 5;

const char* const SKIN_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;        // Edge, random value of the plate, unused, material.
uniform mat3 axes;
uniform vec3 offset;
uniform float phase;
out vec3 local, worldPos, normal;
out vec2 uv;
out vec4 look;
void main() {
    local = vertexPosition;
    int material = int(vertexColor.a * 5.1 + 0.5);
    // It breathes: plates lift a little, one after the other, and sinew swells as a pulse runs through it.
    float breath = sin(time * 1.5 + phase - local.z * 0.10 + vertexColor.g * 1.5), pulse = pow(0.5 + 0.5 * sin(time * 3.1 + phase - local.z * 0.42), 3.0);
    float swell = material == 1 ? 0.06 * breath + 0.13 * pulse : material == 0 ? 0.085 * breath * smoothstep(42.0, 24.0, local.z) : 0.0;
    local += vertexNormal * swell;
    local.y += 0.10 * sin(time * 1.5 + phase) * smoothstep(8.0, 40.0, local.z);
    worldPos = offset + axes * local;
    normal = axes * vertexNormal;
    uv = vertexTexCoord;
    look = vec4(vertexColor.rgb, float(material));
    gl_Position = project(worldPos);
}
)";
const char* const SKIN_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 local, worldPos, normal;
in vec2 uv;
in vec4 look;
uniform sampler2D armour;
uniform mat3 axes;
uniform vec3 offset;
uniform float phase, charge, flash, sunlight;
out vec4 finalColor;
float bright(vec2 p) { vec3 c = texture(armour, p).rgb; return dot(c, vec3(0.35, 0.40, 0.25)); }
void main() {
    int material = int(look.a + 0.5);
    vec3 view = -normalize(worldPos), n = normalize(normal), up = upAt(offset);
    if (dot(n, view) < 0.0) n = -n;
    lightAt(radiusAt(offset), dot(up, sunDir)); underClouds(offset);
    float beat = pow(0.5 + 0.5 * sin(time * 3.1 + phase - local.z * 0.42), 3.0); // Runs from the heart to the blades.
    vec3 color, glow = vec3(0.0); float gloss = 60.0, shine = 0.5;

    if (material == 2) { // The eye: a burning slit that widens and brightens as the weapon charges.
        float across = abs(uv.x - 0.5) * 2.0, high = uv.y, wander = 0.16 * sin(time * 0.9 + phase) + 0.07 * sin(time * 2.3 + phase);
        float ends = smoothstep(0.0, 0.18, high) * smoothstep(1.0, 0.82, high);
        float pupil = exp(-pow((uv.x - 0.5 - wander * 0.35) / (0.055 + 0.11 * charge), 2.0)), fibre = texture(armour, vec2(uv.x * 0.6, uv.y * 0.25 + time * 0.01)).r;
        float power = 0.75 + 0.25 * sin(time * 2.1 + phase) + 3.2 * charge * charge + 5.0 * flash;
        glow = (vec3(1.4, 0.035, 0.012) * (0.25 + 1.8 * fibre) * (1.0 - across * 0.75) + vec3(3.4, 1.15, 0.45) * pupil) * ends * power;
        finalColor = finish(glow + vec3(0.02, 0.0, 0.0), worldPos);
        return;
    }
    if (material == 3) { // Inside the engines.
        float deep = uv.y, crack = texture(armour, vec2(uv.x * 2.0, uv.y * 0.6 - time * 0.15)).r;
        glow = mix(vec3(0.75, 0.02, 0.01), vec3(5.0, 1.3, 0.55), smoothstep(0.25, 1.0, deep)) * (0.55 + 2.2 * crack) * (0.85 + 0.15 * sin(time * 31.0 + uv.x * 12.0));
        finalColor = finish(glow, worldPos);
        return;
    }
    vec2 p = uv + look.g * vec2(0.37, 0.71);
    vec3 skin = texture(armour, p).rgb;
    // The picture doubles as relief.
    vec3 px = dFdx(worldPos), py = dFdy(worldPos); vec2 ux = dFdx(p), uy = dFdy(p); float det = ux.x * uy.y - ux.y * uy.x;
    if (abs(det) > 1e-12) {
        vec3 t = normalize((px * uy.y - py * ux.y) * sign(det)), b = normalize((py * ux.x - px * uy.x) * sign(det)); float e = 0.0022, h = bright(p);
        n = normalize(n - (t * (bright(p + vec2(e, 0.0)) - h) + b * (bright(p + vec2(0.0, e)) - h)) * (material == 0 ? 5.5 : 3.0));
    }
    float facing = clamp(dot(n, view), 0.0, 1.0), rim = 1.0 - facing;
    vec3 level = vec3(dot(n, vec3(1.0, 0.0, 0.0)), dot(n, up), dot(n, vec3(0.0, 0.0, 1.0))), around = reflect(-view, n);
    float sky = smoothstep(-0.35, 0.45, dot(around, up));
    if (material == 1) { // Wet sinew.
        float fibre = 0.5 + 0.5 * sin(uv.x * 44.0 + 6.0 * skin.g + uv.y * 3.0);
        color = mix(vec3(0.060, 0.008, 0.014), vec3(0.34, 0.040, 0.060), fibre * 0.55 + 0.45 * bright(p * 1.7) * 3.0);
        glow = vec3(0.85, 0.030, 0.018) * (0.05 + 0.75 * beat + 0.8 * charge) * smoothstep(0.62, 0.98, fibre) * 0.45;
        gloss = 90.0; shine = 0.65;
    } else { // Armour. Its colour depends on the angle it is seen from, like oil on water.
        color = skin * skin * 1.5 + vec3(0.006, 0.005, 0.010);
        float film = rim * 1.15 + 0.55 * look.g + 0.10 * sin(local.z * 0.45 + local.x * 0.3) + bright(p * 0.5) * 1.1 + 0.03 * time * 0.3;
        vec3 hue = 0.5 + 0.5 * cos(6.2831853 * (film * vec3(1.0, 1.0, 1.0) + vec3(0.08, 0.42, 0.78)));
        hue = mix(hue, vec3(0.42, 0.16, 1.0), 0.27) * vec3(0.85, 0.80, 1.15); // Mostly purple and blue, with flashes of green.
        float patches = smoothstep(0.42, 0.70, textureLod(cloudNoise, local * 0.035 + look.g, 0.0).g); // Oily where it has been polished.
        float fresnel = 0.05 + 0.10 * patches + 0.85 * pow(rim, 3.2);
        color += hue * (0.012 + 0.24 * patches * smoothstep(0.06, 0.28, bright(p)));
        color = mix(color, vec3(0.42, 0.34, 0.46), look.r * look.r * 0.40); // Worn edges.
        glow = hue * fresnel * (skyTint * 1.1 * sky + sunTint * 0.06 * sunlight) * 0.62;
        float vein = smoothstep(0.045, 0.22, skin.r - max(skin.g, skin.b) * 1.05);
        glow += vec3(2.6, 0.10, 0.06) * vein * (0.10 + 1.25 * beat + 1.6 * charge);
        gloss = 70.0; shine = 0.10 + 0.5 * patches * bright(p) * 2.0;
    }
    float direct = max(dot(n, sunDir), 0.0) * sunlight, open = 0.45 + 0.55 * smoothstep(-0.8, 0.8, level.y);
    vec3 result = color * (lightOn(level, sunDir, direct, open) + skyTint * 0.35);
    vec3 middle = normalize(view + sunDir);
    result += sunTint * pow(max(dot(n, middle), 0.0), gloss) * shine * sunlight * smoothstep(0.0, 0.1, dot(n, sunDir));
    // The gathering plasma lights up the blades.
    vec3 from = vec3(0.0, -3.2, 35.0) - local; float near = 1.0 / (1.0 + dot(from, from) * 0.030);
    result += (color + 0.05) * vec3(5.0, 0.75, 1.5) * near * (charge * charge * 0.8 + flash * 2.0) * (0.35 + 0.65 * max(dot(transpose(axes) * n, normalize(from)), 0.0));
    finalColor = finish(result + glow, worldPos);
}
)";

const char* const PLASMA_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
uniform vec3 offset, sideways, upwards;
out vec3 worldPos;
out vec2 at;
void main() { at = vertexPosition.xy; worldPos = offset + sideways * at.x + upwards * at.y; gl_Position = project(worldPos); }
)";
const char* const PLASMA_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
in vec2 at;
uniform int kind;      // 0 ball, 1 arc from a blade, 2 exhaust, 3 plain glow.
uniform float power;
uniform float seed;
out vec4 finalColor;
float wave(float x, float s) { return textureLod(cloudNoise, vec3(x * 0.21, s * 0.37 + floor(time * 18.0) * 0.137, seed), 0.0).g - 0.5; }
void main() {
    vec3 light = vec3(0.0); float d = length(at);
    if (kind == 0) {
        float a = atan(at.y, at.x), swirl = textureLod(cloudNoise, vec3(at * 0.35 / (0.35 + d) + vec2(cos(time * 2.0), sin(time * 1.7)) * 0.08, time * 0.23 + seed), 0.0).g;
        float core = exp(-d * d * 22.0), shell = exp(-pow((d - 0.42 - 0.05 * sin(a * 5.0 + time * 9.0)) * 9.0, 2.0)) * smoothstep(0.35, 0.8, swirl);
        light = vec3(5.0, 3.1, 2.7) * core + vec3(2.6, 0.22, 0.55) * shell + vec3(1.1, 0.06, 0.16) * exp(-d * 4.2) * (0.5 + swirl);
        light *= smoothstep(1.0, 0.7, d);
    } else if (kind == 1) {
        float x = at.y * 0.5 + 0.5, hold = x * (1.0 - x) * 4.0, off = at.x - (wave(x * 3.0, 1.0) * 1.5 + wave(x * 9.0, 2.0) * 0.5) * hold;
        light = vec3(3.4, 1.4, 1.9) * exp(-abs(off) * 42.0) + vec3(1.2, 0.08, 0.26) * exp(-abs(off) * 9.0);
        light *= smoothstep(1.0, 0.8, abs(at.x)) * step(0.35, fract(seed * 7.1 + floor(time * 18.0) * 0.618));
    } else if (kind == 2) {
        float x = at.y * 0.5 + 0.5, wide = mix(0.75, 0.12, x), flow = textureLod(cloudNoise, vec3(at.x * 0.3, x * 0.5 - time * 0.9, seed), 0.0).g;
        light = mix(vec3(3.2, 0.75, 0.35), vec3(0.9, 0.03, 0.02), smoothstep(0.0, 0.5, x)) * exp(-pow(at.x / wide, 2.0) * 4.0) * pow(1.0 - x, 1.6) * (0.55 + flow);
    } else light = vec3(1.3, 0.06, 0.04) * exp(-d * d * 5.0) * smoothstep(1.0, 0.6, d);
    finalColor = finishGlow(light * power, worldPos);
}
)";
} // namespace

Vector3 Reaper::up() const {
    const Vector3 right{-std::cos(yaw), 0, -std::sin(yaw)};
    return Vector3Add(Vector3Scale(Vector3CrossProduct(right, forward()), std::cos(roll)), Vector3Scale(right, std::sin(roll)));
}
Pose Reaper::pose() const {
    const Vector3 y = toFloat(frame.toPlanet(up())), z = toFloat(frame.toPlanet(forward())), x = Vector3CrossProduct(y, z);
    return {place, QuaternionFromMatrix({x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1})};
}
Vec3d Reaper::at(Vector3 p) const {
    const Vector3 y = up(), z = forward(), x = Vector3CrossProduct(y, z);
    return place + frame.toPlanet(Vector3Add(Vector3Add(Vector3Scale(x, p.x), Vector3Scale(y, p.y)), Vector3Scale(z, p.z)));
}

ReaperModel::ReaperModel() : skin(SKIN_VERTEX_SHADER, SKIN_FRAGMENT_SHADER, "the Reaper"), plasma(PLASMA_VERTEX_SHADER, PLASMA_FRAGMENT_SHADER, "plasma") {
    const std::string path = std::string(GetApplicationDirectory()) + "assets/reaper.png";
    armour = LoadTexture(path.c_str());
    if (armour.id == 0) throw std::runtime_error("Could not load " + path);
    GenTextureMipmaps(&armour);
    SetTextureFilter(armour, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(armour, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(armour, TEXTURE_WRAP_REPEAT);
    body = ReaperBuilder().build();
    SolidBuilder b;
    b.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, WHITE);
    card = b.upload();
}
ReaperModel::~ReaperModel() { UnloadMesh(body); UnloadMesh(card); UnloadTexture(armour); }

void ReaperModel::draw(const Reaper& r, const SceneView& view, const AtmosphereRenderer& air) const {
    const Vector3 at = view.relative(r.place);
    if (Vector3Length(at) > 14000 || !view.sees(at, 45)) return;
    const auto axis = [&](Vector3 v) { return view.frame.toLocal(r.frame.toPlanet(v)); };
    const Vector3 y = r.up(), z = r.forward();
    air.apply(skin, view);
    skin.set("axes", axis(Vector3CrossProduct(y, z)), axis(y), axis(z));
    skin.set("offset", at);
    skin.set("phase", r.phase);
    skin.set("charge", r.charge);
    skin.set("flash", r.flash);
    skin.set("sunlight", r.sunlight);
    skin.texture("armour", 0, armour.id);
    glDisable(GL_CULL_FACE);
    drawVertices(body);
    glEnable(GL_CULL_FACE);
}

void ReaperModel::drawGlow(const std::vector<Reaper>& pack, const std::vector<PlasmaBolt>& bolts, const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(plasma, view);
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(view.forward, view.camera.up)), up = Vector3CrossProduct(right, view.forward);
    const auto ball = [&](Vec3d place, float size, float power, int kind, float seed) {
        const Vector3 at = view.relative(place);
        if (!view.sees(at, size)) return;
        plasma.set("kind", kind); plasma.set("power", power); plasma.set("seed", seed);
        plasma.set("offset", at); plasma.set("sideways", Vector3Scale(right, size)); plasma.set("upwards", Vector3Scale(up, size));
        drawVertices(card);
    };
    const auto ribbon = [&](Vec3d from, Vec3d to, float width, float power, int kind, float seed) { // Along a line, turned to the viewer.
        const Vector3 a = view.relative(from), b = view.relative(to), half = Vector3Scale(Vector3Subtract(b, a), 0.5f), at = Vector3Add(a, half);
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(half, at));
        plasma.set("kind", kind); plasma.set("power", power); plasma.set("seed", seed);
        plasma.set("offset", at); plasma.set("sideways", Vector3Scale(side, width)); plasma.set("upwards", half);
        drawVertices(card);
    };
    for (const Reaper& r : pack) {
        if (Vector3Length(view.relative(r.place)) > 14000) continue;
        const float seed = r.phase * 0.13f;
        for (const float s : {-1.0f, 1.0f}) {
            const Vector3 n{ReaperBuilder::NOZZLE.x * s, ReaperBuilder::NOZZLE.y, ReaperBuilder::NOZZLE.z};
            ribbon(r.at(n), r.at(Vector3Add(n, {0, 0, -9 - 12 * r.speed / 260})), 2.9f, 1, 2, seed + s * 0.3f);
            ball(r.at(Vector3Add(n, {0, 0, -0.5f})), 8, 0.5f, 3, seed);
        }
        ball(r.at({0, 3.6f, 12.4f}), 3.5f + 3 * r.charge, 0.16f + 0.35f * r.charge * r.charge + r.flash, 3, seed); // Around the eye.
        if (r.charge > 0.02f || r.flash > 0.02f) {
            ball(r.at(ReaperBuilder::MUZZLE), 2 + 6.0f * r.charge + 9 * r.flash, 0.25f + 0.7f * r.charge + r.flash, 0, seed);
            for (const float s : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) {
                const Vector3 from = Vector3Lerp({ReaperBuilder::TIP.x * s, ReaperBuilder::TIP.y, ReaperBuilder::TIP.z - 1}, {10.2f * s, -2.2f, 31.0f}, float(i) / 2);
                ribbon(r.at(from), r.at(ReaperBuilder::MUZZLE), 2.2f, r.charge * 0.9f, 1, seed + float(i) * 0.31f + s);
            }
        }
    }
    for (const PlasmaBolt& b : bolts) {
        const Vec3d back = toDouble(Vector3Normalize(b.velocity)) * -60;
        ribbon(b.place, b.place + back, 3.5f, 1.4f, 2, b.age);
        ball(b.place, 9, 1.6f, 0, b.age);
    }
}

ReaperPack::ReaperPack(const TerrainSystem& t, uint32_t seed, Vec3d start, Vec3d heading) : terrain(t), random(seed + 4242), home(normalize(start)) {
    const Vec3d side = cross(home, heading);
    const double ahead[COUNT] = {2300, 6500, -5000}, across[COUNT] = {700, -5200, 4200};
    for (int i = 0; i < COUNT; ++i) {
        Reaper r;
        const Vec3d up = normalize(home + (heading * ahead[i] + side * across[i]) * (1 / PLANET_RADIUS));
        r.place = up * (PLANET_RADIUS + terrain.heightAt(up) + CLEARANCE);
        r.frame = LocalFrame::at(r.place, i == 0 ? side * -1 : heading);
        r.phase = float(i) * 2.1f;
        r.wait = 5 + 4 * float(i);
        newGoal(r);
        pack.push_back(r);
    }
    before = pack;
}

void ReaperPack::newGoal(Reaper& r) {
    std::uniform_real_distribution<double> part(-1, 1);
    const LocalFrame f = LocalFrame::at(home, northAt(home));
    do r.goal = normalize(home + (f.x * part(random) + f.z * part(random)) * (ROAM / PLANET_RADIUS)); while (length(r.goal - normalize(r.place)) * PLANET_RADIUS < 2500);
}

void ReaperPack::step(PhysicsWorld& physics, Vec3d ship, float dt) {
    before = pack;
    std::uniform_real_distribution<float> part(0, 1);
    for (Reaper& r : pack) {
        const Vec3d up = normalize(r.place);
        if (length(r.goal - up) * PLANET_RADIUS < 900) newGoal(r);
        // Turn towards the goal, or away from the ship and the others if they are too close.
        Vector3 to = r.frame.toLocal(r.goal - up);
        const auto keepAway = [&](Vec3d other, double distance) {
            const Vec3d off = r.place - other; const double d = length(off);
            if (d > 1 && d < distance) to = Vector3Add(Vector3Scale(Vector3Normalize(to), float(d / distance)), Vector3Scale(r.frame.toLocal(off * (1 / d)), 1.5f));
        };
        keepAway(ship, 220);
        for (const Reaper& other : pack) if (&other != &r) keepAway(other.place, 500);
        float turn = std::atan2(-to.x, to.z) - r.yaw;
        turn = std::remainder(turn, 2 * PI);
        const float rate = std::clamp(turn * 0.8f, -TURN_RATE, TURN_RATE);
        r.yaw += rate * dt;
        r.roll += (rate / TURN_RATE * 0.95f + 0.05f * std::sin(float(GetTime()) * 0.7f + r.phase) - r.roll) * (1 - std::exp(-1.6f * dt));
        // Stay above the highest ground of the next seconds.
        const Vec3d level = r.frame.toPlanet({-std::sin(r.yaw), 0, std::cos(r.yaw)});
        double highest = 0;
        for (int i = 0; i <= 8; ++i) highest = std::max(highest, terrain.heightAt(r.place + level * (i * 200.0)) - i * 45.0);
        const float error = float(highest + CLEARANCE + 60 * std::sin(GetTime() * 0.21 + r.phase) - altitudeOf(r.place));
        const float wanted = std::clamp(error / 420, -0.45f, 0.75f);
        r.pitch += (wanted - r.pitch) * (1 - std::exp(-1.3f * dt));
        r.speed += (190 + 50 * std::sin(float(GetTime()) * 0.13f + r.phase) - 60 * r.charge - r.speed) * (1 - std::exp(-0.8f * dt));
        r.place = r.place + r.frame.toPlanet(Vector3Scale(r.forward(), r.speed * dt));
        const double floor = terrain.heightAt(r.place) + 45;
        if (altitudeOf(r.place) < floor) r.place = normalize(r.place) * (PLANET_RADIUS + floor);
        r.frame.moveTo(r.place);

        // Now and then it gathers plasma between its blades and lets go.
        r.flash *= std::exp(-4 * dt);
        if ((r.wait -= dt) < 0) {
            r.charge += dt / CHARGE_TIME;
            if (r.charge >= 1) {
                const Vector3 aim = Vector3Normalize(Vector3Add(r.forward(), {0, -0.10f, 0}));
                shots.push_back({r.at(ReaperBuilder::MUZZLE), toFloat(r.frame.toPlanet(Vector3Scale(aim, BOLT_SPEED)))});
                r.charge = 0; r.flash = 1; r.wait = 7 + 9 * part(random);
            }
        }
        const bool close = length(r.place - ship) < 2500;
        if (close && !r.body) r.body = physics.add(Thing::Enemy, r.pose(), BODY_RADIUS);
        if (!close && r.body) { physics.remove(r.body); r.body = 0; }
        if (r.body) physics.moveEnemy(r.body, r.pose());
        r.sunlight += (terrain.sunlightAt(r.place) - r.sunlight) * (1 - std::exp(-4 * dt));
    }
    std::erase_if(shots, [&](PlasmaBolt& b) {
        for (int i = 0; i < 4; ++i) { // Short steps, so that it does not skip a ridge.
            b.place = b.place + toDouble(b.velocity) * (dt / 4);
            if (altitudeOf(b.place) < terrain.heightAt(b.place)) { hits.push_back(b.place); return true; }
        }
        return (b.age += dt) > BOLT_LIFE;
    });
}

std::vector<Reaper> ReaperPack::between(double t) const {
    std::vector<Reaper> result = pack;
    for (size_t i = 0; i < pack.size(); ++i) {
        Reaper& r = result[i]; const Reaper& a = before[i];
        r.place = a.place + (r.place - a.place) * t;
        r.yaw = Lerp(a.yaw, r.yaw, float(t)); r.pitch = Lerp(a.pitch, r.pitch, float(t)); r.roll = Lerp(a.roll, r.roll, float(t));
    }
    return result;
}
std::vector<Vec3d> ReaperPack::takeHits() { return std::exchange(hits, {}); }

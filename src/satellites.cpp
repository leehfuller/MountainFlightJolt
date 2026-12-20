#include "satellites.h"
#include "props.h"
#include "machine_shaders.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace {
constexpr int SHADOW_SIZE = 2048;
constexpr double SOLID_WITHIN = 1500; // Metres from the surface of its ball.
struct Kind { const char* name; float size, radius; double sight; }; // `radius` is in units of the model.
const Kind KINDS[] = {{"ATLAS", 1.6f, 31, 30000}, {"ARGUS", 1.6f, 25, 30000}, {"VULCAN", 1.5f, 26, 30000}, {"PIONEER", 1.6f, 34, 30000}, {"HORIZON STATION", 4.0f, 48, 150000}};
const Kind& kindOf(const Satellite& s) { return KINDS[int(s.craft)]; }

float wave(double time, double seconds, float shift = 0) { return float(std::sin(std::fmod(time / seconds, 1.0) * 2 * PI + shift)); }
float circle(double time, double seconds) { return float(std::fmod(time / seconds, 1.0) * 2 * PI); }

const char* const FRAGMENT_SHADER = MACHINE_GLSL R"(
uniform vec3 middle;       // Of the whole thing, relative to the camera.
uniform mat4 shadow;       // From metres relative to the middle to the shadow map.
uniform sampler2D shadowMap;
uniform float shadowed;    // 1 for the one that has a shadow map.
// What a mirror shows in that direction: the planet with its clouds and its thin blue edge, or the dark sky.
vec3 spaceAround(vec3 dir, float blur) {
    vec3 up = upAt(worldPos); float r = radiusAt(worldPos), mu = dot(dir, up), edge = -sqrt(max(1.0 - (PLANET / r) * (PLANET / r), 0.0)), day = smoothstep(-0.15, 0.35, dot(up, sunDir));
    float soft = 0.004 + blur, ground = smoothstep(edge + soft, edge - soft, mu);
    vec3 color = vec3(0.010, 0.012, 0.020) + vec3(0.22, 0.50, 1.10) * day * exp(-max(mu - edge, 0.0) / (0.018 + blur)) * 0.8;
    if (ground > 0.0) {
        float past = r * length(dir - up * mu), far = -mu * r - sqrt(max((PLANET - past) * (PLANET + past), 0.0)); // In this form it stays exact.
        vec3 place = normalize(up * r + dir * far);
        float cloud = textureLod(cloudNoise, place * 2.1, 0.0).g * 0.45 + textureLod(cloudNoise, place * 7.3, 0.0).g * 0.30 + textureLod(cloudNoise, place * 23.0, 0.0).g * 0.25, land = textureLod(cloudNoise, place * 0.9 + 0.4, 0.0).g;
        vec3 below = mix(mix(vec3(0.015, 0.055, 0.16), vec3(0.10, 0.12, 0.06), smoothstep(0.50, 0.58, land)), vec3(0.72, 0.76, 0.80), smoothstep(0.48, 0.70, cloud));
        color = mix(color, below * (0.02 + 1.15 * smoothstep(-0.12, 0.35, dot(place, sunDir))) + vec3(0.06, 0.16, 0.38) * day * smoothstep(-0.95, edge, mu), ground);
    }
    float sun = max(dot(dir, sunDir), 0.0);
    return color + sunTint * (pow(sun, 900.0) * 14.0 + pow(sun, 40.0) * 0.12);
}
float selfShadow(vec3 n) {
    if (shadowed < 0.5) return 1.0;
    vec3 s = (shadow * vec4(worldPos - middle + n * 0.10 * size, 1.0)).xyz; float depth = s.z * 0.5 + 0.5 - 0.0012, lit = 0.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) lit += step(depth, textureLod(shadowMap, s.xy * 0.5 + 0.5 + vec2(x, y) * 0.0006, 0.0).r);
    return lit / 9.0;
}
void main() {
    lightAt(radiusAt(middle), dot(upAt(middle), sunDir)); underClouds(middle);
    int material = int(look.a * 32.0 + 0.5);
    vec3 view = -normalize(worldPos), n = normalize(normal);
    if (dot(n, view) < 0.0) n = -n;
    surface(material, n, view);

    float open = look.r * look.r, lit = selfShadow(n), facing = max(dot(n, sunDir), 0.0);
    vec3 up = upAt(middle), bounced = reflect(-view, n), half_ = normalize(view + sunDir);
    vec3 light = lightOn(n, sunDir, facing * lit, open) + skyTint * 0.5 * open;
    light += vec3(0.32, 0.48, 0.68) * (0.5 - 0.5 * dot(n, up)) * open * smoothstep(-0.1, 0.4, dot(up, sunDir)) * outInSpace(); // From the planet below.
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, view), 0.0), 5.0);
    vec3 result = color * light * (1.0 - 0.8 * mirror);
    result += spaceAround(bounced, blur) * tint * (mirror + fresnel * (0.15 + mirror) * (1.0 - mirror)) * mix(open, 1.0, 0.3) * mix(0.35 + 0.65 * lit, 1.0, smoothstep(0.9, 0.0, dot(bounced, sunDir)));
    result += sunTint * tint * pow(max(dot(n, half_), 0.0), gloss) * gloss / 60.0 * lit * facing * (0.08 + 0.5 * metal);
    finalColor = finish(result + glow, worldPos);
}
)";

Matrix rows(Vector3 x, Vector3 y, Vector3 z) { return {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, 0, 0, 0, 1}; }
// From the model, with its size, to the axes of the view.
Placing inView(const Satellite& s, const SceneView& view) {
    const Placing a = s.axes();
    const auto turn = [&](Vector3 v) { return view.frame.toLocal(s.frame.toPlanet(v)) * s.size(); };
    return {turn(a.x), turn(a.y), turn(a.z), view.relative(s.place)};
}
bool seen(const Satellite& s, const SceneView& view) {
    const Vector3 at = view.relative(s.place);
    return Vector3Length(at) < kindOf(s).sight && view.sees(at, s.radius());
}
} // namespace

float Satellite::size() const { return kindOf(*this).size; }
float Satellite::radius() const { return kindOf(*this).radius * size(); }
const char* Satellite::name() const { return kindOf(*this).name; }
Placing Satellite::axes() const { return turnY(yaw).then(turnX(pitch)).then(turnZ(roll)); }
Vec3d Satellite::at(Vector3 p) const { return place + frame.toPlanet(axes().turned(p * size())); }

std::vector<Satellite::Piece> Satellite::pieces() const {
    using B = OrbitalBuilder;
    std::vector<Piece> all;
    const double t = clock;
    switch (craft) {
    case Craft::Atlas: {
        all.push_back({B::ATLAS_BODY, {}});
        const Placing mount = moved(B::ATLAS_PIVOT).then(turnY(dishTurn));
        all.push_back({B::ATLAS_MOUNT, mount});
        all.push_back({B::ATLAS_DISH, mount.then(turnX(dishTilt))});
        // The panels turn around their booms until the sun shines on them.
        const Vector3 sun = frame.toLocal(SUN_DIRECTION);
        const Placing a = axes();
        const float turn = std::atan2(Vector3DotProduct(sun, a.z), Vector3DotProduct(sun, a.y));
        all.push_back({B::ATLAS_PANEL, moved(B::ATLAS_WING).then(turnX(turn))});
        all.push_back({B::ATLAS_PANEL, moved({-B::ATLAS_WING.x, B::ATLAS_WING.y, 0}).then(turnX(turn)).then(turnY(PI))});
        break;
    }
    case Craft::Argus:
        all.push_back({B::ARGUS_BODY, {}});
        all.push_back({B::ARGUS_LENS, moved({0, 0, 0.9f * steps(t, 7, 1) - 0.4f})});
        all.push_back({B::ARGUS_RING, turnZ(steps(t, 5, 2) * PI)});
        for (const float side : {0.0f, PI}) all.push_back({B::ARGUS_RADIATOR, turnZ(side).then(moved(B::ARGUS_HINGE)).then(turnX(0.03f + 0.03f * wave(t, 40)))});
        all.push_back({B::ARGUS_CAMERA, moved({-0.3f, 8.1f, -17.2f}).then(turnY(steps(t, 4, 3) * 2.4f))});
        break;
    case Craft::Vulcan:
        all.push_back({B::VULCAN_BODY, {}});
        all.push_back({B::VULCAN_EYES, moved({1.2f, -5.9f, 4.6f}).then(turnY(0.5f * steps(t, 3, 4))).then(turnX(0.25f + 0.2f * steps(t, 4, 5)))});
        for (const float s : {-1.0f, 1.0f}) {
            const int n = s > 0 ? 10 : 20;
            const Placing base = moved({B::VULCAN_ARM.x * s, B::VULCAN_ARM.y, B::VULCAN_ARM.z + 1.1f}).then(turnZ(s * (-0.35f + 0.40f * steps(t, 6, n))));
            const Placing upper = base.then(moved({0, 0, 1.6f})).then(turnX((s > 0 ? 0.65f : 1.9f) + 0.45f * steps(t, 6, n + 1)));
            const Placing fore = upper.then(moved({0, B::UPPER_ARM, 0})).then(turnX(0.95f + 0.45f * steps(t, 6, n + 2)));
            const Placing hand = fore.then(moved({0, B::FORE_ARM, 0})).then(turnX(0.45f + 0.35f * steps(t, 6, n + 3))).then(turnY(steps(t, 5, n + 4) * 1.5f));
            const float open = -0.10f + 0.22f * steps(t, 3, n + 5);
            all.push_back({B::VULCAN_SHOULDER, base});
            all.push_back({B::VULCAN_UPPER, upper});
            all.push_back({B::VULCAN_FORE, fore});
            all.push_back({B::VULCAN_HAND, hand});
            for (const float side : {0.0f, PI}) all.push_back({B::VULCAN_CLAW, hand.then(turnY(side)).then(moved({0.45f, 1.9f, 0})).then(turnZ(open))});
        }
        break;
    case Craft::Pioneer: {
        all.push_back({B::PIONEER_BODY, {}});
        const float out = 0.62f + 0.38f * std::clamp(wave(t, 46) * 1.8f, -1.0f, 1.0f); // Out for a while, then in.
        for (int i = 0; i < 4; ++i) {
            const Placing turn = turnY(-(PI / 4 + float(i) * PI / 2));
            for (int k = 0; k < 3; ++k) {
                const float slide = B::BOOM_START - B::BOOM * (1 - out) * 0.9f + B::BOOM * 0.96f * float(k) * out;
                all.push_back({B::Part(B::PIONEER_BOOM_1 + k), turn.then(moved({k ? slide : B::BOOM_START, 0, 0}))});
            }
        }
        break;
    }
    default: {
        const float turn = circle(t, 62);
        all.push_back({B::HORIZON_SPINDLE, {}});
        all.push_back({B::HORIZON_RING, turnZ(turn)});
        all.push_back({B::HORIZON_SPOKES, turnZ(turn)});
        for (const float s : {-1.0f, 1.0f}) all.push_back({B::HORIZON_COLLAR, turnZ(turn / 2).then(moved({0, 0, B::COLLAR_Z * s}))});
    }
    }
    return all;
}

std::vector<Vector4> Satellite::balls() const {
    std::vector<Vector4> all;
    const auto add = [&](Vector3 p, float r) { all.push_back({p.x, p.y, p.z, r}); };
    const std::vector<Piece> where = pieces();
    switch (craft) {
    case Craft::Atlas:
        add({0, -1, 0}, 10);
        add(where[2].where({0, 3, 0}), 6);
        for (int i = 0; i < 6; ++i) { const float a = float(i) * PI / 3; add(where[2].where({std::cos(a) * 13, 5, std::sin(a) * 13}), 6); }
        for (size_t i = 3; i < 5; ++i) add(where[i].where({9.5f, 0, 0}), 5);
        break;
    case Craft::Argus: for (int i = 0; i < 5; ++i) add({0, 0, -16 + 8.0f * float(i)}, 8.6f); break;
    case Craft::Vulcan:
        for (int i = -2; i <= 2; ++i) add({5.6f * float(i), 0, 0}, 5.5f);
        for (const Piece& p : where) if (p.part == OrbitalBuilder::VULCAN_FORE || p.part == OrbitalBuilder::VULCAN_HAND) add(p.where({0, 1, 0}), 1.8f);
        break;
    case Craft::Pioneer:
        add({0, 0, 0}, 8);
        for (const Piece& p : where) if (p.part == OrbitalBuilder::PIONEER_BOOM_2) add(p.where({4, 0, 0}), 1.6f); else if (p.part == OrbitalBuilder::PIONEER_BOOM_3) add(p.where({OrbitalBuilder::BOOM + 3, 0, 0}), 1.8f);
        break;
    default:
        for (int i = -5; i <= 5; ++i) add({0, 0, 7.4f * float(i)}, 4);
        for (int i = 0; i < 36; ++i) { const float a = 2 * PI * float(i) / 36; add(where[1].where({std::cos(a) * OrbitalBuilder::RING_RADIUS, std::sin(a) * OrbitalBuilder::RING_RADIUS, 0}), 5.4f); }
        for (int i = 0; i < 6; ++i) for (int k = 0; k < 6; ++k) { const float a = 2 * PI * float(i) / 6, r = 8 + 4.6f * float(k); add(where[2].where({std::cos(a) * r, std::sin(a) * r, 0}), 2.4f); }
    }
    return all;
}

SatelliteModel::SatelliteModel()
    : shader(MACHINE_VERTEX_SHADER, FRAGMENT_SHADER, "the satellites"), halo(HALO_VERTEX_SHADER, HALO_FRAGMENT_SHADER, "lights in orbit"), shadowShader(CASTER_VERTEX_SHADER, SHIP_SHADOW_FRAGMENT_SHADER, "shadows in orbit") {
    const std::string path = std::string(GetApplicationDirectory()) + "assets/hull.png";
    plates = LoadTexture(path.c_str());
    if (plates.id == 0) throw std::runtime_error("Could not load " + path);
    GenTextureMipmaps(&plates);
    SetTextureFilter(plates, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(plates, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(plates, TEXTURE_WRAP_REPEAT);
    std::vector<OrbitalBuilder> builders(OrbitalBuilder::PARTS);
    parallelFor(OrbitalBuilder::PARTS, [&](int i) { builders[size_t(i)].build(OrbitalBuilder::Part(i)); });
    for (size_t i = 0; i < builders.size(); ++i) {
        parts[i] = builders[i].upload();
        lights.insert(lights.end(), builders[i].lights.begin(), builders[i].lights.end());
    }
    SolidBuilder flat;
    flat.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, WHITE);
    card = flat.upload();
    shadowMap = rlLoadTextureDepth(SHADOW_SIZE, SHADOW_SIZE, false);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    shadowBuffer = rlLoadFramebuffer();
    rlFramebufferAttach(shadowBuffer, shadowMap, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
}
SatelliteModel::~SatelliteModel() {
    rlUnloadFramebuffer(shadowBuffer); // Also frees the shadow map.
    for (Mesh& part : parts) UnloadMesh(part);
    UnloadMesh(card);
    UnloadTexture(plates);
}

void SatelliteModel::castShadow(const std::vector<Satellite>& all, const SceneView& view) {
    shadowed = nullptr;
    double nearest = 20; // In radii. Further away nobody can tell.
    for (const Satellite& s : all) if (const double away = length(s.place - view.eye) / s.radius(); away < nearest && seen(s, view)) { nearest = away; shadowed = &s; }
    if (!shadowed) return;
    const float reach = shadowed->radius();
    const Vector3 sun = view.sun, side = Vector3Normalize(Vector3CrossProduct(std::fabs(sun.y) < 0.99f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}, sun)), up = Vector3CrossProduct(sun, side);
    shadow = rows(side * (1 / reach), up * (1 / reach), sun * (-1 / reach));
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    shadowShader.set("shadow", shadow);
    Placing whole = inView(*shadowed, view);
    whole.move = {0, 0, 0};
    for (const Satellite::Piece& p : shadowed->pieces()) {
        const Placing w = whole.then(p.where);
        shadowShader.set("axes", w.x, w.y, w.z);
        shadowShader.set("offset", w.move);
        drawVertices(parts[p.part]);
    }
    glEnable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void SatelliteModel::draw(const std::vector<Satellite>& all, const SceneView& view, const AtmosphereRenderer& air) const {
    bool ready = false;
    for (const Satellite& s : all) {
        if (!seen(s, view)) continue;
        if (!std::exchange(ready, true)) {
            air.apply(shader, view);
            shader.texture("plates", 0, plates.id);
            shader.texture("shadowMap", 1, shadowMap);
            shader.set("shadow", shadow);
            glDisable(GL_CULL_FACE);
        }
        const Placing whole = inView(s, view);
        shader.set("middle", whole.move);
        shader.set("size", s.size());
        shader.set("shadowed", &s == shadowed ? 1.0f : 0.0f);
        for (const Satellite::Piece& p : s.pieces()) {
            const Placing w = whole.then(p.where);
            shader.set("axes", w.x, w.y, w.z);
            shader.set("offset", w.move);
            drawVertices(parts[p.part]);
        }
    }
    if (ready) glEnable(GL_CULL_FACE);
}

void SatelliteModel::drawGlow(const std::vector<Satellite>& all, const SceneView& view, const AtmosphereRenderer& air) const {
    bool ready = false;
    const Vector3 right = view.right, up = view.up;
    for (const Satellite& s : all) {
        if (!seen(s, view)) continue;
        if (!std::exchange(ready, true)) air.apply(halo, view);
        const Placing whole = inView(s, view);
        const auto ball = [&](Vector3 at, float size, Vector3 color) {
            size = std::max(size, Vector3Length(at) * 0.0035f); // Still a spark from far away.
            if (!view.sees(at, size)) return;
            halo.set("jet", 0); halo.set("color", color);
            halo.set("offset", at - Vector3Normalize(at) * std::min(size * 0.3f, 2.0f)); halo.set("sideways", right * size); halo.set("upwards", up * size);
            drawVertices(card);
        };
        for (const Satellite::Piece& p : s.pieces()) for (const OrbitalBuilder::Light& l : lights) {
            if (l.part != p.part) continue;
            const float on = l.blink == 0 ? 1.0f : std::fmod(view.time * l.blink, 1.0f) > 0.5f ? 1.0f : 0.08f; // In step with the shader.
            ball(whole(p.where(l.at)), l.size * s.size() * 0.8f, l.color * on);
        }
        if (s.craft != Craft::Vulcan) continue;
        for (const float side : {-1.0f, 1.0f}) for (const float y : {-1.0f, 1.0f}) for (const float z : {-1.4f, 1.4f}) { // Short bursts keep it in place.
            const double t = s.clock / 1.7 + side * 0.31 + y * 0.17 + z * 0.23, n = std::floor(t);
            const double luck = std::fabs(std::fmod(std::sin(n * 12.9898 + side * 3 + y * 7 + z * 11) * 43758.5453, 1.0));
            if (luck < 0.68 || t - n > 0.45) continue;
            const Vector3 from = whole(Vector3{side * 16.2f, y * 0.6f, z}), to = whole(Vector3{side * 23.5f, y * 0.6f, z}), half = (to - from) * 0.5f, at = from + half;
            halo.set("jet", 1); halo.set("color", Vector3{0.75f, 0.95f, 1.25f});
            halo.set("offset", at); halo.set("sideways", Vector3Normalize(Vector3CrossProduct(half, at)) * 3.4f); halo.set("upwards", half);
            drawVertices(card);
        }
    }
}

Satellites::Satellites(uint32_t seed, Vec3d start, Vec3d heading) {
    std::mt19937 random(seed + 80000);
    std::uniform_real_distribution<double> part(-1, 1);
    constexpr int EACH = 3; // Of every satellite, and two stations.
    for (int n = 0; n < EACH; ++n) for (int c = 0; c < 5; ++c) {
        if (c == int(Craft::Horizon) && n == 2) continue;
        Satellite s;
        s.craft = Craft(c);
        s.height = float(HEIGHT + 5000 * part(random));
        Vec3d up = normalize(start), way = heading;
        if (n > 0) { do up = {part(random), part(random), part(random)}; while (length(up) > 1 || length(up) < 0.1); up = normalize(up); way = normalize(cross(up, {part(random), part(random), part(random)})); }
        s.frame = LocalFrame::at(up, way);
        s.place = up * (PLANET_RADIUS + s.height);
        s.clock = 500 + 400 * part(random);
        crafts.push_back(s);
    }
    // The first five form a group above the start.
    const LocalFrame f = LocalFrame::at(start, heading);
    const double ahead[] = {-900, 1500, -300, 900, 0}, across[] = {-500, 700, 600, -1100, 0};
    for (size_t i = 0; i < 5; ++i) {
        crafts[i].place = normalize(normalize(start) * PLANET_RADIUS + f.z * ahead[i] + f.x * across[i]) * (PLANET_RADIUS + HEIGHT);
        crafts[i].frame = f;
        crafts[i].frame.moveTo(crafts[i].place);
        crafts[i].height = float(HEIGHT);
    }
    for (Satellite& s : crafts) {
        if (s.craft == Craft::Argus) { s.yaw = 2.5f; s.pitch = 0.32f; }   // Looks down at the planet,
        if (s.craft == Craft::Vulcan) { s.yaw = 2.8f; s.pitch = 0.10f; }
        if (s.craft == Craft::Pioneer) { s.pitch = 0.16f; s.roll = 0.10f; }
        if (s.craft == Craft::Horizon) { s.yaw = 0.95f; s.pitch = -0.22f; s.roll = 0.15f; }
        if (s.craft == Craft::Atlas) s.yaw = 0.5f;
    }
    before = crafts;
}

void Satellites::letGo(Satellite& s, PhysicsWorld& physics) {
    for (const int body : s.bodies) physics.remove(body);
    s.bodies.clear();
}

void Satellites::step(PhysicsWorld& physics, Vec3d ship, float dt) {
    before = crafts;
    for (Satellite& s : crafts) {
        s.clock += dt;
        s.place = s.place + s.frame.z * double(s.speed * dt);
        s.place = normalize(s.place) * (PLANET_RADIUS + s.height);
        s.frame.moveTo(s.place);
        const double away = length(ship - s.place);
        if (s.craft == Craft::Pioneer) s.yaw += 0.07f * dt;
        if (s.craft == Craft::Atlas) { // The dish follows a ship that is near, and searches the sky otherwise.
            const Placing a = s.axes();
            const Vector3 to = s.frame.toLocal(ship - s.place);
            const Vector3 in{Vector3DotProduct(to, a.x), Vector3DotProduct(to, a.y), Vector3DotProduct(to, a.z)};
            const bool tracks = away < 9000;
            const float turn = tracks ? std::atan2(in.x, in.z) : 2.5f * steps(s.clock, 23, 6);
            const float tilt = tracks ? std::clamp(std::atan2(std::hypot(in.x, in.z), in.y), 0.05f, 0.62f) : 0.33f + 0.27f * steps(s.clock, 17, 7);
            s.dishTurn += std::clamp(std::remainder(turn - s.dishTurn, 2 * PI) * 0.6f, -0.35f, 0.35f) * dt;
            s.dishTilt += std::clamp((tilt - s.dishTilt) * 0.6f, -0.2f, 0.2f) * dt;
        }
        if (away > SOLID_WITHIN + s.radius()) { letGo(s, physics); continue; }
        const std::vector<Vector4> balls = s.balls();
        for (size_t i = 0; i < balls.size(); ++i) {
            const Pose pose{s.at({balls[i].x, balls[i].y, balls[i].z}), {0, 0, 0, 1}};
            if (i >= s.bodies.size()) s.bodies.push_back(physics.add(Thing::Enemy, pose, balls[i].w * s.size()));
            else physics.moveEnemy(s.bodies[i], pose);
        }
    }
}

void Satellites::meet(PhysicsWorld& physics, Vec3d ship, Vec3d heading) {
    const LocalFrame f = LocalFrame::at(ship, heading);
    // Along the way down in front of the ship, in metres: how far ahead, below and to the left.
    const Vec3d places[] = {{430, 330, 190}, {1150, 700, -420}, {700, 620, -170}, {900, 420, 400}, {1500, 1010, 130}};
    for (size_t i = 0; i < 5; ++i) {
        Satellite& s = crafts[i];
        letGo(s, physics);
        s.place = ship + f.z * places[i].x - f.y * places[i].y + f.x * places[i].z;
        s.height = float(altitudeOf(s.place));
        s.frame = LocalFrame::at(s.place, f.z);
    }
    before = crafts;
}

std::vector<Satellite> Satellites::between(double t) const {
    std::vector<Satellite> result = crafts;
    for (size_t i = 0; i < crafts.size(); ++i) {
        Satellite& s = result[i];
        const Satellite& a = before[i];
        s.place = a.place + (s.place - a.place) * t;
        s.clock = a.clock + (s.clock - a.clock) * t;
        s.yaw = Lerp(a.yaw, s.yaw, float(t));
        s.dishTurn = Lerp(a.dishTurn, s.dishTurn, float(t));
        s.dishTilt = Lerp(a.dishTilt, s.dishTilt, float(t));
    }
    return result;
}

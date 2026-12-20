#include "scientists.h"
#include "sky_shaders.h"

#include <utility>

namespace {
constexpr float WALK_SPEED = 1.35f, RUN_SPEED = 6.2f, CLIMB_SPEED = 3.0f;
constexpr double ROAM = 45;           // How far they walk from their camp.
constexpr double AWAKE = 4000;        // Nobody sees what they do further away than this.
constexpr double SIGNAL_RANGE = 1800; // They wave at a ship that is this near.
constexpr double SCARED_RANGE = 420;  // And hide from a Reaper that is this near.
constexpr float DRAWN_WITHIN = 1300;

const char* const PERSON_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexTangent;      // Two bones, the share of the second, and the stuff.
in vec4 vertexColor;
uniform vec4 bones[45];     // Three rows for each bone: from the model at rest to the one that moves.
uniform mat3 axes;
uniform vec3 offset;
out vec3 rest, worldPos, normal, color;
flat out int stuff;
void main() {
    int a = int(vertexTangent.x + 0.5) * 3, b = int(vertexTangent.y + 0.5) * 3; float t = vertexTangent.z;
    vec4 r0 = mix(bones[a], bones[b], t), r1 = mix(bones[a + 1], bones[b + 1], t), r2 = mix(bones[a + 2], bones[b + 2], t), p = vec4(vertexPosition, 1.0);
    rest = vertexPosition; color = pow(vertexColor.rgb, vec3(2.0)); stuff = int(vertexTangent.w + 0.5);
    worldPos = offset + axes * vec3(dot(r0, p), dot(r1, p), dot(r2, p));
    normal = axes * vec3(dot(r0.xyz, vertexNormal), dot(r1.xyz, vertexNormal), dot(r2.xyz, vertexNormal));
    gl_Position = project(worldPos);
}
)";
const char* const PERSON_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 rest, worldPos, normal, color;
flat in int stuff;         // As in ScientistBuilder: cloth, rib, hard, web, leather, metal, skin, hair, light, jar, eye, glass.
uniform vec3 offset;
uniform float sunlight, phase;
out vec4 finalColor;
float noise(vec3 p) { return textureLod(cloudNoise, p, 0.0).g; }
void main() {
    vec3 view = -normalize(worldPos), n = normalize(normal), up = upAt(offset);
    if (dot(n, view) < 0.0) n = -n;
    lightAt(radiusAt(offset), dot(up, sunDir)); underClouds(offset);
    float rim = 1.0 - max(dot(n, view), 0.0);
    vec3 bounced = reflect(-view, n), middle = normalize(view + sunDir);
    vec3 around = skyTint * mix(vec3(0.45, 0.38, 0.28), vec3(1.5, 1.5, 1.45), smoothstep(-0.25, 0.25, dot(bounced, up)));
    if (stuff == 11) { // The bubble of the helmet: clear in the middle, and it mirrors the sky at its edge.
        float edge = 0.05 + 0.95 * pow(rim, 3.5), spark = pow(max(dot(n, middle), 0.0), 900.0) * 6.0 * sunlight;
        vec3 light = around * edge * 0.75 + sunTint * spark + vec3(0.05, 0.30, 0.34) * pow(rim, 5.0) * 0.5;
        float alpha = clamp(edge * 0.55, 0.0, 1.0);
        finalColor = vec4(finish(light / max(alpha, 0.05), worldPos).rgb * alpha, alpha);
        return;
    }
    if (stuff == 8) { float beat = 0.55 + 0.45 * sin(time * 4.0 + phase); finalColor = finish(color * (1.2 + 3.2 * beat), worldPos); return; }
    vec3 paint = color; float gloss = 18.0, shine = 0.06;
    float fine = noise(rest * 6.0), dirt = noise(rest * 1.1 + phase);
    if (stuff == 0) { // Padded cloth, with a weave and wrinkles.
        float weave = sin(rest.y * 900.0) * sin((rest.x + rest.z) * 900.0), wrinkle = noise(vec3(rest.x * 2.6, rest.y * 7.0, rest.z * 2.6));
        n = normalize(n + (vec3(noise(rest * 4.0), noise(rest * 4.0 + 0.4), noise(rest * 4.0 + 0.7)) - 0.5) * 0.55);
        paint *= (0.82 + 0.45 * wrinkle) * (1.0 + 0.05 * weave);
        paint = mix(paint, vec3(0.15, 0.11, 0.07), smoothstep(0.95, 0.05, rest.y) * smoothstep(0.35, 0.70, dirt) * 0.55); // Dusty from the knees down.
    } else if (stuff == 1) { // Ribbed joints.
        float rib = 0.5 + 0.5 * cos(rest.y * 420.0); n = normalize(n + up * (rib - 0.5) * 0.9); paint *= 0.45 + 0.8 * rib;
    } else if (stuff == 2) { gloss = 50.0; shine = 0.22; paint *= 0.88 + 0.25 * fine; paint = mix(paint, vec3(0.10, 0.09, 0.08), smoothstep(0.60, 0.78, dirt * 0.6 + fine * 0.4) * 0.5); }
    else if (stuff == 3) { paint *= 0.85 + 0.3 * step(0.0, sin(rest.y * 700.0 + rest.x * 300.0)); }
    else if (stuff == 4) { gloss = 30.0; shine = 0.14; paint *= 0.70 + 0.6 * fine; }
    else if (stuff == 5) { gloss = 90.0; shine = 0.8; paint *= 0.7 + 0.4 * fine; paint += around * 0.25; }
    else if (stuff == 6) { gloss = 26.0; shine = 0.10; paint *= 0.90 + 0.2 * fine; paint += vec3(0.05, 0.012, 0.008) * pow(rim, 2.0); }
    else if (stuff == 7) { paint *= 0.55 + 0.9 * noise(vec3(rest.x * 14.0, rest.y * 5.0, rest.z * 14.0)); shine = 0.15; }
    else if (stuff == 9) { paint *= 0.4 + 1.3 * noise(rest * 13.0); gloss = 200.0; shine = 1.2; paint += around * (0.06 + 0.5 * pow(rim, 4.0)); } // Samples behind glass.
    else if (stuff == 10) { gloss = 300.0; shine = 1.6; }
    vec3 level = vec3(n.x, dot(n, up), n.z);
    float open = 0.62 + 0.38 * smoothstep(-0.6, 0.8, level.y), direct = max(dot(n, sunDir), 0.0) * sunlight;
    vec3 light = paint * lightOn(level, sunDir, direct, open) + sunTint * pow(max(dot(n, middle), 0.0), gloss) * shine * direct;
    light += paint * skyTint * 0.30 * open + around * paint * 0.5 * pow(rim, 3.0); // Readable from far away, also in the shade.
    light += paint * lampOn(worldPos, n, lampAt - worldPos);
    finalColor = finish(light, worldPos);
}
)";

Quaternion about(Vector3 axis, float angle) { return QuaternionFromAxisAngle(axis, angle); }
Quaternion x(float a) { return about({1, 0, 0}, a); }
Quaternion y(float a) { return about({0, 1, 0}, a); }
Quaternion z(float a) { return about({0, 0, 1}, a); }
Quaternion both(Quaternion first, Quaternion then) { return QuaternionMultiply(then, first); }

// Bends the joints for what somebody is doing. Forwards is a negative angle for arms and legs, and a positive one for the back.
void bend(const Scientist& s, float time, Quaternion (&t)[BONES]) {
    using Act = Scientist::Act;
    for (Quaternion& q : t) q = {0, 0, 0, 1};
    const float p = s.stride, now = time + s.phase * 7, breath = std::sin(now * 1.7f);
    t[ARM_L] = z(0.13f); t[ARM_R] = z(-0.13f);
    t[FOREARM_L] = x(-0.22f); t[FOREARM_R] = x(-0.22f);
    t[CHEST] = x(0.015f * breath);
    if (s.act == Act::Walk || s.act == Act::Run || s.act == Act::Climb) {
        const bool run = s.act == Act::Run;
        const float swing = run ? 0.82f : 0.46f, fold = run ? 1.55f : 0.85f;
        for (int i = 0; i < 2; ++i) {
            const float a = p + float(i) * PI, forward = std::sin(a); // The leg is ahead at 1.
            const int leg = i ? THIGH_R : THIGH_L, arm = i ? ARM_R : ARM_L;
            t[leg] = x(-swing * forward - (run ? 0.22f : 0.05f) - (s.act == Act::Climb ? 0.22f : 0.0f));
            const float lifting = std::max(std::cos(a), 0.0f); // While it swings forwards, the knee folds.
            t[leg + 1] = x(0.10f + fold * lifting * lifting + (run ? 0.18f : 0.04f));
            t[leg + 2] = x(0.20f * -forward + 0.25f * std::max(-forward, 0.0f));
            t[arm] = both(x(swing * 0.9f * forward), z(i ? -0.13f : 0.13f));
            t[arm + 1] = x(run ? -1.45f : -0.35f - 0.20f * std::max(-forward, 0.0f));
        }
        t[PELVIS] = y(0.10f * std::sin(p));
        t[CHEST] = both(x(run ? 0.24f : 0.05f), y(-0.16f * std::sin(p)));
        t[HEAD] = x(run ? -0.16f : 0);
    } else if (s.act == Act::Look) { // Around, at the ground, and at what is in the hand.
        const float turn = std::sin(now * 0.45f) * 0.75f, down = std::max(std::sin(now * 0.23f), 0.0f);
        t[HEAD] = both(x(0.35f * down), y(turn));
        t[CHEST] = both(x(0.02f * breath + 0.10f * down), y(turn * 0.30f));
        if (s.geologist) { t[ARM_R] = both(x(-0.75f * down), z(-0.12f)); t[FOREARM_R] = x(-0.25f - 1.15f * down); } // Reads the tablet.
        else { t[ARM_L] = both(x(-1.55f * down), z(0.25f)); t[FOREARM_L] = both(x(-1.75f * down - 0.2f), y(-0.5f * down)); } // Shades the eyes.
        t[THIGH_L] = z(0.07f); t[THIGH_R] = z(-0.07f);
    } else if (s.act == Act::Wave) {
        const float w = std::sin(now * 7.5f);
        if (s.geologist) { // One hand high, like in the picture.
            t[ARM_R] = z(-2.45f - 0.10f * w); t[FOREARM_R] = z(-0.35f - 0.45f * w); t[HAND_R] = z(-0.25f * w);
            t[ARM_L] = z(0.30f); t[FOREARM_L] = x(-0.35f);
        } else { // Both arms cross over the head.
            t[ARM_R] = z(-2.45f - 0.35f * w); t[FOREARM_R] = z(-0.30f - 0.30f * w);
            t[ARM_L] = z(2.45f + 0.35f * w); t[FOREARM_L] = z(0.30f + 0.30f * w);
        }
        t[CHEST] = both(x(-0.07f), z(0.04f * w));
        t[HEAD] = x(-0.22f);
        t[THIGH_L] = z(0.12f); t[THIGH_R] = z(-0.12f);
        const float spring = 0.16f * (0.5f + 0.5f * std::sin(now * 5));
        for (const int leg : {THIGH_L, THIGH_R}) { t[leg] = both(x(-spring), t[leg]); t[leg + 1] = x(2 * spring); t[leg + 2] = x(-spring); }
    } else { // Crouching, with the arms over the head.
        const float shiver = 0.02f * std::sin(now * 23);
        t[PELVIS] = x(0.25f);
        t[CHEST] = x(0.62f + shiver); t[HEAD] = both(x(0.15f), y(0.35f * std::sin(now * 0.9f)));
        t[THIGH_L] = both(x(-2.05f), z(0.16f)); t[THIGH_R] = both(x(-1.35f), z(-0.16f));
        t[SHIN_L] = x(2.15f); t[SHIN_R] = x(2.45f);
        t[FOOT_L] = x(-0.35f); t[FOOT_R] = x(0.35f);
        t[ARM_L] = both(x(-2.35f), z(0.25f)); t[ARM_R] = both(x(-2.35f), z(-0.25f));
        t[FOREARM_L] = x(-1.35f + shiver); t[FOREARM_R] = x(-1.35f - shiver);
    }
}
} // namespace

ScientistModel::ScientistModel() : shader(PERSON_VERTEX_SHADER, PERSON_FRAGMENT_SHADER, "the scientists") {
    ScientistBuilder a, b, c;
    a.build(false); field = a.upload();
    b.build(true); geologist = b.upload();
    c.buildGlass(); bubble = c.upload();
}
ScientistModel::~ScientistModel() { for (const Mesh& m : {field, geologist, bubble}) UnloadMesh(m); }

void ScientistModel::show(const Scientist& s, const Mesh& mesh, const SceneView& view, bool) const {
    const Vector3 at = view.relative(s.place);
    if (Vector3Length(at) > DRAWN_WITHIN || !view.sees(at, 3)) return;
    Quaternion turn[BONES];
    Vector3 joint[BONES];
    for (int i = 0; i < BONES; ++i) {
        const int on = SKELETON[i].parent;
        turn[i] = on < 0 ? s.turns[i] : QuaternionMultiply(turn[on], s.turns[i]);
        joint[i] = on < 0 ? SKELETON[i].at : joint[on] + Vector3RotateByQuaternion(SKELETON[i].at - SKELETON[on].at, turn[on]);
    }
    float lowest = 10; // Whatever the legs do, one foot stands on the ground.
    for (const int foot : {FOOT_L, FOOT_R}) for (const float along : {-0.08f, 0.17f}) lowest = std::min(lowest, (joint[foot] + Vector3RotateByQuaternion(Vector3{0, -0.10f, along}, turn[foot])).y);
    for (const int shin : {SHIN_L, SHIN_R}) lowest = std::min(lowest, joint[shin].y - 0.07f);
    Vector4 rows[BONES * 3];
    for (int i = 0; i < BONES; ++i) {
        const Matrix m = QuaternionToMatrix(turn[i]);
        const Vector3 move = joint[i] - Vector3RotateByQuaternion(SKELETON[i].at, turn[i]) - Vector3{0, lowest, 0};
        rows[i * 3] = {m.m0, m.m4, m.m8, move.x}; rows[i * 3 + 1] = {m.m1, m.m5, m.m9, move.y}; rows[i * 3 + 2] = {m.m2, m.m6, m.m10, move.z};
    }
    const auto axis = [&](Vector3 v) { return view.frame.toLocal(s.frame.toPlanet(v)); };
    shader.set("bones", rows, BONES * 3);
    shader.set("axes", axis({std::cos(s.yaw), 0, std::sin(s.yaw)}), axis({0, 1, 0}), axis({-std::sin(s.yaw), 0, std::cos(s.yaw)}));
    shader.set("offset", at);
    shader.set("sunlight", s.sunlight);
    shader.set("phase", s.phase);
    drawVertices(mesh);
}
void ScientistModel::draw(const std::vector<Scientist>& people, const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(shader, view);
    glDisable(GL_CULL_FACE);
    for (const Scientist& s : people) show(s, s.geologist ? geologist : field, view, false);
    glEnable(GL_CULL_FACE);
}
void ScientistModel::drawGlass(const std::vector<Scientist>& people, const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(shader, view);
    for (const Scientist& s : people) show(s, bubble, view, true);
}

// ------------------------------------------------------------------------------------------ What they do
void Expedition::settle(Scientist& s) {
    s.place = s.home = ground.on(s.home);
    s.frame = Ground::frame(s.place, northAt(s.place));
    s.goal = s.place;
    s.phase = float(made++ % 17) * 0.7f;
    s.geologist = s.geologist || made % 2 == 0;
    s.yaw = s.phase;
    s.sunlight = ground.sunlight(s.place + s.frame.y * 3);
    camps.push_back(s.place);
}
Scientist Expedition::someone(Vec3d near, double closest, double furthest) {
    std::uniform_real_distribution<double> part(0, 1);
    const LocalFrame f = LocalFrame::at(near, northAt(near));
    Scientist s;
    double least = 1e9;
    for (int i = 0; i < 400; ++i) {
        const double angle = part(random) * 2 * PI, far = closest + (furthest - closest) * part(random);
        const Vec3d up = f.y * std::cos(far / PLANET_RADIUS) + (f.x * std::sin(angle) + f.z * std::cos(angle)) * std::sin(far / PLANET_RADIUS);
        const TerrainSystem& t = ground.terrain;
        const double h = t.roughHeightAt(up), bend = std::fabs(t.roughHeightAt(up + f.x * 0.001) - h) + std::fabs(t.roughHeightAt(up + f.z * 0.001) - h);
        // On dry, gentle ground by daylight, or as near to that as possible.
        const double cost = std::max(bend - 25, 0.0) + (h < 8 ? 2000 - h : 0) + std::max(h - 900, 0.0) * 0.1 + (t.cities().near(up, 500) ? 1500 : 0) + (dot(up, SUN_DIRECTION) < 0.1 ? 300 : 0);
        if (cost >= least) continue;
        least = cost;
        s.home = up * PLANET_RADIUS;
        if (cost <= 0) break;
    }
    settle(s);
    return s;
}
Scientist Expedition::onTheMoon(size_t colony) { // A little way from the gate of a colony.
    std::uniform_real_distribution<double> part(0, 1);
    const std::vector<Colony>& all = ground.moon.colonies;
    const Colony& c = all[colony % all.size()];
    Scientist s;
    s.geologist = true;
    double least = 1e9;
    for (int i = 0; i < 80; ++i) {
        const double angle = part(random) * 2 * PI, far = 700 + 900 * part(random);
        const Vec3d p = ground.on(c.place + c.frame.x * (std::sin(angle) * far) + c.frame.z * (std::cos(angle) * far));
        const double cost = ground.slope(p, 40);
        if (cost < least) { least = cost; s.home = p; }
    }
    settle(s);
    return s;
}
void Expedition::place(Vec3d start, Vec3d heading) {
    waiting.clear();
    saved = 0;
    const Vec3d up = normalize(start);
    waiting.push_back(someone(normalize(up + heading * (4500 / PLANET_RADIUS)), 0, 2800));
    for (int i = 0; i < 2; ++i) waiting.push_back(someone(up, 8000, 20000));
    for (int i = 0; i < 5; ++i) waiting.push_back(someone(up, 20000, 110000));
    for (size_t i = 0; i < std::min<size_t>(ground.moon.colonies.size(), 4); ++i) waiting.push_back(onTheMoon(i));
}
const Scientist* Expedition::nearest(Vec3d ship) const {
    const Scientist* best = nullptr;
    for (const Scientist& s : waiting) if (nearMoon(s.place) == nearMoon(ship) && (!best || length(s.place - ship) < length(best->place - ship))) best = &s;
    return best;
}

void Expedition::walk(Scientist& s, Vec3d to, float speed, float dt) {
    const Vector3 way = s.frame.toLocal(to - s.place);
    const float turn = std::remainder(std::atan2(-way.x, way.z) - s.yaw, 2 * PI);
    s.yaw += std::clamp(turn * 6, -5.0f, 5.0f) * dt;
    s.speed += (speed * std::max(1 - std::fabs(turn) * 0.8f, 0.15f) - s.speed) * (1 - std::exp(-5 * dt));
    s.place = s.place + s.frame.toPlanet({-std::sin(s.yaw) * s.speed * dt, 0, std::cos(s.yaw) * s.speed * dt});
    s.stride = std::fmod(s.stride + s.speed * dt * 2 * PI / (speed > 3 ? 2.5f : 1.45f), 2 * PI);
}

int Expedition::update(Vec3d ship, float shipSpeed, const Ramp& ramp, const std::vector<Vec3d>& dangers, float dt) {
    using Act = Scientist::Act;
    std::uniform_real_distribution<float> part(0, 1);
    int aboard = 0;
    for (Scientist& s : waiting) {
        const double away = length(s.place - ship);
        if (away > AWAKE) continue;
        const auto face = [&](Vec3d to) {
            const Vector3 way = s.frame.toLocal(to - s.place);
            s.yaw += std::clamp(std::remainder(std::atan2(-way.x, way.z) - s.yaw, 2 * PI) * 4, -4.0f, 4.0f) * dt;
        };
        double danger = 1e9;
        for (const Vec3d& d : dangers) danger = std::min(danger, length(d - s.place));
        s.left -= dt;
        const Act before = s.act;
        const double toFoot = ramp.down ? length(ramp.foot - s.place) : 1e9;
        if (s.climbed > 0 && ramp.down) { // Up the ramp.
            s.act = Act::Climb;
            s.speed = CLIMB_SPEED;
            s.climbed += CLIMB_SPEED * dt / float(std::max(length(ramp.top - ramp.foot), 1.0));
            s.stride = std::fmod(s.stride + CLIMB_SPEED * dt * 2 * PI / 1.3f, 2 * PI);
            s.place = ramp.foot + (ramp.top - ramp.foot) * double(std::min(s.climbed, 1.0f));
            face(ramp.top);
            if (s.climbed >= 1) {
                ++saved; ++aboard;
                s = nearMoon(ship) ? onTheMoon(size_t(random())) : someone(ship, 6000, 30000);
                continue;
            }
        } else {
            s.climbed = 0;
            if (toFoot < RUN_RANGE) { // The ship has landed: run for it.
                s.act = Act::Run;
                if (toFoot < 1.2) s.climbed = 0.001f;
                // First around to the back, where the ramp is.
                const Vec3d behind = normalize(ramp.foot - ramp.top), side = s.place - ramp.foot;
                const bool straight = dot(side, behind) > -2 || toFoot < 2;
                const Vec3d across = cross(upFrom(ship), behind);
                walk(s, straight ? ramp.foot : ramp.foot + behind * 4 + across * (dot(side, across) > 0 ? 15.0 : -15.0), toFoot < 4 ? 2.5f : RUN_SPEED, dt);
            } else if (danger < SCARED_RANGE || (away < 90 && shipSpeed > 150)) {
                s.act = Act::Crouch;
                s.left = 2.5f;
            } else if (s.act == Act::Crouch && s.left > 0) { // Better wait a little longer.
            } else if (away < SIGNAL_RANGE) {
                s.act = Act::Wave;
                face(ship);
            } else if (s.act != Act::Walk && s.act != Act::Look) {
                s.act = Act::Look;
                s.left = 2;
            } else if (s.left < 0) {
                s.act = s.act == Act::Walk ? Act::Look : Act::Walk;
                s.left = s.act == Act::Walk ? 25 : 3 + 6 * part(random);
                const float angle = part(random) * 2 * PI, far = float(ROAM) * std::sqrt(part(random));
                const Vec3d goal = s.home + s.frame.x * double(std::sin(angle) * far) + s.frame.z * double(std::cos(angle) * far);
                if (ground.dry(goal) && ground.slope(goal, 4) < 0.6) s.goal = goal; else s.act = Act::Look;
            }
            if (s.act == Act::Walk) {
                if (length(ground.on(s.goal) - s.place) < 1.5) s.left = -1;
                else walk(s, s.goal, WALK_SPEED, dt);
            }
            s.place = ground.on(s.place);
        }
        s.frame.moveTo(upFrom(s.place));
        if (s.act != before && s.act != Act::Walk && s.act != Act::Run && s.act != Act::Climb) s.speed = 0;
        s.sunlight += (ground.sunlight(s.place + s.frame.y * 3) - s.sunlight) * (1 - std::exp(-4 * dt));
        Quaternion wanted[BONES];
        bend(s, float(std::fmod(GetTime(), 3600.0)), wanted);
        const float follow = s.posed ? 1 - std::exp(-13 * dt) : 1;
        for (int i = 0; i < BONES; ++i) s.turns[i] = s.posed ? QuaternionSlerp(s.turns[i], wanted[i], follow) : wanted[i];
        s.posed = true;
    }
    return aboard;
}

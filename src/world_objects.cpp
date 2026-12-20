#include "world_objects.h"
#include "props.h"
#include "sky_shaders.h"

namespace {
constexpr double FILL_RANGE = 2000, KEEP_RANGE = 2900;
constexpr double FILL_TIME = 0.0012; // Seconds per frame for putting things on new ground.
constexpr size_t MOST_ITEMS = 420, MOST_PUFFS = 160, MOST_WITH_FIRE = 520;
constexpr float SIGHT = 3200; // Things further away than this are too small to draw, except tall ones.

const char* const SOLID_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat3 axes;
uniform vec3 offset;
uniform float size;
out vec3 local, worldPos, normal;
out vec4 look;
void main() {
    local = vertexPosition * size;
    worldPos = offset + axes * local;
    normal = axes * vertexNormal;
    look = vertexColor;
    gl_Position = project(worldPos);
}
)";
const char* const SOLID_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 local, worldPos, normal;
in vec4 look;
uniform sampler2D rockMap;
uniform vec3 offset;
uniform float sunlight;
uniform float size;
uniform float shown;   // Fades in from 0 to 1.
uniform float blink;
out vec4 finalColor;
void main() {
    if (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) >= shown) discard;
    vec3 n = normalize(normal), up = upAt(offset), color = pow(look.rgb, vec3(2.0));
    lightAt(radiusAt(offset), dot(up, sunDir)); underClouds(offset);
    if (look.a > 0.4 && look.a < 0.6) { // Rock, with the ground's own texture from three sides.
        vec3 w = pow(abs(n), vec3(4.0)); w /= w.x + w.y + w.z;
        vec4 x = texture(rockMap, local.zy / 9.0), y = texture(rockMap, local.xz / 9.0), z = texture(rockMap, local.xy / 9.0);
        vec4 fx = texture(rockMap, local.zy / 41.0 + 0.3), fy = texture(rockMap, local.xz / 41.0 + 0.3), fz = texture(rockMap, local.xy / 41.0 + 0.3);
        float grain = (x.b * w.x + y.b * w.y + z.b * w.z) * 0.55 + (fx.b * w.x + fy.b * w.y + fz.b * w.z) * 0.45, tint = fx.a * w.x + fy.a * w.y + fz.a * w.z;
        n = normalize(n + w.x * vec3(0.0, x.yx * 2.0 - 1.0) * 0.6 + w.y * vec3(y.x * 2.0 - 1.0, 0.0, y.y * 2.0 - 1.0) * 0.6 + w.z * vec3(z.xy * 2.0 - 1.0, 0.0) * 0.6);
        color = mix(vec3(0.12, 0.115, 0.11), vec3(0.40, 0.36, 0.31), smoothstep(0.28, 0.72, grain)) * (0.7 + 0.6 * tint);
    } else {
        float dirt = texture(rockMap, local.xy / 5.0 + local.z * 0.13).b;
        color *= 0.65 + 0.6 * dirt;
        if (size > 30.0 && radiusAt(worldPos) < PLANET) { // Wrecks and ruins are overgrown.
            vec4 moss = texture(rockMap, local.xz / 23.0 + local.y * 0.07);
            vec3 crust = moss.a < 0.45 ? vec3(0.10, 0.13, 0.045) : moss.a < 0.55 ? vec3(0.30, 0.13, 0.06) : vec3(0.26, 0.20, 0.10);
            color = mix(color, crust * (0.4 + 1.2 * moss.b), smoothstep(0.42, 0.60, moss.b + 0.22 * dot(n, up)) * 0.85);
        }
    }
    vec3 level = vec3(n.x, dot(n, up), n.z);
    vec3 light = color * lightOn(level, sunDir, max(dot(n, sunDir), 0.0) * sunlight, 0.55 + 0.45 * level.y);
    light += color * lampOn(worldPos, n, lampAt - worldPos);
    if (look.a > 0.8) light = look.rgb * look.rgb * mix(0.25, 2.6, blink);
    finalColor = finish(light, worldPos);
}
)";

// A flat card that faces the viewer: dust, sparks, fire, and the beam of light over somebody who waits.
const char* const GLOW_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
uniform vec3 offset, sideways, upwards;
out vec3 worldPos;
out vec2 at;
void main() { at = vertexPosition.xy; worldPos = offset + sideways * at.x + upwards * at.y; gl_Position = project(worldPos); }
)";
const char* const GLOW_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
in vec2 at;
uniform vec4 color;
uniform int kind;     // 0 dust, 1 spark, 2 beam, 3 fire, 4 the ring of an explosion.
uniform vec3 offset;
out vec4 finalColor;
void main() {
    if (kind == 2) {
        float beam = exp(-at.x * at.x * 9.0) * smoothstep(1.0, 0.1, at.y) * (0.75 + 0.25 * sin(time * 4.0 - at.y * 40.0));
        finalColor = finishGlow(color.rgb * beam * color.a, worldPos);
        return;
    }
    float d = dot(at, at); if (d > 1.0) discard;
    if (kind == 4) { finalColor = finishGlow(color.rgb * (exp(-pow((sqrt(d) - 0.82) * 14.0, 2.0)) + 0.12 * d) * color.a * smoothstep(1.0, 0.9, d), worldPos); return; }
    if (kind == 3) { // Hot in the middle and early on, then red, and torn by the wind. color.r is its seed.
        vec2 p = at * 0.22 + vec2(color.r * 7.0, color.r * 3.0 - color.a * 0.25);
        float n = texture(cloudNoise, vec3(p, color.r)).g * 0.65 + texture(cloudNoise, vec3(p * 2.7, color.r + color.a)).g * 0.35;
        float heat = clamp((1.0 - sqrt(d)) * 1.5 + (n - 0.5) * 2.2 - (1.0 - color.a) * 0.9, 0.0, 1.0), fade = smoothstep(0.0, 0.35, color.a);
        vec3 fire = mix(vec3(0.5, 0.03, 0.0), mix(vec3(3.4, 0.8, 0.06), vec3(7.0, 4.6, 2.2), smoothstep(0.55, 1.0, heat)), smoothstep(0.1, 0.6, heat));
        float cover = heat * fade * 0.85; // It hides a little of what is behind it.
        finalColor = finishGlow(fire * heat * fade, worldPos); finalColor.a = max(finalColor.a, cover * 0.7);
        return;
    }
    if (kind == 1) { finalColor = finishGlow(color.rgb * 3.0 * exp(-d * 4.0) * color.a, worldPos); return; }
    lightAt(radiusAt(offset), dot(upAt(offset), sunDir)); underClouds(offset);
    float soft = (1.0 - d) * (1.0 - d) * (0.35 + 0.65 * texture(cloudNoise, vec3(at * 0.10, color.a + offset.x * 0.001)).g) * color.a;
    finalColor = vec4(finish(color.rgb * (sunTint * 0.5 + skyTint), worldPos).rgb * soft, soft);
}
)";

Color paint(float r, float g, float b) { return {static_cast<unsigned char>(r * 255), static_cast<unsigned char>(g * 255), static_cast<unsigned char>(b * 255), 255}; }
} // namespace

WorldObjects::WorldObjects(const TerrainSystem& t, uint32_t worldSeed)
    : terrain(t), random(worldSeed + 77), seed(worldSeed), solid(SOLID_VERTEX_SHADER, SOLID_FRAGMENT_SHADER, "things"), glow(GLOW_VERTEX_SHADER, GLOW_FRAGMENT_SHADER, "dust and beacons") {
    for (int i = 0; i < 4; ++i) rocks[i] = Props::rock(i);
    for (int i = 0; i < 3; ++i) spires[i] = Props::spire(i);
    for (int i = 0; i < Props::RELICS; ++i) { wrecks[i] = Props::wreck(i).upload(); ruins[i] = Props::ruin(i).upload(); arches[i] = Props::arch(i).upload(); }
    crate = Props::crate(); barrel = Props::barrel(); mast = Props::mast();
    SolidBuilder b;
    b.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, WHITE);
    card = b.upload();
}

WorldObjects::~WorldObjects() {
    for (const Mesh& m : rocks) UnloadMesh(m);
    for (const Mesh& m : spires) UnloadMesh(m);
    for (int i = 0; i < Props::RELICS; ++i) for (const Mesh& m : {wrecks[i], ruins[i], arches[i]}) UnloadMesh(m);
    for (const Mesh& m : {crate, barrel, mast, card}) UnloadMesh(m);
}

void WorldObjects::addItem(PhysicsWorld& physics, Thing thing, uint64_t tile, Vec3d up, double above, float size, int variant, float turn) {
    if (items.size() >= MOST_ITEMS) return;
    const LocalFrame f = LocalFrame::at(up, northAt(up));
    const Matrix m{float(f.x.x), float(f.y.x), float(f.z.x), 0, float(f.x.y), float(f.y.y), float(f.z.y), 0, float(f.x.z), float(f.y.z), float(f.z.z), 0, 0, 0, 0, 1};
    const Vec3d place = up * (PLANET_RADIUS + terrain.floorAt(up) + above);
    const int body = physics.add(thing, {place, QuaternionMultiply(QuaternionFromMatrix(m), QuaternionFromAxisAngle({0, 1, 0}, turn))}, size, variant);
    if (body) items.push_back({body, thing, size, variant, tile, terrain.sunlightAt(place + up * double(size)), 0});
}

// What stands on a tile follows from its place, so it is the same on every visit.
void WorldObjects::fill(PhysicsWorld& physics, const Tile& tile) {
    const uint64_t id = tile.key.packed();
    filled[id] = 1;
    if (terrain.cities().near(directionOf({tile.key.face, tile.key.u(), tile.key.v()}), FINEST_TILE * 0.6)) return; // People keep their cities tidy.
    std::mt19937 luck(uint32_t(id ^ id >> 24) * 2654435761u + seed);
    const auto chance = [&] { return float(luck() >> 8) / 16777216.0f; };
    struct Spot { Vec3d up; float height, slope; };
    const auto spot = [&](double u, double v) {
        const double gap = 8;
        const float h = tile.heights->heightAt(u, v), x = tile.heights->heightAt(u + gap, v) - h, y = tile.heights->heightAt(u, v + gap) - h;
        return Spot{directionOf({tile.key.face, u, v}), h, std::sqrt(x * x + y * y) / float(gap)};
    };
    const auto anywhere = [&] { const double u = tile.key.u() + (chance() - 0.5) * FINEST_TILE * 0.96; return spot(u, tile.key.v() + (chance() - 0.5) * FINEST_TILE * 0.96); };
    const float kind = chance(), tall = chance();
    for (int i = 0; i < (kind < 0.35f ? 16 : 7); ++i) { // Boulders lie on slopes, and roll down them.
        const Spot s = anywhere();
        const float size = 1.6f + 5.5f * std::pow(chance(), 2.5f), turn = chance() * 6;
        if ((s.height > 4 || s.height < -12) && s.slope > 0.22f && s.slope < 0.9f) addItem(physics, Thing::Boulder, id, s.up, size * 1.15, size, int(luck() % Props::ROCKS), turn);
    }
    if (tall < 0.16f) for (int i = 0; i < 5; ++i) { // A group of rock spires.
        const Spot s = anywhere();
        const float size = 32 + 48 * chance();
        if (s.height > 3 && s.slope < 0.35f) addItem(physics, Thing::Spire, id, s.up, size * 0.86, size, int(luck() % Props::SPIRES), chance() * 6);
    } else if (tall < 0.26f) {
        const Spot s = anywhere();
        if (s.height > 3 && s.slope < 0.2f) addItem(physics, Thing::Mast, id, s.up, 58, 60, 0, chance() * 6);
    }
    const Spot here = spot(tile.key.u(), tile.key.v());
    if (here.height < -30) { // The sea floor.
        const float what = chance();
        const auto flat = [&](float room) { // A place that is level and deep enough.
            Spot best{}; float least = 9;
            for (int i = 0; i < 14; ++i) { const Spot s = anywhere(); if (s.height < -room && s.slope < least) { least = s.slope; best = s; } }
            best.slope = least;
            return best;
        };
        if (what < 0.17f) {
            const Spot s = flat(45);
            const float size = 48 + 14 * chance(), turn = chance() * 6;
            if (s.slope < 0.30f) {
                addItem(physics, Thing::Wreck, id, s.up, -size * 0.015, size, int(luck() % Props::RELICS), turn);
                for (int i = 0; i < 10; ++i) { // Its cargo lies around it.
                    const FacePoint at = onFace(tile.key.face, s.up);
                    const Spot c = spot(at.u + (chance() - 0.5) * 110, at.v + (chance() - 0.5) * 110);
                    const bool box = chance() < 0.6f;
                    addItem(physics, box ? Thing::Crate : Thing::Barrel, id, c.up, 2.4 + (i > 6 ? 14 : 0), box ? 1.3f + chance() : 1.4f, 1, chance() * 6);
                }
            }
        } else if (what < 0.29f) {
            const Spot s = flat(40);
            if (s.slope < 0.22f) addItem(physics, Thing::Ruin, id, s.up, 0.4, 40 + 18 * chance(), int(luck() % Props::RELICS), chance() * 6);
        } else if (what < 0.60f) for (int i = 0; i < 1 + int(chance() * 2.5f); ++i) {
            const Spot s = flat(90);
            const float size = 40 + 36 * chance();
            if (s.height < -size * 1.35f && s.slope < 0.8f) addItem(physics, Thing::Arch, id, s.up, 0, size, int(luck() % Props::RELICS), chance() * 6);
        }
    }
    if (kind > 0.80f) { // Somebody's lost cargo.
        const double u = tile.key.u() + (chance() - 0.5) * 800, v = tile.key.v() + (chance() - 0.5) * 800;
        const Spot middle = spot(u, v);
        if (middle.height > 3 && middle.slope < 0.2f) for (int i = 0; i < 14; ++i) {
            const Spot s = spot(u + (chance() - 0.5) * 70, v + (chance() - 0.5) * 70);
            const bool box = chance() < 0.5f;
            const float size = box ? 1.3f + chance() : 1.4f;
            addItem(physics, box ? Thing::Crate : Thing::Barrel, id, s.up, size * 1.2 + (i > 9 ? 5 : 0), size, 0, chance() * 6);
        }
    }
}

void WorldObjects::update(PhysicsWorld& physics, Vec3d ship, float shipSpeed, float dt) {
    // New things only where the ground is already solid, or they would fall through it.
    if (shipSpeed < 2500 && altitudeOf(ship) < HIGHEST_GROUND + FILL_RANGE) {
        std::vector<std::pair<double, const Tile*>> bare;
        for (const Tile* tile : terrain.finestNear(ship, FILL_RANGE)) {
            const Vec3d up = directionOf({tile->key.face, tile->key.u(), tile->key.v()});
            if (tile->heights && !filled.contains(tile->key.packed()) && physics.groundReady(up)) bare.push_back({length(up * length(ship) - ship), tile});
        }
        std::sort(bare.begin(), bare.end());
        // The nearest first, and only a little per frame. The rest can wait for the next ones.
        const double began = GetTime();
        for (const auto& [away, tile] : bare) { fill(physics, *tile); if (GetTime() - began > FILL_TIME) break; }
    }
    const auto tooFar = [&](int body) { const Vec3d p = physics.pose(body, 1).place; return length(p - ship) > KEEP_RANGE || !physics.groundReady(p) || altitudeOf(p) < terrain.floorAt(p) - 60; };
    std::erase_if(items, [&](Item& item) {
        item.age += dt;
        if (!tooFar(item.body)) return false;
        physics.remove(item.body);
        return true;
    });
    // A tile may be filled again after the ship has been away.
    std::erase_if(filled, [&](const auto& entry) {
        const TileKey key{int(entry.first >> 40), int(entry.first >> 32 & 255), int(entry.first >> 16 & 65535), int(entry.first & 65535)};
        if (length(directionOf({key.face, key.u(), key.v()}) * length(ship) - ship) < KEEP_RANGE + FINEST_TILE) return false;
        std::erase_if(items, [&](const Item& item) { if (item.tile != entry.first) return false; physics.remove(item.body); return true; });
        return true;
    });

    for (Puff& p : puffs) {
        p.age += dt;
        p.place = p.place + toDouble(p.velocity) * dt;
        if (p.kind == SPARK) p.velocity = Vector3Subtract(p.velocity, Vector3Scale(toFloat(upFrom(p.place)), 30 * dt));
        else p.velocity = Vector3Add(Vector3Scale(p.velocity, std::exp(-1.6f * dt)), Vector3Scale(toFloat(upFrom(p.place)), p.rise * dt));
    }
    std::erase_if(puffs, [](const Puff& p) { return p.age >= p.life; });

}

void WorldObjects::burst(const Impact& hit, float strength) {
    const bool hard = hit.a != Thing::Ground && hit.b != Thing::Ground, deep = !hard && altitudeOf(hit.place) < -1, moon = nearMoon(hit.place);
    std::uniform_real_distribution<float> part(-1, 1);
    const Vector3 up = toFloat(upFrom(hit.place));
    const int dust = int(3 + 7 * strength), sparks = deep ? 0 : int((hard ? 10 : 5) * strength);
    for (int i = 0; i < dust + sparks && puffs.size() < MOST_PUFFS; ++i) {
        const bool spark = i >= dust;
        const Vector3 any{part(random), part(random), part(random)};
        const float push = spark ? 45.0f : 14.0f;
        const Vector3 v = Vector3Scale(Vector3Add(any, Vector3Scale(up, spark ? 0.9f : 0.6f)), push * (0.4f + strength));
        puffs.push_back({hit.place + toDouble(Vector3Scale(any, 4)), v, 0, spark ? 0.5f + 0.4f * std::fabs(any.x) : 1.2f + 1.2f * std::fabs(any.y), spark ? 0.35f : 5 + 9 * strength,
                         spark ? paint(1, 0.62f, 0.22f) : deep ? paint(0.42f, 0.40f, 0.34f) : moon ? paint(0.30f, 0.29f, 0.27f) : paint(0.45f, 0.38f, 0.30f), spark ? SPARK : DUST});
    }
}

void WorldObjects::trail(Vec3d place, Vector3 velocity) {
    if (puffs.size() >= MOST_PUFFS) return;
    const bool moon = nearMoon(place);
    puffs.push_back({place, velocity, 0, 1.8f, 4, moon ? paint(0.30f, 0.29f, 0.27f) : paint(0.42f, 0.36f, 0.27f), DUST});
}

void WorldObjects::explode(Vec3d place, Vector3 velocity, float size) {
    std::uniform_real_distribution<float> part(-1, 1);
    const Vector3 up = toFloat(upFrom(place));
    const bool air = !nearMoon(place) && altitudeOf(place) < 30000;
    const auto any = [&] { return Vector3{part(random), part(random), part(random)}; };
    const auto add = [&](float far, float push, float life, float big, Color color, PuffKind kind, float rise) {
        const Vector3 a = any();
        if (puffs.size() < MOST_WITH_FIRE) puffs.push_back({place + toDouble(Vector3Scale(a, far * size)), Vector3Add(Vector3Scale(velocity, 0.7f), Vector3Scale(Vector3Add(a, Vector3Scale(up, 0.25f)), push)), 0, life * (0.7f + 0.5f * std::fabs(a.y)), big * size, color, kind, rise});
    };
    const auto seedling = [&] { return paint(std::fabs(part(random)), 0, 0); };
    if (air) for (int i = 0; i < 26; ++i) add(9, 26, 5.5f, 15, paint(0.028f, 0.026f, 0.025f), DUST, 7);
    for (int i = 0; i < 22; ++i) add(5, 34, 1.5f, 13, seedling(), FIRE, 6);
    for (int i = 0; i < 12; ++i) add(12, 70, 0.9f, 8, seedling(), FIRE, 0);
    for (int i = 0; i < 70; ++i) add(4, 120, 1.5f, 0.55f, paint(1, 0.60f, 0.20f), SPARK, 0);
    puffs.push_back({place, velocity, 0, 0.9f, 85 * size, paint(1, 0.55f, 0.25f), RING});
    puffs.push_back({place, velocity, 0, 0.35f, 60 * size, paint(1, 0.85f, 0.6f), SPARK});
}

void WorldObjects::burn(Vec3d place, Vector3 velocity, float strength, bool smoke) {
    std::uniform_real_distribution<float> part(0, 1);
    const Vector3 slow = Vector3Scale(velocity, 0.15f), off{part(random) - 0.5f, part(random) - 0.5f, part(random) - 0.5f};
    const Vec3d at = place + toDouble(off) * (3.0 * strength);
    if (puffs.size() < MOST_WITH_FIRE) puffs.push_back({at, slow, 0, (smoke ? 0.4f : 0.25f) + 0.4f * part(random), 0.9f + 2.4f * strength, paint(part(random), 0, 0), FIRE, 9});
    if (smoke && part(random) < 0.6f && puffs.size() < MOST_WITH_FIRE) puffs.push_back({at, Vector3Add(slow, Vector3Scale(off, 3)), 0, 3.5f + 2.5f * part(random), 2.5f + 6 * strength, paint(0.030f, 0.028f, 0.026f), DUST, 8});
}

void WorldObjects::blow(Vec3d ground, Vec3d along, float strength) {
    std::uniform_real_distribution<float> part(-1, 1);
    const Vec3d up = upFrom(ground), side = cross(up, along);
    const Color color = nearMoon(ground) ? paint(0.30f, 0.29f, 0.27f) : paint(0.40f, 0.35f, 0.26f);
    if (puffs.size() >= MOST_PUFFS * 2 / 3) return;
    const float turn = part(random) * PI;
    const Vec3d out = along * double(std::cos(turn)) + side * double(std::sin(turn));
    puffs.push_back({ground + out * (4 + 6.0 * std::fabs(part(random))) + up, toFloat(out * (10 + 26.0 * strength) + along * (14.0 * strength) + up * (3 + 4.0 * std::fabs(part(random)))), 0, 0.9f + 0.8f * std::fabs(part(random)), 4 + 8 * strength,
                     color, DUST});
}

void WorldObjects::draw(const PhysicsWorld& physics, const SceneView& view, const AtmosphereRenderer& air, unsigned rockTexture, double between) {
    air.apply(solid, view);
    solid.texture("rockMap", 0, rockTexture);
    const bool under = view.underSea();
    const auto show = [&](const Mesh& mesh, const Pose& pose, float size, float sunlight, float shown) {
        const Vector3 at = view.relative(pose.place);
        const double high = altitudeOf(pose.place) + size;
        if (under ? Vector3Length(at) > 1500 : high < -70) return; // Lost in the blue.
        if (Vector3Length(at) > SIGHT * std::max(size / 8, 1.0f) || !view.sees(at, size * 1.6f)) return;
        const auto axis = [&](Vector3 v) { return view.frame.toLocal(toDouble(Vector3RotateByQuaternion(v, pose.turn))); };
        solid.set("axes", axis({1, 0, 0}), axis({0, 1, 0}), axis({0, 0, 1}));
        solid.set("offset", at);
        solid.set("size", size);
        solid.set("sunlight", sunlight);
        solid.set("shown", shown);
        drawVertices(mesh);
    };
    glDisable(GL_CULL_FACE);
    const float beat = std::fmod(view.time, 1.6f) < 0.5f ? 1.0f : 0.0f;
    solid.set("blink", beat);
    for (const Item& item : items) {
        const Mesh& mesh = item.thing == Thing::Boulder ? rocks[item.variant] : item.thing == Thing::Spire ? spires[item.variant] : item.thing == Thing::Crate ? crate : item.thing == Thing::Barrel ? barrel
                         : item.thing == Thing::Wreck ? wrecks[item.variant] : item.thing == Thing::Ruin ? ruins[item.variant] : item.thing == Thing::Arch ? arches[item.variant] : mast;
        show(mesh, physics.pose(item.body, between), item.size, item.sunlight, std::min(item.age / 0.8f, 1.0f));
    }
    glEnable(GL_CULL_FACE);
}

void WorldObjects::drawGlow(const std::vector<Vec3d>& beacons, const SceneView& view, const AtmosphereRenderer& air) {
    air.apply(glow, view);
    for (const Vec3d& place : beacons) { // A beam of light that can be seen from far away.
        const Vec3d up = upFrom(place);
        const Vector3 at = view.relative(place);
        const float away = Vector3Length(at), tall = 700.0f;
        if (away > 45000) continue;
        const Vector3 rise = view.frame.toLocal(up), side = Vector3Normalize(Vector3CrossProduct(rise, at));
        glow.set("kind", 2);
        const Vector4 color{0.15f, 0.95f, 1.0f, std::clamp(away / 150, 0.15f, 1.0f) * std::clamp(2 - away / 22000, 0.0f, 1.0f)};
        glow.set("color", &color, 1);
        glow.set("offset", at);
        glow.set("sideways", Vector3Scale(side, std::max(1.6f, away * 0.0035f)));
        glow.set("upwards", Vector3Scale(rise, tall));
        drawVertices(card);
    }
    const Vector3 right = view.right, up = view.up;
    for (const bool fire : {false, true}) for (const Puff& p : puffs) { // Smoke does not hide the fire that it comes from.
        if ((p.kind == FIRE || p.kind == SPARK) != fire) continue;
        const float part = p.age / p.life, size = p.kind == SPARK ? p.size : p.kind == RING ? p.size * (0.05f + std::sqrt(part)) : p.size * (0.4f + 1.4f * std::sqrt(part));
        const Vector3 at = view.relative(p.place);
        if (!view.sees(at, size)) continue;
        glow.set("kind", int(p.kind));
        const Vector4 color{float(p.color.r) / 255, float(p.color.g) / 255, float(p.color.b) / 255, (1 - part) * (p.kind == DUST ? 0.8f : 1.0f)};
        glow.set("color", &color, 1);
        glow.set("offset", at);
        glow.set("sideways", Vector3Scale(right, size));
        glow.set("upwards", Vector3Scale(up, size));
        drawVertices(card);
    }
}

std::vector<Vector4> WorldObjects::shadows(const PhysicsWorld& physics, const SceneView& view, double between) const {
    std::vector<Vector4> blobs;
    const auto add = [&](const Vector3 at, float radius) { if (Vector3Length(at) < 1100) blobs.push_back({at.x, at.y, at.z, radius}); };
    for (const Item& item : items) {
        const Pose pose = physics.pose(item.body, between);
        if (item.thing == Thing::Mast || item.thing == Thing::Wreck || item.thing == Thing::Ruin || item.thing == Thing::Arch) continue;
        if (item.thing == Thing::Spire) { // Several balls, thinner towards the top.
            const Vec3d up = normalize(pose.place);
            for (int i = 0; i < 3; ++i) add(view.relative(pose.place + up * (item.size * (-0.55 + 0.5 * i))), item.size * (0.25f - 0.06f * float(i)));
        } else add(view.relative(pose.place), item.size * 0.9f);
    }
    std::sort(blobs.begin(), blobs.end(), [](const Vector4& a, const Vector4& b) { return (a.x * a.x + a.y * a.y + a.z * a.z) / (a.w * a.w) < (b.x * b.x + b.y * b.y + b.z * b.z) / (b.w * b.w); });
    return blobs;
}

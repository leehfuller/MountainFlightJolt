#include "ground_forces.h"
#include "parallel.h"

namespace {
struct Kind {
    const char* name;
    float size, radius, speed, turnRate, aimRate;
    Vector3 ring, trunnion, muzzle[2]; // In the hull, the turret and the weapon.
    double range, near;                // From how far it shoots, and how close it wants to come.
    float damage, boltSpeed, boltSize, chargeTime, reload, low, high;
};
const Kind KINDS[] = {
    {"SENTINEL", 0.42f, 10, 0, 0, 0.8f, {0, 10.6f, 0}, {0, 9.0f, 4}, {{0, 0, 31}, {}}, 3000, 0, 0.12f, 950, 1.0f, 2.2f, 5.5f, -0.20f, 1.35f},
    {"STALKER", 0.36f, 7, 19, 0.75f, 1.4f, {0, 8.2f, -2}, {0, 2.6f, 8}, {{0, 0, 33}, {}}, 2200, 260, 0.11f, 1100, 0.7f, 1.6f, 4.5f, -0.18f, 1.10f},
    {"BEHEMOTH", 0.48f, 12, 7.5f, 0.22f, 0.45f, {0, 14.0f, -2}, {0, 3.4f, 8}, {{7.2f, 0, 31}, {-7.2f, 0, 31}}, 3200, 600, 0.12f, 800, 1.3f, 2.8f, 8, -0.16f, 0.95f},
};
const Kind& kindOf(const GroundUnit& u) { return KINDS[u.kind]; }
constexpr double AWAKE = 6500, SOLID = 2000;
constexpr size_t MOST = 46;
} // namespace

// ------------------------------------------------------------------------------------------ Where its parts are
GroundUnit::Axes GroundUnit::hull() const {
    const Vector3 y = Vector3Normalize(lean), ahead{-std::sin(yaw), 0, std::cos(yaw)};
    const Vector3 z = Vector3Normalize(Vector3Subtract(ahead, Vector3Scale(y, Vector3DotProduct(ahead, y)))), x = Vector3CrossProduct(y, z);
    return {place, frame.toPlanet(x), frame.toPlanet(y), frame.toPlanet(z)};
}
GroundUnit::Axes GroundUnit::turret() const {
    const Axes h = hull();
    const double c = std::cos(aim), s = std::sin(aim);
    return {on(h, kindOf(*this).ring), h.x * c + h.z * s, h.y, h.z * c - h.x * s};
}
GroundUnit::Axes GroundUnit::weapon() const {
    const Axes t = turret();
    const double c = std::cos(lift), s = std::sin(lift);
    const Vec3d y = t.y * c - t.z * s, z = t.z * c + t.y * s;
    return {on(t, kindOf(*this).trunnion) - z * double(kick * 2.4f * size()), t.x, y, z};
}
Vec3d GroundUnit::on(const Axes& a, Vector3 p) const { return a.at + (a.x * p.x + a.y * p.y + a.z * p.z) * double(size()); }
Vec3d GroundUnit::muzzle(int barrel) const { return on(weapon(), kindOf(*this).muzzle[barrel]); }
float GroundUnit::size() const { return kindOf(*this).size; }
float GroundUnit::radius() const { return kindOf(*this).radius; }
const char* GroundUnit::name() const { return kindOf(*this).name; }

// ------------------------------------------------------------------------------------------ Where they are
void GroundForces::add(GroundUnit::Kind kind, Vec3d near, double closest, double furthest) {
    std::uniform_real_distribution<double> part(0, 1);
    const LocalFrame f = Ground::frame(near, northAt(near));
    GroundUnit u;
    u.kind = kind;
    double least = 1e9;
    for (int i = 0; i < 60; ++i) {
        const double angle = part(random) * 2 * PI, far = closest + (furthest - closest) * part(random);
        const Vec3d p = ground.on(near + f.x * (std::sin(angle) * far) + f.z * (std::cos(angle) * far));
        double cost = ground.slope(p, 60);
        if (!nearMoon(p)) cost += (ground.terrain.roughFloorAt(p) < 4 || !ground.dry(p) ? 50 : 0) + (ground.terrain.cities().near(p, 60) ? 20 : 0);
        for (const GroundUnit& o : units) if (length(o.place - p) < 60) cost += 5;
        if (cost >= least) continue;
        least = cost;
        u.home = p;
        if (cost < 0.15) break;
    }
    if (least > 15) return; // Nothing but water or streets here.
    if (units.size() >= MOST) { // The one that is furthest away from here is needed no more.
        const auto far = [&](const GroundUnit& a) { return a.body ? 0 : length(a.place - near); };
        const auto last = std::max_element(units.begin(), units.end(), [&](const GroundUnit& a, const GroundUnit& b) { return far(a) < far(b); });
        if (last->body) return;
        units.erase(last);
    }
    u.place = u.goal = u.home;
    u.frame = Ground::frame(u.place, f.z);
    u.yaw = u.course = float(part(random)) * 2 * PI;
    u.phase = float(part(random)) * 6;
    u.wait = 2 + 5 * float(part(random));
    u.sunlight = ground.sunlight(u.place + u.frame.y * 8);
    units.push_back(u);
}
void GroundForces::guard(Vec3d camp, bool first) {
    const int luck = int(random() % 4);
    if (first) { add(GroundUnit::STALKER, camp, 900, 1300); return; }
    add(GroundUnit::SENTINEL, camp, 650, 1200);
    if (nearMoon(camp)) return;
    if (luck > 0) add(GroundUnit::STALKER, camp, 700, 1500);
    if (luck == 3) add(GroundUnit::BEHEMOTH, camp, 900, 1800);
}
void GroundForces::patrol(Vec3d start, Vec3d heading) {
    const Vec3d up = normalize(start), side = cross(up, heading);
    const auto at = [&](double ahead, double across) { return (up + (heading * ahead + side * across) * (1 / PLANET_RADIUS)) * PLANET_RADIUS; };
    add(GroundUnit::STALKER, at(5200, -2600), 0, 900);
    add(GroundUnit::BEHEMOTH, at(7800, 1900), 0, 1500);
    add(GroundUnit::SENTINEL, at(7800, 1900), 300, 1500);
    add(GroundUnit::STALKER, at(-5200, 3000), 0, 1500);
    add(GroundUnit::SENTINEL, at(1800, 8000), 0, 1500);
    add(GroundUnit::BEHEMOTH, at(12000, -6500), 0, 2000);
}

// ------------------------------------------------------------------------------------------ What they do
void GroundForces::drive(GroundUnit& u, const Prey& prey, double away, float dt) {
    const Kind& k = kindOf(u);
    if (k.speed > 0) {
        if ((u.thinking -= dt) < 0) { // Looks for a way around water, cliffs and towns a few times per second.
            u.thinking = 0.3f;
            std::uniform_real_distribution<double> part(-1, 1);
            if (length(ground.on(u.goal) - u.place) < 40) u.goal = u.home + (u.frame.x * part(random) + u.frame.z * part(random)) * 600;
            const Vec3d to = u.hunting ? prey.place - u.place : u.goal - u.place;
            Vector3 way = Vector3Normalize(u.frame.toLocal(to));
            if (u.hunting && away < k.near * 1.4) { // Circles around the ship instead of driving under it.
                const float s = std::sin(u.phase) > 0 ? 1.0f : -1.0f, in = float(away / k.near) - 1;
                way = {way.x * in + way.z * s, 0, way.z * in - way.x * s};
            }
            const float wish = std::atan2(-way.x, way.z);
            float best = 1e9f;
            for (const float off : {0.0f, 0.5f, -0.5f, 1.1f, -1.1f, 1.9f, -1.9f, 2.9f}) {
                const float yaw = u.yaw + std::remainder(wish + off - u.yaw, 2 * PI);
                const Vec3d ahead = u.frame.toPlanet({-std::sin(yaw), 0, std::cos(yaw)});
                float cost = std::fabs(off) * 0.6f + 0.1f * std::fabs(yaw - u.yaw);
                for (const double d : {12.0, 30.0, 60.0}) {
                    const Vec3d p = ground.on(u.place + ahead * d);
                    if (!ground.dry(p)) cost += 6;
                    cost += float(std::max(ground.slope(p, 12) - 0.35, 0.0)) * 6;
                    if (!nearMoon(p) && ground.terrain.cities().near(p, 30)) cost += 5;
                }
                for (const GroundUnit& o : units) if (&o != &u && length(o.place - (u.place + ahead * 25.0)) < o.radius() + k.radius + 4) cost += 4;
                if (cost < best) { best = cost; u.course = yaw; }
            }
        }
        const float off = std::remainder(u.course - u.yaw, 2 * PI), rate = std::clamp(off * 1.5f, -k.turnRate, k.turnRate);
        u.turn += (rate - u.turn) * (1 - std::exp(-3 * dt));
        u.yaw += u.turn * dt;
        const float pace = k.speed * (u.hunting ? 1.0f : 0.45f) * std::max(1 - std::fabs(off) * 0.9f, 0.0f);
        u.speed += (pace - u.speed) * (1 - std::exp(-1.2f * dt));
        u.place = u.place + u.frame.toPlanet({-std::sin(u.yaw) * u.speed * dt, 0, std::cos(u.yaw) * u.speed * dt});
        u.travel = std::fmod(u.travel + (u.speed + std::fabs(u.turn) * 5) * dt / k.size, 3600.0f);
        if (u.speed > 4 && away < 2500 && dust.size() < 12 && std::uniform_real_distribution<float>(0, 1)(random) < dt * u.speed * 0.5f) {
            const float s = random() % 2 ? 1.0f : -1.0f;
            const bool wide = u.kind == GroundUnit::BEHEMOTH;
            dust.push_back({u.on(u.hull(), {s * (wide ? 16.0f : 10.0f), 1, wide ? -23.0f : -15.0f}), toFloat(u.frame.toPlanet({std::sin(u.yaw) * u.speed * 0.3f, 2.5f, -std::cos(u.yaw) * u.speed * 0.3f}))});
        }
    }
    u.place = ground.on(u.place);
    u.frame.moveTo(upFrom(u.place));
    const Vector3 slope = u.frame.toLocal(ground.normal(u.place, u.kind == GroundUnit::STALKER ? 9 : 14));
    u.lean = Vector3Normalize(Vector3Lerp(u.lean, slope, 1 - std::exp(-5 * dt)));
}

void GroundForces::shoot(GroundUnit& u, PlasmaFire& fire, const Prey& prey, double away, float dt) {
    const Kind& k = kindOf(u);
    u.flash *= std::exp(-5 * dt);
    u.kick *= std::exp(-4 * dt);
    // The turret follows the ship, or looks around.
    float yaw = 0.8f * std::sin(float(std::fmod(GetTime(), 3600.0)) * 0.25f + u.phase), lift = 0.12f, off = 9;
    if (u.hunting) {
        const GroundUnit::Axes h = u.hull();
        const Vec3d to = prey.place + prey.velocity * (away / k.boltSpeed) - u.on(u.turret(), k.trunnion);
        const double x = dot(to, h.x), y = dot(to, h.y), z = dot(to, h.z);
        const float high = float(std::atan2(y, std::hypot(x, z)));
        yaw = float(std::atan2(-x, z));
        lift = std::clamp(high, k.low, k.high);
        off = std::fabs(std::remainder(yaw - u.aim, 2 * PI)) + std::fabs(high - u.lift);
    }
    u.aim = std::remainder(u.aim + std::clamp(std::remainder(yaw - u.aim, 2 * PI), -k.aimRate * dt, k.aimRate * dt), 2 * PI);
    u.lift += std::clamp(lift - u.lift, -0.6f * dt, 0.6f * dt);
    u.wait -= dt;
    if (u.charge <= 0) {
        if (!u.hunting || u.wait > 0 || off > 0.35f || away > k.range || !fire.mayCharge() || !ground.sees(u.muzzle(0), prey.place)) return;
        fire.charged();
    } else if (!u.hunting) { u.charge = std::max(u.charge - dt, 0.0f); return; }
    u.charge += dt / k.chargeTime;
    if (u.charge < 1) return;
    u.charge = 0;
    u.wait = k.reload * (0.8f + 0.6f * fire.part());
    if (off > 0.5f) return; // It got away.
    for (int i = 0; i < u.barrels(); ++i) fire.fire(u.muzzle(i), fire.aim(u.muzzle(i), prey, k.boltSpeed), k.boltSpeed, k.damage, k.boltSize);
    u.flash = u.kick = 1;
}

void GroundForces::step(PhysicsWorld& physics, PlasmaFire& fire, const Prey& prey, float dt) {
    for (GroundUnit& u : units) {
        const double away = length(u.place - prey.place);
        if (u.body && away > SOLID) { physics.remove(u.body); u.body = 0; }
        if (away > AWAKE) continue;
        u.hunting = prey.there && away < kindOf(u).range * 1.25 && (nearMoon(prey.place) || altitudeOf(prey.place) > -2);
        drive(u, prey, away, dt);
        shoot(u, fire, prey, away, dt);
        u.sunlight += (ground.sunlight(u.place + u.frame.y * 8) - u.sunlight) * (1 - std::exp(-4 * dt));
        if (away > SOLID) continue;
        const Pose pose{u.place + u.hull().y * double(u.radius() * 0.45f)};
        if (!u.body) u.body = physics.add(Thing::Enemy, pose, u.radius() * 0.85f);
        else physics.moveEnemy(u.body, pose);
    }
}

// ------------------------------------------------------------------------------------------ Drawing
GroundForcesModel::GroundForcesModel() {
    constexpr int KINDS_OF_THEM = GroundUnit::KINDS, PARTS = GroundBuilder::PARTS;
    parallelFor(KINDS_OF_THEM * PARTS, [&](int i) { parts[i / PARTS][i % PARTS] = GroundBuilder().build(i / PARTS, i % PARTS); });
    for (auto& kind : parts) for (Mesh& m : kind) UploadMesh(&m, false);
}
GroundForcesModel::~GroundForcesModel() { for (auto& kind : parts) for (Mesh& m : kind) UnloadMesh(m); }

void GroundForcesModel::draw(const std::vector<GroundUnit>& units, const ReaperModel& skin, const SceneView& view, const AtmosphereRenderer& air) const {
    bool begun = false;
    for (const GroundUnit& u : units) {
        const Vector3 at = view.relative(u.place);
        if (Vector3Length(at) > GroundForces::SIGHT || !view.sees(at, u.radius() * 1.8f)) continue;
        if (!std::exchange(begun, true)) skin.beginParts(view, air);
        const GroundUnit::Axes axes[] = {u.hull(), u.turret(), u.weapon()};
        for (int i = 0; i < GroundBuilder::PARTS; ++i) {
            const auto axis = [&](Vec3d v) { return Vector3Scale(view.frame.toLocal(v), u.size()); };
            // The plasma lights up whatever is near it.
            const Vec3d off = (u.muzzle(0) - axes[i].at) * (1.0 / u.size());
            skin.drawPart(parts[u.kind][i], view.relative(axes[i].at), axis(axes[i].x), axis(axes[i].y), axis(axes[i].z), toFloat({dot(off, axes[i].x), dot(off, axes[i].y), dot(off, axes[i].z)}), u.phase, u.charge, u.flash, u.sunlight, u.travel);
        }
    }
    if (begun) skin.endParts();
}

void GroundForcesModel::drawGlow(const std::vector<GroundUnit>& units, const ReaperModel& skin, const SceneView& view, const AtmosphereRenderer& air) {
    bool begun = false;
    for (const GroundUnit& u : units) {
        const Vector3 at = view.relative(u.place);
        if (Vector3Length(at) > GroundForces::SIGHT || !view.sees(at, u.radius() * 2)) continue;
        if (!std::exchange(begun, true)) skin.beginGlow(view, air);
        const float size = u.size(), seed = u.phase * 0.13f;
        const GroundUnit::Axes hull = u.hull(), turret = u.turret(), weapon = u.weapon();
        const Vector3 pipe = u.kind == GroundUnit::SENTINEL ? Vector3{3.2f, 5.5f, -17.5f} : u.kind == GroundUnit::STALKER ? Vector3{2.6f, 4.4f, -16.5f} : Vector3{4.0f, 7.4f, -21.5f};
        for (const float s : {-1.0f, 1.0f}) skin.ball(u.on(u.kind == GroundUnit::SENTINEL ? turret : hull, {pipe.x * s, pipe.y, pipe.z}), 5 * size, 0.35f, 3, seed);
        skin.ball(u.on(turret, {0, u.kind == GroundUnit::STALKER ? 6.5f : 10.5f, 9}), (4 + 3 * u.charge) * size, 0.14f + 0.4f * u.charge * u.charge + u.flash, 3, seed); // The eye.
        for (int i = 0; i < u.barrels(); ++i) {
            const Vec3d tip = u.muzzle(i);
            const bool open = u.kind == GroundUnit::SENTINEL; // Between its jaws there is always some plasma.
            const float power = (open ? 0.22f : 0.10f) + 0.8f * u.charge + 1.6f * u.flash;
            skin.ball(tip, ((open ? 3.2f : 1.6f) + 5.0f * u.charge + 10 * u.flash) * size, power, 0, seed + float(i) * 0.3f);
            if (open) for (const float s : {-1.0f, 1.0f}) skin.ribbon(u.on(weapon, {0, 2.2f * s, 29.5f}), tip, 1.4f * size, 0.3f + 0.9f * u.charge, 1, seed + s);
            if (u.charge > 0.05f) skin.ball(tip, 14 * u.charge * size, 0.35f * u.charge, 3, seed);
        }
    }
}

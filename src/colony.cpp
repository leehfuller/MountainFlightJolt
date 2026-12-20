#include "colony.h"

#include <algorithm>
#include <cmath>

namespace {
using B = LunarBuilder;
constexpr int WAY_X[] = {0, 1, 0, -1}, WAY_Z[] = {1, 0, -1, 0};
void quarter(int turn, float& x, float& z) { // From +z towards +x.
    for (int i = 0; i < (turn & 3); ++i) { const float old = x; x = z; z = -old; }
}
Placing placed(int turn, float x, float z) {
    Placing p;
    p.x = {float(WAY_Z[turn & 3]), 0, float(-WAY_X[turn & 3])};
    p.z = {float(WAY_X[turn & 3]), 0, float(WAY_Z[turn & 3])};
    p.move = {x, 0, z};
    return p;
}
} // namespace

const std::vector<Colony::Port>& Colony::portsOf(B::Part part) {
    static const std::vector<Port> none, straight{{0, B::STRAIGHT_LENGTH / 2, 0}, {0, -B::STRAIGHT_LENGTH / 2, 2}}, airlock{{0, B::AIRLOCK_LENGTH / 2, 0}, {0, -B::AIRLOCK_LENGTH / 2, 2}},
        curve{{0, 0, 2}, {B::CURVE_RADIUS, B::CURVE_RADIUS, 1}}, platform{{0, B::PLATFORM_PORT, 0}, {0, -B::PLATFORM_PORT, 2}},
        habitat{{B::HABITAT_PORT, 0, 1}, {-B::HABITAT_PORT, 0, 3}}, refinery{{B::REFINERY_PORT, 0, 1}, {-B::REFINERY_PORT, 0, 3}};
    const auto cross = [](float r) { return std::vector<Port>{{0, r, 0}, {r, 0, 1}, {0, -r, 2}, {-r, 0, 3}}; };
    static const std::vector<Port> junction = cross(B::JUNCTION_ARM), command = cross(B::COMMAND_PORT);
    switch (part) {
    case B::STRAIGHT: return straight;
    case B::AIRLOCK: return airlock;
    case B::CURVE: return curve;
    case B::PLATFORM: return platform;
    case B::HABITAT: return habitat;
    case B::REFINERY: return refinery;
    case B::JUNCTION: return junction;
    case B::COMMAND: return command;
    default: return none;
    }
}
Colony::Area Colony::areaOf(B::Part part) { // What has to stay free, a little smaller than the corridors are long.
    const auto around = [](float x, float z) { return Area{-x, -z, x, z}; };
    switch (part) {
    case B::COMMAND: return around(29.5f, 29.5f);
    case B::STRAIGHT: return around(4, 7.5f);
    case B::AIRLOCK: return {-4, -7.5f, 13, 7.5f};
    case B::CURVE: return {-4, 0.5f, 12.5f, 17};
    case B::JUNCTION: return around(9.5f, 9.5f);
    case B::HABITAT: return {-19, -41, 19, 32};
    case B::PLATFORM: return around(57, 38.5f);
    case B::REFINERY: return around(38.5f, 17);
    case B::SOLAR_BASE: return around(13, 13);
    case B::DISH_BASE: return around(12, 12);
    case B::FIELD: return around(27, 6);
    case B::STORES: return around(9, 6);
    default: return around(1.5f, 1.5f);
    }
}
Colony::Area Colony::turned(const Area& a, int turn, float x, float z) {
    float ax = a.x0, az = a.z0, bx = a.x1, bz = a.z1;
    quarter(turn, ax, az); quarter(turn, bx, bz);
    return {x + std::min(ax, bx), z + std::min(az, bz), x + std::max(ax, bx), z + std::max(az, bz)};
}
bool Colony::free(const Area& a) const {
    for (const Area& b : taken) if (a.x0 < b.x1 && b.x0 < a.x1 && a.z0 < b.z1 && b.z0 < a.z1) return false;
    const float x = std::max(std::fabs(a.x0), std::fabs(a.x1)), z = std::max(std::fabs(a.z0), std::fabs(a.z1));
    return std::hypot(x, z) < MoonShape::FLAT - 60; // The rover needs some room as well.
}
void Colony::add(B::Part part, int turn, float x, float z) {
    modules.push_back({part, placed(turn, x, z), turn & 3});
    const Area a = turned(areaOf(part), turn, x, z);
    taken.push_back(a);
    reach = std::max(reach, std::hypot(std::max(std::fabs(a.x0), std::fabs(a.x1)), std::max(std::fabs(a.z0), std::fabs(a.z1))));
    if (part == B::PLATFORM) platforms.push_back({x, B::DECK, z});
}
bool Colony::grow(size_t from, const std::vector<Step>& way) {
    if (from >= open.size()) return false;
    const std::vector<Module> oldModules = modules; const std::vector<Area> oldTaken = taken; const std::vector<Vector3> oldPads = platforms; const float oldReach = reach;
    std::vector<Port> fresh;
    Port at = open[from];
    for (size_t i = 0; i < way.size(); ++i) {
        const std::vector<Port>& ports = portsOf(way[i].part);
        const Port& in = ports[size_t(way[i].in)];
        const int turn = (at.way + 2 - in.way) & 3;
        float px = in.x, pz = in.z;
        quarter(turn, px, pz);
        const float x = at.x - px, z = at.z - pz;
        if (!free(turned(areaOf(way[i].part), turn, x, z))) { modules = oldModules; taken = oldTaken; platforms = oldPads; reach = oldReach; return false; }
        add(way[i].part, turn, x, z);
        for (int k = 0; k < int(ports.size()); ++k) {
            if (k == way[i].in) continue;
            Port p = ports[size_t(k)];
            quarter(turn, p.x, p.z);
            p = {p.x + x, p.z + z, (p.way + turn) & 3};
            if (k == way[i].out && i + 1 < way.size()) at = p; else fresh.push_back(p);
        }
    }
    open.erase(open.begin() + std::ptrdiff_t(from));
    open.insert(open.end(), fresh.begin(), fresh.end());
    return true;
}
bool Colony::put(B::Part part, int turn, float x, float z) {
    if (!free(turned(areaOf(part), turn, x, z))) return false;
    add(part, turn, x, z);
    return true;
}
void Colony::scatter(B::Part part, int count, float nearest, float furthest, std::mt19937& random) {
    std::uniform_real_distribution<float> any(0, 1);
    for (int tries = 0; count > 0 && tries < 300; ++tries) {
        const float angle = any(random) * 2 * PI, far = Lerp(nearest, furthest, any(random));
        if (put(part, int(any(random) * 4), std::cos(angle) * far, std::sin(angle) * far)) --count;
    }
}

// The layout of the reference picture, seen from +z: homes to the left and right of the command centre, the landing platform in front on one side and
// the refinery on the other, and behind it the dishes and rows of solar panels.
void Colony::plan() {
    const Step straight{B::STRAIGHT, 1, 0};
    const auto towards = [&](int way, float x, float z) { // The open port that looks there and is nearest.
        size_t best = open.size(); float least = 1e9f;
        for (size_t i = 0; i < open.size(); ++i) if (const float d = std::hypot(open[i].x - x, open[i].z - z); open[i].way == way && d < least) { least = d; best = i; }
        return best;
    };
    grow(towards(1, 0, 0), {straight, {B::HABITAT, 0, 1}});
    grow(towards(3, 0, 0), {straight, {B::HABITAT, 1, 0}});
    grow(towards(0, 0, 0), {straight, straight, straight, straight, {B::JUNCTION, 2, 0}});
    grow(towards(1, 0, 104), {straight, {B::REFINERY, 1, 0}});
    grow(towards(3, 0, 104), {straight, {B::PLATFORM, 0, 1}});
    grow(towards(0, 0, 104), {{B::AIRLOCK, 1, 0}});
    grow(towards(2, 0, 0), {straight, {B::JUNCTION, 2, 0}});
    grow(towards(1, 0, -60), {{B::CURVE, 0, 1}, {B::AIRLOCK, 0, 1}});
    grow(towards(3, 0, -60), {straight, {B::CURVE, 0, 1}});
    grow(towards(2, 0, -60), {straight, {B::AIRLOCK, 0, 1}});
    grow(towards(1, 85, 0), {{B::CURVE, 0, 1}, {B::AIRLOCK, 0, 1}});
    grow(towards(3, -85, 0), {{B::AIRLOCK, 0, 1}});
    put(B::DISH_BASE, 0, -52, -92); put(B::DISH_BASE, 0, 62, -118); put(B::DISH_BASE, 0, -122, -62);
    put(B::SOLAR_BASE, 0, 100, -60); put(B::SOLAR_BASE, 0, -84, -118); put(B::SOLAR_BASE, 0, 130, -26); put(B::SOLAR_BASE, 0, -128, -20); put(B::SOLAR_BASE, 0, 46, 52);
}
void Colony::invent(std::mt19937& random) {
    std::uniform_real_distribution<float> any(0, 1);
    std::vector<B::Part> wanted{B::HABITAT, B::PLATFORM, B::REFINERY, B::AIRLOCK};
    for (int i = int(any(random) * 4); i > 0; --i) wanted.push_back(any(random) < 0.5f ? B::HABITAT : any(random) < 0.4f ? B::PLATFORM : B::AIRLOCK);
    std::shuffle(wanted.begin(), wanted.end(), random);
    for (const B::Part part : wanted) for (int tries = 0; tries < 80 && !open.empty(); ++tries) {
        std::vector<Step> way;
        for (int i = 1 + int(any(random) * 4); i > 0; --i) {
            const float luck = any(random);
            if (luck < 0.60f) way.push_back({B::STRAIGHT, 1, 0});
            else if (luck < 0.80f) { const int in = any(random) < 0.5f; way.push_back({B::CURVE, in, 1 - in}); }
            else { const int in = int(any(random) * 4) & 3; way.push_back({B::JUNCTION, in, (in + 1 + int(any(random) * 3)) & 3}); }
        }
        const int in = any(random) < 0.5f;
        way.push_back({part, in, 1 - in});
        if (grow(size_t(any(random) * float(open.size())) % open.size(), way)) break;
    }
}

Colony::Colony(const MoonShape& shape, int site, uint32_t seed) {
    static const char* const NAMES[] = {"SELENE BASE", "NIGHTFALL STATION", "GREYWATER MINE", "HALLOW POINT", "FAR REACH"};
    const MoonShape::Site& s = shape.sites()[size_t(site)];
    std::mt19937 random(seed * 31u + uint32_t(site) * 977u);
    name = NAMES[size_t(site) % std::size(NAMES)];
    place = MOON_PLACE + s.up * (MOON_RADIUS + s.floor);
    // The sun comes from the front and one side, so that fronts are lit. The frame must point away from the moon, not from the planet.
    const Vec3d sun = SUN_DIRECTION - s.up * dot(SUN_DIRECTION, s.up);
    frame = LocalFrame::at(s.up, normalize(sun) * 0.75 + normalize(cross(s.up, sun)) * 0.66);

    add(B::COMMAND, 0, 0, 0);
    open = portsOf(B::COMMAND);
    if (site == 0) plan(); else invent(random);
    // What stands on its own. The long rows of panels look towards the sun.
    const Vector3 light = frame.toLocal(SUN_DIRECTION);
    const int sunny = std::fabs(light.x) > std::fabs(light.z) ? (light.x > 0 ? 1 : 3) : (light.z > 0 ? 0 : 2);
    if (site == 0) { // Behind the base.
        for (int row = 0; row < 3; ++row) for (const float x : {-165.0f, 120.0f}) put(B::FIELD, sunny, x + (sunny % 2 ? 16.0f * float(row) : 0.0f), sunny % 2 ? -95.0f : -100.0f - 18.0f * float(row));
        put(B::FIELD, sunny, 178, -40); put(B::FIELD, sunny, -190, -30);
    } else {
        for (int i = 0; i < 2; ++i) scatter(B::FIELD, 1, 60, reach + 40, random);
        for (Module& m : modules) if (m.part == B::FIELD && (m.turn - sunny) % 2 == 0 && m.turn != sunny) m = {m.part, placed(sunny, m.where.move.x, m.where.move.z), sunny}; // About face.
        scatter(B::DISH_BASE, 1 + int(random() % 2), 45, reach + 20, random);
        scatter(B::SOLAR_BASE, 2 + int(random() % 3), 45, reach + 20, random);
    }
    scatter(B::STORES, 5, 34, reach, random);
    for (const Vector3& p : std::vector<Vector3>(platforms)) for (const float x : {-60.0f, 60.0f}) for (const float z : {-42.0f, 42.0f}) put(B::MAST, 0, p.x + x, p.z + z);
    scatter(B::MAST, 7, 36, reach, random);
    road = std::min(reach + 16, float(MoonShape::FLAT) - 25);
}

std::vector<Colony::Module> Colony::pieces(double time) const {
    std::vector<Module> all = modules;
    const auto add = [&](B::Part part, const Placing& where) { all.push_back({part, where, 0}); };
    const auto circle = [&](double seconds, double shift) { return float((time / seconds + shift - std::floor(time / seconds + shift)) * 2 * PI); };
    const Vector3 sun = frame.toLocal(SUN_DIRECTION);
    int n = 0;
    for (const Module& m : modules) {
        ++n;
        if (m.part == B::COMMAND) add(B::RADAR, m.where.then(moved(B::RADAR_PIVOT)).then(turnY(circle(7, 0))).then(turnX(1.05f)));
        else if (m.part == B::PLATFORM) {
            const Placing foot = m.where.then(moved(B::CRANE_FOOT)).then(turnY(0.35f + 0.75f * steps(time, 9, n)));
            add(B::CRANE, foot);
            add(B::CRANE_ARM, foot.then(moved(B::CRANE_ELBOW)).then(turnX(-0.10f + 0.22f * steps(time, 7, n + 40))));
        } else if (m.part == B::SOLAR_BASE) { // It follows the sun, or rests if that is below the horizon.
            const float yaw = std::atan2(sun.x, sun.z), tilt = std::min(std::acos(std::clamp(sun.y, -1.0f, 1.0f)), 1.25f);
            add(B::SOLAR_HEAD, Placing{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, m.where.move}.then(moved(B::SOLAR_PIVOT)).then(turnY(yaw)).then(turnX(tilt)));
        } else if (m.part == B::DISH_BASE) {
            const Placing yoke = m.where.then(moved(B::DISH_PIVOT)).then(turnY(circle(90, n * 0.37) + 0.5f * steps(time, 13, n)));
            add(B::DISH_YOKE, yoke);
            add(B::DISH_BOWL, yoke.then(moved(B::BOWL_PIVOT)).then(turnX(0.75f + 0.25f * steps(time, 11, n + 9))));
        }
    }
    for (int i = 0; i < 2; ++i) { // Two rovers on their way around.
        const double speed = 7, turn = time * speed / road + i * 2.6;
        const float a = float(turn - std::floor(turn / (2 * PI)) * 2 * PI);
        const Placing rover = moved({std::cos(a) * road, 0.02f * std::sin(a * 160), std::sin(a) * road}).then(turnY(std::atan2(-std::sin(a), std::cos(a))));
        add(B::ROVER, rover);
        const float roll = float(std::fmod(time * speed / 0.74, 2 * PI));
        for (const float x : {-1.75f, 1.75f}) for (const float z : {-2.0f, 0.0f, 2.0f}) add(B::WHEEL, rover.then(moved({x, 0.74f, z})).then(turnX(roll)));
    }
    return all;
}

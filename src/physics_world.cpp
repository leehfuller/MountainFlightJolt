#include "physics_world.h"
#include "flight_controller.h"
#include "parallel.h"
#include "props.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

namespace {
constexpr double SHIFT_DISTANCE = 4096;  // The origin moves when the ship is further than this from it.
constexpr double GROUND_RANGE = 1600;    // How far from the ship the ground is solid, plus a share for its speed.
constexpr int GROUND_SAMPLES = 136;      // Along one side of a tile, about 8 m apart.
constexpr float GRAVITY = 9.81f;

namespace Layers { constexpr JPH::ObjectLayer STILL = 0, MOVING = 1, DEBRIS = 2, GHOST = 3; }
namespace Broad { constexpr JPH::BroadPhaseLayer STILL{0}, MOVING{1}; }
class BroadLayers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override { return layer == Layers::STILL ? Broad::STILL : Broad::MOVING; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override { return layer == Broad::STILL ? "STILL" : "MOVING"; }
#endif
};
class PairFilter final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        if (a == Layers::GHOST || b == Layers::GHOST || (a == Layers::DEBRIS && b == Layers::DEBRIS)) return false; // Pieces start inside each other.
        return a != Layers::STILL || b != Layers::STILL;
    }
};
class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override { return layer != Layers::GHOST && (layer != Layers::STILL || broad == Broad::MOVING); }
};

JPH::Vec3 jolt(Vector3 v) { return {v.x, v.y, v.z}; }
JPH::Quat jolt(Quaternion q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }

struct GroundShape {
    TileKey key;
    JPH::ShapeRefC shape; // Empty if it could not be made.
};
Vec3d tileMiddle(const TileKey& key) { return directionOf({key.face, key.u(), key.v()}) * PLANET_RADIUS; }
LocalFrame tileFrame(const TileKey& key) { return LocalFrame::at(tileMiddle(key), FACES[key.face].north); }

// A height field on the plane that touches the planet in the middle of the tile. Its heights bend down with the planet.
// Each sample is the highest of the ground around it, so that no thin spire is missed.
GroundShape makeGround(const TileHeights& tile) {
    const TileKey& key = tile.key;
    const LocalFrame frame = tileFrame(key);
    const double half = key.size() / 2, gap = key.size() / TILE_QUADS;
    double reach = 0;
    for (const double u : {-half, half}) for (const double v : {-half, half}) {
        const Vector3 corner = frame.toLocal(directionOf({key.face, key.u() + u, key.v() + v}) * (PLANET_RADIUS + tile.heightAt(key.u() + u, key.v() + v)));
        reach = std::max({reach, std::fabs(double(corner.x)), std::fabs(double(corner.z))});
    }
    reach += 24;
    const double spacing = 2 * reach / (GROUND_SAMPLES - 1);
    std::vector<float> heights(size_t(GROUND_SAMPLES) * GROUND_SAMPLES, JPH::HeightFieldShapeConstants::cNoCollisionValue);
    for (int j = 0; j < GROUND_SAMPLES; ++j) for (int i = 0; i < GROUND_SAMPLES; ++i) {
        const double x = i * spacing - reach, z = j * spacing - reach, across = x * x + z * z;
        double h = 0, y = 0;
        bool inside = false;
        for (int again = 0; again < 3; ++again) { // The ground below a point shifts a little with its height.
            y = std::sqrt((PLANET_RADIUS + h) * (PLANET_RADIUS + h) - across) - PLANET_RADIUS;
            const FacePoint at = onFace(key.face, frame.x * x + frame.y * (PLANET_RADIUS + y) + frame.z * z);
            const double gx = (at.u - key.u() + half) / gap, gy = (at.v - key.v() + half) / gap;
            inside = gx > -5 && gy > -5 && gx < TILE_QUADS + 5 && gy < TILE_QUADS + 5; // The next tile covers the rest.
            if (!inside) break;
            const int cx = int(std::lround(gx)), cy = int(std::lround(gy));
            h = HEIGHT_LOW;
            for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) h = std::max(h, double(tile.sample(cx + a, cy + b)));
        }
        if (inside) heights[size_t(j) * GROUND_SAMPLES + size_t(i)] = float(std::sqrt((PLANET_RADIUS + h) * (PLANET_RADIUS + h) - across) - PLANET_RADIUS);
    }
    JPH::HeightFieldShapeSettings settings(heights.data(), JPH::Vec3(float(-reach), 0, float(-reach)), JPH::Vec3(float(spacing), 1, float(spacing)), JPH::uint32(GROUND_SAMPLES));
    settings.mBlockSize = 8;
    settings.SetEmbedded(); // On the stack: stops Jolt's reference counting from deleting it.
    const JPH::ShapeSettings::ShapeResult result = settings.Create();
    return {key, result.IsValid() ? result.Get() : JPH::ShapeRefC()};
}

constexpr int DISTRICTS = 16;           // Along one side of a city.
constexpr double DISTRICT = City::BLOCK * City::BLOCKS / DISTRICTS, CITY_RANGE = 1100;
Vec3d districtMiddle(const City& c, int i) { return c.place((i % DISTRICTS - DISTRICTS / 2 + 0.5) * DISTRICT, (i / DISTRICTS - DISTRICTS / 2 + 0.5) * DISTRICT, 0); }

// All the buildings of a district as one shape, along the axes of planet space and around its middle.
JPH::ShapeRefC makeDistrict(const City& c, const std::vector<const CityPart*>& parts, Vec3d middle) {
    JPH::StaticCompoundShapeSettings all;
    all.SetEmbedded();
    for (const CityPart* p : parts) {
        const Vec3d foot = c.place(p->x, p->z, p->bottom);
        const LocalFrame f = LocalFrame::at(foot, c.z);
        const JPH::Mat44 turn(JPH::Vec4(jolt(toFloat(f.x)), 0), JPH::Vec4(jolt(toFloat(f.y)), 0), JPH::Vec4(jolt(toFloat(f.z)), 0), JPH::Vec4(0, 0, 0, 1));
        // The shader turns from x towards z, which is the other way round about the axis that points up.
        const JPH::Quat way = (turn.GetQuaternion().Normalized() * JPH::Quat::sRotation(JPH::Vec3::sAxisY(), -p->turn)).Normalized();
        const JPH::Vec3 at = jolt(toFloat(foot - middle));
        const PartShape shape = PartShape(int(p->shape));
        const float skin = std::min({0.05f, p->halfX * 0.2f, p->halfZ * 0.2f, p->height * 0.1f});
        if (shape == PartShape::Box && p->taper > 0.99f) { all.AddShape(at + way * JPH::Vec3(0, p->height / 2, 0), way, new JPH::BoxShapeSettings(JPH::Vec3(p->halfX, p->height / 2, p->halfZ), skin)); continue; }
        if (shape == PartShape::Cylinder && p->taper > 0.99f && p->taper < 1.01f) { all.AddShape(at + way * JPH::Vec3(0, p->height / 2, 0), way, new JPH::CylinderShapeSettings(p->height / 2, p->halfX, skin)); continue; }
        const bool round = shape == PartShape::Cylinder || shape == PartShape::Dome;
        const int steps = shape == PartShape::Twisted ? 5 : 1, corners = round ? 10 : 4;
        for (int s = 0; s < steps; ++s) {
            JPH::Array<JPH::Vec3> points;
            for (int k = 0; k < (shape == PartShape::Dome ? 3 : 2); ++k) for (int i = 0; i < corners; ++i) {
                const float t = shape == PartShape::Dome ? float(k) * 0.4f : float(s + k) / float(steps), angle = round ? float(i) * 2 * PI / float(corners) : 0;
                float x = round ? std::cos(angle) : i % 2 ? 1.0f : -1.0f, z = round ? std::sin(angle) : i / 2 ? 1.0f : -1.0f;
                if (shape == PartShape::Gable) x *= 1 - t;
                const float wide = shape == PartShape::Dome ? std::sqrt(1 - t * t) : Lerp(1, p->taper, t), spin = p->twist * t;
                x *= p->halfX * wide; z *= p->halfZ * wide;
                points.push_back({x * std::cos(spin) - z * std::sin(spin), t * p->height, x * std::sin(spin) + z * std::cos(spin)});
            }
            if (shape == PartShape::Dome) points.push_back({0, p->height, 0});
            JPH::Ref<JPH::ConvexHullShapeSettings> hull = new JPH::ConvexHullShapeSettings(points, skin);
            if (!hull->Create().HasError()) all.AddShape(at, way, hull);
        }
    }
    if (all.mSubShapes.empty()) return {};
    const JPH::ShapeSettings::ShapeResult result = all.Create();
    if (result.HasError()) { TraceLog(LOG_WARNING, "PHYSICS: No shape for a district: %s", result.GetError().c_str()); return {}; }
    return result.Get();
}

#ifdef JPH_ENABLE_ASSERTS
// Debug builds check much more. Say what went wrong before the debugger stops.
bool reportFailedCheck(const char* expression, const char* message, const char* file, JPH::uint line) {
    TraceLog(LOG_ERROR, "JOLT: %s:%u: (%s) %s", file, line, expression, message ? message : "");
    return true;
}
#endif

// Jolt needs this once for the whole program.
struct JoltSetup {
    // Shapes that take long to make, at size 1. Everything in the world uses these, scaled to its own size.
    std::map<std::pair<Thing, int>, JPH::ShapeRefC> shapes;
    JoltSetup() {
        JPH::RegisterDefaultAllocator();
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = reportFailedCheck;)
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
        for (int i = 0; i < Props::ROCKS; ++i) shapes[{Thing::Boulder, i}] = {};
        for (int i = 0; i < Props::SPIRES; ++i) shapes[{Thing::Spire, i}] = {};
        for (const Thing thing : {Thing::Wreck, Thing::Ruin, Thing::Arch}) for (int i = 0; i < Props::RELICS; ++i) shapes[{thing, i}] = {};
        std::vector<std::pair<const std::pair<Thing, int>, JPH::ShapeRefC>*> all;
        for (auto& entry : shapes) all.push_back(&entry);
        parallelFor(int(all.size()), [&](int i) { all[size_t(i)]->second = make(all[size_t(i)]->first.first, all[size_t(i)]->first.second); });
    }
    static JPH::ShapeRefC make(Thing thing, int variant) {
        JPH::Ref<JPH::ShapeSettings> settings;
        if (thing == Thing::Boulder || thing == Thing::Spire) {
            JPH::Array<JPH::Vec3> points;
            for (const Vector3 p : thing == Thing::Spire ? Props::spirePoints(variant) : Props::rockPoints(variant)) points.push_back(jolt(p));
            settings = new JPH::ConvexHullShapeSettings(points, 0.03f);
        } else { // Hollow, so every wall counts.
            const std::vector<Vector3> corners = (thing == Thing::Wreck ? Props::wreck(variant) : thing == Thing::Ruin ? Props::ruin(variant) : Props::arch(variant)).corners();
            JPH::TriangleList triangles;
            for (size_t i = 0; i + 2 < corners.size(); i += 3) triangles.push_back(JPH::Triangle(jolt(corners[i]), jolt(corners[i + 1]), jolt(corners[i + 2])));
            settings = new JPH::MeshShapeSettings(std::move(triangles));
        }
        const JPH::ShapeSettings::ShapeResult result = settings->Create();
        if (result.HasError()) { TraceLog(LOG_WARNING, "PHYSICS: No shape for thing %d: %s", int(thing), result.GetError().c_str()); return {}; }
        return result.Get();
    }
    ~JoltSetup() { shapes.clear(); JPH::UnregisterTypes(); delete JPH::Factory::sInstance; JPH::Factory::sInstance = nullptr; }
};
const JoltSetup& setUpJolt() { static const JoltSetup once; return once; }
} // namespace

struct PhysicsWorld::Inside final : JPH::ContactListener {
    struct Item { JPH::BodyID body; Pose before; Thing thing; float size, buoyancy; }; // It floats if the buoyancy is above 1.

    const TerrainSystem& terrain;
    const MoonShape& moon;
    BroadLayers broadLayers;
    PairFilter pairFilter;
    BroadFilter broadFilter;
    JPH::PhysicsSystem system;
    JPH::TempAllocatorImpl allocator{16 * 1024 * 1024};
    JPH::JobSystemThreadPool jobs{JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 3};
    Vec3d origin; // Where Jolt's zero is in planet space.
    JPH::BodyID ship;
    Vec3d shipBefore;
    std::unordered_map<int, Item> items;
    int nextItem = 1;

    const City* city = nullptr; // The one whose buildings are solid,
    std::vector<std::vector<const CityPart*>> districts; // what stands in each of its districts,
    std::unordered_map<int, JPH::BodyID> built;          // and those that are near.

    std::unordered_map<uint64_t, std::pair<JPH::BodyID, TileKey>> ground;
    // One thread turns heights into shapes, so that flying never has to wait for it.
    std::set<uint64_t> asked;
    std::deque<std::shared_ptr<const TileHeights>> todo;
    std::vector<GroundShape> done;
    std::mutex groundLock, impactLock;
    std::condition_variable wakeUp, finished;
    bool stopping = false, busy = false;
    std::thread worker;
    std::vector<Impact> impacts;

    Inside(const TerrainSystem& t, const MoonShape& m) : terrain(t), moon(m) {}

    JPH::BodyInterface& bodies() { return system.GetBodyInterface(); }
    const JPH::BodyInterface& bodies() const { return system.GetBodyInterface(); }
    JPH::RVec3 local(Vec3d place) const { const Vec3d p = place - origin; return {JPH::Real(p.x), JPH::Real(p.y), JPH::Real(p.z)}; }
    Vec3d global(JPH::RVec3Arg p) const { return origin + Vec3d{double(p.GetX()), double(p.GetY()), double(p.GetZ())}; }
    Pose poseOf(JPH::BodyID id) const {
        JPH::RVec3 p; JPH::Quat q;
        bodies().GetPositionAndRotation(id, p, q);
        return {global(p), {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}};
    }

    void work() {
        std::unique_lock lock(groundLock);
        while (true) {
            wakeUp.wait(lock, [&] { return stopping || !todo.empty(); });
            if (stopping) return;
            const std::shared_ptr<const TileHeights> heights = todo.front();
            todo.pop_front();
            busy = true;
            lock.unlock();
            GroundShape shape = makeGround(*heights);
            lock.lock();
            done.push_back(std::move(shape));
            busy = false;
            finished.notify_all();
        }
    }
    void addFinished() {
        std::vector<GroundShape> fresh;
        { const std::lock_guard lock(groundLock); fresh.swap(done); }
        for (const GroundShape& g : fresh) {
            asked.erase(g.key.packed());
            if (!g.shape) continue;
            const LocalFrame f = tileFrame(g.key);
            const JPH::Mat44 turn(JPH::Vec4(jolt(toFloat(f.x)), 0), JPH::Vec4(jolt(toFloat(f.y)), 0), JPH::Vec4(jolt(toFloat(f.z)), 0), JPH::Vec4(0, 0, 0, 1));
            JPH::BodyCreationSettings settings(g.shape, local(tileMiddle(g.key)), turn.GetQuaternion().Normalized(), JPH::EMotionType::Static, Layers::STILL);
            settings.mUserData = JPH::uint64(Thing::Ground);
            settings.mFriction = 0.7f;
            ground[g.key.packed()] = {bodies().CreateAndAddBody(settings, JPH::EActivation::DontActivate), g.key};
        }
    }
    // Moves Jolt's zero to the ship. Nothing moves in planet space.
    void shiftOrigin() {
        const Vec3d at = global(bodies().GetPosition(ship)), from = origin;
        if (length(at - from) < SHIFT_DISTANCE) return;
        origin = {std::round(at.x), std::round(at.y), std::round(at.z)}; // Whole metres are exact in floats, so nothing shakes.
        const Vec3d move = from - origin;
        JPH::BodyIDVector all;
        system.GetBodies(all);
        for (const JPH::BodyID id : all) {
            const JPH::RVec3 p = bodies().GetPosition(id);
            bodies().SetPosition(id, {JPH::Real(p.GetX() + move.x), JPH::Real(p.GetY() + move.y), JPH::Real(p.GetZ() + move.z)}, JPH::EActivation::DontActivate);
        }
    }

    // Looks along the way of the last step for the place where the ship would go into the ground, and lifts it out again.
    void landOnMoon(Vec3d from, Vec3d velocity) {
        const Vec3d to = global(bodies().GetPosition(ship)), way = to - from;
        if (std::min(heightOverMoon(from), heightOverMoon(to)) > 4800) return;
        const auto above = [&](Vec3d p) { const Vec3d q = p - MOON_PLACE; const double r = length(q); return r - MOON_RADIUS - moon.heightAt(q * (1 / r)); };
        const int parts = std::clamp(int(length(way) / 12) + 1, 1, 12);
        for (int i = 1; i <= parts; ++i) {
            const Vec3d p = from + way * (double(i) / parts);
            if (above(p) > SHIP_RADIUS * 3) continue;
            // The slope, from three more places, tells how far away the ground really is.
            const Vec3d up = normalize(p - MOON_PLACE);
            const LocalFrame f = LocalFrame::at(up, Vec3d{0.3, 1, 0.2});
            constexpr double E = 5;
            const double h = above(p), sx = (above(p - f.x * E) - above(p + f.x * E)) / (2 * E), sz = (above(p - f.z * E) - above(p + f.z * E)) / (2 * E);
            const Vec3d n = normalize(f.y - f.x * sx - f.z * sz);
            const double gap = std::min(h * dot(n, f.y), h) - SHIP_RADIUS;
            if (gap > 0) continue;
            const Vec3d rest = to - p, along = rest - n * std::min(dot(rest, n), 0.0); // It slides on for the rest of the step.
            Vec3d out = p + n * -gap + along;
            if (const double low = above(out); low < SHIP_RADIUS * 0.9) out = out + normalize(out - MOON_PLACE) * (SHIP_RADIUS * 0.9 - low);
            bodies().SetPosition(ship, local(out), JPH::EActivation::Activate);
            const double speed = -dot(velocity, n);
            if (speed < 3) return;
            const std::lock_guard lock(impactLock);
            if (impacts.size() < 64) impacts.push_back({Thing::Ship, Thing::Ground, p - n * double(SHIP_RADIUS), toFloat(n), float(speed)});
            return;
        }
    }

    // Pieces of a wreck have to stay above the ground where Jolt does not know any: on the moon, and far from the ship.
    void keepAbove(const Item& item) {
        const Vec3d at = global(bodies().GetPosition(item.body));
        const double high = nearMoon(at) ? length(at - MOON_PLACE) - MOON_RADIUS : altitudeOf(at);
        if (high > 6000) return;
        const double over = nearMoon(at) ? high - moon.heightAt(normalize(at - MOON_PLACE)) - item.size : high - terrain.floorAt(at);
        if (over > 0) return;
        const JPH::Vec3 up = jolt(toFloat(upFrom(at)));
        JPH::Vec3 v = bodies().GetLinearVelocity(item.body);
        const float down = std::min(v.Dot(up), 0.0f);
        v -= up * down;                                          // It slides and tumbles on, slower every time...
        v = v * 0.97f + up * (down < -4 ? -down * 0.3f : 0.0f); // ...and bounces if it was fast.
        bodies().SetPosition(item.body, local(at - upFrom(at) * over), JPH::EActivation::Activate);
        bodies().SetLinearVelocity(item.body, v.Length() < 0.3f ? JPH::Vec3::sZero() : v);
        bodies().SetAngularVelocity(item.body, bodies().GetAngularVelocity(item.body) * 0.95f);
    }

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& contact, JPH::ContactSettings&) override {
        const JPH::RVec3 at = contact.GetWorldSpaceContactPointOn1(0);
        const float speed = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(contact.mWorldSpaceNormal);
        if (speed < 3) return;
        const JPH::Vec3 n = contact.mWorldSpaceNormal;
        const std::lock_guard lock(impactLock); // Jolt calls this from several threads.
        if (impacts.size() < 64) impacts.push_back({Thing(a.GetUserData()), Thing(b.GetUserData()), global(at), {n.GetX(), n.GetY(), n.GetZ()}, speed});
    }
};

PhysicsWorld::PhysicsWorld(const TerrainSystem& terrain, const MoonShape& moon) {
    setUpJolt();
    in = std::make_unique<Inside>(terrain, moon);
    in->system.Init(4096, 0, 4096, 4096, in->broadLayers, in->broadFilter, in->pairFilter);
    // Sweep the ship at every flight speed. By default Jolt only does so above 450 m/s for this size, and since the
    // controls push into the ground on every step, slower flight could be forced through it.
    JPH::PhysicsSettings settings = in->system.GetPhysicsSettings();
    settings.mLinearCastThreshold = 0.1f;
    in->system.SetPhysicsSettings(settings);
    in->system.SetContactListener(in.get());
    in->origin = {0, PLANET_RADIUS, 0};
    in->shipBefore = in->origin;
    JPH::BodyCreationSettings ship(new JPH::SphereShape(SHIP_RADIUS), JPH::RVec3::sZero(), JPH::Quat::sIdentity(), JPH::EMotionType::Dynamic, Layers::MOVING);
    ship.mMaxLinearVelocity = FlightController::MAX_SPEED * FlightController::CRUISE * 1.01f; // Jolt stops at 500 m/s by default.
    ship.mGravityFactor = 0;
    ship.mMotionQuality = JPH::EMotionQuality::LinearCast;
    ship.mLinearDamping = ship.mAngularDamping = 0;
    ship.mFriction = 0.05f;
    ship.mRestitution = 0;
    ship.mUserData = JPH::uint64(Thing::Ship);
    in->ship = in->bodies().CreateAndAddBody(ship, JPH::EActivation::Activate);
    if (in->ship.IsInvalid()) throw std::runtime_error("Could not start the physics");
    in->worker = std::thread([inside = in.get()] { inside->work(); });
}

PhysicsWorld::~PhysicsWorld() {
    { const std::lock_guard lock(in->groundLock); in->stopping = true; }
    in->wakeUp.notify_all();
    in->worker.join();
    JPH::BodyIDVector all;
    in->system.GetBodies(all);
    for (const JPH::BodyID id : all) { in->bodies().RemoveBody(id); in->bodies().DestroyBody(id); }
}

void PhysicsWorld::stream(Vec3d velocity) {
    in->addFinished();
    const Vec3d at = ship();
    const double ahead = length(velocity) * 0.5, range = GROUND_RANGE + ahead;
    const Vec3d middle = at + velocity * 0.25;
    if (altitudeOf(at) < HIGHEST_GROUND + range) {
        std::vector<std::shared_ptr<const TileHeights>> fresh;
        for (const Tile* tile : in->terrain.finestNear(middle, range)) {
            const uint64_t id = tile->key.packed();
            if (tile->heights && !in->ground.contains(id) && in->asked.insert(id).second) fresh.push_back(tile->heights);
        }
        if (!fresh.empty()) {
            const std::lock_guard lock(in->groundLock);
            in->todo.insert(in->todo.end(), fresh.begin(), fresh.end());
            // The nearest ground first: it is needed soonest.
            std::sort(in->todo.begin(), in->todo.end(), [&](const auto& a, const auto& b) { return length(tileMiddle(a->key) - at) < length(tileMiddle(b->key) - at); });
        }
        in->wakeUp.notify_all();
    }
    std::erase_if(in->ground, [&](const auto& entry) {
        const auto& [body, key] = entry.second;
        if (length(tileMiddle(key) - at) < range * 1.5 + 2500) return false;
        in->bodies().RemoveBody(body);
        in->bodies().DestroyBody(body);
        return true;
    });
}

void PhysicsWorld::streamCity(const City* city, Vec3d velocity) {
    const Vec3d at = ship(), middle = at + velocity * 0.35;
    const auto forget = [&](JPH::BodyID body) { if (!body.IsInvalid()) { in->bodies().RemoveBody(body); in->bodies().DestroyBody(body); } };
    if (city != in->city) {
        for (const auto& [i, body] : in->built) forget(body);
        in->built.clear();
        in->city = city;
        in->districts.assign(DISTRICTS * DISTRICTS, {});
        if (city) for (const CityPart& p : city->parts) {
            if (p.height < 2.5f && p.bottom > 12) continue; // Too small to matter.
            const auto index = [](float x) { return std::clamp(int(std::floor(x / DISTRICT)) + DISTRICTS / 2, 0, DISTRICTS - 1); };
            in->districts[size_t(index(p.z) * DISTRICTS + index(p.x))].push_back(&p);
        }
    }
    if (!city) return;
    const double range = CITY_RANGE + length(velocity) * 0.7;
    std::vector<std::pair<double, int>> wanted;
    for (int i = 0; i < DISTRICTS * DISTRICTS; ++i) {
        if (in->districts[size_t(i)].empty()) continue;
        const Vec3d there = districtMiddle(*city, i);
        const bool here = in->built.contains(i);
        const double away = std::min(length(there - middle), length(there - at));
        if (!here && away < range) wanted.push_back({length(there - at), i});
        if (here && away > range + 900) { forget(in->built[i]); in->built.erase(i); }
    }
    std::sort(wanted.begin(), wanted.end());
    const double began = GetTime();
    for (size_t k = 0; k < wanted.size() && (k == 0 || GetTime() - began < 0.0012); ++k) { // At least one, and more only if there is time.
        const int i = wanted[k].second;
        const Vec3d there = districtMiddle(*city, i);
        const JPH::ShapeRefC shape = makeDistrict(*city, in->districts[size_t(i)], there);
        in->built[i] = JPH::BodyID();
        if (!shape) continue;
        JPH::BodyCreationSettings settings(shape, in->local(there), JPH::Quat::sIdentity(), JPH::EMotionType::Static, Layers::STILL);
        settings.mUserData = JPH::uint64(Thing::Building);
        settings.mFriction = 0.5f;
        in->built[i] = in->bodies().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
    }
}

void PhysicsWorld::settle() {
    stream({});
    {
        std::unique_lock lock(in->groundLock);
        in->finished.wait(lock, [&] { return in->todo.empty() && !in->busy; });
    }
    in->addFinished();
    in->system.OptimizeBroadPhase();
}

void PhysicsWorld::ghost(bool on) { in->bodies().SetObjectLayer(in->ship, on ? Layers::GHOST : Layers::MOVING); }

void PhysicsWorld::moveShip(Vec3d place) {
    in->bodies().SetPosition(in->ship, in->local(place), JPH::EActivation::Activate);
    in->bodies().SetLinearVelocity(in->ship, JPH::Vec3::sZero());
    in->shiftOrigin();
    in->shipBefore = place;
}

void PhysicsWorld::step(Vec3d velocity) {
    in->shiftOrigin();
    const Vec3d at = ship();
    in->shipBefore = at;
    const JPH::Vec3 gravity = jolt(toFloat(upFrom(at) * (nearMoon(at) ? -1.62 : altitudeOf(at) > 45000 ? 0.0 : -double(GRAVITY))));
    for (auto& [id, item] : in->items) {
        item.before = in->poseOf(item.body);
        if (item.buoyancy <= 0 || altitudeOf(item.before.place) > item.size * 2 || !in->bodies().IsActive(item.body)) continue;
        const Vec3d up = normalize(item.before.place);
        in->bodies().ApplyBuoyancyImpulse(item.body, in->local(up * PLANET_RADIUS), jolt(toFloat(up)), item.buoyancy, 0.6f, 0.25f, JPH::Vec3::sZero(), gravity, float(STEP));
    }
    in->system.SetGravity(gravity);
    in->bodies().SetLinearVelocity(in->ship, jolt(toFloat(velocity)));
    in->system.Update(float(STEP), 1, &in->allocator, &in->jobs);
    for (const auto& [id, item] : in->items) if (item.thing == Thing::Debris) in->keepAbove(item);
    if (in->bodies().GetObjectLayer(in->ship) == Layers::GHOST) return;
    if (nearMoon(at)) { in->landOnMoon(at, velocity); return; }
    // A safety net: in a narrow gap, or where the ground has not arrived yet, the ship can end up below it. Put it back.
    const Vec3d now = ship();
    const double surface = in->terrain.floorAt(now);
    if (altitudeOf(now) < surface) {
        in->bodies().SetPosition(in->ship, in->local(normalize(now) * (PLANET_RADIUS + surface + SHIP_RADIUS)), JPH::EActivation::Activate);
        ++rescues;
    }
}

Vec3d PhysicsWorld::ship() const { return in->global(in->bodies().GetPosition(in->ship)); }
Vec3d PhysicsWorld::shipBetween(double t) const { return in->shipBefore + (ship() - in->shipBefore) * t; }

int PhysicsWorld::add(Thing thing, const Pose& pose, float size, int variant) {
    JPH::Ref<JPH::ShapeSettings> shape;
    if (thing == Thing::Crate) shape = new JPH::BoxShapeSettings(JPH::Vec3::sReplicate(size), 0.05f * size);
    else if (thing == Thing::Barrel) shape = new JPH::CylinderShapeSettings(size, size * Props::BARREL_WIDTH, 0.05f * size);
    else if (thing == Thing::Mast) shape = new JPH::BoxShapeSettings(JPH::Vec3(size * Props::MAST_WIDTH, size, size * Props::MAST_WIDTH));
    else if (thing == Thing::Enemy) shape = new JPH::SphereShapeSettings(size);
    else {
        const auto ready = setUpJolt().shapes.find({thing, variant});
        if (ready == setUpJolt().shapes.end() || !ready->second) return 0;
        shape = new JPH::ScaledShapeSettings(ready->second, JPH::Vec3::sReplicate(size));
    }
    const JPH::ShapeSettings::ShapeResult result = shape->Create();
    if (result.HasError()) { TraceLog(LOG_WARNING, "PHYSICS: No shape for thing %d: %s", int(thing), result.GetError().c_str()); return 0; }
    const bool still = thing == Thing::Spire || thing == Thing::Mast || thing == Thing::Wreck || thing == Thing::Ruin || thing == Thing::Arch, enemy = thing == Thing::Enemy;
    JPH::BodyCreationSettings settings(result.Get(), in->local(pose.place), jolt(pose.turn),
        still ? JPH::EMotionType::Static : enemy ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic, still ? Layers::STILL : Layers::MOVING);
    settings.mUserData = JPH::uint64(thing);
    settings.mFriction = 0.6f;
    settings.mRestitution = 0.25f;
    settings.mLinearDamping = 0.02f;
    settings.mAngularDamping = 0.12f;
    settings.mMaxLinearVelocity = enemy ? FlightController::MAX_SPEED : 900.0f;
    const JPH::BodyID body = in->bodies().CreateAndAddBody(settings, still ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (body.IsInvalid()) return 0;
    const bool cargo = thing == Thing::Crate || thing == Thing::Barrel;
    in->items[in->nextItem] = {body, pose, thing, size, still || enemy ? 0.0f : cargo && variant == 0 ? 1.5f : cargo ? 0.6f : 0.4f};
    return in->nextItem++;
}

int PhysicsWorld::addDebris(const Pose& pose, Vector3 half, Vector3 velocity, Vector3 spin) {
    const JPH::Vec3 size = JPH::Vec3::sMax(jolt(half) * 0.75f, JPH::Vec3::sReplicate(0.15f)); // The pieces are not as full as a box.
    JPH::BodyCreationSettings settings(new JPH::BoxShape(size, 0.05f), in->local(pose.place), jolt(pose.turn), JPH::EMotionType::Dynamic, Layers::DEBRIS);
    settings.mUserData = JPH::uint64(Thing::Debris);
    settings.mFriction = 0.75f;
    settings.mRestitution = 0.25f;
    settings.mLinearDamping = altitudeOf(pose.place) < 45000 ? 0.06f : 0.0f;
    settings.mAngularDamping = altitudeOf(pose.place) < 45000 ? 0.25f : 0.02f;
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    settings.mLinearVelocity = jolt(velocity);
    settings.mAngularVelocity = jolt(spin);
    const JPH::BodyID body = in->bodies().CreateAndAddBody(settings, JPH::EActivation::Activate);
    if (body.IsInvalid()) return 0;
    in->items[in->nextItem] = {body, pose, Thing::Debris, std::min({half.x, half.y, half.z}) * 0.75f, 0.35f};
    return in->nextItem++;
}

int PhysicsWorld::addBuilding(Vec3d place, const LocalFrame& f, const std::vector<Block>& blocks) {
    JPH::StaticCompoundShapeSettings all;
    all.SetEmbedded();
    for (const Block& b : blocks) all.AddShape(jolt(b.at), JPH::Quat::sIdentity(), new JPH::BoxShapeSettings(jolt(b.half), 0.05f));
    const JPH::ShapeSettings::ShapeResult result = all.Create();
    if (result.HasError()) { TraceLog(LOG_WARNING, "PHYSICS: No shape for a building: %s", result.GetError().c_str()); return 0; }
    const JPH::Mat44 turn(JPH::Vec4(jolt(toFloat(f.x)), 0), JPH::Vec4(jolt(toFloat(f.y)), 0), JPH::Vec4(jolt(toFloat(f.z)), 0), JPH::Vec4(0, 0, 0, 1));
    const JPH::Quat way = turn.GetQuaternion().Normalized();
    JPH::BodyCreationSettings settings(result.Get(), in->local(place), way, JPH::EMotionType::Static, Layers::STILL);
    settings.mUserData = JPH::uint64(Thing::Building);
    settings.mFriction = 0.5f;
    const JPH::BodyID body = in->bodies().CreateAndAddBody(settings, JPH::EActivation::DontActivate);
    if (body.IsInvalid()) return 0;
    in->items[in->nextItem] = {body, {place, {way.GetX(), way.GetY(), way.GetZ(), way.GetW()}}, Thing::Building, 1, 0};
    return in->nextItem++;
}

void PhysicsWorld::remove(int id) {
    const auto found = in->items.find(id);
    if (found == in->items.end()) return;
    in->bodies().RemoveBody(found->second.body);
    in->bodies().DestroyBody(found->second.body);
    in->items.erase(found);
}

Pose PhysicsWorld::pose(int id, double t) const {
    const auto found = in->items.find(id);
    if (found == in->items.end()) return {};
    const Pose now = in->poseOf(found->second.body), &before = found->second.before;
    return {before.place + (now.place - before.place) * t, QuaternionSlerp(before.turn, now.turn, float(t))};
}

Vector3 PhysicsWorld::velocityOf(int id) const {
    const auto found = in->items.find(id);
    if (found == in->items.end()) return {};
    const JPH::Vec3 v = in->bodies().GetLinearVelocity(found->second.body);
    return {v.GetX(), v.GetY(), v.GetZ()};
}

void PhysicsWorld::moveEnemy(int id, const Pose& pose) {
    const auto found = in->items.find(id);
    if (found != in->items.end()) in->bodies().MoveKinematic(found->second.body, in->local(pose.place), jolt(pose.turn), float(STEP));
}

bool PhysicsWorld::groundReady(Vec3d place) const {
    const int face = faceOf(place), last = (1 << FINEST_LEVEL) - 1;
    const FacePoint at = onFace(face, place);
    const auto index = [last](double metres) { return std::clamp(int((metres + FACE_SIZE / 2) / FINEST_TILE), 0, last); };
    return in->ground.contains(TileKey{face, FINEST_LEVEL, index(at.u), index(at.v)}.packed());
}

std::vector<Impact> PhysicsWorld::takeImpacts() {
    const std::lock_guard lock(in->impactLock);
    return std::exchange(in->impacts, {});
}
int PhysicsWorld::groundTiles() const { return int(in->ground.size()); }
Vec3d PhysicsWorld::originNow() const { return in->origin; }

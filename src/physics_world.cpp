#include "physics_world.h"
#include "flight_controller.h"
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
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <utility>

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace {
constexpr double SHIFT_DISTANCE = 4096;  // The origin moves when the ship is further than this from it.
constexpr double GROUND_RANGE = 1600;    // How far from the ship the ground is solid, plus a share for its speed.
constexpr int GROUND_SAMPLES = 136;      // Along one side of a tile, about 8 m apart.
constexpr float GRAVITY = 9.81f;

namespace Layers { constexpr JPH::ObjectLayer STILL = 0, MOVING = 1; }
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
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { return a == Layers::MOVING || b == Layers::MOVING; }
};
class BroadFilter final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer broad) const override { return layer == Layers::MOVING || broad == Broad::MOVING; }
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

#ifdef JPH_ENABLE_ASSERTS
// Debug builds check much more. Say what went wrong before the debugger stops.
bool reportFailedCheck(const char* expression, const char* message, const char* file, JPH::uint line) {
    TraceLog(LOG_ERROR, "JOLT: %s:%u: (%s) %s", file, line, expression, message ? message : "");
    return true;
}
#endif

// Jolt needs this once for the whole program.
struct JoltSetup {
    JoltSetup() {
        JPH::RegisterDefaultAllocator();
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = reportFailedCheck;)
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
    ~JoltSetup() { JPH::UnregisterTypes(); delete JPH::Factory::sInstance; JPH::Factory::sInstance = nullptr; }
};
void setUpJolt() { static const JoltSetup once; }
} // namespace

struct PhysicsWorld::Inside final : JPH::ContactListener {
    struct Item { JPH::BodyID body; Pose before; Thing thing; float size, buoyancy; }; // It floats if the buoyancy is above 1.

    const TerrainSystem& terrain;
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
    std::map<std::pair<Thing, int>, JPH::Ref<JPH::ShapeSettings>> relics;
    int nextItem = 1;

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

    explicit Inside(const TerrainSystem& t) : terrain(t) {}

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

    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& contact, JPH::ContactSettings&) override {
        const JPH::RVec3 at = contact.GetWorldSpaceContactPointOn1(0);
        const float speed = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(contact.mWorldSpaceNormal);
        if (speed < 3) return;
        const JPH::Vec3 n = contact.mWorldSpaceNormal;
        const std::lock_guard lock(impactLock); // Jolt calls this from several threads.
        if (impacts.size() < 64) impacts.push_back({Thing(a.GetUserData()), Thing(b.GetUserData()), global(at), {n.GetX(), n.GetY(), n.GetZ()}, speed});
    }
};

PhysicsWorld::PhysicsWorld(const TerrainSystem& terrain) {
    setUpJolt();
    in = std::make_unique<Inside>(terrain);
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
    ship.mMaxLinearVelocity = FlightController::MAX_SPEED * 1.01f; // Jolt stops at 500 m/s by default.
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

void PhysicsWorld::settle() {
    stream({});
    {
        std::unique_lock lock(in->groundLock);
        in->finished.wait(lock, [&] { return in->todo.empty() && !in->busy; });
    }
    in->addFinished();
    in->system.OptimizeBroadPhase();
}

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
    const JPH::Vec3 gravity = jolt(toFloat(normalize(at) * -GRAVITY));
    for (auto& [id, item] : in->items) {
        item.before = in->poseOf(item.body);
        if (item.buoyancy <= 0 || altitudeOf(item.before.place) > item.size * 2 || !in->bodies().IsActive(item.body)) continue;
        const Vec3d up = normalize(item.before.place);
        in->bodies().ApplyBuoyancyImpulse(item.body, in->local(up * PLANET_RADIUS), jolt(toFloat(up)), item.buoyancy, 0.6f, 0.25f, JPH::Vec3::sZero(), gravity, float(STEP));
    }
    in->system.SetGravity(gravity);
    in->bodies().SetLinearVelocity(in->ship, jolt(toFloat(velocity)));
    in->system.Update(float(STEP), 1, &in->allocator, &in->jobs);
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
    else if (thing == Thing::Pod) shape = new JPH::CapsuleShapeSettings(size * Props::POD_LENGTH, size);
    else if (thing == Thing::Mast) shape = new JPH::BoxShapeSettings(JPH::Vec3(size * Props::MAST_WIDTH, size, size * Props::MAST_WIDTH));
    else if (thing == Thing::Enemy) shape = new JPH::SphereShapeSettings(size);
    else if (thing == Thing::Wreck || thing == Thing::Ruin || thing == Thing::Arch) { // Hollow, so every wall counts.
        JPH::Ref<JPH::ShapeSettings>& made = in->relics[{thing, variant}]; // Made once, and then used in every size.
        if (!made) {
            const std::vector<Vector3> corners = (thing == Thing::Wreck ? Props::wreck(variant) : thing == Thing::Ruin ? Props::ruin(variant) : Props::arch(variant)).corners();
            JPH::TriangleList triangles;
            for (size_t i = 0; i + 2 < corners.size(); i += 3) triangles.push_back(JPH::Triangle(jolt(corners[i]), jolt(corners[i + 1]), jolt(corners[i + 2])));
            made = new JPH::MeshShapeSettings(std::move(triangles));
        }
        shape = new JPH::ScaledShapeSettings(made, JPH::Vec3::sReplicate(size));
    }
    else {
        JPH::Array<JPH::Vec3> points;
        for (const Vector3 p : thing == Thing::Spire ? Props::spirePoints(variant) : Props::rockPoints(variant)) points.push_back(jolt(Vector3Scale(p, size)));
        shape = new JPH::ConvexHullShapeSettings(points, 0.03f * size);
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
    in->items[in->nextItem] = {body, pose, thing, size, still || enemy ? 0.0f : thing == Thing::Pod ? 2.0f : cargo && variant == 0 ? 1.5f : cargo ? 0.6f : 0.4f};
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

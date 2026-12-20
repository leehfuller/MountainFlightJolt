#include "wreckage.h"

namespace {
constexpr double KEEP_RANGE = 3500;
constexpr int SCRAPS = 26;       // Small plates and beams that fly the furthest.
constexpr float COLD = 45;       // Seconds until nothing glows any more.
} // namespace

void Wreckage::explode(PhysicsWorld& physics, WorldObjects& objects, const ShipModel& ship, Vec3d place, const Pose& pose, Vec3d velocity, uint32_t seed) {
    for (const Piece& p : pieces) physics.remove(p.body); // Only the last wreck stays.
    pieces.clear();
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> part(-1, 1);
    // The wreck keeps some of the ship's speed, or it would be out of sight at once.
    const double fast = length(velocity);
    if (fast > 1) velocity = velocity * (std::min(fast * 0.6, 110.0) / fast);
    const Vec3d up = upFrom(place);
    const auto shapes = ship.pieces();
    const int hull = int(shapes.size()) - ShipModel::SCRAP_SHAPES;
    for (int i = 0; i < hull + SCRAPS; ++i) {
        const bool scrap = i >= hull;
        const int shape = scrap ? hull + i % ShipModel::SCRAP_SHAPES : i;
        const Vector3 any{part(random), part(random), part(random)};
        const Vector3 from = scrap ? Vector3{any.x * 6, any.y * 3, any.z * 15} : shapes[size_t(shape)].middle;
        const Vec3d off = toDouble(Vector3RotateByQuaternion(from, pose.turn));
        // Outwards from the middle, and up, because the ground throws the blast back.
        const Vec3d out = normalize(off + toDouble(any) * 4 + up * 0.5);
        const double push = scrap ? 26 + 30 * std::fabs(part(random)) : 13 + 9 * std::fabs(part(random));
        const Vec3d speed = velocity + out * push + up * (scrap ? 16.0 : 9.0);
        const float spin = scrap ? 9.0f : 2.2f;
        const int body = physics.addDebris({place + off, pose.turn}, shapes[size_t(shape)].half, toFloat(speed), {any.y * spin, any.z * spin, any.x * spin});
        if (body) pieces.push_back({body, shape, 0, scrap ? 5 + 4 * std::fabs(any.x) : 14 + 10 * std::fabs(any.y), 0});
    }
    objects.explode(place, toFloat(velocity), 1);
}

void Wreckage::update(PhysicsWorld& physics, WorldObjects& objects, Vec3d ship, float dt) {
    std::erase_if(pieces, [&](Piece& p) {
        p.age += dt;
        const Vec3d at = physics.pose(p.body, 1).place;
        if (length(at - ship) > KEEP_RANGE) { physics.remove(p.body); return true; }
        const bool air = heightOverMoon(at) > 100000 && altitudeOf(at) < 30000;
        if (p.age < p.burning && (p.puff -= dt) < 0 && (nearMoon(at) || altitudeOf(at) > 0)) { // Where there is no air it only glows.
            p.puff = 0.07f + 0.12f * p.age / p.burning;
            objects.burn(at, physics.velocityOf(p.body), (1 - p.age / p.burning) * (p.burning > 10 ? 1.0f : 0.45f), air);
        }
        return false;
    });
}

Vec3d Wreckage::middle(const PhysicsWorld& physics) const { return pieces.empty() ? Vec3d{} : physics.pose(pieces.front().body, 1).place; }

void Wreckage::draw(const PhysicsWorld& physics, const ShipModel& ship, const SceneView& view, const AtmosphereRenderer& air, float sunlight, double between) const {
    if (pieces.empty()) return;
    ship.beginPieces(view, air, sunlight);
    for (const Piece& p : pieces) {
        const Pose pose = physics.pose(p.body, between);
        const Vector3 at = view.relative(pose.place);
        if (Vector3Length(at) > 3000 || !view.sees(at, 10)) continue;
        const auto axis = [&](Vector3 v) { return view.frame.toLocal(toDouble(Vector3RotateByQuaternion(v, pose.turn))); };
        const bool wet = !nearMoon(pose.place) && altitudeOf(pose.place) < 0; // The sea puts it out.
        ship.drawPiece(p.shape, at, axis({1, 0, 0}), axis({0, 1, 0}), axis({0, 0, 1}), wet ? 0.0f : std::max(1 - p.age / COLD, 0.0f));
    }
    ship.endPieces();
}

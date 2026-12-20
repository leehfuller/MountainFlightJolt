// What every renderer needs to know about the current frame. Everything is drawn in metres relative to the camera, along
// the level axes of the place where the ship is, so numbers stay small and y points up.
#pragma once
#include "geometry.h"
#include "gpu.h"

struct City;

struct SceneView {
    Vec3d eye;             // The camera in planet space.
    LocalFrame frame;      // Axes that the scene is drawn in.
    Camera3D camera{};     // Relative to `eye`, so its position is always zero.
    Matrix viewProjection{};
    float coneCos = 0, coneSin = 1; // A cone that contains the whole screen.
    Vector3 forward{};
    Vector3 sun{};         // Direction of the sun along the axes of the frame.
    float time = 0;        // Seconds, for waves and wind.
    int width = 1, height = 1;
    Matrix shipShadow{};   // See ShipModel::castShadow().
    unsigned shipShadowMap = 0;
    const City* city = nullptr; // The nearest one. See CityRenderer::prepare().
    bool citySeen = false, citySunny = false; // Whether it is near enough to be seen, and whether its buildings cast shadows.
    Matrix cityShadow{};
    unsigned cityShadowMap = 0;

    Vector3 lampAt{}, lampDir{0, 0, 1}; // The ship's searchlight, for dark water.
    float lampPower = 0;
    bool underSea() const { return length(eye) < PLANET_RADIUS; }

    static SceneView make(Vec3d eye, const LocalFrame& frame, Camera3D camera, int width, int height, float time) {
        SceneView v;
        v.eye = eye; v.frame = frame; v.width = std::max(width, 1); v.height = std::max(height, 1); v.time = time;
        camera.target = Vector3Subtract(camera.target, camera.position);
        camera.position = {0, 0, 0};
        v.camera = camera;
        v.forward = Vector3Normalize(camera.target);
        const double aspect = double(v.width) / v.height;
        v.viewProjection = MatrixMultiply(MatrixLookAt(camera.position, v.forward, camera.up), MatrixPerspective(camera.fovy * DEG2RAD, aspect, 1.0, 1000.0));
        const float angle = std::atan(std::tan(camera.fovy * DEG2RAD / 2) * float(std::sqrt(1 + aspect * aspect)));
        v.coneCos = std::cos(angle); v.coneSin = std::sin(angle);
        v.sun = frame.toLocal(SUN_DIRECTION);
        return v;
    }
    Vector3 relative(Vec3d place) const { return frame.toLocal(place - eye); }
    bool sees(Vector3 centre, float radius) const {
        const float along = Vector3DotProduct(centre, forward);
        const float across = std::sqrt(std::max(Vector3LengthSqr(centre) - along * along, 0.0f));
        return across * coneCos - along * coneSin <= radius;
    }
    // The point on the screen where a place appears. Returns false if it is behind the viewer.
    bool onScreen(Vector3 p, Vector2& out) const {
        const Quaternion q = QuaternionTransform({p.x, p.y, p.z, 1}, viewProjection);
        if (q.w < 0.1f) return false;
        out = {(q.x / q.w * 0.5f + 0.5f) * float(width), (0.5f - q.y / q.w * 0.5f) * float(height)};
        return true;
    }
};

// Texture slots while drawing the scene.
enum Slot { SLOT_HEIGHT, SLOT_PARENT_HEIGHT, SLOT_SURFACE, SLOT_PARENT_SURFACE, SLOT_COVER, SLOT_DETAIL, SLOT_FOLIAGE = SLOT_DETAIL + 5,
            SLOT_CLIMATE, SLOT_REGION, SLOT_FEATURE, SLOT_SHIP_SHADOW, SLOT_AIR, SLOT_SUNLIGHT, SLOT_CLOUDS, SLOT_WEATHER,
            SLOT_WILD, SLOT_SETTLED, SLOT_BLOCKS, SLOT_CITY_SHADOW, SLOT_COUNT };

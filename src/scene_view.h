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
    Vector3 forward{}, right{}, up{};
    float wide = 1, tall = 1; // Half the width and height of what is seen at a distance of 1.
    Vector3 sun{};         // Direction of the sun along the axes of the frame.
    float time = 0;        // Seconds, for waves and wind.
    int width = 1, height = 1;             // Of the picture that the scene is drawn into, in pixels.
    int windowWidth = 1, windowHeight = 1; // Of the window. The scene may have fewer pixels, see Sharpness.
    Matrix shipShadow{};   // See ShipModel::castShadow().
    unsigned shipShadowMap = 0;
    const City* city = nullptr; // The nearest one. See CityRenderer::prepare().
    bool citySeen = false, citySunny = false; // Whether it is near enough to be seen, and whether its buildings cast shadows.
    Matrix cityShadow{};
    unsigned cityShadowMap = 0;
    unsigned citySkins = 0; // See city_skins.h.

    Vector3 lampAt{}, lampDir{0, 0, 1}; // The ship's searchlight, for dark water.
    float lampPower = 0;
    Vector3 lensAt{}, flameFrom{}, flameTo{}; // Where light is bent around the ring of an Eclipse, and the radius of that ring. 0 if there is none. Its engines burn along the line.
    float lensRadius = 0;
    bool underSea() const { return length(eye) < PLANET_RADIUS; }

    static SceneView make(Vec3d eye, const LocalFrame& frame, Camera3D camera, int windowWidth, int windowHeight, float scale, float time) {
        SceneView v;
        v.eye = eye; v.frame = frame; v.time = time;
        v.windowWidth = std::max(windowWidth, 1); v.windowHeight = std::max(windowHeight, 1);
        v.width = std::max(int(std::lround(float(v.windowWidth) * scale)), 1); v.height = std::max(int(std::lround(float(v.windowHeight) * scale)), 1);
        camera.target = Vector3Subtract(camera.target, camera.position);
        camera.position = {0, 0, 0};
        v.camera = camera;
        v.forward = Vector3Normalize(camera.target);
        const double aspect = double(v.windowWidth) / v.windowHeight;
        v.right = Vector3Normalize(Vector3CrossProduct(v.forward, camera.up));
        v.up = Vector3CrossProduct(v.right, v.forward);
        v.tall = std::tan(camera.fovy * DEG2RAD / 2);
        v.wide = v.tall * float(aspect);
        v.viewProjection = MatrixMultiply(MatrixLookAt(camera.position, v.forward, camera.up), MatrixPerspective(camera.fovy * DEG2RAD, aspect, 1.0, 1000.0));
        v.sun = frame.toLocal(SUN_DIRECTION);
        return v;
    }
    Vector3 relative(Vec3d place) const { return frame.toLocal(place - eye); }
    // Whether a ball is inside the four sides of what the screen shows, or touches them.
    bool sees(Vector3 centre, float radius) const {
        const float along = Vector3DotProduct(centre, forward);
        if (along < -radius) return false;
        const float x = std::fabs(Vector3DotProduct(centre, right)), y = std::fabs(Vector3DotProduct(centre, up));
        return x - along * wide <= radius * std::sqrt(1 + wide * wide) && y - along * tall <= radius * std::sqrt(1 + tall * tall);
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
            SLOT_WILD, SLOT_SETTLED, SLOT_BLOCKS, SLOT_CITY_SHADOW, SLOT_CITY_SKINS, SLOT_COUNT };

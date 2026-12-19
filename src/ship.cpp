#include "ship.h"
#include "ship_builder.h"
#include "ship_shaders.h"

#include "rlgl.h"

#include <stdexcept>
#include <string>

namespace {
constexpr float SHADOW_REACH = 23.0f; // Half the width of the shadow map in metres. It must contain the whole ship.
constexpr int SHADOW_SIZE = 2048;

Matrix rows(Vector3 x, Vector3 y, Vector3 z, Vector3 move) {
    return {x.x, x.y, x.z, move.x, y.x, y.y, y.z, move.y, z.x, z.y, z.z, move.z, 0, 0, 0, 1};
}
Matrix columns(const ShipAxes& a) { // The model's +X is the ship's left.
    return {-a.right.x, a.up.x, a.forward.x, 0, -a.right.y, a.up.y, a.forward.y, 0, -a.right.z, a.up.z, a.forward.z, 0, 0, 0, 0, 1};
}
void drawMesh(const Mesh& mesh) {
    rlEnableVertexArray(mesh.vaoId);
    rlDrawVertexArray(0, mesh.vertexCount);
    rlDisableVertexArray();
}
} // namespace

ShipModel::ShipModel() {
    const std::string path = std::string(GetApplicationDirectory()) + "assets/hull.png";
    plates = LoadTexture(path.c_str());
    if (plates.id == 0) throw std::runtime_error("Could not load " + path);
    GenTextureMipmaps(&plates);
    SetTextureFilter(plates, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(plates, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(plates, TEXTURE_WRAP_REPEAT);

    ShipBuilder body, exhaust;
    body.build();
    hull = body.upload();
    exhaust.buildFlames();
    flames = exhaust.upload();

    shader = LoadShaderFromMemory(SHIP_VERTEX_SHADER, SHIP_FRAGMENT_SHADER);
    shadowShader = LoadShaderFromMemory(SHIP_SHADOW_VERTEX_SHADER, SHIP_SHADOW_FRAGMENT_SHADER);
    if (shader.id == rlGetShaderIdDefault() || shadowShader.id == rlGetShaderIdDefault()) throw std::runtime_error("Could not compile a ship shader");

    shadowMap = rlLoadTextureDepth(SHADOW_SIZE, SHADOW_SIZE, false);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    shadowBuffer = rlLoadFramebuffer();
    rlFramebufferAttach(shadowBuffer, shadowMap, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
}

ShipModel::~ShipModel() {
    rlUnloadFramebuffer(shadowBuffer); // Also frees the shadow map.
    UnloadShader(shader);
    UnloadShader(shadowShader);
    UnloadMesh(hull);
    UnloadMesh(flames);
    UnloadTexture(plates);
}

void ShipModel::castShadow(const Camera3D& camera, Vector3 position, const ShipAxes& axes, Atmosphere& air) {
    const Vector3 sun = air.sunDirection, side = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, sun)), up = Vector3CrossProduct(sun, side);
    const Vector3 x = side * (1 / SHADOW_REACH), y = up * (1 / SHADOW_REACH);
    shadow = rows(x, y, sun * (-1 / SHADOW_REACH), {0, 0, 0});
    rlDrawRenderBatchActive();
    rlEnableFramebuffer(shadowBuffer);
    rlViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    rlEnableDepthTest();
    rlEnableDepthMask();
    rlClearScreenBuffers();
    rlDisableBackfaceCulling();
    SetShaderValueMatrix(shadowShader, GetShaderLocation(shadowShader, "axes"), columns(axes));
    SetShaderValueMatrix(shadowShader, GetShaderLocation(shadowShader, "shadow"), shadow);
    rlEnableShader(shadowShader.id);
    drawMesh(hull);
    rlDisableShader();
    rlEnableBackfaceCulling();
    rlDisableDepthTest();
    rlDisableFramebuffer();
    rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());

    // The ground works in metres relative to the camera and wants the third value to be metres behind the ship.
    const Vector3 fromShip = camera.position - position, z = sun * -1.0f;
    const auto shift = [&](Vector3 row) { return Vector3DotProduct(row, fromShip); };
    air.shipShadow = rows(x, y, z, {shift(x), shift(y), shift(z)});
    air.shipShadowMap = shadowMap;
}

void ShipModel::draw(const Camera3D& camera, Vector3 position, const ShipAxes& axes, const Atmosphere& air, float sunlight, float thrust) const {
    rlDrawRenderBatchActive();
    Matrix rotation = rlGetMatrixModelview();
    rotation.m12 = rotation.m13 = rotation.m14 = 0; // The shader works relative to the camera.
    const auto at = [this](const char* name) { return GetShaderLocation(shader, name); };
    const auto number = [&](const char* name, float value) { SetShaderValue(shader, at(name), &value, SHADER_UNIFORM_FLOAT); };
    const auto vector = [&](const char* name, Vector3 value) { SetShaderValue(shader, at(name), &value, SHADER_UNIFORM_VEC3); };
    const auto color = [&](const char* name, Color c) { vector(name, Vector3{float(c.r), float(c.g), float(c.b)} * (1.0f / 255)); };
    const auto slot = [&](const char* name, int value) { SetShaderValue(shader, at(name), &value, SHADER_UNIFORM_INT); };
    SetShaderValueMatrix(shader, at("viewProjection"), MatrixMultiply(rotation, rlGetMatrixProjection()));
    SetShaderValueMatrix(shader, at("axes"), columns(axes));
    SetShaderValueMatrix(shader, at("shadow"), shadow);
    vector("offset", position - camera.position);
    vector("sunDir", air.sunDirection);
    color("hazeColor", air.haze);
    color("skyColor", air.sky);
    number("time", air.time);
    number("sunlight", sunlight);
    number("thrust", thrust);
    number("opacity", 1);
    slot("plates", 0);
    slot("shadowMap", 1);
    rlActiveTextureSlot(1);
    rlEnableTexture(shadowMap);
    rlActiveTextureSlot(0);
    rlEnableTexture(plates.id);
    rlDisableBackfaceCulling();
    rlEnableShader(shader.id);
    drawMesh(hull);
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    rlEnableShader(shader.id);
    drawMesh(flames);
    EndBlendMode();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlDisableShader();
    rlActiveTextureSlot(1);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlDisableTexture();
}

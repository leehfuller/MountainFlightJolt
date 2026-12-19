#include "ship.h"
#include "ship_builder.h"
#include "ship_shaders.h"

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
} // namespace

ShipModel::ShipModel()
    : shader(SHIP_VERTEX_SHADER, SHIP_FRAGMENT_SHADER, "the ship"), shadowShader(SHIP_SHADOW_VERTEX_SHADER, SHIP_SHADOW_FRAGMENT_SHADER, "the ship's shadow") {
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

    shadowMap = rlLoadTextureDepth(SHADOW_SIZE, SHADOW_SIZE, false);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(shadowMap, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    shadowBuffer = rlLoadFramebuffer();
    rlFramebufferAttach(shadowBuffer, shadowMap, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
}

ShipModel::~ShipModel() {
    rlUnloadFramebuffer(shadowBuffer); // Also frees the shadow map.
    UnloadMesh(hull);
    UnloadMesh(flames);
    UnloadTexture(plates);
}

void ShipModel::castShadow(SceneView& view, Vector3 position, const ShipAxes& axes) {
    const Vector3 sun = view.sun, side = Vector3Normalize(Vector3CrossProduct(std::fabs(sun.y) < 0.99f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}, sun)), up = Vector3CrossProduct(sun, side);
    shadow = rows(Vector3Scale(side, 1 / SHADOW_REACH), Vector3Scale(up, 1 / SHADOW_REACH), Vector3Scale(sun, -1 / SHADOW_REACH), {0, 0, 0});
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    shadowShader.set("axes", columns(axes));
    shadowShader.set("shadow", shadow);
    drawVertices(hull);
    glEnable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // The ground works in metres relative to the camera and wants the third value to be metres behind the ship.
    const Vector3 z = Vector3Scale(sun, -1), x = Vector3Scale(side, 1 / SHADOW_REACH), y = Vector3Scale(up, 1 / SHADOW_REACH);
    const auto shift = [&](Vector3 row) { return -Vector3DotProduct(row, position); };
    view.shipShadow = rows(x, y, z, {shift(x), shift(y), shift(z)});
    view.shipShadowMap = shadowMap;
}

void ShipModel::draw(const SceneView& view, const AtmosphereRenderer& air, Vector3 position, const ShipAxes& axes, float sunlight, float thrust, bool flamesOnly) const {
    air.apply(shader, view);
    shader.set("axes", columns(axes));
    shader.set("shadow", shadow);
    shader.set("offset", position);
    shader.set("sunlight", sunlight);
    shader.set("thrust", thrust);
    shader.texture("plates", 0, plates.id);
    shader.texture("shadowMap", 1, shadowMap);
    if (flamesOnly) {
        drawVertices(flames); // After AtmosphereRenderer::drawSky().
        return;
    }
    glDisable(GL_CULL_FACE);
    drawVertices(hull);
    glEnable(GL_CULL_FACE);
}

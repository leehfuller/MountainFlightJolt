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

    ShipBuilder body, exhaust, bits, leg, foot, plank;
    body.build();
    hull = body.upload();
    for (const ShipBuilder::Piece& p : body.pieces()) ranges.push_back({p.first, p.count, p.middle, p.half, false});
    bits.buildScrap(SCRAP_SHAPES);
    scrap = bits.upload();
    for (const ShipBuilder::Piece& p : bits.pieces()) ranges.push_back({p.first, p.count, p.middle, p.half, true});
    leg.buildStrut();
    strut = leg.upload();
    foot.buildPad();
    pad = foot.upload();
    plank.buildRamp(std::hypot(Gear::RAMP_REACH, 12 + Gear::HINGE.y));
    ramp = plank.upload();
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
    for (const Mesh& m : {hull, flames, scrap, strut, pad, ramp}) UnloadMesh(m);
    UnloadTexture(plates);
}

std::vector<ShipModel::GearPart> ShipModel::gearParts(const Gear& gear) const {
    std::vector<GearPart> parts;
    if (gear.out > 0) {
        const float part = gear.out * gear.out * (3 - 2 * gear.out);
        for (int i = 0; i < Gear::LEGS; ++i) {
            const float top = i < 2 ? -3.8f : -2.4f, foot = Lerp(top - 1.0f, -gear.reach[i], part);
            const Vector3 at{Gear::FEET[i].x, foot, Gear::FEET[i].z};
            parts.push_back({&pad, at, MatrixIdentity()});
            parts.push_back({&strut, {at.x, foot + 0.6f, at.z}, MatrixScale(1, top - foot - 0.6f, 1)});
        }
    }
    if (gear.ramp > 0) parts.push_back({&ramp, Gear::HINGE, MatrixRotateX(-gear.slope * gear.ramp)});
    return parts;
}

void ShipModel::castShadow(SceneView& view, Vector3 position, const ShipAxes& axes, const Gear& gear, bool whole) {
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
    shadowShader.set("middle", Vector3{0, 0, 0});
    if (whole) {
        drawVertices(hull);
        for (const GearPart& p : gearParts(gear)) {
            shadowShader.set("axes", MatrixMultiply(p.turn, columns(axes)));
            shadowShader.set("middle", Vector3Transform(p.at, columns(axes)));
            drawVertices(*p.mesh);
        }
    }
    glEnable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // The ground works in metres relative to the camera and wants the third value to be metres behind the ship.
    const Vector3 z = Vector3Scale(sun, -1), x = Vector3Scale(side, 1 / SHADOW_REACH), y = Vector3Scale(up, 1 / SHADOW_REACH);
    const auto shift = [&](Vector3 row) { return -Vector3DotProduct(row, position); };
    view.shipShadow = rows(x, y, z, {shift(x), shift(y), shift(z)});
    view.shipShadowMap = shadowMap;
}

void ShipModel::draw(const SceneView& view, const AtmosphereRenderer& air, Vector3 position, const ShipAxes& axes, float sunlight, float thrust, const Gear& gear, bool flamesOnly, bool inTransit) const {
    air.apply(shader, view);
    shader.set("inTransit", int(inTransit));
    shader.set("axes", columns(axes));
    shader.set("shadow", shadow);
    shader.set("offset", position);
    shader.set("sunlight", sunlight);
    shader.set("thrust", thrust);
    shader.texture("plates", 0, plates.id);
    shader.texture("shadowMap", 1, shadowMap);
    shader.set("middle", Vector3{0, 0, 0});
    shader.set("broken", 0.0f);
    if (flamesOnly) {
        drawVertices(flames); // After AtmosphereRenderer::drawSky().
        return;
    }
    glDisable(GL_CULL_FACE);
    drawVertices(hull);
    for (const GearPart& p : gearParts(gear)) {
        shader.set("axes", MatrixMultiply(p.turn, columns(axes)));
        shader.set("middle", Vector3Transform(p.at, columns(axes)));
        drawVertices(*p.mesh);
    }
    glEnable(GL_CULL_FACE);
}

std::vector<ShipModel::Piece> ShipModel::pieces() const {
    std::vector<Piece> all;
    for (const Range& r : ranges) all.push_back({r.middle, r.half});
    return all;
}
void ShipModel::beginPieces(const SceneView& view, const AtmosphereRenderer& air, float sunlight) const {
    air.apply(shader, view);
    shader.set("sunlight", sunlight);
    shader.set("thrust", 0.0f);
    shader.texture("plates", 0, plates.id);
    shader.texture("shadowMap", 1, shadowMap);
    shader.set("inTransit", 0);
    shader.set("broken", 1.0f);
    glDisable(GL_CULL_FACE);
}
void ShipModel::drawPiece(int piece, Vector3 middle, Vector3 x, Vector3 y, Vector3 z, float heat) const {
    const Range& r = ranges[size_t(piece)];
    const Matrix axes{x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1};
    shader.set("axes", axes);
    shader.set("offset", middle);
    shader.set("middle", Vector3Scale(Vector3Transform(r.middle, axes), -1));
    shader.set("heat", heat);
    glBindVertexArray((r.scrap ? scrap : hull).vaoId);
    glDrawArrays(GL_TRIANGLES, r.first, r.count);
}
void ShipModel::endPieces() const { glEnable(GL_CULL_FACE); }

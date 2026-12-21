#include "shield.h"
#include "sky_shaders.h"

namespace {
const char* const SHIELD_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
uniform mat3 axes;
uniform vec3 offset;
out vec3 on, worldPos, normal;
void main() {
    const vec3 HALF = vec3(13.0, 10.5, 24.0);
    on = vertexPosition; worldPos = offset + axes * (on * HALF); normal = axes * normalize(on / HALF);
    gl_Position = project(worldPos);
}
)";
const char* const SHIELD_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 on, worldPos, normal;
uniform vec4 hits[4];    // Where it was hit, and seconds since then.
uniform float power, shown, collapse;
out vec4 finalColor;
// Distance to the edge of the nearest cell of a honeycomb.
float comb(vec2 p) {
    const vec2 S = vec2(1.0, 1.7320508); vec2 a = mod(p, S) - S * 0.5, b = mod(p + S * 0.5, S) - S * 0.5, g = dot(a, a) < dot(b, b) ? a : b;
    g = abs(g); return 0.5 - max(g.x, dot(g, normalize(S)));
}
void main() {
    vec3 n = normalize(normal), view = -normalize(worldPos), d = normalize(on);
    float rim = pow(1.0 - abs(dot(n, view)), 2.5), cells = 1.0 - smoothstep(0.01, 0.07, comb(vec2(atan(d.x, d.z) * 5.5, d.y * 6.0)));
    vec3 tint = mix(vec3(2.4, 0.25, 0.10), vec3(0.10, 0.95, 1.50), smoothstep(0.05, 0.55, power));
    float light = shown * (0.032 * rim + 0.019 * cells * (0.1 + rim));
    for (int i = 0; i < 4; ++i) { // Rings run out from every hit.
        float age = hits[i].w; if (age > 1.6) continue;
        float far = acos(clamp(dot(d, normalize(hits[i].xyz + 1e-4)), -1.0, 1.0)), fade = exp(-age * 3.0);
        light += 0.65 * fade * (exp(-pow((far - age * 2.4) * 5.0, 2.0)) * (0.35 + 1.1 * cells) + exp(-far * far * 7.0) * (0.5 + 1.2 * cells) * exp(-age * 2.0));
    }
    light += 0.65 * collapse * (cells * 0.7 + rim * 0.5) * step(0.35, textureLod(cloudNoise, vec3(d.xy * 0.6, time * 2.0), 0.0).g);
    if (light < 0.004) discard;
    finalColor = finishGlow(tint * light, worldPos);
}
)";
} // namespace

ShieldModel::ShieldModel() : shader(SHIELD_VERTEX_SHADER, SHIELD_FRAGMENT_SHADER, "the shield"), bubble(GenMeshSphere(1, 32, 48)) {}
ShieldModel::~ShieldModel() { UnloadMesh(bubble); }

void ShieldModel::draw(const Shield& s, const SceneView& view, const AtmosphereRenderer& air, Vector3 ship, const ShipAxes& axes) const {
    const float shown = s.protect > 0 ? std::min(s.protect, 1.0f) : 0.0f;
    if (shown <= 0 && s.collapse < 0.01f && s.hits[0].w > 1.6f) return;
    air.apply(shader, view);
    shader.set("axes", Vector3Scale(axes.right, -1), axes.up, axes.forward);
    shader.set("offset", ship);
    shader.set("hits", s.hits, Shield::HITS);
    shader.set("power", s.power);
    shader.set("shown", shown);
    shader.set("collapse", s.collapse);
    glDisable(GL_CULL_FACE);
    drawVertices(bubble);
    glEnable(GL_CULL_FACE);
}

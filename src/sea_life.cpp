#include "sea_life.h"
#include "sky_shaders.h"

#include <array>
#include <cstring>
#include <random>

namespace {
constexpr double SIGHT = 1000; // How far animals can be seen through the water.

const char* const SWIM_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;       // One unit long, with the nose at z = 0.5.
in vec3 vertexNormal;
in vec4 vertexColor;          // 1 for fins, from belly to back, from tail to nose.
uniform vec3 middle;          // Of the group, relative to the camera.
uniform mat3 level;           // Right, up and ahead for the group.
uniform vec3 shipAt;
uniform float spread, size, seed, seconds, speed;
uniform int kind;             // As in SeaLife::Kind.
out vec3 worldPos, normal, local;
out vec4 look;
flat out vec4 luck;
flat out vec3 sunShine, skyShine;
uint bits(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
vec3 dice(uint n) { uint id = uint(gl_InstanceID) * 5u + n + uint(seed * 65536.0) * 977u; return vec3(bits(id * 3u + 1u) >> 8, bits(id * 3u + 2u) >> 8, bits(id * 3u + 3u) >> 8) / 16777216.0; }
void main() {
    vec3 r = dice(0u), q = dice(1u), p = vertexPosition, n = vertexNormal; local = p; look = vertexColor; luck = vec4(r, q.x);
    float mine = size * (kind < 3 ? 0.65 + 0.7 * r.x : 0.8 + 0.4 * r.x), beat = seconds * (kind == 5 ? 0.9 : kind == 4 ? 1.5 : kind == 3 ? 2.6 : 7.5) * (0.85 + 0.3 * r.y) + r.z * 6.28;
    // Every animal has its own place in the group and wanders around it.
    vec3 home = normalize(r - 0.5 + 1e-3) * pow(q.x, 0.45) * spread * vec3(1.0, 0.42, 1.7);
    if (gl_InstanceID == 0 && kind >= 3) home = vec3(0.0);
    float slow = seconds * 0.35 + q.y * 6.28;
    home += vec3(sin(slow), 0.35 * sin(slow * 1.3 + 1.0), cos(slow * 0.8)) * spread * 0.16;
    vec3 ahead = normalize(vec3(cos(slow) * 0.22, 0.10 * cos(slow * 1.3 + 1.0), 1.0));
    if (kind == 6) { // Jellyfish pulse upwards and sink again.
        float pulse = sin(beat * 0.28); home.y += pulse * 0.4 * size; float bell = smoothstep(-0.1, 0.35, p.y);
        p.xz *= 1.0 + 0.16 * pulse * (1.0 - bell); p.x += (1.0 - bell) * 0.10 * sin(beat * 0.25 + p.y * 5.0 + r.y * 6.0) * max(-p.y, 0.0) * 1.5; ahead = vec3(0.0, 0.0, 1.0);
    } else if (kind == 4) p.y += sin(beat - abs(p.x) * 2.2) * abs(p.x) * abs(p.x) * 0.9; // Wings.
    else {
        float rear = 0.5 - p.z, wag = sin(beat - rear * 3.6) * rear * rear * (kind == 5 ? 0.16 : 0.20);
        if (kind == 5) p.y += wag; else p.x += wag; // Whales beat up and down.
    }
    vec3 place = level * home + middle, away = place - shipAt; float close = length(away);
    place += away / max(close, 1.0) * 46.0 * smoothstep(95.0, 12.0, close) * (kind == 5 ? 0.4 : 1.0); // Make way for the ship.
    vec3 z = normalize(level * ahead + away / max(close, 1.0) * 0.9 * smoothstep(95.0, 25.0, close)), x = normalize(cross(level[1], z)), y = cross(z, x);
    if (PLANET - radiusAt(place) < mine * 0.35) place -= level[1] * (mine * 0.35 - PLANET + radiusAt(place)); // Stay in the water.
    mat3 turn = mat3(x, y, z);
    worldPos = place + turn * p * mine; normal = turn * n;
    lightAt(radiusAt(place), dot(upAt(place), sunDir)); underClouds(place); sunShine = sunTint; skyShine = skyTint;
    gl_Position = project(worldPos);
}
)";
const char* const SWIM_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos, normal, local;
in vec4 look;
flat in vec4 luck;
flat in vec3 sunShine, skyShine;
uniform int kind;
uniform float seed, seconds;
out vec4 finalColor;
void main() {
    sunTint = sunShine; skyTint = skyShine;
    vec3 up = upAt(worldPos), view = -normalize(worldPos), n = normalize(normal), color, glow = vec3(0.0);
    if (dot(n, view) < 0.0) n = -n;
    float back = look.g, along = look.b, fin = look.r, shine = 0.25;
    float spots = textureLod(cloudNoise, local * 0.9 + luck.x, 0.0).g;
    if (kind == 0) { color = mix(vec3(0.62, 0.68, 0.72), vec3(0.06, 0.13, 0.22), smoothstep(0.45, 0.75, back)); color = mix(color, vec3(0.75, 0.62, 0.16), fin * 0.6); shine = 1.2; }
    else if (kind == 1) { // Reef fish: every school has its own colours.
        float hue = fract(seed * 7.0);
        vec3 a = hue < 0.2 ? vec3(0.90, 0.30, 0.03) : hue < 0.4 ? vec3(0.95, 0.72, 0.05) : hue < 0.6 ? vec3(0.04, 0.22, 0.80) : hue < 0.8 ? vec3(0.55, 0.10, 0.50) : vec3(0.10, 0.60, 0.55);
        vec3 b = hue < 0.2 ? vec3(0.85, 0.85, 0.82) : hue < 0.4 ? vec3(0.03, 0.03, 0.05) : hue < 0.6 ? vec3(0.95, 0.75, 0.08) : hue < 0.8 ? vec3(0.95, 0.60, 0.10) : vec3(0.90, 0.35, 0.25);
        color = mix(a, b, smoothstep(0.05, 0.25, sin(along * (12.0 + 10.0 * fract(seed * 31.0))) - 0.35)); color = mix(color, b, fin * 0.7); shine = 0.5;
    } else if (kind == 2) { // Lantern fish.
        color = vec3(0.035, 0.040, 0.060);
        glow = vec3(0.15, 0.95, 1.25) * smoothstep(0.35, 0.05, abs(fract(along * 9.0) - 0.5)) * smoothstep(0.42, 0.30, back) * (1.0 - fin) * (0.7 + 0.5 * sin(seconds * 2.0 + luck.y * 6.28));
    } else if (kind == 3) color = mix(vec3(0.60, 0.62, 0.60), vec3(0.115, 0.135, 0.150), smoothstep(0.38, 0.52, back + 0.10 * (spots - 0.5)));
    else if (kind == 4) { color = mix(vec3(0.72, 0.74, 0.74), vec3(0.018, 0.022, 0.032), smoothstep(0.42, 0.56, back)); color = mix(color, vec3(0.5), smoothstep(0.62, 0.72, spots) * step(0.5, back) * 0.5); }
    else if (kind == 5) { // Whales: pale grooves under the throat and scars on the back.
        float groove = smoothstep(0.35, 0.65, 0.5 + 0.5 * sin(atan(local.x, -local.y) * 46.0)) * smoothstep(0.50, 0.62, along) * smoothstep(0.50, 0.40, back);
        color = mix(vec3(0.42, 0.45, 0.46), vec3(0.060, 0.085, 0.110), smoothstep(0.30, 0.50, back + 0.16 * (spots - 0.5))) * (1.0 - 0.45 * groove) * (0.7 + 0.6 * spots);
        shine = 0.35;
    } else { // Jellyfish let light through, so part of their pixels stay empty.
        float rim = 1.0 - abs(dot(n, view)), cover = fin > 0.5 ? 0.45 : 0.22 + 0.75 * rim * rim;
        if (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) > cover) discard;
        vec3 tint = fract(seed * 5.0) < 0.5 ? vec3(0.95, 0.35, 0.75) : vec3(0.30, 0.70, 1.10);
        color = tint * 0.6 + 0.2; glow = tint * (0.10 + 0.38 * rim + 0.5 * smoothstep(0.65, 0.8, spots)) * (0.35 + 0.65 * smoothstep(0.0, 0.5, sin(seconds * 1.4 + luck.z * 6.28 + local.y * 5.0)));
    }
    vec3 sun = sunInWater(), level = vec3(n.x, dot(n, up), n.z);
    float net = textureLod(cloudNoise, worldPos * 0.0 + (camPlanet + toPlanet * worldPos) / 90.0 + seconds * 0.02, 0.0).g;
    vec3 light = lightOn(level, sun, max(dot(n, sun), 0.0) * (0.5 + net) + 0.15, 0.75 + 0.25 * level.y) + lampOn(worldPos, n, lampAt - worldPos);
    vec3 lit = color * light + (sunTint + skyTint * 0.6) * shine * pow(max(dot(n, normalize(view + sun)), 0.0), 24.0) * 0.5;
    lit += lampOn(worldPos, n, lampAt - worldPos) * shine * 0.3;
    finalColor = finish(lit + glow, worldPos);
}
)";

// Builds animals from rings around an axis along z, and fins. Normals are smoothed.
class BodyBuilder {
public:
    struct Ring { float z, wide, high, lift; };
    void body(const std::vector<Ring>& rings, int sides) {
        const int first = int(points.size());
        for (const Ring& r : rings) for (int i = 0; i <= sides; ++i) {
            const float a = 2 * PI * float(i) / float(sides), x = std::sin(a), y = -std::cos(a);
            add({x * r.wide, y * r.high + r.lift, r.z}, 0, y * 0.5f + 0.5f, r.z + 0.5f);
        }
        for (int r = 0; r + 1 < int(rings.size()); ++r) for (int i = 0; i < sides; ++i) {
            const int a = first + r * (sides + 1) + i, b = a + sides + 1;
            quad(a, a + 1, b, b + 1);
        }
    }
    void fin(Vector3 a, Vector3 b, Vector3 c, Vector3 d, float back) { // a and b are on the body.
        const int first = int(points.size());
        for (const Vector3 p : {a, b, c, d}) add(p, 1, back, p.z + 0.5f);
        quad(first, first + 1, first + 3, first + 2);
    }
    int add(Vector3 p, float fin, float back, float along) {
        const auto byte = [](float v) { return static_cast<unsigned char>(255 * std::clamp(v, 0.0f, 1.0f)); };
        points.push_back(p); colors.push_back({byte(fin), byte(back), byte(along), 255});
        return int(points.size()) - 1;
    }
    void quad(int a, int b, int c, int d) { for (const int i : {a, b, c, b, d, c}) indices.push_back(static_cast<unsigned short>(i)); }
    Mesh upload() const {
        std::vector<Vector3> normals(points.size(), Vector3{});
        for (size_t i = 0; i < indices.size(); i += 3) {
            const Vector3 a = points[indices[i]], b = points[indices[i + 1]], c = points[indices[i + 2]], n = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
            for (int k = 0; k < 3; ++k) normals[indices[i + size_t(k)]] = Vector3Add(normals[indices[i + size_t(k)]], n);
        }
        for (Vector3& n : normals) n = Vector3Normalize(n);
        Mesh mesh{};
        mesh.vertexCount = int(points.size());
        mesh.triangleCount = int(indices.size() / 3);
        const auto copy = [](const auto& from) { void* to = MemAlloc(unsigned(from.size() * sizeof(from[0]))); std::memcpy(to, from.data(), from.size() * sizeof(from[0])); return to; };
        mesh.vertices = static_cast<float*>(copy(points));
        mesh.normals = static_cast<float*>(copy(normals));
        mesh.colors = static_cast<unsigned char*>(copy(colors));
        mesh.indices = static_cast<unsigned short*>(copy(indices));
        UploadMesh(&mesh, false);
        return mesh;
    }

private:
    std::vector<Vector3> points;
    std::vector<Color> colors;
    std::vector<unsigned short> indices;
};

Mesh fishShape(float deep, float wide) {
    BodyBuilder b;
    b.body({{0.50f, 0.004f, 0.006f, 0}, {0.44f, wide * 0.55f, deep * 0.45f, 0}, {0.30f, wide, deep * 0.85f, 0}, {0.10f, wide, deep, 0}, {-0.12f, wide * 0.7f, deep * 0.75f, 0}, {-0.30f, wide * 0.3f, deep * 0.28f, 0}, {-0.36f, wide * 0.15f, deep * 0.18f, 0}}, 8);
    b.fin({0, deep * 0.16f, -0.34f}, {0, 0, -0.32f}, {0, deep * 1.05f, -0.50f}, {0, 0, -0.43f}, 0.7f);
    b.fin({0, 0, -0.32f}, {0, -deep * 0.16f, -0.34f}, {0, 0, -0.43f}, {0, -deep * 1.05f, -0.50f}, 0.3f);
    b.fin({0, deep * 0.80f, 0.16f}, {0, deep * 0.60f, -0.20f}, {0, deep * 1.45f, 0.02f}, {0, deep * 0.95f, -0.26f}, 0.8f);
    for (const float s : {-1.0f, 1.0f}) b.fin({s * wide * 0.9f, -deep * 0.2f, 0.24f}, {s * wide * 0.9f, -deep * 0.35f, 0.16f}, {s * (wide + 0.12f), -deep * 0.5f, 0.12f}, {s * (wide + 0.09f), -deep * 0.65f, 0.06f}, 0.5f);
    return b.upload();
}
Mesh sharkShape() {
    BodyBuilder b;
    b.body({{0.50f, 0.006f, 0.006f, 0.01f}, {0.45f, 0.035f, 0.030f, 0.008f}, {0.35f, 0.062f, 0.060f, 0}, {0.18f, 0.074f, 0.082f, 0}, {0.0f, 0.068f, 0.074f, 0}, {-0.18f, 0.044f, 0.048f, 0}, {-0.32f, 0.020f, 0.024f, 0}, {-0.40f, 0.010f, 0.014f, 0}}, 12);
    b.fin({0, 0.014f, -0.36f}, {0, 0, -0.42f}, {0, 0.17f, -0.50f}, {0, 0.13f, -0.51f}, 0.8f);
    b.fin({0, 0, -0.38f}, {0, -0.010f, -0.41f}, {0, -0.08f, -0.46f}, {0, -0.07f, -0.48f}, 0.6f);
    b.fin({0, 0.070f, 0.10f}, {0, 0.064f, -0.02f}, {0, 0.165f, -0.01f}, {0, 0.155f, -0.04f}, 0.9f);
    for (const float s : {-1.0f, 1.0f}) b.fin({s * 0.062f, -0.025f, 0.22f}, {s * 0.060f, -0.030f, 0.11f}, {s * 0.215f, -0.075f, 0.08f}, {s * 0.205f, -0.075f, 0.04f}, 0.8f);
    return b.upload();
}
Mesh mantaShape() {
    BodyBuilder b;
    constexpr int ACROSS = 20, ALONG = 8;
    for (int side = 0; side < 2; ++side) { // The top and the bottom of a flying wing.
        const int first = int((ACROSS + 1) * (ALONG + 1)) * side;
        for (int i = 0; i <= ACROSS; ++i) for (int j = 0; j <= ALONG; ++j) {
            const float x = float(i) / ACROSS * 2 - 1, out = std::fabs(x), s = float(j) / ALONG;
            const float front = 0.34f - 0.40f * std::pow(out, 1.6f) + 0.05f * std::exp(-out * out * 90), rear = -0.30f + 0.22f * std::pow(out, 0.7f) - 0.0f * out;
            const float thick = 0.075f * std::sqrt(std::max(1 - out, 0.0f)) * std::sin(PI * std::pow(s, 0.7f)) * (0.35f + 0.65f * std::exp(-out * out * 14));
            b.add({x * 0.72f, side ? -thick * 0.7f : thick, Lerp(rear, std::max(front, rear), s)}, 0, side ? 0.1f : 0.95f, s);
        }
        for (int i = 0; i < ACROSS; ++i) for (int j = 0; j < ALONG; ++j) { const int a = first + i * (ALONG + 1) + j; if (side) b.quad(a, a + ALONG + 1, a + 1, a + ALONG + 2); else b.quad(a, a + 1, a + ALONG + 1, a + ALONG + 2); }
    }
    for (const float s : {-1.0f, 1.0f}) b.fin({s * 0.07f, 0, 0.36f}, {s * 0.12f, 0, 0.33f}, {s * 0.075f, -0.02f, 0.47f}, {s * 0.10f, -0.02f, 0.46f}, 0.8f);
    b.fin({-0.008f, 0, -0.28f}, {0.008f, 0, -0.28f}, {-0.002f, 0.01f, -0.72f}, {0.002f, 0.01f, -0.72f}, 0.8f);
    return b.upload();
}
Mesh whaleShape() {
    BodyBuilder b;
    b.body({{0.50f, 0.010f, 0.012f, 0.012f}, {0.48f, 0.040f, 0.034f, 0.008f}, {0.42f, 0.068f, 0.060f, 0}, {0.32f, 0.088f, 0.086f, -0.006f}, {0.20f, 0.096f, 0.100f, -0.010f}, {0.06f, 0.092f, 0.098f, -0.006f}, {-0.08f, 0.074f, 0.080f, 0}, {-0.20f, 0.050f, 0.058f, 0.006f},
            {-0.31f, 0.028f, 0.038f, 0.010f}, {-0.40f, 0.014f, 0.024f, 0.012f}, {-0.45f, 0.010f, 0.012f, 0.012f}}, 20);
    for (const float s : {-1.0f, 1.0f}) {
        b.fin({0, 0.012f, -0.42f}, {0, 0.012f, -0.47f}, {s * 0.145f, 0.012f, -0.50f}, {s * 0.125f, 0.012f, -0.515f}, 0.9f);
        b.fin({s * 0.080f, -0.045f, 0.24f}, {s * 0.078f, -0.050f, 0.16f}, {s * 0.205f, -0.105f, 0.10f}, {s * 0.190f, -0.105f, 0.06f}, 0.8f);
    }
    b.fin({0, 0.074f, -0.13f}, {0, 0.060f, -0.20f}, {0, 0.100f, -0.19f}, {0, 0.092f, -0.21f}, 0.9f);
    return b.upload();
}
Mesh jellyShape() {
    BodyBuilder b;
    constexpr int SIDES = 18;
    const std::vector<Vector2> bell = {{0.02f, 0.40f}, {0.14f, 0.385f}, {0.25f, 0.33f}, {0.32f, 0.24f}, {0.35f, 0.12f}, {0.34f, 0.04f}, {0.29f, 0.03f}, {0.24f, 0.12f}, {0.05f, 0.24f}};
    for (const Vector2 p : bell) for (int i = 0; i <= SIDES; ++i) { const float a = 2 * PI * float(i) / SIDES, w = 1 + (p.y < 0.1f ? 0.05f * std::cos(a * 9) : 0.0f); b.add({std::cos(a) * p.x * w, p.y, std::sin(a) * p.x * w}, 0, p.y, 0.5f); }
    for (int r = 0; r + 1 < int(bell.size()); ++r) for (int i = 0; i < SIDES; ++i) { const int a = r * (SIDES + 1) + i; b.quad(a, a + 1, a + SIDES + 1, a + SIDES + 2); }
    for (int k = 0; k < 14; ++k) { // Arms and tentacles.
        const float a = float(k) * 2.39996f, reach = k < 4 ? 0.08f : 0.31f, wide = k < 4 ? 0.05f : 0.010f, length = k < 4 ? 0.65f : 0.9f + 0.25f * std::sin(float(k) * 5);
        const Vector3 side{-std::sin(a) * wide, 0, std::cos(a) * wide};
        int last = -1;
        for (int i = 0; i <= 8; ++i) {
            const float s = float(i) / 8, ruffle = k < 4 ? 0.03f * std::sin(s * 19 + float(k)) : 0.0f;
            const Vector3 p{std::cos(a) * (reach + ruffle), 0.08f - s * length, std::sin(a) * (reach + ruffle)};
            const int at = b.add(Vector3Subtract(p, Vector3Scale(side, 1 - 0.7f * s)), 1, 0.4f, 0.5f);
            b.add(Vector3Add(p, Vector3Scale(side, 1 - 0.7f * s)), 1, 0.4f, 0.5f);
            if (last >= 0) b.quad(last, last + 1, at, at + 1);
            last = at;
        }
    }
    return b.upload();
}
} // namespace

SeaLife::SeaLife() : shader(SWIM_VERTEX_SHADER, SWIM_FRAGMENT_SHADER, "sea animals") {
    shapes[SILVER] = fishShape(0.135f, 0.062f);
    shapes[REEF] = fishShape(0.26f, 0.062f);
    shapes[LANTERN] = fishShape(0.15f, 0.07f);
    shapes[SHARK] = sharkShape();
    shapes[MANTA] = mantaShape();
    shapes[WHALE] = whaleShape();
    shapes[JELLY] = jellyShape();
}
SeaLife::~SeaLife() { for (const Mesh& m : shapes) UnloadMesh(m); }

std::vector<SeaLife::Group> SeaLife::populate(const TerrainSystem& terrain, const Tile& tile, uint32_t worldSeed) const {
    const uint64_t id = tile.key.packed();
    std::mt19937 dice(uint32_t(id ^ id >> 24) * 2246822519u + worldSeed);
    const auto chance = [&] { return float(dice() >> 8) / 16777216.0f; };
    std::vector<Group> groups;
    const auto add = [&](Kind kind, int count, double path, double speed, float spread, float size, double low, double high) { // Between these shares of the depth.
        const double u = tile.key.u() + (chance() - 0.5) * FINEST_TILE, v = tile.key.v() + (chance() - 0.5) * FINEST_TILE;
        const float part = chance(), seed = chance(), start = chance() * 2 * PI;
        const Vec3d up = directionOf({tile.key.face, u, v});
        const LocalFrame f = LocalFrame::at(up, northAt(up));
        double floor = terrain.floorAt(up);
        for (int i = 0; i < 8; ++i) floor = std::max(floor, terrain.floorAt(up + (f.x * std::sin(i * PI / 4) + f.z * std::cos(i * PI / 4)) * (path / PLANET_RADIUS)));
        const double bottom = floor + spread * 0.45 + size * 0.5 + 3, top = -spread * 0.45 - size * 0.5 - 2;
        if (bottom > top) return; // Too shallow.
        groups.push_back({kind, count, up * (PLANET_RADIUS + bottom + (top - bottom) * (low + (high - low) * part)), path, speed * (chance() < 0.5f ? -1 : 1), spread, size, seed, start});
    };
    const double depth = -terrain.floorAt(directionOf({tile.key.face, tile.key.u(), tile.key.v()})), across = directionOf({tile.key.face, tile.key.u(), tile.key.v()}).y;
    if (depth < 8) return groups;
    const bool warm = std::fabs(across) < 0.72;
    if (warm && depth < 90) for (int i = 0; i < 5; ++i) add(REEF, 45 + int(chance() * 60), 30 + 60 * chance(), 5, 9 + 9 * chance(), 1.5f + 0.9f * chance(), 0.0, 0.5);
    if (depth < 420) for (int i = 0; i < 1 + int(chance() * 2.4f); ++i) add(SILVER, 170 + int(chance() * 260), 90 + 140 * chance(), 10, 20 + 20 * chance(), 2.0f + 0.9f * chance(), 0.35, 0.95);
    if (depth > 200) for (int i = 0; i < 2; ++i) add(LANTERN, 130 + int(chance() * 130), 60 + 90 * chance(), 5, 20 + 16 * chance(), 1.5f + 0.8f * chance(), 0.0, 0.45);
    if (chance() < 0.30f) add(SHARK, 1 + int(chance() * 3), 120 + 100 * chance(), 8, 22, 8 + 3 * chance(), 0.2, 0.8);
    if (warm && chance() < 0.28f) add(MANTA, 2 + int(chance() * 4), 130 + 100 * chance(), 7, 24, 11 + 3 * chance(), 0.4, 0.9);
    if (depth > 90 && chance() < 0.16f) add(WHALE, 1 + int(chance() * 2.5f), 260 + 160 * chance(), 8, 42, 34 + 8 * chance(), 0.45, 0.9);
    if (chance() < (depth > 200 ? 0.75f : 0.25f)) add(JELLY, 14 + int(chance() * 24), 30, 0.6, 38, 4 + 3.5f * chance(), depth > 200 ? 0.05 : 0.5, 0.8);
    return groups;
}

void SeaLife::draw(const TerrainSystem& terrain, uint32_t worldSeed, const SceneView& view, const AtmosphereRenderer& air, Vec3d ship, double seconds) {
    drawn = 0;
    const bool under = view.underSea();
    const double sight = under ? SIGHT : 420;
    if (altitudeOf(view.eye) > 250) return;
    std::erase_if(tiles, [&](const auto& entry) {
        const TileKey key{int(entry.first >> 40), int(entry.first >> 32 & 255), int(entry.first >> 16 & 65535), int(entry.first & 65535)};
        return length(directionOf({key.face, key.u(), key.v()}) * length(view.eye) - view.eye) > 5000;
    });
    bool ready = false;
    for (const Tile* tile : terrain.finestNear(view.eye, sight + 450)) {
        if (!tile->heights || tile->low > -8) continue;
        auto found = tiles.find(tile->key.packed());
        if (found == tiles.end()) found = tiles.emplace(tile->key.packed(), populate(terrain, *tile, worldSeed)).first;
        for (const Group& g : found->second) {
            const LocalFrame around = LocalFrame::at(g.middle, northAt(g.middle));
            const double angle = g.start + g.speed / g.path * seconds;
            const Vec3d place = g.middle + (around.x * std::sin(angle) + around.z * std::cos(angle)) * g.path;
            const Vector3 at = view.relative(place);
            const float reach = g.spread * 1.9f + g.size + 50;
            if (Vector3Length(at) > float(sight) + reach || !view.sees(at, reach) || (!under && altitudeOf(place) < -35)) continue;
            const Vec3d ahead = (around.x * std::cos(angle) - around.z * std::sin(angle)) * (g.speed < 0 ? -1 : 1), side = cross(around.y, ahead);
            if (!ready) { air.apply(shader, view); shader.set("shipAt", view.relative(ship)); shader.set("seconds", float(std::fmod(seconds, 3600.0))); glDisable(GL_CULL_FACE); ready = true; }
            shader.set("middle", at);
            shader.set("level", view.frame.toLocal(side), view.frame.toLocal(around.y), view.frame.toLocal(ahead));
            shader.set("spread", g.spread); shader.set("size", g.size); shader.set("seed", g.seed); shader.set("kind", int(g.kind));
            drawVertices(shapes[g.kind], g.count);
            ++drawn;
        }
    }
    if (ready) glEnable(GL_CULL_FACE);
}

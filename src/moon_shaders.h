// GLSL for the moon: its ground, its rocks, and the colonies that stand on it.
#pragma once
#include "machine_shaders.h"

// What lights the moon. There is no air, so shadows are nearly black, apart from a little light from the planet.
#define MOON_GLSL R"(
uniform vec3 moonUp;         // Away from the moon, at the ship.
uniform vec3 home;           // Direction of the planet,
uniform float homeLight;     // and how much of its lit side shows.
uniform vec4 lamps[16];      // Lamps of the nearest colony: where they are, relative to the camera, and how strong they are.
uniform int lampCount;
uniform sampler2DShadow colonyMap;
uniform mat4 colonyShadow;
uniform float colonyShadowOn;
const vec3 MOON_SUN = vec3(2.22, 2.12, 2.04);
float shadowOfColony(vec3 p) {
    if (colonyShadowOn <= 0.0) return 1.0;
    vec3 s = (colonyShadow * vec4(p, 1.0)).xyz; if (any(greaterThan(abs(s), vec3(0.998)))) return 1.0;
    s = s * 0.5 + 0.5; float light = 0.0; const float E = 1.0 / 4096.0; s.z -= 0.00035;
    for (int i = 0; i < 4; ++i) light += textureLod(colonyMap, vec3(s.xy + E * (vec2(i & 1, i >> 1) - 0.5), s.z), 0.0);
    return light / 4.0;
}
vec3 lampsOn(vec3 p, vec3 n) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < lampCount; ++i) {
        vec3 to = lamps[i].xyz - p; float d2 = dot(to, to); if (d2 > 14400.0) continue;
        sum += vec3(1.0, 0.80, 0.55) * lamps[i].w * max(dot(n, to / sqrt(d2)) * 0.85 + 0.15, 0.0) / (1.0 + d2 * 0.012) * smoothstep(14400.0, 3600.0, d2);
    }
    return sum;
}
vec3 dimLight(vec3 n, float open) { return (vec3(0.030, 0.034, 0.044) * (0.7 + 0.3 * dot(n, moonUp)) + vec3(0.17, 0.27, 0.44) * homeLight * max(dot(n, home) * 0.8 + 0.2, 0.0)) * open; }
float shipLamp(vec3 p, vec3 n) { // A cone of light ahead of the ship.
    if (lampPower <= 0.0) return 0.0;
    vec3 to = lampAt - p; float far = length(to), cone = smoothstep(0.80, 0.97, dot(-to / far, lampDir));
    return lampPower * cone * max(dot(n, to / far), 0.0) / (1.0 + far * far / 26000.0);
}
)"

static const char* const MOON_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL R"(
in vec4 vertexPosition;      // From the middle of the tile along the axes of planet space, and how much lower the coarser tile is.
uniform vec3 offset;         // The middle of the tile, relative to the camera.
uniform vec3 tileUp;
uniform vec3 anchor;         // The middle of the tile on the moon, without multiples of 4096 m.
uniform float tileReach, born; // Where the next coarser tile takes over, and how far this one has faded in.
out vec3 worldPos;
out vec3 metres;
out vec2 at;                 // 0 to 1 across the tile.
out float own;               // How much of this tile shows, and not of the coarser one.
const int N = 65;
void main() {
    int id = gl_VertexID, i = id % N, j = id / N;
    if (id >= N * N) { int edge = (id - N * N) / N, k = (id - N * N) % N; i = edge == 0 ? k : edge == 1 ? N - 1 : edge == 2 ? N - 1 - k : 0; j = edge == 0 ? 0 : edge == 1 ? k : edge == 2 ? N - 1 : N - 1 - k; }
    at = vec2(i, j) / float(N - 1);
    own = tileReach <= 0.0 ? 1.0 : min(clamp((tileReach - length(offset + vertexPosition.xyz * toPlanet)) / (0.3 * tileReach), 0.0, 1.0), born);
    vec3 p = vertexPosition.xyz - tileUp * vertexPosition.w * (1.0 - own);
    metres = anchor + p; worldPos = offset + p * toPlanet; // The same as transpose(toPlanet) * p.
    gl_Position = project(worldPos); gl_Position.z = min(gl_Position.z, gl_Position.w * 0.999999);
}
)";
static const char* const MOON_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL "in vec3 worldPos;" SHIP_SHADOW_GLSL MOON_GLSL R"(
in vec3 metres;
in vec2 at;
in float own;
uniform sampler2D shadingMap, parentMap;
uniform vec4 inParent;       // Where this tile is in the next coarser one.
uniform mat3 tileAxes, parentAxes; // Level axes of both, in the scene.
uniform vec3 siteAt, siteX, siteZ; // The nearest colony: relative to the camera, and its axes.
uniform vec2 site;           // Its reach and the radius of its road. 0 if there is none.
out vec4 finalColor;
const float PLACES = 129.0;
const mat3 FINE_TURN = mat3(1.0, 2.0, -1.0, -2.0, 1.0, 1.0, 1.0, 0.0, 2.0); // Whole numbers, like the one in main().
vec4 shadingAt(sampler2D map, vec2 p, mat3 axes, out vec3 n) {
    vec4 t = textureLod(map, (p * (PLACES - 1.0) + 0.5) / PLACES, 0.0); vec2 s = t.xy * 2.0 - 1.0;
    n = axes * vec3(s.x, sqrt(max(1.0 - dot(s, s), 0.0)), s.y); return t;
}
uint bits(ivec3 p) { uint h = uint(p.x) * 0x9e3779b1u ^ uint(p.y) * 0x85ebca6bu ^ uint(p.z) * 0x27d4eb2fu; h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
// Small craters that are not in the shape of the ground. Returns their slope, along the axes of planet space.
vec3 pits(vec3 m, float cell, out float fresh) {
    vec3 q = m / cell; ivec3 base = ivec3(floor(q - 0.5)); int wrap = int(4096.0 / cell) - 1; vec3 slope = vec3(0.0); fresh = 0.0;
    for (int i = 0; i < 8; ++i) {
        ivec3 c = base + ivec3(i & 1, (i >> 1) & 1, i >> 2); uint h = bits((c & wrap) + int(cell * 8.0) * 64); if ((h & 7u) > 4u) continue;
        vec3 to = q - (vec3(c) + 0.3 + 0.4 * vec3(float((h >> 6) & 255u), float((h >> 14) & 255u), float((h >> 22) & 255u)) / 255.0);
        float k = float((h >> 10) & 255u) / 255.0, size = 0.10 + 0.22 * k * k, d = length(to) / size; if (d > 1.6) continue;
        float deep = 0.35 + 0.65 * float((h >> 18) & 255u) / 255.0;
        slope += to / max(length(to), 1e-4) * deep * (d < 1.0 ? d * 0.75 * smoothstep(1.0, 0.85, d) : -0.28 * (1.6 - d) / 0.6 * smoothstep(1.0, 1.1, d));
        fresh += deep * smoothstep(1.6, 0.9, d) * smoothstep(0.75, 1.0, deep);
    }
    return slope;
}
// Noise that repeats every 4096 m, and its slope.
float dust(vec3 m, float size, float lod) { return textureLod(cloudNoise, m / size, lod).r; }
vec3 bumps(vec3 m, float size, float lod) {
    float h = dust(m, size, lod), e = size / 48.0;
    return (vec3(dust(m + vec3(e, 0, 0), size, lod), dust(m + vec3(0, e, 0), size, lod), dust(m + vec3(0, 0, e), size, lod)) - h) / e * size;
}
void main() {
    float dist = length(worldPos); vec3 view = -worldPos / dist, n, coarse;
    vec4 t = shadingAt(shadingMap, at, tileAxes, n);
    if (own < 1.0) { vec4 p = shadingAt(parentMap, inParent.xy + at * inParent.zw, parentAxes, coarse); t = mix(p, t, own); n = mix(coarse, n, own); }
    n = normalize(n);
    vec3 up = n, push = vec3(0.0); float bright = t.b, fresh = 0.0, f;
    float near = smoothstep(900.0, 250.0, dist), close = smoothstep(260.0, 60.0, dist), pixel = dist / screen.y;

    // Wheel tracks and trodden ground around a colony.
    float trodden = 0.0, track = 0.0;
    if (site.x > 0.0) {
        vec3 to = worldPos - siteAt; vec2 q = vec2(dot(to, siteX), dot(to, siteZ)); float r = length(q);
        if (r < site.y + 120.0) {
            float wander = (textureLod(cloudNoise, vec3(q / 90.0, 0.3), 0.0).r - 0.5) * 3.0, off = r - site.y - wander * 0.25;
            float grooves = max(smoothstep(0.55, 0.30, abs(abs(off) - 1.75)), 0.6 * smoothstep(0.55, 0.30, abs(abs(off - 5.0 - wander * 1.8) - 1.75)));
            for (int i = 0; i < 4; ++i) { // Roads that lead inwards.
                float a = float(i) * 1.5708 + 0.5; vec2 d = vec2(cos(a), sin(a)); float along = dot(q, d), across = dot(q, vec2(-d.y, d.x)) - 14.0 * sin(along * 0.023 + float(i)) - wander;
                grooves = max(grooves, smoothstep(0.55, 0.30, abs(abs(across) - 1.75)) * smoothstep(34.0, 60.0, along) * smoothstep(site.y + 2.0, site.y - 6.0, along));
            }
            track = grooves * smoothstep(700.0, 200.0, dist); trodden = smoothstep(site.y * 1.05, site.x * 0.35, r) * 0.6;
        }
    }
    if (near > 0.0) {
        push -= pits(metres, 8.0, f) * 1.1 * near * (1.0 - track); fresh += f * near;
        if (close > 0.0) { push -= pits(metres, 2.0, f) * 0.9 * close * (1.0 - trodden) * (1.0 - track); fresh += f * 0.6 * close; }
        push += bumps(metres, 16.0, clamp(log2(pixel * 40.0), 0.0, 4.0)) * 0.10 * near + (bumps(metres, 4.0, clamp(log2(pixel * 180.0), 0.0, 5.0)) * 0.04 + transpose(FINE_TURN) * bumps(FINE_TURN * metres, 8.0, clamp(log2(pixel * 220.0), 0.0, 5.0)) * 0.02) * close;
    }
    // Lumps of some ten metres. Two turned layers that come and go, so that their repetition does not show.
    float wide = smoothstep(9000.0, 2500.0, dist);
    if (wide > 0.0) {
        float lod = clamp(log2(pixel * 5.0), 0.0, 5.0), some = smoothstep(0.38, 0.62, dust(metres.zxy, 2048.0, 0.0)), other = smoothstep(0.40, 0.60, dust(metres.yzx, 1024.0, 0.0));
        mat3 turn = mat3(2.0, -1.0, 1.0, 1.0, 2.0, 0.0, -1.0, 1.0, 2.0); // Whole numbers, so that it still repeats every 4096 m.
        push += (transpose(turn) * bumps(turn * metres, 512.0, lod) * 0.035 * (0.25 + some) + bumps(metres, 128.0, lod) * 0.06 * other * some) * wide;
    }
    n = normalize(n - push * toPlanet * 0.55);

    float patchy = dust(metres, 512.0, 0.0) * 0.6 + dust(metres, 64.0, clamp(log2(pixel * 8.0), 0.0, 4.0)) * 0.4;
    vec3 color = mix(vec3(0.085, 0.084, 0.086), vec3(0.32, 0.307, 0.285), bright) * (0.78 + 0.44 * mix(0.5, patchy, smoothstep(30000.0, 4000.0, dist)));
    color *= 1.0 + 0.18 * min(fresh, 1.0); color = mix(color, color * 0.80, trodden); color *= 1.0 - 0.42 * track;
    if (close > 0.0) { float grit = 0.5 * dust(metres, 2.0, clamp(log2(pixel * 400.0), 0.0, 5.0)) + 0.5 * dust(FINE_TURN * metres, 4.0, clamp(log2(pixel * 450.0), 0.0, 5.0)); color *= mix(1.0, 0.76 + 0.48 * grit, close); }

    // Moon dust throws light back towards where it came from, so it stays bright to its edge.
    float sun = max(dot(n, sunDir), 0.0), look = max(dot(n, view), 0.0), back = 1.0 + 0.45 * exp(-acos(clamp(dot(view, sunDir), -1.0, 1.0)) * 4.0);
    float lit = t.a * smoothstep(-0.02, 0.05, dot(up, sunDir)) * shadowOfColony(worldPos + up * 0.15); if (dist < 3000.0) lit *= shadowOfShip();
    float facing = mix(sun, 1.45 * sun / (sun + look + 0.15), 0.55) * back;
    vec3 light = MOON_SUN * facing * lit + dimLight(n, 1.0) + MOON_SUN * 0.020 * lit;
    if (dist < 2500.0) light += lampsOn(worldPos, n) + vec3(1.0, 0.93, 0.80) * shipLamp(worldPos, n);
    finalColor = finish(color * light, worldPos);
}
)";

static const char* const MOON_ROCK_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec4 vertexTangent;       // Where the rock is in the tile, and its size.
uniform vec3 offset;
out vec3 worldPos;
out vec3 normal;
out vec3 local;
out float tone_;
void main() {
    vec4 rock = vertexTangent; float turn = fract(rock.x * 7.13 + rock.z * 3.7) * 6.2831853, c = cos(turn), s = sin(turn), tilt = fract(rock.y * 5.1 + rock.x) * 3.1, a = cos(tilt), b = sin(tilt);
    mat3 spin = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c) * mat3(1.0, 0.0, 0.0, 0.0, a, b, 0.0, -b, a);
    vec3 base = offset + rock.xyz * toPlanet; float shown = smoothstep(820.0, 520.0, length(base) / max(rock.w * 0.5, 0.35) * 0.5);
    local = vertexPosition; normal = spin * vertexNormal; worldPos = base + spin * (vertexPosition * vec3(1.0, 0.72, 1.0)) * rock.w * shown; tone_ = fract(rock.w * 91.7);
    gl_Position = project(worldPos);
}
)";
static const char* const MOON_ROCK_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL "in vec3 worldPos;" SHIP_SHADOW_GLSL MOON_GLSL R"(
in vec3 normal;
in vec3 local;
in float tone_;
uniform float ground;        // How much sunlight reaches the tile.
out vec4 finalColor;
void main() {
    vec3 n = normalize(normal + (vec3(textureLod(cloudNoise, local * 0.7, 0.0).r, textureLod(cloudNoise, local * 0.7 + 0.3, 0.0).r, textureLod(cloudNoise, local * 0.7 + 0.6, 0.0).r) - 0.5) * 1.4);
    float top = dot(n, moonUp); vec3 color = mix(vec3(0.19, 0.18, 0.17), vec3(0.34, 0.32, 0.29), tone_) * (0.6 + 0.7 * textureLod(cloudNoise, local * 1.9, 0.0).g);
    color = mix(color, vec3(0.24, 0.23, 0.215), smoothstep(0.45, 0.9, top) * 0.8);
    vec3 light = MOON_SUN * max(dot(n, sunDir), 0.0) * ground * shadowOfColony(worldPos) * shadowOfShip() + dimLight(n, 0.6 + 0.4 * top) + lampsOn(worldPos, n) + vec3(1.0, 0.93, 0.80) * shipLamp(worldPos, n);
    finalColor = finish(color * light, worldPos);
}
)";

static const char* const COLONY_FRAGMENT_SHADER = MACHINE_GLSL MOON_GLSL R"(
uniform float sunlight;      // How much reaches the colony.
uniform vec3 siteAt;         // The ground in its middle, relative to the camera.
// What a mirror shows: the sunlit ground, or the black sky with the planet in it.
vec3 spaceAround(vec3 dir, float soft) {
    float high = dot(dir, moonUp); vec3 ground = vec3(0.25, 0.24, 0.225) * (MOON_SUN * max(dot(moonUp, sunDir), 0.0) * sunlight * 0.9 + dimLight(moonUp, 1.0)) * (0.75 + 0.5 * textureLod(cloudNoise, dir * 0.8, 1.0).r);
    float past = acos(clamp(dot(dir, home), -1.0, 1.0)); vec3 sky = vec3(0.006, 0.007, 0.011) + vec3(0.10, 0.24, 0.55) * homeLight * smoothstep(0.19 + soft, 0.19 - soft, past) * 1.6;
    float sun = max(dot(dir, sunDir), 0.0);
    return mix(sky, ground, smoothstep(soft + 0.02, -soft - 0.02, high)) + MOON_SUN * sunlight * (pow(sun, 900.0) * 14.0 + pow(sun, 60.0) * 0.10);
}
void main() {
    sunTint = MOON_SUN; skyTint = vec3(0.05);
    int material = int(look.a * 32.0 + 0.5);
    vec3 view = -normalize(worldPos), n = normalize(normal), flat_ = normalize(cross(dFdx(worldPos), dFdy(worldPos)));
    if (dot(n, view) < 0.0) n = -n;
    if (dot(flat_, n) < 0.0) flat_ = -flat_;
    vec3 smooth_ = n;
    surface(material, n, view);

    // Dust settles on whatever faces up, and most of all where nobody walks.
    float open = look.r * look.r, top = dot(smooth_, moonUp), lies = grain(local * 0.55) * 0.55 + grain(local * 2.7) * 0.45;
    float dusty = smoothstep(0.35, 0.95, top) * smoothstep(0.42, 0.72, lies + 0.14 * look.r) * (material == 13 ? 0.3 : material == 28 || material == 24 ? 0.4 : 0.72);
    dusty += 0.35 * smoothstep(2.5, 0.0, dot(worldPos - siteAt, moonUp)) * lies; // Wheels and feet throw it against the lowest parts.
    if (dot(glow, vec3(1.0)) > 0.0 || material == 23) dusty *= 0.15;
    color = mix(color, vec3(0.225, 0.215, 0.20) * (0.8 + 0.4 * lies), min(dusty, 0.95)); metal *= 1.0 - dusty; mirror *= 1.0 - 0.9 * min(dusty, 1.0);

    float lit = sunlight * shadowOfColony(worldPos + smooth_ * 0.14), facing = max(dot(n, sunDir), 0.0);
    vec3 light = MOON_SUN * facing * lit + dimLight(n, open) + lampsOn(worldPos, n) * open + vec3(1.0, 0.93, 0.80) * shipLamp(worldPos, n);
    light += vec3(0.25, 0.24, 0.225) * MOON_SUN * sunlight * max(dot(moonUp, sunDir), 0.0) * (0.5 - 0.5 * dot(n, moonUp)) * open * 0.85; // From the bright ground.
    light += MOON_SUN * 0.05 * sunlight * open;
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, view), 0.0), 5.0); vec3 bounced = reflect(-view, n), half_ = normalize(view + sunDir);
    vec3 result = color * light * (1.0 - 0.8 * mirror);
    result += spaceAround(bounced, blur) * tint * (mirror + fresnel * (0.15 + mirror) * (1.0 - mirror)) * mix(open, 1.0, 0.3) * (1.0 - min(dusty, 1.0));
    result += MOON_SUN * tint * pow(max(dot(n, half_), 0.0), gloss) * gloss / 60.0 * lit * facing * (0.08 + 0.5 * metal) * (1.0 - min(dusty, 1.0));
    finalColor = finish(result + glow, worldPos);
}
)";

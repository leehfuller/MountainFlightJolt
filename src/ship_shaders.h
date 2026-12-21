// GLSL that draws the ship. Materials are numbered as in ShipBuilder (ship_builder.h).
#pragma once
#include "terrain_shaders.h"

// How old metal, paint and lamps look. Shared by the ship and everything in orbit. `paint` is 1 where a plate has yellow stripes.
// Needs WORLD_GLSL_COMMON, SCENE_GLSL and a sampler `plates` with the picture of the hull.
#define INDUSTRIAL_GLSL R"(
uniform sampler2D plates;
float grain(vec3 p) {
    float layer = floor(p.y), f = fract(p.y);
    float a = wrapNoise(p.xz + layer * vec2(17.3, 9.7), 256, 801u), b = wrapNoise(p.xz + (layer + 1.0) * vec2(17.3, 9.7), 256, 801u);
    return mix(a, b, f * f * (3.0 - 2.0 * f));
}
// Returns the light that it gives off.
vec3 weathered(int material, vec3 at, vec2 uv, vec4 look, float paint, out vec3 color, out float metal, out float gloss) {
    float coarse = grain(at * 0.9), fine = grain(at * 5.0), grit = grain(at * 17.0);
    float worn = coarse * 0.45 + fine * 0.35 + grit * 0.20;
    vec3 rust = mix(vec3(0.16, 0.050, 0.018), vec3(0.42, 0.135, 0.030), fine);
    vec3 yellow = vec3(0.60, 0.33, 0.035) * (0.75 + 0.4 * fine), glow = vec3(0.0);
    metal = 0.25; gloss = 24.0; color = vec3(0.0);
    if (material == 0) { // Painted armour plates.
        vec3 plate = pow(texture(plates, uv).rgb, vec3(2.0));
        color = plate * 1.35 * (0.66 + 0.5 * look.g) * (0.65 + 0.6 * coarse);
        color = mix(color, yellow * (0.5 + 1.6 * plate.g), paint * smoothstep(0.60, 0.50, worn));
        float rusty = smoothstep(0.655, 0.73, worn + 0.12 * (1.0 - look.r));
        color = mix(color, rust, rusty * 0.85);
        color = mix(color, vec3(0.45), smoothstep(0.72, 0.78, grit * 0.6 + fine * 0.4) * 0.5 * (1.0 - rusty)); // Bare scratches.
        color *= 0.75 + 0.35 * smoothstep(0.2, 0.6, grain(at * vec3(3.0, 0.35, 3.0)));                         // Streaks of grime.
        metal = 0.30 * (1.0 - rusty);
    } else if (material == 1) { // Pipes.
        color = mix(vec3(0.22, 0.225, 0.24), vec3(0.36, 0.36, 0.37), look.g) * (0.6 + 0.7 * coarse);
        float rusty = smoothstep(0.60, 0.72, worn);
        color = mix(color, rust, rusty * 0.8); metal = 0.65 * (1.0 - rusty); gloss = 70.0;
    } else if (material == 2) { // Dark machinery.
        color = vec3(0.045, 0.046, 0.050) * (0.6 + 1.2 * look.g) * (0.7 + 0.6 * fine);
        color = mix(color, rust * 0.7, smoothstep(0.62, 0.74, worn) * 0.6);
    } else if (material == 3) { // Girders.
        color = mix(vec3(0.075, 0.075, 0.080), rust * 0.8, smoothstep(0.52, 0.66, worn));
    } else if (material == 4) { // Rusty joints.
        color = mix(vec3(0.34, 0.105, 0.028), vec3(0.11, 0.075, 0.060), smoothstep(0.45, 0.65, worn));
        metal = 0.05;
    } else if (material == 5) { // Yellow paint.
        color = mix(yellow * 1.15, rust, smoothstep(0.56, 0.64, worn)); gloss = 40.0;
    } else if (material == 8) glow = vec3(3.2, 2.7, 1.9);                                           // Lamps.
    else if (material == 9) glow = vec3(2.8, 0.12, 0.06) * (0.15 + step(0.5, fract(time * 0.8)));   // Beacon.
    else { color = vec3(0.50, 0.50, 0.48) * (0.8 + 0.3 * fine); gloss = 60.0; }                     // White radome.
    return glow;
}
)"

static const char* const SHIP_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;        // Open sky, random value, markings, material.
uniform mat4 axes;
uniform vec3 offset;        // Ship position relative to the camera.
uniform vec3 middle;        // Of this part, relative to the ship.
uniform float thrust;
out vec3 local;
out vec3 turnedPos;         // Relative to the ship, in world directions.
out vec3 normal;
out vec2 uv;
out vec4 look;
void main() {
    local = vertexPosition;
    if (vertexColor.a > 0.95) local.z -= vertexTexCoord.x * (3.0 + 24.0 * thrust); // Exhaust flames stretch.
    turnedPos = middle + mat3(axes) * local;
    normal = mat3(axes) * vertexNormal;
    uv = vertexTexCoord;
    look = vertexColor;
    gl_Position = project(turnedPos + offset);
}
)";

static const char* const SHIP_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL INDUSTRIAL_GLSL R"(
in vec3 local;
in vec3 turnedPos;
in vec3 normal;
in vec2 uv;
in vec4 look;
uniform vec3 offset;
uniform sampler2D shadowMap;
uniform mat4 shadow;
uniform float sunlight;
uniform bool inTransit;
uniform float thrust;
uniform float broken, heat; // 1 for a piece of a wreck, and how much it still glows.
out vec4 finalColor;

float selfShadow(vec3 n) {
    if (broken > 0.5) return 1.0;
    vec3 s = (shadow * vec4(turnedPos + n * 0.12, 1.0)).xyz;
    float depth = s.z * 0.5 + 0.5 - 0.0015, lit = 0.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
        lit += step(depth, textureLod(shadowMap, s.xy * 0.5 + 0.5 + vec2(x, y) * 0.0007, 0.0).r);
    return lit / 9.0;
}
void main() {
    if (inTransit) { sunTint = vec3(2.2, 2.1, 2.0); skyTint = vec3(0.17, 0.25, 0.42); }
    else { lightAt(radiusAt(offset), dot(upAt(offset), sunDir)); underClouds(offset); }
    int material = int(look.a * 12.0 + 0.5);
    vec3 view = -normalize(turnedPos + offset), n = normalize(normal);
    if (dot(n, view) < 0.0) n = -n;
    vec3 teal = vec3(0.10, 1.35, 1.20);
    if (material == 12) { // Exhaust: brightest at the nozzle and in the middle of the flame.
        float core = 0.22 + 0.78 * pow(abs(dot(n, view)), 1.5), away = 1.0 - uv.x;
        float flicker = 0.85 + 0.15 * sin(time * 47.0 + uv.x * 19.0) * sin(time * 31.0 - uv.x * 7.0);
        vec3 flame = mix(teal, vec3(0.8, 1.5, 1.5), core * away) * core * away * away * flicker * (0.25 + 0.85 * thrust);
        finalColor = inTransit ? vec4(tone(flame), 0.0) : finishGlow(flame, turnedPos + offset);
        return;
    }

    float paint = 0.0, metal = 0.25, gloss = 24.0;
    vec3 color = vec3(0.0), glow = vec3(0.0);
    if (material == 0) {
        float upwards = abs(normalize(cross(dFdx(local), dFdy(local))).y);
        if (look.b > 0.75) { // Slanted warning stripes on the nose.
            float q = abs(local.x) - 0.75 * (19.0 - local.z);
            paint = max(step(0.35, q) * step(q, 1.25), step(-1.30, q) * step(q, -0.20)) * step(1.0, abs(local.x)) * step(10.6, local.z) * step(0.55, upwards);
        } else if (look.b > 0.25) { // And around the engines.
            float a = atan(local.y, abs(local.x) - 5.3) / 6.2831853;
            paint = step(fract(a * 5.0 + local.z * 0.42), 0.48) * step(-15.6, local.z) * step(local.z, -13.9);
        }
    }
    if (material == 6) { // Bridge windows, lit from inside by screens.
        vec2 pane = local.xz * 1.6 + local.y * 2.3;
        float screens = smoothstep(0.50, 0.78, grain(vec3(pane.x * 1.7, floor(local.y * 5.0), pane.y * 1.7)));
        glow = vec3(0.015, 0.20, 0.19) * (0.5 + 0.8 * grain(local * 0.9)) + teal * 0.55 * screens;
        color = vec3(0.010, 0.030, 0.032); metal = 1.0; gloss = 220.0;
    } else if (material == 7) { // Engine glow.
        float flicker = 0.92 + 0.08 * sin(time * 40.0 + local.x);
        float throat = look.b * smoothstep(2.0, 0.6, length(vec2(abs(local.x) - 5.3, local.y)));
        glow = mix(teal * 0.75, vec3(0.45, 1.6, 1.5), throat) * (0.55 + 1.6 * thrust * throat + 0.45 * thrust) * flicker;
    } else glow = weathered(material, local, uv, look, paint, color, metal, gloss);

    if (broken > 0.5) { // Burnt, with embers along its torn edges. Nothing in it has any power.
        float soot = grain(local * 0.45 + 3.0), ember = smoothstep(0.56, 0.78, grain(local * 1.3 + vec3(0.0, time * 0.25, 0.0))) * smoothstep(0.35, 0.65, soot);
        color = mix(color, vec3(0.012, 0.011, 0.010), smoothstep(0.25, 0.60, soot) * 0.88); metal *= 0.5;
        glow = vec3(3.6, 0.62, 0.07) * ember * heat * heat;
    }
    float lit = sunlight * (inTransit ? 1.0 : selfShadow(n)), open = look.r * look.r;
    vec3 middle = normalize(view + sunDir), bounced = reflect(-view, n);
    float facing = max(dot(n, sunDir), 0.0);
    vec3 light = lightOn(n, sunDir, facing * lit, open) + skyTint * 0.5 * open; // Extra sky light keeps the shaded stern readable.
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, view), 0.0), 5.0);
    vec3 around = skyTint * mix(vec3(0.47, 0.37, 0.21), mix(vec3(1.97, 1.70, 1.32), vec3(0.44, 0.75, 0.92), clamp(bounced.y * 1.4, 0.0, 1.0)), smoothstep(-0.25, 0.10, bounced.y));
    vec3 result = color * light * (1.0 - metal * 0.4);
    result += around * open * (metal * 0.45 * (material == 6 ? vec3(0.6) : color * 1.8) + fresnel * (material == 6 ? 0.8 : 0.22));
    result += sunTint * pow(max(dot(n, middle), 0.0), gloss) * gloss / 60.0 * lit * facing * (0.08 + 0.5 * metal);
    if (material == 8 && broken < 0.5) glow += vec3(9.0, 8.0, 6.0) * min(lampPower, 1.0); // The searchlights.
    finalColor = inTransit ? vec4(tone(result + glow), 1.0) : finish(result + glow, turnedPos + offset);
}
)";

static const char* const SHIP_SHADOW_VERTEX_SHADER = R"(#version 330
in vec3 vertexPosition;
uniform mat4 axes;
uniform mat4 shadow;
uniform vec3 middle;
void main() { gl_Position = shadow * vec4(middle + mat3(axes) * vertexPosition, 1.0); }
)";
static const char* const SHIP_SHADOW_FRAGMENT_SHADER = R"(#version 330
void main() {}
)";

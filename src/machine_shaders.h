// GLSL for machines in orbit and on the moon. Materials are numbered as in IndustrialBuilder and MachineBuilder.
#pragma once
#include "ship_shaders.h"

static const char* const MACHINE_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;        // Open sky, random value, markings, material.
uniform mat3 axes;          // Of the part, with its size.
uniform vec3 offset;        // Of the part, relative to the camera.
out vec3 local;
out vec3 worldPos;
out vec3 normal;
out vec2 uv;
out vec4 look;
void main() {
    local = vertexPosition; uv = vertexTexCoord; look = vertexColor;
    worldPos = offset + axes * local; normal = axes * vertexNormal;
    gl_Position = project(worldPos);
}
)";

// The start of their fragment shaders. surface() works out what a material looks like; the shader that uses it must define spaceAround(),
// which says what a mirror shows in a direction.
#define MACHINE_GLSL WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL INDUSTRIAL_GLSL R"(
in vec3 local;
in vec3 worldPos;
in vec3 normal;
in vec2 uv;
in vec4 look;
uniform mat3 axes;
uniform float size;        // Metres for one unit.
out vec4 finalColor;
float chance(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
vec3 spaceAround(vec3 dir, float blur);
uniform float landing;      // 1 while the ship is close to a landing platform.
vec3 color = vec3(0.0), glow = vec3(0.0), tint = vec3(1.0);
float metal = 0.25, gloss = 24.0, mirror = 0.0, blur = 0.25;
void surface(int material, inout vec3 n, vec3 view) {
    vec3 teal = vec3(0.10, 1.35, 1.20), at = local * size; // Rust and scratches have the same size on all of them.
    float dist = length(worldPos);
    vec2 q = uv * 5.0;                                                                         // In units along the surface.

    if (material == 0 || material == 1) {
        float paint = 0.0;
        if (look.b > 0.75) paint = step(fract((q.x + q.y) * 0.55), 0.48);                      // Slanted stripes,
        else if (look.b > 0.5) paint = step(0.18, chance(floor(q * 1.6)) + 0.3 * look.g);      // plain yellow that has come off in places,
        else if (look.b > 0.25) paint = step(0.56, grain(local * 0.35 + look.g * 5.0));        // or only what is left of it.
        glow = weathered(material, at, uv * (size > 2.0 ? 2.2 : 1.0), look, paint, color, metal, gloss);
        mirror = 0.10 * metal;
    } else if (material <= 11) { glow = weathered(material, at, uv, look, 0.0, color, metal, gloss); if (material == 10) mirror = 0.25; }
    else if (material == 13) { // Solar cells: dark blue glass with fine silver lines.
        vec2 cell = fract(q * 1.45), line = abs(cell - 0.5), width = fwidth(q * 1.45) * 0.7, fine = abs(fract(q * vec2(1.45, 11.6)) - 0.5);
        float frame = max(smoothstep(0.455 - width.x, 0.475, line.x), smoothstep(0.455 - width.y, 0.475, line.y)), wires = smoothstep(0.40, 0.5, fine.y) * smoothstep(0.35, 0.1, fwidth(q.y * 11.6));
        float tone = chance(floor(q * 1.45) + floor(look.g * 50.0));
        color = mix(mix(vec3(0.010, 0.016, 0.062), vec3(0.018, 0.032, 0.11), tone) * (0.8 + 0.4 * grain(at)), vec3(0.30, 0.31, 0.34), max(frame, wires * 0.35));
        n = normalize(n + 0.012 * axes * (vec3(tone, chance(floor(q * 1.45) + 9.0), 0.5) - 0.5) / size);
        mirror = 0.22; blur = 0.02; gloss = 420.0; metal = 0.8; tint = vec3(0.55, 0.70, 1.0);
    } else if (material == 14) { // Gold foil with creases.
        vec3 tilt = vec3(0.0); float seam = 0.0;
        for (int k = 0; k < 2; ++k) { // Two sizes of flat pieces, each tilted in its own way.
            vec2 c = q * (k == 0 ? 1.1 : 3.1) + float(k) * 17.0 + 0.35 * vec2(grain(at * 0.9), grain(at * 0.9 + 5.0)), id = floor(c), best = id; float first = 9.0, second = 9.0;
            for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
                vec2 other = id + vec2(x, y); float d = length(other + vec2(chance(other), chance(other + 31.0)) - c);
                if (d < first) { second = first; first = d; best = other; } else second = min(second, d);
            }
            tilt += (vec3(chance(best + 3.0), chance(best + 5.0), chance(best + 7.0)) - 0.5) * (k == 0 ? 1.1 : 0.7); seam += smoothstep(0.10, 0.0, second - first) * 0.5;
        }
        n = normalize(n + axes * tilt / size);
        color = vec3(0.60, 0.27, 0.035) * (1.0 - 0.45 * seam); tint = vec3(1.0, 0.60, 0.17); mirror = 0.55; blur = 0.10; gloss = 60.0; metal = 1.0;
)" R"(
    } else if (material == 15) { // The dish: a woven grid in a frame of ribs.
        float r = length(local.xz), angle = atan(local.z, local.x) / 6.2831853, ring = floor(r / 3.2), parts = 24.0 * max(ring, 1.0);
        vec2 net = vec2(r * 3.2, angle * 190.0 * max(floor(r / 2.4) / 2.0, 1.0)), gap = abs(fract(net) - 0.5); float far = max(fwidth(net.x), min(fwidth(net.y), 4.0));
        float hole = smoothstep(0.30, 0.22, max(gap.x, gap.y)), panel = chance(vec2(ring, floor(angle * parts)));
        float seam = max(smoothstep(0.47, 0.5, abs(fract(r / 3.2) - 0.5)), smoothstep(0.5 - 0.012 * parts / max(r, 1.0), 0.5, abs(fract(angle * parts) - 0.5)));
        bool open_ = panel > 0.34 && seam < 0.1;
        if (open_ && hole > 0.5 && far < 0.8) discard;
        float worn = grain(at * 0.5) * 0.6 + grain(at * 3.0) * 0.4;
        color = mix(vec3(0.42, 0.36, 0.27), vec3(0.24, 0.17, 0.11), smoothstep(0.45, 0.70, worn)) * (0.75 + 0.35 * panel) * (open_ ? 1.0 - 0.45 * smoothstep(0.5, 1.2, far) : 1.0);
        color = mix(color, vec3(0.30, 0.10, 0.03), seam * 0.6); metal = 0.15;
    } else if (material == 16) { // The lens: coated glass over rings that go down into the dark.
        vec3 inner = normalize(transpose(axes) * view), axis = vec3(0.0, 0.0, 1.0); vec2 c = local.xy;
        float deep = 0.0;
        for (int i = 1; i <= 5; ++i) { vec2 p = c - inner.xy / max(inner.z, 0.25) * float(i) * 1.5; float r = length(p), rim = 5.0 - 0.55 * float(i); deep += smoothstep(0.10, 0.0, abs(r - rim)) * (0.75 - 0.12 * float(i)); if (r > rim) break; }
        float facing = max(dot(n, view), 0.0);
        glow = (vec3(0.006, 0.030, 0.040) + vec3(0.01, 0.20, 0.22) * deep) * (0.5 + 0.5 * sunTint);
        tint = mix(vec3(0.35, 0.85, 1.05), vec3(0.95, 0.45, 1.15), smoothstep(0.95, 0.45, facing)); mirror = 0.55; blur = 0.0; gloss = 700.0; metal = 1.0;
        vec3 ghost = spaceAround(reflect(-view, normalize(n + axes * vec3(-c, 0.0) * 0.085 / size)), 0.02); glow += ghost * vec3(0.10, 0.22, 0.30); // A second, smaller picture from a glass further in.
    } else if (material == 17) { // Rows of windows, some of them lit.
        vec2 w = q * vec2(1.9, 2.2), id = floor(w), in_ = abs(fract(w) - 0.5), block = floor(w / vec2(6.0, 1.0));
        float room = chance(id + look.g * 91.0), flat_ = chance(block + look.g * 37.0), pane = smoothstep(0.36, 0.30, in_.x) * smoothstep(0.32, 0.26, in_.y) * step(0.5, mod(id.x, 8.0)), lit = step(0.34, room) * step(0.22, flat_);
        weathered(2, at, uv, vec4(look.r, 0.7, 0.0, 0.0), 0.0, color, metal, gloss); color *= 1.4;
        vec3 lamp = mix(vec3(1.65, 0.60, 0.12), vec3(1.6, 1.25, 0.72), step(0.85, chance(id + 3.0))) * (0.45 + 0.75 * chance(id + 7.0));
        float near = smoothstep(1.3, 0.35, max(fwidth(w.x), fwidth(w.y)));                     // Far away, the windows run together.
        glow = lamp * mix(0.13, pane, near) * mix(0.55, lit, near) * 1.25; color *= 1.0 - 0.8 * pane * near; mirror = 0.12 * pane; blur = 0.03;
    } else if (material == 18) { // Screens and lit slots.
        vec2 w = at.xz * 2.1 + at.y * vec2(1.3, 2.4); float on = step(0.30, chance(floor(w * vec2(2.0, 2.6)) + floor(time * 0.4 + look.g * 9.0)));
        glow = teal * (0.30 + 0.95 * on * smoothstep(0.48, 0.30, abs(fract(w.x * 2.0) - 0.5)));
    } else if (material == 19) { color = vec3(0.46, 0.47, 0.49) * (0.8 + 0.3 * grain(at * 0.8)); mirror = 0.85; blur = 0.015; gloss = 500.0; metal = 1.0; } // Polished steel.
    else if (material == 20) { color = vec3(0.030, 0.031, 0.034) * (0.6 + 0.8 * grain(at * 2.0)) * (0.5 + 0.5 * step(0.4, fract(q.x * 4.0))); metal = 0.4; }  // Cooling fins.
    else if (material == 21) glow = vec3(4.0, 0.25, 0.12) * (0.2 + step(0.5, fract(time * 0.5)));
    else if (material == 22) glow = vec3(0.2, 3.6, 0.9) * (0.2 + step(0.5, fract(time * 0.5)));
)" R"(
    else if (material == 23) { // Panoramic windows: a dim room with screens behind dark glass.
        vec3 inner = normalize(transpose(axes) * view); vec2 room = local.xz * 0.55 - inner.xz / max(abs(inner.y) + 0.4, 0.3) * 1.2;
        float screens = smoothstep(0.52, 0.74, grain(vec3(room.x * 1.9, floor(at.y * 2.2), room.y * 1.9) + 3.0)), people = smoothstep(0.62, 0.66, grain(vec3(room.x * 1.1, 4.0, room.y * 1.1)));
        glow = (teal * (0.16 + 0.10 * grain(at * 0.4)) + teal * 0.55 * screens + vec3(0.85, 0.42, 0.12) * 0.5 * smoothstep(0.70, 0.78, grain(vec3(room * 0.7, 9.0).xzy))) * (1.0 - 0.75 * people);
        color = vec3(0.010, 0.026, 0.030); mirror = 0.16; blur = 0.01; gloss = 400.0; metal = 1.0;
    } else if (material == 24) { // Steel grating.
        vec2 g = q * 3.4, hole = abs(fract(g) - 0.5), w = fwidth(g); float far = smoothstep(0.25, 0.8, max(w.x, w.y));
        float open_ = smoothstep(0.40, 0.34, max(hole.x, hole.y)) * (1.0 - far) + 0.55 * far;
        color = mix(vec3(0.20, 0.20, 0.21) * (0.6 + 0.6 * grain(at * 1.3)), vec3(0.012), open_); color = mix(color, vec3(0.30, 0.10, 0.03), smoothstep(0.60, 0.72, grain(at * 1.1 + 4.0)) * 0.6 * (1.0 - open_)); metal = 0.4;
    } else if (material == 25) { // Warm round windows.
        glow = vec3(1.9, 1.05, 0.42) * (0.65 + 0.6 * grain(at * 1.4)) * (0.5 + 0.5 * step(0.12, look.g)); mirror = 0.10; blur = 0.02; gloss = 300.0;
    } else if (material == 26) { // The conveyor belt carries ore upwards.
        vec2 belt = vec2(uv.x - time * 1.6, uv.y); float side = smoothstep(1.30, 1.15, abs(uv.y)), lump = grain(vec3(belt.x * 1.15, 2.0, belt.y * 1.4)) * 0.65 + grain(vec3(belt.x * 3.1, 5.0, belt.y * 3.3)) * 0.35, ore = smoothstep(0.44, 0.50, lump) * side;
        vec2 slope = vec2(grain(vec3(belt.x * 1.15 + 0.12, 2.0, belt.y * 1.4)) - grain(vec3(belt.x * 1.15 - 0.12, 2.0, belt.y * 1.4)), grain(vec3(belt.x * 1.15, 2.0, belt.y * 1.4 + 0.12)) - grain(vec3(belt.x * 1.15, 2.0, belt.y * 1.4 - 0.12)));
        color = mix(vec3(0.022) * (0.7 + 0.6 * step(0.5, fract(belt.x * 1.3))), vec3(0.23, 0.20, 0.17) * (0.5 + 0.9 * lump), ore); n = normalize(n + axes * vec3(-slope.x, 0.0, -slope.y) * 2.2 * ore / size); metal = 0.0;
    } else if (material == 27) { color = vec3(0.23, 0.205, 0.18) * (0.55 + 0.7 * grain(at * 1.7)) * (0.7 + 0.6 * look.g); metal = 0.0; gloss = 12.0; } // Ore.
    else if (material == 28) { // The landing deck: painted rings and lines on steel plates, with vents between them.
        float r = length(local.xz), a = atan(local.z, local.x) / 6.2831853 * 8.0, edge = 0.0, e = fwidth(r) + 0.02; vec2 p = abs(local.xz);
        edge = max(max(p.x, p.y), (p.x + p.y) * 0.70711); // To the sides of the octagon.
        vec3 plate = pow(texture(plates, local.xz / 9.0).rgb, vec3(2.0)); float worn = grain(at * 0.7) * 0.45 + grain(at * 3.1) * 0.35 + grain(at * 11.0) * 0.2;
        color = plate * 0.72 * (0.7 + 0.5 * grain(at * 0.23)); metal = 0.25;
        float gap = abs(fract(a) - 0.5) * r * 0.785, wedge = smoothstep(0.0, e, r - 20.5) * smoothstep(0.0, e, 27.5 - r) * smoothstep(0.0, e, 4.2 - gap);
        color = mix(color, vec3(0.016) + vec3(0.05) * step(0.62, fract(r * 2.2)) * (1.0 - smoothstep(0.2, 0.5, fwidth(r * 2.2))), wedge);
        float white = max(smoothstep(0.55 + e, 0.55, abs(r - 18.0)), smoothstep(0.40 + e, 0.40, abs(r - 9.5)));
        white = max(white, smoothstep(0.40 + e, 0.40, min(p.x, p.y)) * step(9.5, r) * step(r, 18.0)); white = max(white, smoothstep(0.35 + e, 0.35, min(p.x, p.y)) * step(r, 3.4));
        color = mix(color, vec3(0.62, 0.62, 0.60) * (0.7 + 0.5 * plate.g), white * smoothstep(0.66, 0.58, worn));
        float border = smoothstep(0.0, e, edge - 34.2) * step(edge, 36.6), stripes = step(0.5, fract((local.x + local.z) * 0.28));
        color = mix(color, mix(vec3(0.025), vec3(0.60, 0.33, 0.035), max(stripes, step(edge, 34.9))) * (0.75 + 0.4 * grain(at * 5.0)), border * smoothstep(0.64, 0.56, worn));
        color = mix(color, vec3(0.16, 0.06, 0.02), smoothstep(0.66, 0.74, worn) * 0.6); color *= 1.0 - 0.45 * exp(-r * r / 60.0); // Scorched by engines.
    } else if (material == 29) { // Lights that run around the landing platform and wait for the ship.
        float turn = fract(atan(local.z, local.x) / 6.2831853 * 2.0 - time * mix(0.35, 1.1, landing)); glow = mix(vec3(3.2, 2.6, 1.7), vec3(0.4, 3.6, 1.4), landing) * (0.12 + pow(turn, 6.0) * (1.0 + landing));
    }
}
)"

// Lights and thrusters, drawn on cards that face the viewer.
static const char* const HALO_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
uniform vec3 offset, sideways, upwards;
out vec2 at;
out vec3 worldPos;
void main() { at = vertexPosition.xy; worldPos = offset + sideways * at.x + upwards * at.y; gl_Position = project(worldPos); }
)";
static const char* const HALO_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec2 at;
in vec3 worldPos;
uniform vec3 color;
uniform int jet;      // 1 for a thruster that blows along +Y.
out vec4 finalColor;
void main() {
    float d = length(at), x = at.y * 0.5 + 0.5; vec3 light;
    if (jet == 1) light = color * exp(-pow(at.x / (0.12 + 0.75 * x), 2.0) * 3.0) * pow(1.0 - x, 1.5) * smoothstep(0.0, 0.03, x) * (0.6 + 0.8 * textureLod(cloudNoise, vec3(at.x * 0.3, x - time * 2.3, 0.2), 0.0).g);
    else light = color * (exp(-d * d * 60.0) * 1.6 + exp(-d * d * 7.0) * 0.30) * smoothstep(1.0, 0.6, d);
    finalColor = finishGlow(light, worldPos);
}
)";

// Things that cast a shadow. They have no colour, so SHIP_SHADOW_FRAGMENT_SHADER goes with it.
static const char* const CASTER_VERTEX_SHADER = R"(#version 330
in vec3 vertexPosition;
uniform mat3 axes;
uniform vec3 offset;
uniform mat4 shadow;
void main() { gl_Position = shadow * vec4(axes * vertexPosition + offset, 1.0); }
)";

// GLSL that draws the world every frame: the ground and sea, trees, and grass.
#pragma once
#include "sky_shaders.h"
#include "world_shaders.h"

// The ground and what grows on it, tile by tile. Goes after SCENE_GLSL.
#define TERRAIN_GLSL_DRAW WORLD_GLSL_CLIMATE R"(
uniform sampler2D heightMap;
uniform sampler2D surfaceMap;
uniform sampler2D coverMap;
uniform sampler2D rockMap;
uniform sampler2D soilMap;
uniform sampler2D treeMap;
uniform sampler2D grassMap;
uniform sampler2D waterMap;
uniform sampler2D foliageMap;
uniform mat3 tileAxes;     // East, out and north of the tile's face along the axes of the scene.
uniform vec3 tileOffset;   // The middle of the tile at sea level, relative to the camera.
uniform vec2 tileMetres;   // The same place along the face, from 0 to REGION, for textures that repeat.
uniform float treeRange, seaRange;
// A place on the tile relative to the camera. `level` turns from level axes at that place to the axes of the scene.
vec3 placeOnTile(vec2 m, float h, out mat3 level, out vec3 planetUp) {
    vec3 change, up = tileDirection(m, change);
    level = tileAxes * levelAxes(up);
    planetUp = toPlanet * (tileAxes * up);
    return tileOffset + tileAxes * (change * RADIUS + up * h);
}
// Texture coordinates for a detail texture repeated `tiles` times per REGION.
vec2 tiled(vec2 metres, float tiles) { return metres * (tiles / REGION); }
// Turned by 26.6 degrees and sqrt(5) times finer. Mixed with unturned textures, it hides their repetition.
vec2 turned(vec2 v) { return vec2(2.0 * v.x - v.y, v.x + 2.0 * v.y); }
float tileHeight(vec2 m) { return readHeight(textureLod(heightMap, heightUV(m, tileSize), 0.0).r); } // Below 0 is sea floor.
vec3 unpackNormal(vec2 stored) { vec2 t = stored * 2.0 - 1.0; return normalize(vec3(t.x, sqrt(max(1.0 - dot(t, t), 0.001)), t.y)); }

vec3 grassTint(float heat, float wet, float vary) {
    vec3 lush = mix(vec3(0.085, 0.135, 0.035), vec3(0.20, 0.25, 0.075), vary);
    vec3 dry = mix(vec3(0.25, 0.21, 0.09), vec3(0.43, 0.37, 0.18), vary);
    vec3 tundra = mix(vec3(0.17, 0.15, 0.08), vec3(0.30, 0.25, 0.14), vary);
    return mix(tundra, mix(dry, lush, smoothstep(0.30, 0.60, wet)), smoothstep(0.24, 0.42, heat));
}
vec3 treeTint(int kind, float heat, float vary, float autumn) {
    vec3 conifer = mix(vec3(0.035, 0.070, 0.035), vec3(0.070, 0.115, 0.050), vary);
    vec3 broad = mix(vec3(0.060, 0.115, 0.028), vec3(0.150, 0.195, 0.050), vary);
    vec3 palm = mix(vec3(0.095, 0.150, 0.040), vec3(0.170, 0.210, 0.070), vary);
    vec3 bush = mix(vec3(0.110, 0.130, 0.055), vec3(0.220, 0.210, 0.100), vary);
    float pick = fract(vary * 5.3); // Red, orange and gold leaves.
    vec3 fall = pick < 0.35 ? vec3(0.34, 0.055, 0.025) : pick < 0.7 ? vec3(0.42, 0.155, 0.025) : vec3(0.46, 0.29, 0.045);
    broad = mix(broad, fall * (0.75 + 0.5 * vary), max(autumn, 0.0) * step(0.12, fract(vary * 11.0)));
    broad = mix(broad, mix(vec3(0.62, 0.22, 0.32), vec3(0.78, 0.52, 0.58), pick) * (0.8 + 0.4 * vary), max(-autumn, 0.0) * step(0.15, fract(vary * 11.0))); // Below 0 they are in blossom. 
    if (kind >= 5) return kind == 5 ? mix(vec3(0.105, 0.125, 0.040), vec3(0.185, 0.185, 0.070), vary) : vec3(0.115, 0.165, 0.075);
    return kind == 1 ? conifer : kind == 2 ? broad : kind == 3 ? palm : bush;
}
// Light on a place whose sun stands in direction `sun`, measured from level.
void lightPlace(vec3 p, vec3 sun) { lightAt(radiusAt(p), sun.y); underClouds(p); }
)"

// ---------------------------------------------------------------------------------------------
// Ground and sea
// ---------------------------------------------------------------------------------------------
static const char* const TERRAIN_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL TERRAIN_GLSL_DRAW R"(
in vec3 vertexPosition;       // Whole grid steps in x and z. y is 1 along the skirt that hides cracks between patches.
uniform sampler2D parentHeightMap;
uniform vec3 parentPlace;     // Middle of the parent tile relative to this one, and its size.
uniform vec3 patchOrigin;     // First corner relative to the middle of the tile, and the grid spacing.
uniform float patchReach;     // How far away this level is used.
uniform float slideGrid;      // 0 for patches whose grid must stay as it is.
uniform int layer;            // 0 the surface of land and sea, 1 the ground with the sea floor, 2 only the water.
uniform vec2 parentMix;       // How much of the parent to show at once, and how much more with distance.
out vec3 worldPos;            // Relative to the camera.
out vec3 flatPos;             // Along the face, with the height in y.
out vec2 tilePos;
out vec3 sunLevel, viewLevel; // Directions of the sun and the viewer in level axes.
out vec3 planetUp;
out vec3 sunShine, skyShine;
out float toParent;
out vec3 toLamp;              // In level axes.
float heightAt(vec2 m, float mixed) {
    float own = tileHeight(m);
    return mixed <= 0.0 ? own : mix(own, readHeight(textureLod(parentHeightMap, heightUV(m - parentPlace.xy, parentPlace.z), 0.0).r), mixed);
}
void main() {
    float spacing = patchOrigin.z;
    vec2 m = patchOrigin.xy + vertexPosition.xz * spacing;
    mat3 level;
    // Slide every other vertex onto its neighbour, and take the heights of the parent tile, before the next level takes
    // over. That way nothing pops.
    float far = smoothstep(0.80, 0.98, length(placeOnTile(m, max(tileHeight(m), 0.0), level, planetUp)) / patchReach);
    m -= mod(vertexPosition.xz, 2.0) * spacing * max(far, parentMix.x * step(0.001, parentMix.y)) * slideGrid;
    toParent = clamp(parentMix.x + parentMix.y * far, 0.0, 1.0);
    float raw = heightAt(m, toParent), h = layer == 1 ? raw : layer == 2 ? 0.0 : max(raw, 0.0);
    worldPos = placeOnTile(m, h, level, planetUp);
    tilePos = m;
    flatPos = vec3(tileMetres.x + m.x, h, tileMetres.y + m.y);

    // Real bumps for nearby rocks and waves.
    float near = 1.0 - smoothstep(500.0, 1400.0, length(worldPos));
    if (near > 0.0) {
        float flatness = unpackNormal(textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0).xy).y;
        float rock = textureLod(rockMap, tiled(flatPos.xz, 512.0), 2.0).b - 0.5;
        float bump = near * rock * 4.5 * (1.0 - smoothstep(0.70, 0.88, flatness)) * (layer == 1 ? step(2.5, abs(raw)) : layer == 2 ? 0.0 : step(0.0, raw));
        float swell = textureLod(waterMap, tiled(flatPos.xz + vec2(time * 7.0, time * 3.0), 128.0), 2.0).b - 0.45;
        if (layer != 1) bump += near * swell * 3.0 * smoothstep(1.0, 14.0, -raw) * smoothstep(0.12, 0.2, climateAt(planetUp).r);
        worldPos += level[1] * bump; flatPos.y += bump;
    }
    if (layer != 2) worldPos -= level[1] * vertexPosition.y * spacing * 3.0;
    sunLevel = transpose(level) * sunDir;
    viewLevel = -transpose(level) * worldPos;
    toLamp = transpose(level) * (lampAt - worldPos);
    lightPlace(worldPos, sunLevel);
    sunShine = sunTint; skyShine = skyTint;
    gl_Position = project(worldPos);
}
)";

// What the ground and the water have in common.
// Needs `worldPos`, metres relative to the camera.
#define SHIP_SHADOW_GLSL R"(
uniform sampler2D shipShadowMap;
uniform mat4 shipShadow;     // From metres relative to the camera to the ship's shadow map.
uniform float shipShadowOn;
// The ship's own shadow. It softens and fades as the ship climbs.
float shadowOfShip() {
    if (shipShadowOn <= 0.0) return 1.0;
    vec3 s = (shipShadow * vec4(worldPos, 1.0)).xyz;
    if (any(greaterThan(abs(s.xy), vec2(1.0))) || s.z < 0.0) return 1.0; // Outside, or between the ship and the sun.
    float blur = 0.004 + 0.00009 * s.z, hit = 0.0; // s.z is metres behind the ship.
    for (int i = 0; i < 16; ++i) {
        vec2 o = (vec2(i % 4, i / 4) - 1.5 + 0.8 * (hash2(ivec2(gl_FragCoord.xy), uint(i)) - 0.5)) * blur;
        hit += step(textureLod(shipShadowMap, (s.xy + o) * 0.5 + 0.5, 0.0).r, 0.9999);
    }
    return 1.0 - hit / 16.0 * shipShadowOn * (1.0 - smoothstep(150.0, 1100.0, s.z));
}
)"
#define GROUND_GLSL R"(
in vec3 worldPos;
in vec3 flatPos;
in vec2 tilePos;
in vec3 sunLevel, viewLevel;
in vec3 planetUp;
in vec3 sunShine, skyShine;
in float toParent;
in vec3 toLamp;
out vec4 finalColor;
uniform sampler2D parentHeightMap;
uniform sampler2D parentSurfaceMap;
uniform vec3 parentPlace;
uniform int layer;
uniform vec4 blobs[16];      // Rocks and other things that cast a round shadow: middle and radius.
uniform int blobCount;
vec3 sunHere;
)" SHIP_SHADOW_GLSL R"(
float shadowOfThings() {
    float light = 1.0;
    for (int i = 0; i < blobCount; ++i) {
        vec3 to = blobs[i].xyz - worldPos; float t = dot(to, sunDir);
        if (t < -blobs[i].w || t > 60.0 * blobs[i].w) continue;
        light = min(light, smoothstep(0.72, 1.12 + 0.02 * max(t, 0.0) / blobs[i].w, length(to - sunDir * t) / blobs[i].w) + smoothstep(20.0, 60.0, t / blobs[i].w));
    }
    return light;
}
float shadowOfClouds(float h) {
    return cloudShade(planetUp, h, sunHere.y);
}

)" R"(
// Projects a texture from three sides so that cliffs are not stretched. bump collects the world-space normal change.
vec2 threeSided(sampler2D map, float tiles, vec3 weights, inout vec3 bump, float strength) {
    vec4 x = texture(map, tiled(flatPos.zy, tiles)), y = texture(map, tiled(flatPos.xz, tiles)), z = texture(map, tiled(flatPos.xy, tiles));
    vec2 bx = x.xy * 2.0 - 1.0, by = y.xy * 2.0 - 1.0, bz = z.xy * 2.0 - 1.0;
    bump += strength * (weights.x * vec3(0.0, bx.y, bx.x) + weights.y * vec3(by.x, 0.0, by.y) + weights.z * vec3(bz.x, bz.y, 0.0));
    return x.ba * weights.x + y.ba * weights.y + z.ba * weights.z;
}
vec2 threeSidedTurned(sampler2D map, float tiles, vec3 weights, inout vec3 bump, float strength) {
    vec4 x = texture(map, tiled(turned(flatPos.zy), tiles)), y = texture(map, tiled(turned(flatPos.xz), tiles)), z = texture(map, tiled(turned(flatPos.xy), tiles));
    vec2 bx = turned(x.yx * 2.0 - 1.0).yx * 0.447, by = turned(y.yx * 2.0 - 1.0).yx * 0.447, bz = turned(z.yx * 2.0 - 1.0).yx * 0.447;
    bump += strength * (weights.x * vec3(0.0, bx.y, bx.x) + weights.y * vec3(by.x, 0.0, by.y) + weights.z * vec3(bz.x, bz.y, 0.0));
    return x.ba * weights.x + y.ba * weights.y + z.ba * weights.z;
}

)"
#define SEA_GLSL R"(
vec3 flatBump(vec4 t) { return vec3(t.x * 2.0 - 1.0, 0.0, t.y * 2.0 - 1.0); }
vec3 murky(vec3 tint, vec4 region) { return mix(tint, vec3(0.040, 0.062, 0.030), region.a * 0.85); } // Swamps and lakes.
// Foam left by splashes and by a ship that skims the waves: places relative to the camera with their age. The sizes are
// the radius, how strong the outer ring is, and how quickly it fades.
uniform vec4 foamAt[40];
uniform vec4 foamSize[40];
uniform int foamCount;
// Ships with two hulls that swim in the sea: the middle relative to the camera with how much of it is in the water, and the
// direction it swims in with how tight its turn is, in 1 / metres.
uniform vec4 wakeAt[2], wakeWay[2];
uniform int wakeCount;
float gillLight = 0.0; // Of their gills on the water. Set by foam().
float wake(vec3 d, vec4 way) {
    vec3 side = normalize(cross(way.xyz, camUp)); float s = -dot(d, way.xyz), x = dot(d, side); // s is how far behind the middle.
    if (s < -75.0 || s > 900.0) return 0.0;
    if (s > 0.0) x -= 0.5 * way.w * s * s;
    float out_ = abs(x), hull = s < -5.0 ? 22.5 - 12.5 * pow(clamp((-5.0 - s) / 61.0, 0.0, 1.1), 2.0) : mix(22.5, 16.3, smoothstep(-5.0, 45.0, s)), half_ = 6.0 * pow(clamp((s + 66.0) / 60.0, 0.0, 1.0), 0.7) * smoothstep(66.0, 40.0, s);
    float beside = abs(out_ - hull) - half_, most = smoothstep(3.6, -1.0, beside) * smoothstep(-70.0, -62.0, s) * smoothstep(70.0, 50.0, s);
    float after = max(s + 58.0, 0.0), arm = min(abs(out_ - hull - half_ * 0.6 - after * 0.20), s < 20.0 ? abs(hull - out_ - half_ * 0.6 - after * 0.14) : 1e3);
    most = max(most, 0.72 * smoothstep(1.0, 0.0, arm / (3.0 + after * 0.045)) * exp(-after / 170.0) * step(0.1, after));
    float behind = max(s - 48.0, 0.0);
    most = max(most, smoothstep(1.0, 0.0, abs(out_ - 16.3) / (9.0 + behind * 0.065)) * (0.40 * exp(-behind / 330.0) + 0.55 * exp(-behind / 40.0)) * step(0.1, behind));
    return most;
}
float foam(float pattern, float fine) {
    float most = 0.0, trail = 0.0;
    for (int i = 0; i < wakeCount; ++i) {
        vec3 d = worldPos - wakeAt[i].xyz; float away = dot(d, d);
        if (away > 9e5) continue;
        trail = max(trail, wake(d, wakeWay[i]) * wakeAt[i].w);
        gillLight += exp(-away / 1100.0);
    }
    for (int i = 0; i < foamCount; ++i) {
        float age = foamAt[i].w, size = foamSize[i].x, away = length(worldPos - foamAt[i].xyz), r = size * (0.5 + 1.1 * sqrt(age));
        if (away > r * 2.4) continue;
        float ring = exp(-pow((away - r * 1.5) / (0.16 * r + 1.0), 2.0)) * foamSize[i].y;
        most = max(most, max(ring, smoothstep(r, r * 0.35, away)) * exp(-age * foamSize[i].z));
    }
    float white = most < 0.02 ? 0.0 : 0.95 * smoothstep(1.0 - most, 1.25 - most * 0.75, pattern + 0.35);
    return trail < 0.02 ? white : max(white, 0.92 * smoothstep(1.02 - trail, 1.34 - trail * 0.80, fine + 0.22)); // Like lace where it thins out.
}
// The sea: what lies on its surface in rgb, and how much that covers in a. `body` is the water below.
vec4 sea(float depth, float heat, float dist, vec4 surface, vec4 region, out vec3 body) {
    vec2 m = flatPos.xz;
    vec4 a = texture(waterMap, tiled(m + time * vec2(7.0, 3.0), 128.0)), w = texture(waterMap, tiled(turned(m.yx - time * vec2(5.0, 2.0)), 23.0)), b = texture(waterMap, tiled(turned(m + time * vec2(-3.0, 4.0)), 190.0));
    vec4 c = texture(waterMap, tiled(m + time * vec2(-1.2, 1.7), 2048.0));
    float calm = smoothstep(0.0, 10.0, depth) * 0.7 + 0.3;
    vec3 n = normalize(vec3(0.0, 1.0, 0.0) + calm * (flatBump(a) * 0.35 + flatBump(w) * 0.35 + flatBump(b) * 0.45 + flatBump(c) * 0.35));
    vec3 view = normalize(viewLevel);

    // Sand shows through shallow water, and dark mud in lakes and swamps.
    vec3 bed = mix(vec3(0.62, 0.56, 0.42), vec3(0.085, 0.095, 0.060), smoothstep(0.05, 0.4, region.a)) * exp(-depth * (LOSS_ABOVE * 1.15 + WATER_DIM));
    vec3 tint = mix(seaTint, mix(vec3(0.010, 0.045, 0.075), vec3(0.012, 0.095, 0.105), smoothstep(0.4, 0.75, heat)), smoothstep(4500.0, 30000.0, dist));
    tint = murky(tint, region) * mix(1.0, 0.34, outInSpace()); // Deep blue from orbit.
    body = (bed + tint * 1.6 * (1.0 - exp(-depth * LOSS_ABOVE * 1.15))) * (skyTint * 0.75 + sunTint * 0.36 * surface.z);
    float fresnel = min(0.02 + 0.98 * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 5.0), 0.75);
    vec3 up = reflect(-view, n);
    vec4 top = vec4(skyTint * mix(vec3(1.97, 1.70, 1.32), vec3(0.44, 0.75, 0.92), clamp(up.y * 1.6, 0.0, 1.0)) * 0.80, 1.0) * fresnel;
    float gloss = mix(120.0, 45.0, smoothstep(200.0, 5000.0, dist));
    vec3 glint = sunTint * 0.55 * pow(clamp(dot(up, sunHere), 0.0, 1.0), gloss) * surface.z;
    top.rgb += glint; top.a = max(top.a, min(glint.g * 0.8, 0.95));

    // Surf rolls in over the shallows, and a few whitecaps break further out.
    float surf = smoothstep(0.35, 1.0, sin(depth * 2.6 + time * 0.9 + a.a * 7.0)) * smoothstep(3.2, 0.3, depth) + smoothstep(0.5, 0.0, depth);
    surf *= 1.0 - 0.9 * smoothstep(0.1, 0.5, region.a); // Lakes and swamps are calm.
    float caps = smoothstep(0.66, 0.80, a.b * 0.5 + b.b * 0.55) * smoothstep(4.0, 20.0, depth) * 0.5;
    float white = clamp(surf * smoothstep(0.30, 0.62, c.b * 0.6 + b.b * 0.5) + caps * c.b, 0.0, 0.9);
    white = max(white, foam(c.b * 0.6 + b.b * 0.5, w.b * 0.60 + a.b * 0.25 + c.b * 0.25));
    top.rgb += vec3(0.004, 0.16, 0.14) * gillLight; top.a = max(top.a, 0.35 * min(gillLight, 1.0));
    top = mix(top, vec4(vec3(0.82, 0.88, 0.90) * (skyTint * 0.85 + sunTint * 0.34 * surface.z), 1.0), white);

    // Polar seas freeze into floes.
    float ice = smoothstep(0.17, 0.12, heat + 0.10 * (texture(waterMap, tiled(m, 24.0)).b - 0.5));
    if (ice > 0.0) {
        float floes = texture(treeMap, tiled(m, 48.0)).b * 0.7 + 0.3 * texture(treeMap, tiled(m.yx, 170.0)).b;
        float solid = smoothstep(0.02, 0.06, ice - 0.62 + floes * 0.9);
        vec4 snow = texture(soilMap, tiled(m, 512.0));
        vec3 sn = normalize(vec3(0.0, 1.0, 0.0) + flatBump(snow) * 0.5);
        top = mix(top, vec4(vec3(0.74, 0.82, 0.90) * lightOn(sn, sunHere, max(dot(sn, sunHere), 0.0) * surface.z, 1.0) * (0.85 + 0.3 * snow.b), 1.0), solid * step(0.001, ice));
    }
    return top;
}
)"
#define GROUND_GLSL_START R"(
void startGround(out vec3 up, out float dist, out float h, out vec4 surface) {
    sunHere = normalize(sunLevel); sunTint = sunShine; skyTint = skyShine;
    dist = length(worldPos); up = normalize(planetUp);
    vec2 parentPos = tilePos - parentPlace.xy;
    h = readHeight(texture(heightMap, heightUV(tilePos, tileSize)).r);
    surface = texture(surfaceMap, surfaceUV(tilePos, tileSize));
    if (toParent > 0.01) {
        h = mix(h, readHeight(texture(parentHeightMap, heightUV(parentPos, parentPlace.z)).r), toParent);
        surface = mix(surface, texture(parentSurfaceMap, surfaceUV(parentPos, parentPlace.z)), toParent);
    }
}
)"

static const char* const TERRAIN_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL CLOUD_GLSL FINISH_GLSL TERRAIN_GLSL_DRAW GROUND_GLSL SEA_GLSL GROUND_GLSL_START R"(
// The shadows of nearby trees, which stand where plantPosition() puts them.
float treeShadow(vec2 metres) {
    vec2 away = -normalize(sunHere.xz + 1e-5);
    ivec2 centre = ivec2(floor((metres - away * 6.0 + 0.5 * tileSize) / PLANT_CELL));
    float light = 1.0;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        ivec2 cell = centre + ivec2(x, z);
        vec4 plant = texelFetch(coverMap, cell + ivec2(COVER_BORDER), 0);
        int kind = int(plant.r * 16.0 + 0.5);
        if (kind == 0 || kind > 6) continue;
        float size = kind == 4 ? 0.35 : kind == 6 ? 0.45 : 0.65 + 0.6 * plantLuck(cell, 341u).x;
        vec2 q = metres - plantPosition(cell);
        float reach = 13.0 * size, t = clamp(dot(q, away) / reach, 0.0, 1.0);
        float radius = (kind == 1 ? 3.4 * (1.0 - 0.8 * t) : kind == 3 ? 1.0 + 2.2 * t : kind == 5 ? 0.6 + 4.6 * smoothstep(0.35, 0.75, t) : kind == 6 ? 1.0 : 3.0 + 1.6 * t * (1.0 - t) * 4.0) * size;
        light = min(light, 0.25 + 0.75 * smoothstep(radius * 0.55, radius * 1.15, length(q - away * reach * t)));
    }
    return light;
}

)" R"(
vec3 mirrored(vec3 n, float sunlight) { // The sky in still water.
    vec3 up = reflect(-normalize(viewLevel), n); float flat_ = pow(1.0 - clamp(normalize(viewLevel).y, 0.0, 1.0), 3.0);
    return skyTint * mix(vec3(1.97, 1.70, 1.32), vec3(0.44, 0.75, 0.92), clamp(up.y * 1.6, 0.0, 1.0)) * (0.18 + 0.75 * flat_) + sunTint * sunlight * 2.0 * pow(max(dot(up, sunHere), 0.0), 300.0) + vec3(0.02, 0.03, 0.02) * skyTint;
}
// Fields of 128 m, cut into strips with their own crops, with hedges and tracks between them.
void farmland(float h, float flatness, vec4 soilNear, vec4 soilFar, vec4 blade, float amount, inout vec3 color, inout vec3 bump) {
    if (amount <= 0.0) return;
    vec2 m = flatPos.xz, g = m / 128.0; ivec2 cell = ivec2(floor(g)); vec2 f = fract(g);
    float r = hash1(cell, 811u); if (r > 0.5) f = f.yx; float strips = 2.0 + floor(fract(r * 7.0) * 3.0), along = f.x * strips, pick = hash1(cell * 8 + ivec2(int(along), 3), 821u), px = max(fwidth(m.x), fwidth(m.y));
    vec3 crop = pick < 0.26 ? vec3(0.40, 0.31, 0.13) : pick < 0.48 ? vec3(0.12, 0.185, 0.045) : pick < 0.56 ? vec3(0.52, 0.43, 0.05) : pick < 0.70 ? vec3(0.21, 0.150, 0.10) : pick < 0.74 ? vec3(0.23, 0.16, 0.33) : pick < 0.90 ? vec3(0.17, 0.23, 0.075) : vec3(0.31, 0.27, 0.15);
    float width = 128.0 / strips, row = fract(along) * width, rows = 0.5 + 0.5 * cos(row * 6.2831853 / 2.6); rows = mix(rows, 0.5, smoothstep(0.5, 1.5, px));
    crop *= (0.62 + 0.45 * rows) * (0.75 + 0.5 * soilFar.b) * (0.8 + 0.5 * blade.b);
    float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y)) * 128.0, strip = min(fract(along), 1.0 - fract(along)) * width;
    crop = mix(crop, vec3(0.10, 0.12, 0.04) * (0.6 + blade.b), smoothstep(1.4 + px, 0.6, strip)); // Grass between the strips.
    float hedge = hash1(cell, 831u); vec3 rim = hedge < 0.55 ? vec3(0.045, 0.075, 0.025) * (0.5 + soilNear.b * 1.4) : vec3(0.30, 0.25, 0.18) * (0.7 + 0.5 * soilNear.b);
    crop = mix(crop, rim, smoothstep(4.0 + px, 2.8, edge));
    color = mix(color, crop, amount); bump = mix(bump, vec3(0.0, 0.0, 0.0) + flatBump(blade) * 0.35 + flatBump(soilNear) * 0.2, amount);
}
// Rice in every state of growth on the steps of a hillside, some of them under water.
void paddies(float h, float flatness, vec4 soilNear, vec4 blade, float amount, vec3 n, inout vec3 color, inout vec3 bump, inout vec3 shine) {
    float level = (h - 2.5) / 7.0, id = floor(level + 0.12); vec2 m = flatPos.xz; ivec2 plot = ivec2(floor(m / 128.0));
    float pick = hash1(ivec2(int(id) & 1023, plot.x * 3 + plot.y * 5), 841u), flat_ = smoothstep(0.90, 0.965, flatness);
    vec3 rice = pick < 0.45 ? vec3(0.14, 0.24, 0.045) : pick < 0.75 ? vec3(0.24, 0.31, 0.07) : vec3(0.50, 0.42, 0.13);
    rice *= (0.6 + 0.7 * blade.b) * (0.8 + 0.4 * soilNear.b); vec3 bank = mix(vec3(0.16, 0.12, 0.08), vec3(0.10, 0.16, 0.04), 0.55) * (0.6 + 0.8 * soilNear.b);
    color = mix(color, mix(bank, rice, flat_), amount); bump = mix(bump, flatBump(blade) * 0.5 * flat_, amount);
    shine = vec3(amount * flat_ * step(fract(pick * 9.0), 0.42) * 0.85);
}
// Pools of hot water, ringed by the colours of what lives at each temperature.
void springs(float ring, float flatness, vec4 soilNear, vec4 soilFar, float rock, float amount, inout vec3 color, inout vec3 bump, inout vec3 shine) {
    float d = (1.0 - ring) * 3.0 + (soilFar.b - 0.4) * 0.35 + (soilNear.b - 0.4) * 0.10;
    vec3 crust = mix(vec3(0.62, 0.58, 0.52), vec3(0.80, 0.77, 0.71), soilNear.b) * (0.75 + 0.5 * soilFar.b); crust = mix(crust, vec3(0.62, 0.42, 0.24), 0.5 * smoothstep(0.45, 0.65, soilFar.a));
    vec3 pool = mix(vec3(0.010, 0.085, 0.24), vec3(0.04, 0.42, 0.50), smoothstep(0.25, 0.72, d));
    pool = mix(pool, vec3(0.20, 0.46, 0.20), smoothstep(0.74, 0.90, d)); pool = mix(pool, vec3(0.70, 0.52, 0.08), smoothstep(0.90, 1.05, d)); pool = mix(pool, vec3(0.62, 0.22, 0.05), smoothstep(1.10, 1.35, d));
    pool = mix(pool, vec3(0.34, 0.15, 0.08), smoothstep(1.40, 1.8, d));
    color = mix(color, mix(pool, crust, smoothstep(1.75, 2.35, d + 0.25 * (rock - 0.5))), amount * smoothstep(0.75, 0.88, flatness)); bump = mix(bump, flatBump(soilNear) * 0.35, amount);
    shine = vec3(amount * smoothstep(1.02, 0.9, d) * 0.45);
}
)" CITY_GLSL_LAYOUT CITY_GLSL_SHADOW R"(
// Streets and squares. `far` is the share of town on the map, for where the streets are too small to see. Returns how much of the
// ground is covered, and the light of the street lamps.
uniform vec3 cityAt;
uniform mat3 cityAxes;
uniform sampler2DArray citySkins; // The layers are those of CitySkin in cities.h.
// A layer that repeats every `size` metres. `d` is how far one pixel reaches.
vec4 skin(int layer, vec2 q, vec2 size, vec4 d) { return textureGrad(citySkins, vec3(q / size, float(layer)), d.xy / size, d.zw / size); }
// Rows of houses with front gardens, a lane between them, and long gardens behind.
vec3 gardens(vec2 m, vec2 size, int road, ivec2 block, vec4 d, float px, float soft, float fine) {
    float t = min(m.y, size.y - m.y), middle = size.y * 0.5, side = step(middle, m.y); vec3 stone = skin(37, m, vec2(8.0), d).rgb;
    if (t > middle - 4.4) return t > middle - 3.0 ? skin(32 + road, m, vec2(16.0), d).rgb * (0.8 + 0.3 * soft) : stone * (t < middle - 3.2 ? 1.0 : 1.25);
    float bays = floor((size.x - 3.0) / 3.9), x = (m.x - (size.x - bays * 3.9) * 0.5) / 3.9, plot = floor(x), f = fract(x) * 3.9; bool front = t < 8.0 || t > middle - 9.0;
    float back = (14.0 + middle - 16.0) * 0.5, far = step(back, t); float r = hash1(ivec2(int(plot), int(side * 2.0 + far)) + block * 64, 851u), r2 = fract(r * 13.0), r3 = fract(r * 37.0);
    vec3 lawn = mix(vec3(0.085, 0.145, 0.035), vec3(0.15, 0.185, 0.06), r2) * (0.55 + 0.5 * soft + 0.45 * fine);
    if (front) { lawn = r < 0.55 ? stone * 0.9 : lawn; float gate = t < 8.0 ? t : middle - 4.4 - t; lawn = mix(lawn, vec3(0.045, 0.085, 0.025) * (0.5 + fine), step(gate, 0.7) * step(1.3, f)); }
    else {
        float from = far > 0.5 ? middle - 16.0 - t : t - 14.0, deep = back - 14.0; // Metres from the house.
        if (from < 2.0 + 2.5 * r) lawn = r3 < 0.5 ? stone : skin(38, m, vec2(8.0), d).rgb;
        else if (r3 < 0.22 && from > deep * 0.45) lawn = mix(vec3(0.10, 0.065, 0.04), vec3(0.07, 0.14, 0.03), step(0.5, fract(t * 1.1)) * (1.0 - smoothstep(0.3, 0.9, px)) + 0.4 * smoothstep(0.3, 0.9, px)) * (0.6 + 0.8 * fine); // Vegetables.
        else if (f < 0.75 || (r2 > 0.6 && f > 3.1)) lawn = mix(vec3(0.05, 0.09, 0.025), fine > 0.55 ? (r2 < 0.5 ? vec3(0.45, 0.12, 0.22) : vec3(0.42, 0.34, 0.08)) : vec3(0.06, 0.11, 0.03), 0.6) * (0.6 + 0.8 * soft);
        if (r > 0.55 && from > deep - 2.8 && from < deep - 0.5 && f > 1.7 && f < 3.5) lawn = vec3(0.20, 0.13, 0.075) * (0.8 + 0.4 * r2); // A shed.
        if (r3 > 0.90 && length(vec2(f - 1.95, from - deep * 0.55)) < 1.3) lawn = vec3(0.02, 0.025, 0.035); // A trampoline.
    }
    float fence = min(min(f, 3.9 - f), front ? 9.0 : abs(t - back)); return mix(lawn, front ? stone * 0.6 : vec3(0.19, 0.125, 0.075), smoothstep(0.10 + 0.6 * px, 0.06, fence) * mix(0.8, 0.35, smoothstep(0.1, 0.6, px)));
}
float city(float h, float flatness, float far, vec4 soilNear, vec4 soilFar, float wide, inout vec3 color, inout vec3 bump, inout vec3 shine, out vec3 glow) {
    float night = smoothstep(0.10, -0.08, sunHere.y), pond = 0.0; glow = vec3(0.0);
    vec3 plain = vec3(0.155, 0.150, 0.145) * (0.6 + 0.6 * soilFar.b + 0.4 * wide);
    vec3 off = worldPos - cityAt; vec2 q = vec2(dot(off, cityAxes[0]), dot(off, cityAxes[2])); float px = max(length(dFdx(q)), length(dFdy(q)));
    float blur = cityOn > 0.5 && max(abs(q.x), abs(q.y)) < 4096.0 ? smoothstep(14.0, 60.0, px) : 1.0, cover = far * 0.85;
    vec3 street = plain; vec3 lamps = vec3(1.0, 0.60, 0.26) * 0.90 * far;
    if (blur < 1.0) {
        Streets s = streetsAt(q); vec2 on = vec2(s.there) * smoothstep(vec2(0.5 * px + 0.05), vec2(-0.5 * px - 0.05), s.away), walk = vec2(s.there) * smoothstep(vec2(0.5 * px + 0.1), vec2(-0.5 * px - 0.1), s.away - PAVEMENT);
        float road = max(on.x, on.y), path = max(walk.x, walk.y), here = 0.0;
        // What each kind of block is covered with. The pictures of parks fill their block, the others repeat a whole number of times.
        vec4 d = vec4(dFdx(q), dFdy(q)); vec2 size, p = inBlock(q, size), m = p * size; int kind = int(s.kind), bits = bitsOf(s.block), variation = bits / 64, style = int(s.block.a * 255.0 + 0.5) / 16; if (s.block.a == 0.0) style = 1;
        vec3 ground = color; float mottled = 0.80 + 0.45 * soilFar.b;
        if (kind > 0 && kind != 5) here = 1.0;
        if (kind == 1) { vec4 picture = skin(variation, clamp(p, 0.003, 0.997) * size, size, d); ground = picture.rgb * (0.85 + 0.3 * soilNear.b); pond = (1.0 - picture.a) * 0.9 * (1.0 - blur); }
        else if (kind == 2) ground = skin(4 + variation, m, size / (variation == 1 ? 2.0 : 4.0), d).rgb * mottled;
        else if (kind == 3) ground = skin(6, m, size / 8.0, d).rgb * mottled * 0.8;
        else if (kind == 4) { ground = skin(36 + (bits & 3), m, vec2(8.0), d).rgb * mottled; vec2 bed = abs(fract(m / 26.0) - 0.5); if ((bits & 4) != 0) ground = mix(ground, vec3(0.085, 0.14, 0.04) * (0.5 + soilNear.b), step(max(bed.x, bed.y), 0.30)); }
        else if (kind == 5 && plannedHouses(s.block)) { here = 1.0; bool turned_ = (bits & 32) != 0; ground = gardens(turned_ ? m.yx : m, turned_ ? size.yx : size, style / 4, ivec2(floor(q / BLOCK)), turned_ ? d.yxwz : d, px, soilFar.b, soilNear.b); }
        else if (kind == 6) ground = skin(34, m, vec2(16.0), d).rgb * mottled * 0.75;
        else if (kind == 7) { vec2 yard = min(m, size - m); ground = skin(min(yard.x, yard.y) > 13.0 ? 33 : 36 + style % 4, m, vec2(min(yard.x, yard.y) > 13.0 ? 16.0 : 8.0), d).rgb * mottled; }
        else if (kind == 8) ground = skin(40 + variation, m, size / max(floor(size / vec2(30.0, 32.0) + 0.5), 1.0), d).rgb * mottled;
        else if (kind == 9) ground = skin(44, m, vec2(32.0), d).rgb * mottled;
        vec3 slabs = skin(36 + style % 4, q, vec2(8.0), d).rgb * (0.82 + 0.3 * soilFar.b), tar = skin(32 + style / 4, q, vec2(16.0), d).rgb * (0.75 + 0.5 * soilFar.b);
        vec2 edge = vec2(s.there) * smoothstep(vec2(0.28 + 0.5 * px), vec2(0.22), abs(s.away - 0.12)); slabs = mix(slabs, vec3(0.42, 0.41, 0.39), max(edge.x, edge.y) * 0.7 * (1.0 - smoothstep(0.3, 1.2, px))); // Kerbstones.
        float seen = 1.0 - smoothstep(0.5, 1.6, px), marks = 0.0;
        for (int i = 0; i < 2; ++i) { // Along both directions.
            float a = i == 0 ? s.side.x : s.side.y, t = i == 0 ? q.y : q.x, other = i == 0 ? (s.there.y ? s.away.y : 99.0) : (s.there.x ? s.away.x : 99.0), half_ = i == 0 ? s.wide.x : s.wide.y, mine = i == 0 ? on.x : on.y;
            if (mine < 0.5) continue;
            float line = 0.0, soft = max(px, 0.04), dash = step(fract(t / 9.0), 0.45);
            if (half_ > 10.0) { line = smoothstep(0.14 + soft, 0.14, abs(abs(a) - 0.35)); line = max(line, dash * smoothstep(0.10 + soft, 0.10, abs(mod(abs(a), 3.9)) < 1.9 && abs(a) > 3.0 ? mod(abs(a), 3.9) : 9.0)); } else line = dash * smoothstep(0.10 + soft, 0.10, abs(a));
            if (half_ < 10.0 && s.kind >= 2.0 && s.kind < 5.0 && other > 6.0) { float e = -(i == 0 ? s.away.x : s.away.y); if (e > 0.2 && e < 0.75 && abs(e - 0.475) > 0.10) tar = mix(tar, vec3(0.62, 0.42, 0.05), 0.8 * seen); } // Double yellow lines.
            if (other < 5.5) line = other > 1.0 && other < 4.6 ? step(fract(a / 1.3), 0.5) : 0.0; // Nothing on crossings but the way for walkers.
            marks = max(marks, line * 0.85);
        }
        tar = mix(tar, vec3(0.55), marks * seen);
        ground = mix(vec3(0.23, 0.22, 0.20) * mottled, ground, smoothstep(0.70, 0.90, flatness)); // Walls of quays.
        street = mix(mix(ground, slabs, path), tar, road); here = max(here, path);
        // Pools of light below the lamps at the kerb.
        float pool = 0.0;
        if (night > 0.0) {
            if (s.there.x) pool += exp(-(pow((fract(q.y / 32.0) - 0.5) * 32.0, 2.0) + s.away.x * s.away.x) / 70.0);
            if (s.there.y) pool += exp(-(pow((fract(q.x / 32.0) - 0.5) * 32.0, 2.0) + s.away.y * s.away.y) / 70.0);
        }
        lamps = mix(vec3(1.0, 0.62, 0.30), vec3(0.85, 0.92, 1.0), step(0.6, s.block.g)) * (pool * 2.6 + 0.35 * here * (0.3 + s.block.g));
        street = mix(street, plain, blur); lamps = mix(lamps, vec3(1.0, 0.60, 0.26) * 0.90 * far, blur); cover = mix(here, cover, blur);
    }
    glow = lamps * night; color = mix(color, street, cover); bump = mix(bump, flatBump(soilNear) * 0.10, cover);
    shine = max(shine * (1.0 - cover), vec3(pond)); // No flooded fields under the streets.
    return cover;
}
)" R"(
vec3 land(float h, vec4 climate, float dist, vec4 surface, vec4 region, vec4 feature) {
    vec2 m = flatPos.xz;
    vec3 n = unpackNormal(surface.xy);
    float sunlight = surface.z, open = surface.w, flatness = n.y, wet = climate.g;
    vec3 weights = pow(abs(n), vec3(4.0));
    weights /= weights.x + weights.y + weights.z;

    // Several sizes of the same texture together hide the repetition.
    vec3 rockBump = vec3(0.0);
    vec2 rock = threeSided(rockMap, 37.0, weights, rockBump, 0.45) * 0.28;
    rock += threeSidedTurned(rockMap, 61.0, weights, rockBump, 0.45) * 0.27;
    rock += threeSided(rockMap, 593.0, weights, rockBump, 0.50) * 0.22;
    rock += threeSided(rockMap, 2730.0, weights, rockBump, 0.45) * 0.23;
    vec4 soilNear = texture(soilMap, tiled(m, 2730.0)), soilFar = mix(texture(soilMap, tiled(m.yx, 341.0)), texture(soilMap, tiled(turned(m), 149.0)), 0.5);
    soilFar.b = 0.4 + (soilFar.b - 0.4) * 1.4; // Two sizes hide the repetition, but have less contrast.
    vec4 blade = texture(grassMap, tiled(m, 6553.0)), bladeWide = texture(grassMap, tiled(m.yx, 1300.0));
    float wide = texture(soilMap, tiled(m, 21.0)).a, middle = 0.47 + (texture(soilMap, tiled(m, 170.0)).a - 0.47) * 0.45 + (texture(soilMap, tiled(turned(m), 31.0)).a - 0.47) * 0.85;
    vec4 plants = texture(coverMap, coverUV(tilePos)), wild = wildAt(planetUp); float blossom = feature.r; feature.r = wild.b > 0.3 ? 0.0 : plants.g;
    feature.a = max(feature.a, smoothstep(0.2, 0.5, wild.g)); vec2 settled = settledAt(planetUp);

    float heat = climate.r - h * LAPSE;
    float vary = (middle - 0.47) + (soilFar.b - 0.4) * 0.5;
    float edge = (soilFar.b - 0.4) * 0.16 + (rock.x - 0.5) * 0.14;
    float desert = smoothstep(0.58, 0.72, climate.r) * (1.0 - smoothstep(0.26, 0.46, wet));

    // Rock, redder and more clearly layered in deserts.
    float strata = texture(soilMap, vec2(h / mix(420.0, 130.0, desert) + wide * 0.5 + rock.x * 0.03, h / 1900.0)).b;
    vec3 rockColor = mix(vec3(0.115, 0.112, 0.112), vec3(0.36, 0.345, 0.33), smoothstep(0.32, 0.68, rock.x));
    rockColor = mix(rockColor, rockColor * vec3(1.14, 1.0, 0.86), smoothstep(0.42, 0.62, middle * 0.6 + rock.y * 0.4));
    rockColor = mix(rockColor, rockColor * vec3(1.75, 1.02, 0.62) * (0.55 + 1.1 * strata), desert);
    rockColor *= (0.70 + 0.75 * strata) * (0.72 + 0.56 * wide);

    // Painted hills: bright mineral bands. Volcanoes: black basalt. Icebergs: blue ice. Towers: pale limestone, half overgrown.
    float band = h / 23.0 + wide * 2.6 + rock.x * 0.35, stripe = hash1(ivec2(int(floor(band)) & 1023, 5), 701u), next = hash1(ivec2((int(floor(band)) + 1) & 1023, 5), 701u);
    stripe = mix(stripe, next, smoothstep(0.75, 1.0, fract(band)));
    vec3 mineral = stripe < 0.3 ? mix(vec3(0.42, 0.10, 0.06), vec3(0.55, 0.22, 0.09), stripe / 0.3) : stripe < 0.6 ? mix(vec3(0.55, 0.22, 0.09), vec3(0.66, 0.45, 0.17), (stripe - 0.3) / 0.3)
                 : stripe < 0.8 ? mix(vec3(0.66, 0.45, 0.17), vec3(0.64, 0.58, 0.48), (stripe - 0.6) / 0.2) : mix(vec3(0.64, 0.58, 0.48), vec3(0.34, 0.20, 0.19), (stripe - 0.8) / 0.2);
    mineral *= (0.75 + 0.5 * rock.x) * (0.8 + 0.4 * wide);
    rockColor = mix(rockColor, rockColor * vec3(1.75, 1.02, 0.66) * (0.60 + 0.9 * strata), region.b * (1.0 - desert)); // Red canyon walls.
    rockColor = mix(rockColor, mineral, feature.a);
    float basalt = smoothstep(0.10, 0.40, region.r + vary * 0.15);
    rockColor = mix(rockColor, mix(vec3(0.030, 0.029, 0.031), vec3(0.115, 0.100, 0.095), rock.x) * (0.8 + 0.5 * strata), basalt);
    float berg = smoothstep(-0.012, -0.022, climate.a) * smoothstep(0.26, 0.22, climate.r);
    rockColor = mix(rockColor, mix(vec3(0.16, 0.42, 0.56), vec3(0.62, 0.78, 0.86), clamp(rock.x * 0.8 + 0.25 * strata + 0.1, 0.0, 1.0)), berg);
    float overgrown = region.g * smoothstep(0.42, 0.66, middle * 0.5 + soilFar.b * 0.5 + 0.25 * flatness);
    rockColor = mix(rockColor, rockColor * 1.25, region.g);
    rockColor = mix(rockColor, vec3(0.060, 0.105, 0.030) * (0.5 + 1.1 * soilNear.b), overgrown);

    // Loose ground: earth and stones, sand in deserts and on beaches.
    vec3 color = mix(vec3(0.17, 0.145, 0.115), vec3(0.35, 0.315, 0.26), clamp(soilNear.b * 0.6 + soilFar.b * 0.6, 0.0, 1.0));
    float beach = (1.0 - smoothstep(3.0, 6.5, h + vary * 6.0)) * (1.0 - smoothstep(0.1, 0.5, region.a));
    float sandy = max(desert, beach * smoothstep(0.80, 0.92, flatness + edge));
    vec3 sand = mix(vec3(0.70, 0.60, 0.43), vec3(0.64, 0.43, 0.23), desert * (1.0 - beach)) * (0.88 + 0.5 * (soilNear.b - 0.4) + 0.5 * vary);
    float ripple = texture(waterMap, tiled(m * vec2(1.0, 2.2), 2048.0)).b;
    color = mix(color, sand * (0.9 + 0.25 * ripple), sandy);
    color = mix(color, mineral * 1.15, feature.a * (1.0 - beach) * 0.85);
    color = mix(color, vec3(0.070, 0.064, 0.064) * (0.6 + soilNear.b), basalt * (1.0 - beach * 0.6));
    vec4 crust = texture(treeMap, tiled(m, 170.0)); // Salt dries into plates with raised edges.
    color = mix(color, vec3(0.80, 0.775, 0.73) * (0.86 + 0.16 * smoothstep(0.50, 0.15, crust.b) + 0.10 * (soilNear.b - 0.4)), smoothstep(0.35, 0.65, feature.b + vary * 0.4));
    vec3 bump = flatBump(soilNear) * mix(1.1, 0.35, sandy) + 0.7 * flatBump(soilFar) * mix(1.0, 0.4, sandy);

    // Grass, down to single blades.
    float grass = smoothstep(0.30, 0.60, plants.b + (soilFar.b - 0.4) * 0.9 + (soilNear.b - 0.4) * 0.5);
    float tip = blade.b * 0.6 + bladeWide.b * 0.4;
    vec3 grassColor = grassTint(heat, wet + vary * 0.3, clamp(0.45 + vary * 1.3 + (tip - 0.45) * 0.9 + (blade.a - 0.5) * 0.25, 0.0, 1.0)) * (0.62 + 0.85 * tip);
    vec3 grassBump = flatBump(blade) * 0.8 + flatBump(bladeWide) * 0.6 + flatBump(soilFar) * 0.5;
    color = mix(color, grassColor, grass); bump = mix(bump, grassBump, grass);

    // Under trees: dark earth and real shadows nearby, a painted canopy far away.
    float far = smoothstep(treeRange * 0.72, treeRange * 0.98, dist);
    vec4 tree = texture(treeMap, tiled(m, 256.0));
    color = mix(color, vec3(0.085, 0.070, 0.040) * (0.6 + soilNear.b), plants.a * 0.55 * (1.0 - far));
    float canopy = far * smoothstep(0.22, 0.42, plants.a + (tree.b - 0.6) * 0.5);
    float shadow = 1.0;
    if (dist < 1300.0) shadow = mix(tileSize < 1500.0 ? treeShadow(tilePos) : 1.0, 1.0, smoothstep(800.0, 1300.0, dist));
    shadow = min(shadow, mix(1.0, 1.0 - 0.55 * plants.a, smoothstep(800.0, 1300.0, dist) * (1.0 - far)));

    float rocky = 1.0 - smoothstep(0.70, 0.79, flatness + edge);
    color = mix(color, rockColor, rocky); bump = mix(bump, rockBump, rocky);
    int kind = heat < 0.44 ? 1 : 2;
    vec3 canopyColor = mix(treeTint(1, heat, tree.a, 0.0), treeTint(2, heat, tree.a, feature.g - blossom), smoothstep(0.38, 0.50, heat)) * (0.45 + 0.75 * tree.b);
    color = mix(color, canopyColor, canopy); bump = mix(bump, flatBump(tree) * 1.2, canopy);
    color *= mix(0.55, 1.0, smoothstep(0.4, 1.8, h)); // Wet sand at the water's edge.

    float snow = smoothstep(0.205, 0.145, heat + (0.75 - open) * 0.10 - vary * 0.10) * smoothstep(0.60, 0.72, flatness + edge * 1.3) * smoothstep(0.3, 1.5, h);
    snow *= 1.0 - 0.45 * canopy;
    color = mix(color, vec3(0.80, 0.84, 0.90), snow); bump = mix(bump, flatBump(soilNear) * 0.12 + rockBump * 0.10, snow);

    vec3 shine = vec3(0.0);
    if (settled.g > 0.3 && plants.a < 0.5) farmland(h, flatness, soilNear, soilFar, blade, smoothstep(0.35, 0.55, settled.g + 0.1 * vary) * smoothstep(0.90, 0.95, flatness) * smoothstep(2.0, 4.0, h), color, bump);
    if (wild.r > 0.3) paddies(h, flatness, soilNear, blade, smoothstep(0.35, 0.6, wild.r) * smoothstep(3.0, 5.0, h), n, color, bump, shine);
    if (wild.b > 0.3) springs(plants.g, flatness, soilNear, soilFar, rock.x, smoothstep(0.35, 0.6, wild.b + 0.2 * vary), color, bump, shine);
    vec3 glow = vec3(0.0); float town = city(h, flatness, settled.r, soilNear, soilFar, wide, color, bump, shine, glow);
    shadow = min(mix(shadow, 1.0, town * 0.5), shadowOfCity(worldPos));

    vec3 bumped = normalize(n + bump);
    float cavity = mix(mix(1.0, 0.62 + 0.76 * rock.x, rocky), 0.75 + 0.5 * tree.b, canopy);
    float shade = open * mix(cavity, 1.0, snow);
    float direct = clamp(dot(bumped, sunHere), 0.0, 1.0) * sunlight * shadow;
    color *= lightOn(bumped, sunHere, direct, shade * (0.55 + 0.45 * shadow)) + glow;
    if (shine.r > 0.0) color = mix(color, mirrored(normalize(n + flatBump(texture(waterMap, tiled(m + time * vec2(0.6, 0.4), 4096.0))) * 0.04), sunlight * shadow), shine.r);
    if (feature.r > 0.02) { // Lava: dark plates drifting on a glowing melt, with a hot edge on the rock beside it.
        float drift = time * 0.6;
        vec4 plates = texture(treeMap, tiled(m + vec2(drift, -drift * 0.6), 190.0)), finer = texture(treeMap, tiled(turned(m) + vec2(-drift, drift), 420.0));
        float melt = 1.0 - smoothstep(0.30, 0.62, plates.b * 0.65 + finer.b * 0.35), flow = smoothstep(0.35, 0.65, feature.r);
        vec3 hot = mix(vec3(1.5, 0.16, 0.01), vec3(4.2, 1.5, 0.22), melt * melt) * (0.10 + 1.3 * melt) + vec3(0.02);
        color = mix(color + vec3(0.25, 0.045, 0.005) * feature.r, hot, flow);
    }
    return color;
}

)" R"(
// The sea floor: sand, silt, rock, reefs and meadows of sea grass, under moving nets of light.
vec3 seabed(float depth, vec4 climate, float dist, vec4 surface, vec4 region) {
    vec2 m = flatPos.xz;
    vec3 n = unpackNormal(surface.xy), weights = pow(abs(n), vec3(4.0));
    weights /= weights.x + weights.y + weights.z;
    vec3 rockBump = vec3(0.0);
    vec2 rock = threeSided(rockMap, 61.0, weights, rockBump, 0.5) * 0.34;
    rock += threeSidedTurned(rockMap, 170.0, weights, rockBump, 0.5) * 0.33;
    rock += threeSided(rockMap, 1400.0, weights, rockBump, 0.5) * 0.33;
    vec4 soilNear = texture(soilMap, tiled(m, 2730.0)), soilFar = mix(texture(soilMap, tiled(m.yx, 341.0)), texture(soilMap, tiled(turned(m), 149.0)), 0.5);
    float wide = texture(soilMap, tiled(m, 21.0)).a, middle = texture(soilMap, tiled(m, 170.0)).a;
    vec4 plants = texture(coverMap, coverUV(tilePos));
    float warm = smoothstep(0.42, 0.60, climate.r), bright = exp(-depth / 60.0), dark = smoothstep(90.0, 330.0, depth), edge = (soilFar.b - 0.4) * 0.16 + (rock.x - 0.5) * 0.18;

    // Pale coral sand in warm shallows, then grey sand, then brown ooze. Currents leave ripples.
    vec3 color = mix(mix(vec3(0.40, 0.37, 0.30), vec3(0.74, 0.68, 0.53), warm), vec3(0.25, 0.225, 0.185), smoothstep(20.0, 260.0, depth));
    color *= (0.72 + 0.6 * soilFar.b) * (0.82 + 0.4 * wide) * (0.86 + 0.35 * soilNear.b);
    vec4 ripple = texture(waterMap, tiled(m * vec2(1.0, 2.6) + wide * 40.0, 900.0)), dune = texture(waterMap, tiled(turned(m) * vec2(0.8, 2.0), 70.0));
    vec3 bump = flatBump(ripple) * 0.9 * (1.0 - 0.6 * dark) + flatBump(dune) * 0.55 + flatBump(soilNear) * 0.35;
    color *= 0.80 + 0.40 * ripple.b;

    // Rock, crusted with algae where there is light.
    vec3 stone = mix(vec3(0.070, 0.070, 0.078), vec3(0.27, 0.25, 0.23), smoothstep(0.28, 0.72, rock.x)) * (0.7 + 0.6 * wide);
    vec3 crust = mix(mix(vec3(0.17, 0.20, 0.07), vec3(0.30, 0.12, 0.16), smoothstep(0.40, 0.62, middle)), vec3(0.34, 0.24, 0.08), smoothstep(0.5, 0.75, soilFar.b));
    stone = mix(stone, crust * (0.5 + rock.x), smoothstep(0.35, 0.65, soilFar.a * 0.6 + rock.y * 0.5) * (0.25 + 0.65 * bright));
    float berg = smoothstep(-0.012, -0.022, climate.a) * smoothstep(0.26, 0.22, climate.r) * smoothstep(0.75, 0.55, n.y);
    stone = mix(stone, mix(vec3(0.16, 0.42, 0.56), vec3(0.62, 0.78, 0.86), rock.x), berg);
    stone = mix(stone, vec3(0.045, 0.042, 0.045) * (0.6 + rock.x), smoothstep(0.10, 0.40, region.r));
    float rocky = max(1.0 - smoothstep(0.70, 0.84, n.y + edge), smoothstep(0.62, 0.72, middle + (rock.x - 0.5) * 0.3) * 0.8);
    color = mix(color, stone, rocky); bump = mix(bump, rockBump, rocky);

    // Reefs: heads of coral in many colours, seen from a distance as a patchwork. In the deep it is the crust around vents.
    vec4 heads = texture(treeMap, tiled(m, 300.0)), knobs = texture(treeMap, tiled(turned(m), 900.0));
    float reef = smoothstep(0.25, 0.55, plants.a + (heads.b - 0.6) * 0.6);
    float pick = fract(heads.a * 7.0 + 0.3 * knobs.a);
    vec3 coral = pick < 0.25 ? vec3(0.52, 0.24, 0.10) : pick < 0.45 ? vec3(0.44, 0.13, 0.24) : pick < 0.62 ? vec3(0.50, 0.42, 0.12) : pick < 0.80 ? vec3(0.19, 0.30, 0.14) : vec3(0.28, 0.17, 0.42);
    coral = mix(coral, pick < 0.4 ? vec3(0.46, 0.22, 0.06) : pick < 0.7 ? vec3(0.60, 0.55, 0.30) : vec3(0.09, 0.07, 0.07), smoothstep(120.0, 200.0, depth));
    color = mix(color, coral * (0.35 + 0.85 * heads.b * knobs.b + 0.35 * knobs.b), reef); bump = mix(bump, flatBump(heads) * 1.1 + flatBump(knobs) * 0.9, reef);
    // Meadows of sea grass.
    vec4 blade = texture(grassMap, tiled(m, 2600.0));
    float grass = smoothstep(0.30, 0.60, plants.b + (soilFar.b - 0.4) * 1.1) * (1.0 - rocky) * (1.0 - reef);
    color = mix(color, mix(vec3(0.045, 0.085, 0.025), vec3(0.13, 0.19, 0.055), blade.b) * (0.6 + 0.8 * middle), grass); bump = mix(bump, flatBump(blade) * 0.9, grass);
    color = mix(color, vec3(0.085, 0.095, 0.060) * (0.6 + 0.8 * soilFar.b), smoothstep(0.1, 0.5, region.a) * (1.0 - rocky));

    vec3 bumped = normalize(n + bump), sun = normalize(vec3(sunHere.x / 1.33, sqrt(1.0 - (1.0 - sunHere.y * sunHere.y) / 1.77), sunHere.z / 1.33));
    // Waves gather the sunlight into bright nets.
    vec2 q = m + sun.xz / sun.y * depth * 0.2; float t = time;
    float one = texture(waterMap, tiled(q + t * vec2(1.6, 0.9), 520.0)).b, two = texture(waterMap, tiled(turned(q) - t * vec2(1.1, 1.9), 260.0)).b;
    float net = pow(clamp(1.0 - abs(one - two) * 5.5, 0.0, 1.0), 3.0), focus = exp(-depth / 55.0) * smoothstep(0.5, 4.0, depth);
    float direct = clamp(dot(bumped, sun), 0.0, 1.0) * surface.z * mix(1.0, 0.45 + 2.3 * net, focus);
    float shade = surface.w * mix(0.72 + 0.5 * soilFar.b, 0.55 + 0.9 * rock.x, rocky);
    vec3 lit = color * (lightOn(bumped, sun, direct, shade) + lampOn(worldPos, bumped, toLamp));
    if (plants.g > 0.02 || (depth > 170.0 && plants.a > 0.3)) { // Lava, and cracks that glow between the vents.
        vec4 plates = texture(treeMap, tiled(m, 190.0)); float melt = smoothstep(0.34, 0.10, plates.b);
        lit += vec3(2.2, 0.40, 0.04) * melt * max(smoothstep(0.3, 0.7, plants.g), 0.5 * smoothstep(170.0, 230.0, depth) * smoothstep(0.35, 0.7, plants.a));
    }
    return lit;
}
void main() {
    vec3 up, color; float dist, h; vec4 surface;
    startGround(up, dist, h, surface);
    vec4 climate = climateAt(up), region = regionAt(up), feature = featureAt(up);
    surface.z *= shadowOfShip() * shadowOfThings() * shadowOfClouds(max(h, 0.0));
    if (h < 0.0 && layer == 0) {
        vec3 body; vec4 top = sea(-h, climate.r, dist, surface, region, body);
        finalColor = finishAir(top.rgb + body * (1.0 - top.a), worldPos);
        return;
    }
    if (h >= 0.0) color = land(h, climate, dist, surface, region, feature);
    else {
        seaColor = murky(seaTint, region);
        bool hidden = camRadius > PLANET && -h * dist / max(camRadius - PLANET - h, 1.0) > 130.0; // Nothing is seen that deep from above.
        color = hidden ? vec3(0.0) : seabed(-h, climate, dist, surface, region);
    }
    finalColor = finish(color, worldPos);
}
)";

// The surface of the sea over a sea floor that has been drawn already. Gives colours multiplied by their alpha.
static const char* const WATER_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL CLOUD_GLSL FINISH_GLSL TERRAIN_GLSL_DRAW GROUND_GLSL SEA_GLSL GROUND_GLSL_START R"(
uniform float splitRange;    // Further away, the ground and the water are drawn as one.
void main() {
    vec3 up; float dist, h; vec4 surface;
    startGround(up, dist, h, surface);
    if (h > 0.0) discard;
    vec4 climate = climateAt(up), region = regionAt(up);
    surface.z *= shadowOfShip() * shadowOfThings() * shadowOfClouds(0.0);
    vec3 body; vec4 top = sea(-h, climate.r, dist, surface, region, body);
    if (camRadius >= PLANET) {
        // Nothing shows through far away, or where the water is seen so flat that there may be no floor behind it.
        float through = -h * dist / max(camRadius - PLANET, 1.0);
        float whole = max(smoothstep(splitRange * 0.6, splitRange * 0.92, dist), smoothstep(70.0, 125.0, through) * smoothstep(60.0, 140.0, dist)), a = mix(top.a, 1.0, whole);
        vec3 color = top.rgb + body * (1.0 - top.a) * whole;
        finalColor = vec4(finishAir(color / max(a, 0.001), worldPos).rgb * a, a);
        return;
    }
    // From below: the whole sky is squeezed into a bright circle, and around it the waves mirror the deep.
    vec2 m = flatPos.xz;
    vec3 n = normalize(vec3(0.0, -1.0, 0.0) + 0.30 * flatBump(texture(waterMap, tiled(m + time * vec2(7.0, 3.0), 128.0))) + 0.35 * flatBump(texture(waterMap, tiled(turned(m + time * vec2(-3.0, 4.0)), 190.0)))
                       + 0.30 * flatBump(texture(waterMap, tiled(m + time * vec2(-1.2, 1.7), 1400.0))));
    vec3 dir = -normalize(viewLevel), outside = refract(dir, n, 1.33);
    float window = dot(outside, outside) > 0.0 ? 1.0 - pow(1.0 - clamp(outside.y, 0.0, 1.0), 4.0) : 0.0;
    vec3 sky = skyTint * mix(vec3(1.97, 1.70, 1.32), vec3(0.55, 0.85, 1.0), clamp(outside.y * 1.6, 0.0, 1.0)) * 1.15
             + sunTint * surface.z * (9.0 * pow(max(dot(outside, sunHere), 0.0), 260.0) + 0.55 * pow(max(dot(outside, sunHere), 0.0), 12.0));
    vec3 mirror = underGlow(normalize(worldPos)) * 1.15 + seaTint * (skyTint * 0.5 + sunTint * 0.5 * surface.z) * smoothstep(0.45, 0.75, texture(waterMap, tiled(m + time * vec2(1.2, -0.7), 900.0)).b);
    float white = foam(texture(waterMap, tiled(m + time * vec2(-1.2, 1.7), 2048.0)).b * 0.6 + 0.25, texture(waterMap, tiled(turned(m.yx - time * vec2(5.0, 2.0)), 23.0)).b * 0.6 + 0.22);
    vec3 color = mix(mix(mirror, sky, window), vec3(0.70, 0.86, 0.92) * (skyTint + sunTint * 0.3), white * 0.8);
    float a = mix(1.0, 0.70, window * (1.0 - white));
    if (climate.r < 0.17) { color = mix(color, vec3(0.20, 0.42, 0.50) * skyTint * 1.6, 0.75); a = 1.0; }
    finalColor = vec4(finish(color, worldPos).rgb * a, a);
}
)";

// ---------------------------------------------------------------------------------------------
// Trees: one instance per plant cell of a tile. Cells without the right kind of plant draw nothing.
// ---------------------------------------------------------------------------------------------
static const char* const TREE_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL TERRAIN_GLSL_DRAW R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;         // Shading inside the crown, how far it sways, unused, 1 for leaves and 0 for wood.
uniform ivec2 squareCell;    // First plant cell of a square of the tile.
uniform int squareCells;
uniform int kind;
uniform vec2 distances;      // This shape is used between these distances.
out vec3 worldPos;
out vec3 normal;
out vec2 uv;
out vec4 look;               // Shading, leaf, random value, snow.
flat out float autumn;
flat out vec4 site;          // Sunlight, open sky, heat, random value.
flat out vec3 sunLevel, sunShine, skyShine;
void main() {
    ivec2 cell = squareCell + ivec2(gl_InstanceID % squareCells, gl_InstanceID / squareCells);
    vec4 plant = texelFetch(coverMap, cell + ivec2(COVER_BORDER), 0);
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0); // Outside the screen.
    if (int(plant.r * 16.0 + 0.5) != kind) return;
    vec2 m = plantPosition(cell), metres = tileMetres + m; bool wet = kind >= 7;
    mat3 level; vec3 planetUp; float h = tileHeight(m); if (!wet) h = max(h, 0.0);
    vec3 base = placeOnTile(m, h, level, planetUp);
    vec2 r = plantLuck(cell, 501u);
    float d = length(base) * (0.88 + 0.24 * r.x); // Every tree changes shape at its own distance.
    if (d < distances.x || d >= distances.y) return;

    float tall = plantLuck(cell, 341u).x, reach = wet ? seaRange : treeRange, size = (0.65 + 0.6 * tall) * (1.0 - smoothstep(reach * 0.75, reach, d));
    if (kind == 7) size = min(size * 1.3, -h * 0.94 / 22.0); // Kelp ends below the waves.
    float turn = r.y * 6.2831853, c = cos(turn), s = sin(turn);
    mat2 spin = mat2(c, s, -s, c);
    vec3 p = vertexPosition * size;
    p.xz = spin * p.xz * (0.9 + 0.3 * r.x);
    p.xz += vertexColor.g * size * (wet ? 2.6 * vec2(sin(time * 0.55 + metres.x * 0.02 + p.y * 0.16), cos(time * 0.43 + metres.y * 0.02 + p.y * 0.13))
                                        : 0.22 * vec2(sin(time * 1.7 + metres.x * 0.05 + p.y), cos(time * 1.3 + metres.y * 0.05))); // Wind and currents.
    worldPos = base + level * (p - vec3(0.0, 0.35 + d * 0.0006, 0.0));
    normal = vec3(0.0, vertexNormal.y, 0.0); normal.xz = spin * vertexNormal.xz;
    uv = vertexTexCoord;
    vec4 surface = textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0);
    float heat = climateAt(planetUp).r - h * LAPSE;
    site = vec4(surface.z, surface.w, heat, r.x);
    vec2 woods = featureAt(planetUp).rg; autumn = wet ? 0.0 : woods.g - woods.r;
    if (wet) site.z = -h;
    sunLevel = transpose(level) * sunDir; lightPlace(base, sunLevel); sunShine = sunTint; skyShine = skyTint;
    look = vec4(vertexColor.r, vertexColor.a, tall, smoothstep(0.26, 0.17, heat));
    gl_Position = project(worldPos);
}
)";
static const char* const TREE_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL TERRAIN_GLSL_DRAW R"(
in vec3 worldPos;
in vec3 normal;
in vec2 uv;
in vec4 look;
flat in vec4 site;
flat in vec3 sunLevel, sunShine, skyShine;
flat in float autumn;
uniform int kind;
uniform int solid;           // 1 for the simple distant shapes, which have no leaf pictures.
out vec4 finalColor;
vec3 reefTint(float r) { // r is different for every plant.
    float q = fract(r * 17.0);
    if (kind == 7) return mix(vec3(0.16, 0.15, 0.035), vec3(0.30, 0.22, 0.05), q);
    if (kind == 13) return mix(vec3(0.16, 0.12, 0.09), vec3(0.42, 0.26, 0.10), q);
    vec3 a = q < 0.2 ? vec3(0.66, 0.30, 0.12) : q < 0.4 ? vec3(0.62, 0.17, 0.30) : q < 0.55 ? vec3(0.62, 0.52, 0.14) : q < 0.7 ? vec3(0.30, 0.22, 0.60) : q < 0.85 ? vec3(0.22, 0.42, 0.20) : vec3(0.72, 0.64, 0.50);
    return kind == 10 ? mix(a, vec3(0.36, 0.34, 0.14), 0.5) : a;
}
void main() {
    float dist = length(worldPos); sunTint = sunShine; skyTint = skyShine;
    vec3 n = normalize(normal), color; float shade = look.x;
    if (look.y < 0.5) color = kind >= 7 ? reefTint(site.w) * 0.6 : kind == 3 ? vec3(0.24, 0.19, 0.13) : vec3(0.13, 0.10, 0.075);
    else {
        color = (kind >= 7 ? reefTint(site.w) : treeTint(kind, site.z, site.w, autumn)) * (0.8 + 0.4 * fract(site.w * 37.0));
        if (solid == 1) {
            vec4 clumps = texture(treeMap, vec2(uv.x, uv.y) + site.w);
            shade *= 0.45 + 0.85 * clumps.b; n = normalize(n + vec3(clumps.x - 0.5, 0.0, clumps.y - 0.5) * 1.4);
        } else {
            vec4 leaf = texture(foliageMap, uv);
            // Distant leaves blur together, so accept thinner ones there to keep the crown full.
            if (leaf.a < mix(0.5, 0.22, smoothstep(40.0, 300.0, dist))) discard;
            color *= (0.35 + 0.95 * leaf.r) * (0.8 + 0.4 * leaf.g);
        }
        color = mix(color, vec3(0.78, 0.83, 0.90), kind >= 7 ? 0.0 : look.w * smoothstep(0.15, 0.7, n.y) * 0.85);
    }
    float facing = dot(n, sunLevel);
    float direct = (clamp(facing * 0.75 + 0.25, 0.0, 1.0) + 0.18 * clamp(-facing, 0.0, 1.0) * look.y) * site.x * (0.35 + 0.65 * shade);
    vec3 light = lightOn(n, sunLevel, direct, site.y * shade);
    if (kind >= 7) light += lampOn(worldPos, vec3(0.0), lampAt - worldPos) * 3.0 * shade;
    vec3 glow = kind == 13 ? vec3(2.6, 0.55, 0.06) * smoothstep(0.72, 0.95, uv.y) * smoothstep(0.35, 0.6, texture(treeMap, uv * 2.0 + time * 0.02).b) : vec3(0.0); // The mouths of vents.
    if (kind >= 8 && kind < 13) // In the dark, many animals shine by themselves.
        glow = (fract(site.w * 23.0) < 0.6 ? vec3(0.06, 0.55, 0.70) : fract(site.w * 41.0) < 0.5 ? vec3(0.45, 0.16, 0.75) : vec3(0.22, 0.75, 0.25)) * smoothstep(110.0, 260.0, site.z) * smoothstep(0.55, 1.0, look.x)
             * (0.55 + 0.45 * sin(time * 1.1 + site.w * 50.0)) * step(0.35, fract(site.w * 11.0)) * 0.8;
    finalColor = finish(color * light + glow, worldPos);
}
)";

// ---------------------------------------------------------------------------------------------
// Grass: one tuft per half metre close to the viewer
// ---------------------------------------------------------------------------------------------
static const char* const GRASS_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL TERRAIN_GLSL_DRAW CITY_GLSL_LAYOUT R"(
uniform vec3 cityAt;
uniform mat3 cityAxes;
in vec3 vertexPosition;       // x, height along the blade 0 to 1, z
in vec2 vertexTexCoord;       // Random values for this blade.
uniform ivec2 squareCell;     // First tuft of a square of the tile.
uniform int squareCells;
uniform float grassRange;
uniform float grassSpacing;
out vec3 worldPos;
out vec3 color;
flat out vec2 site;
void main() {
    ivec2 cell = squareCell + ivec2(gl_InstanceID % squareCells, gl_InstanceID / squareCells);
    ivec2 anywhere = cell + tileCell * int(PLANT_CELL / grassSpacing);
    vec2 r = hash2(anywhere, 601u + uint(tileFace)), r2 = hash2(anywhere, 611u + uint(tileFace));
    vec2 m = (vec2(cell) + r) * grassSpacing - 0.5 * tileSize, metres = tileMetres + m;
    gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
    vec4 plants = textureLod(coverMap, coverUV(m), 0.0);
    mat3 level; vec3 planetUp; float h = tileHeight(m); bool wet = h < -1.0; if (!wet) h = max(h, 0.0);
    vec3 base = placeOnTile(m, h, level, planetUp);
    float d = length(base);
    float tall = 1.0 - smoothstep(grassRange * 0.55, grassRange, d);
    if (tall <= 0.0 || plants.b * 1.25 < r2.x + 0.15) return;
    if (cityOn > 0.5) { vec3 off = base - cityAt; if (paved(streetsAt(vec2(dot(off, cityAxes[0]), dot(off, cityAxes[2])))) > 0.5) return; }

    vec4 climate = climateAt(planetUp);
    float clump = wrapNoise(metres / 4.0, 8192, 621u), field = wrapNoise(metres / 32.0, 1024, 622u);
    float height = (0.35 + 0.75 * clump + 0.35 * r2.y) * mix(1.25, 0.85, climate.g) * tall * (wet ? 1.7 : 1.0);
    float turn = r2.y * 6.2831853, c = cos(turn), s = sin(turn), up = vertexPosition.y;
    vec2 side = mat2(c, s, -s, c) * vertexPosition.xz;
    float gust = wet ? 1.1 * sin(time * 0.8 + metres.x * 0.06 + metres.y * 0.04) : sin(time * 2.1 + metres.x * 0.11 + metres.y * 0.07) * 0.5 + sin(time * 3.7 + metres.y * 0.31) * 0.2;
    vec2 lean = (side * 0.5 + vec2(0.22, 0.14) * (0.5 + gust)) * up * up * height;
    worldPos = base + level * vec3(side.x + lean.x, up * height - 0.04, side.y + lean.y);

    vec4 surface = textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0);
    vec3 sun = transpose(level) * sunDir; lightPlace(base, sun);
    vec3 n = unpackNormal(surface.xy);
    color = grassTint(climate.r - h * LAPSE, climate.g + (field - 0.5) * 0.25, clamp(0.25 + 0.5 * clump + 0.35 * (vertexTexCoord.x - 0.5) + 0.25 * up, 0.0, 1.0)) * (0.45 + 0.75 * up);
    // Patches of wild flowers on lush ground.
    if (wet) color = mix(vec3(0.035, 0.085, 0.022), vec3(0.16, 0.25, 0.055), clump * 0.6 + 0.4 * r2.y) * (0.40 + 0.85 * up);
    else if (up > 0.9 && vertexTexCoord.y > 0.55 && field > 0.62 && climate.g > 0.45 && r2.x < 0.35)
        color = r.x < 0.4 ? vec3(0.75, 0.62, 0.10) : r.x < 0.7 ? vec3(0.75, 0.72, 0.70) : vec3(0.42, 0.16, 0.48);
    float shadow = 1.0 - 0.5 * plants.a;
    color *= lightOn(normalize(n + vec3(0.0, 0.5, 0.0)), sun, clamp(dot(n, sun) * 0.8 + 0.2, 0.0, 1.0) * surface.z * shadow, surface.w) + lampOn(worldPos, vec3(0.0), lampAt - worldPos) * 3.0;
    gl_Position = project(worldPos);
}
)";
static const char* const GRASS_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
in vec3 color;
out vec4 finalColor;
void main() { finalColor = finish(color, worldPos); }
)";

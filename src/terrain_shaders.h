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
uniform float treeRange;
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
    broad = mix(broad, fall * (0.75 + 0.5 * vary), autumn * step(0.12, fract(vary * 11.0)));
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
uniform vec2 parentMix;       // How much of the parent to show at once, and how much more with distance.
out vec3 worldPos;            // Relative to the camera.
out vec3 flatPos;             // Along the face, with the height in y.
out vec2 tilePos;
out vec3 sunLevel, viewLevel; // Directions of the sun and the viewer in level axes.
out vec3 planetUp;
out vec3 sunShine, skyShine;
out float toParent;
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
    float raw = heightAt(m, toParent), h = max(raw, 0.0);
    worldPos = placeOnTile(m, h, level, planetUp);
    tilePos = m;
    flatPos = vec3(tileMetres.x + m.x, h, tileMetres.y + m.y);

    // Real bumps for nearby rocks and waves.
    float near = 1.0 - smoothstep(500.0, 1400.0, length(worldPos));
    if (near > 0.0) {
        float flatness = unpackNormal(textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0).xy).y;
        float rock = textureLod(rockMap, tiled(flatPos.xz, 512.0), 2.0).b - 0.5;
        float bump = near * rock * 4.5 * (1.0 - smoothstep(0.70, 0.88, flatness)) * step(0.0, raw);
        float swell = textureLod(waterMap, tiled(flatPos.xz + vec2(time * 7.0, time * 3.0), 128.0), 2.0).b - 0.45;
        bump += near * swell * 3.0 * smoothstep(1.0, 14.0, -raw) * smoothstep(0.12, 0.2, climateAt(planetUp).r);
        worldPos += level[1] * bump; flatPos.y += bump;
    }
    worldPos -= level[1] * vertexPosition.y * spacing * 3.0;
    sunLevel = transpose(level) * sunDir;
    viewLevel = -transpose(level) * worldPos;
    lightPlace(worldPos, sunLevel);
    sunShine = sunTint; skyShine = skyTint;
    gl_Position = project(worldPos);
}
)";

static const char* const TERRAIN_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL CLOUD_GLSL FINISH_GLSL TERRAIN_GLSL_DRAW R"(
in vec3 worldPos;
in vec3 flatPos;
in vec2 tilePos;
in vec3 sunLevel, viewLevel;
in vec3 planetUp;
in vec3 sunShine, skyShine;
in float toParent;
out vec4 finalColor;
uniform sampler2D parentHeightMap;
uniform sampler2D parentSurfaceMap;
uniform vec3 parentPlace;
uniform vec4 blobs[16];      // Rocks and other things that cast a round shadow: middle and radius.
uniform int blobCount;
vec3 sunHere;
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
    if (sunHere.y < 0.02) return 1.0;
    float high = max(2000.0, h); // The storms themselves are dealt with in underClouds().
    vec3 q = drifted(planetUp * (PLANET + h) + toPlanet * sunDir * (high - h) / max(sunHere.y, 0.15)); vec4 w = weatherAt(q);
    float base, top; cloudLimits(w, base, top);
    return 1.0 - 0.74 * cloudDensity(q, max(base + 260.0, high), w, 1.5) * smoothstep(top, base, h);
}

)" R"( // Visual Studio 2022 allows no more than 16 kB in one piece.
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
vec3 flatBump(vec4 t) { return vec3(t.x * 2.0 - 1.0, 0.0, t.y * 2.0 - 1.0); }

// The shadows of nearby trees, which stand where plantPosition() puts them.
float treeShadow(vec2 metres) {
    vec2 away = -normalize(sunHere.xz + 1e-5);
    ivec2 centre = ivec2(floor((metres - away * 6.0 + 0.5 * tileSize) / PLANT_CELL));
    float light = 1.0;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        ivec2 cell = centre + ivec2(x, z);
        vec4 plant = texelFetch(coverMap, cell + ivec2(COVER_BORDER), 0);
        int kind = int(plant.r * 8.0 + 0.5);
        if (kind == 0) continue;
        float size = kind == 4 ? 0.35 : kind == 6 ? 0.45 : 0.65 + 0.6 * plantLuck(cell, 341u).x;
        vec2 q = metres - plantPosition(cell);
        float reach = 13.0 * size, t = clamp(dot(q, away) / reach, 0.0, 1.0);
        float radius = (kind == 1 ? 3.4 * (1.0 - 0.8 * t) : kind == 3 ? 1.0 + 2.2 * t : kind == 5 ? 0.6 + 4.6 * smoothstep(0.35, 0.75, t) : kind == 6 ? 1.0 : 3.0 + 1.6 * t * (1.0 - t) * 4.0) * size;
        light = min(light, 0.25 + 0.75 * smoothstep(radius * 0.55, radius * 1.15, length(q - away * reach * t)));
    }
    return light;
}

vec3 sea(float depth, float heat, float dist, vec4 surface, vec4 region) {
    vec2 m = flatPos.xz;
    vec4 a = texture(waterMap, tiled(m + time * vec2(7.0, 3.0), 128.0)), w = texture(waterMap, tiled(turned(m.yx - time * vec2(5.0, 2.0)), 23.0)), b = texture(waterMap, tiled(turned(m + time * vec2(-3.0, 4.0)), 190.0));
    vec4 c = texture(waterMap, tiled(m + time * vec2(-1.2, 1.7), 2048.0));
    float calm = smoothstep(0.0, 10.0, depth) * 0.7 + 0.3;
    vec3 n = normalize(vec3(0.0, 1.0, 0.0) + calm * (flatBump(a) * 0.35 + flatBump(w) * 0.35 + flatBump(b) * 0.45 + flatBump(c) * 0.35));
    vec3 view = normalize(viewLevel);

    // Sand shows through shallow water, and dark mud in lakes and swamps.
    vec3 bed = mix(vec3(0.50, 0.44, 0.32), vec3(0.085, 0.095, 0.060), smoothstep(0.05, 0.4, region.a)) * exp(-depth * vec3(0.42, 0.13, 0.11));
    vec3 deep = mix(vec3(0.010, 0.045, 0.075), vec3(0.012, 0.095, 0.105), smoothstep(0.4, 0.75, heat)) * (1.0 - exp(-depth * 0.16));
    deep = mix(deep, vec3(0.040, 0.062, 0.030) * (1.0 - exp(-depth * 0.5)), region.a * 0.85); // Murky swamps and lakes.
    vec3 color = (bed * 1.3 + deep * 1.6) * (skyTint * 0.75 + sunTint * 0.36 * surface.z);
    float fresnel = 0.02 + 0.98 * pow(1.0 - clamp(dot(n, view), 0.0, 1.0), 5.0);
    vec3 up = reflect(-view, n);
    color = mix(color, skyTint * mix(vec3(1.97, 1.70, 1.32), vec3(0.44, 0.75, 0.92), clamp(up.y * 1.6, 0.0, 1.0)) * 0.80, min(fresnel, 0.75));
    float gloss = mix(120.0, 45.0, smoothstep(200.0, 5000.0, dist));
    color += sunTint * 0.55 * pow(clamp(dot(up, sunHere), 0.0, 1.0), gloss) * surface.z;

    // Surf rolls in over the shallows, and a few whitecaps break further out.
    float surf = smoothstep(0.35, 1.0, sin(depth * 2.6 + time * 0.9 + a.a * 7.0)) * smoothstep(3.2, 0.3, depth) + smoothstep(0.5, 0.0, depth);
    surf *= 1.0 - 0.9 * smoothstep(0.1, 0.5, region.a); // Lakes and swamps are calm.
    float caps = smoothstep(0.66, 0.80, a.b * 0.5 + b.b * 0.55) * smoothstep(4.0, 20.0, depth) * 0.5;
    color = mix(color, vec3(0.82, 0.88, 0.90) * (skyTint * 0.85 + sunTint * 0.34 * surface.z), clamp(surf * smoothstep(0.30, 0.62, c.b * 0.6 + b.b * 0.5) + caps * c.b, 0.0, 0.9));

    // Polar seas freeze into floes.
    float ice = smoothstep(0.17, 0.12, heat + 0.10 * (texture(waterMap, tiled(m, 24.0)).b - 0.5));
    if (ice > 0.0) {
        float floes = texture(treeMap, tiled(m, 48.0)).b * 0.7 + 0.3 * texture(treeMap, tiled(m.yx, 170.0)).b;
        float solid = smoothstep(0.02, 0.06, ice - 0.62 + floes * 0.9);
        vec4 snow = texture(soilMap, tiled(m, 512.0));
        vec3 sn = normalize(vec3(0.0, 1.0, 0.0) + flatBump(snow) * 0.5);
        color = mix(color, vec3(0.74, 0.82, 0.90) * lightOn(sn, sunHere, max(dot(sn, sunHere), 0.0) * surface.z, 1.0) * (0.85 + 0.3 * snow.b), solid * step(0.001, ice));
    }
    return color;
}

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
    vec4 plants = texture(coverMap, coverUV(tilePos)); feature.r = plants.g;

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
    vec3 canopyColor = mix(treeTint(1, heat, tree.a, 0.0), treeTint(2, heat, tree.a, feature.g), smoothstep(0.38, 0.50, heat)) * (0.45 + 0.75 * tree.b);
    color = mix(color, canopyColor, canopy); bump = mix(bump, flatBump(tree) * 1.2, canopy);
    color *= mix(0.55, 1.0, smoothstep(0.4, 1.8, h)); // Wet sand at the water's edge.

    float snow = smoothstep(0.205, 0.145, heat + (0.75 - open) * 0.10 - vary * 0.10) * smoothstep(0.60, 0.72, flatness + edge * 1.3) * smoothstep(0.3, 1.5, h);
    snow *= 1.0 - 0.45 * canopy;
    color = mix(color, vec3(0.80, 0.84, 0.90), snow); bump = mix(bump, flatBump(soilNear) * 0.12 + rockBump * 0.10, snow);

    vec3 bumped = normalize(n + bump);
    float cavity = mix(mix(1.0, 0.62 + 0.76 * rock.x, rocky), 0.75 + 0.5 * tree.b, canopy);
    float shade = open * mix(cavity, 1.0, snow);
    float direct = clamp(dot(bumped, sunHere), 0.0, 1.0) * sunlight * shadow;
    color *= lightOn(bumped, sunHere, direct, shade * (0.55 + 0.45 * shadow));
    if (feature.r > 0.02) { // Lava: dark plates drifting on a glowing melt, with a hot edge on the rock beside it.
        float drift = time * 0.6;
        vec4 plates = texture(treeMap, tiled(m + vec2(drift, -drift * 0.6), 190.0)), finer = texture(treeMap, tiled(turned(m) + vec2(-drift, drift), 420.0));
        float melt = 1.0 - smoothstep(0.30, 0.62, plates.b * 0.65 + finer.b * 0.35), flow = smoothstep(0.35, 0.65, feature.r);
        vec3 hot = mix(vec3(1.5, 0.16, 0.01), vec3(4.2, 1.5, 0.22), melt * melt) * (0.10 + 1.3 * melt) + vec3(0.02);
        color = mix(color + vec3(0.25, 0.045, 0.005) * feature.r, hot, flow);
    }
    return color;
}

void main() {
    sunHere = normalize(sunLevel); sunTint = sunShine; skyTint = skyShine;
    float dist = length(worldPos);
    vec3 up = normalize(planetUp);
    vec2 parentPos = tilePos - parentPlace.xy;
    float h = readHeight(texture(heightMap, heightUV(tilePos, tileSize)).r);
    vec4 surface = texture(surfaceMap, surfaceUV(tilePos, tileSize));
    if (toParent > 0.01) {
        h = mix(h, readHeight(texture(parentHeightMap, heightUV(parentPos, parentPlace.z)).r), toParent);
        surface = mix(surface, texture(parentSurfaceMap, surfaceUV(parentPos, parentPlace.z)), toParent);
    }
    vec4 climate = climateAt(up), region = regionAt(up), feature = featureAt(up);
    surface.z *= shadowOfShip() * shadowOfThings() * shadowOfClouds(max(h, 0.0));
    vec3 color;
    if (h < 0.0) color = sea(-h, climate.r, dist, surface, region);
    else color = land(h, climate, dist, surface, region, feature);
    finalColor = finish(color, worldPos);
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
    if (int(plant.r * 8.0 + 0.5) != kind) return;
    vec2 m = plantPosition(cell), metres = tileMetres + m;
    mat3 level; vec3 planetUp; float h = max(tileHeight(m), 0.0);
    vec3 base = placeOnTile(m, h, level, planetUp);
    vec2 r = plantLuck(cell, 501u);
    float d = length(base) * (0.88 + 0.24 * r.x); // Every tree changes shape at its own distance.
    if (d < distances.x || d >= distances.y) return;

    float tall = plantLuck(cell, 341u).x, size = (0.65 + 0.6 * tall) * (1.0 - smoothstep(treeRange * 0.75, treeRange, d));
    float turn = r.y * 6.2831853, c = cos(turn), s = sin(turn);
    mat2 spin = mat2(c, s, -s, c);
    vec3 p = vertexPosition * size;
    p.xz = spin * p.xz * (0.9 + 0.3 * r.x);
    p.xz += vertexColor.g * size * 0.22 * vec2(sin(time * 1.7 + metres.x * 0.05 + p.y), cos(time * 1.3 + metres.y * 0.05)); // Wind.
    worldPos = base + level * (p - vec3(0.0, 0.35 + d * 0.0006, 0.0));
    normal = vec3(0.0, vertexNormal.y, 0.0); normal.xz = spin * vertexNormal.xz;
    uv = vertexTexCoord;
    vec4 surface = textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0);
    float heat = climateAt(planetUp).r - h * LAPSE;
    site = vec4(surface.z, surface.w, heat, r.x);
    autumn = featureAt(planetUp).g;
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
void main() {
    float dist = length(worldPos); sunTint = sunShine; skyTint = skyShine;
    vec3 n = normalize(normal), color; float shade = look.x;
    if (look.y < 0.5) color = kind == 3 ? vec3(0.24, 0.19, 0.13) : vec3(0.13, 0.10, 0.075);
    else {
        color = treeTint(kind, site.z, site.w, autumn) * (0.8 + 0.4 * fract(site.w * 37.0));
        if (solid == 1) {
            vec4 clumps = texture(treeMap, vec2(uv.x, uv.y) + site.w);
            shade *= 0.45 + 0.85 * clumps.b; n = normalize(n + vec3(clumps.x - 0.5, 0.0, clumps.y - 0.5) * 1.4);
        } else {
            vec4 leaf = texture(foliageMap, uv);
            // Distant leaves blur together, so accept thinner ones there to keep the crown full.
            if (leaf.a < mix(0.5, 0.22, smoothstep(40.0, 300.0, dist))) discard;
            color *= (0.35 + 0.95 * leaf.r) * (0.8 + 0.4 * leaf.g);
        }
        color = mix(color, vec3(0.78, 0.83, 0.90), look.w * smoothstep(0.15, 0.7, n.y) * 0.85);
    }
    float facing = dot(n, sunLevel);
    float direct = (clamp(facing * 0.75 + 0.25, 0.0, 1.0) + 0.18 * clamp(-facing, 0.0, 1.0) * look.y) * site.x * (0.35 + 0.65 * shade);
    finalColor = finish(color * lightOn(n, sunLevel, direct, site.y * shade), worldPos);
}
)";

// ---------------------------------------------------------------------------------------------
// Grass: one tuft per half metre close to the viewer
// ---------------------------------------------------------------------------------------------
static const char* const GRASS_VERTEX_SHADER = WORLD_GLSL_COMMON SCENE_GLSL TERRAIN_GLSL_DRAW R"(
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
    mat3 level; vec3 planetUp; float h = max(tileHeight(m), 0.0);
    vec3 base = placeOnTile(m, h, level, planetUp);
    float d = length(base);
    float tall = 1.0 - smoothstep(grassRange * 0.55, grassRange, d);
    if (tall <= 0.0 || plants.b * 1.25 < r2.x + 0.15) return;

    vec4 climate = climateAt(planetUp);
    float clump = wrapNoise(metres / 4.0, 8192, 621u), field = wrapNoise(metres / 32.0, 1024, 622u);
    float height = (0.35 + 0.75 * clump + 0.35 * r2.y) * mix(1.25, 0.85, climate.g) * tall;
    float turn = r2.y * 6.2831853, c = cos(turn), s = sin(turn), up = vertexPosition.y;
    vec2 side = mat2(c, s, -s, c) * vertexPosition.xz;
    float gust = sin(time * 2.1 + metres.x * 0.11 + metres.y * 0.07) * 0.5 + sin(time * 3.7 + metres.y * 0.31) * 0.2;
    vec2 lean = (side * 0.5 + vec2(0.22, 0.14) * (0.5 + gust)) * up * up * height;
    worldPos = base + level * vec3(side.x + lean.x, up * height - 0.04, side.y + lean.y);

    vec4 surface = textureLod(surfaceMap, surfaceUV(m, tileSize), 0.0);
    vec3 sun = transpose(level) * sunDir; lightPlace(base, sun);
    vec3 n = unpackNormal(surface.xy);
    color = grassTint(climate.r - h * LAPSE, climate.g + (field - 0.5) * 0.25, clamp(0.25 + 0.5 * clump + 0.35 * (vertexTexCoord.x - 0.5) + 0.25 * up, 0.0, 1.0)) * (0.45 + 0.75 * up);
    // Patches of wild flowers on lush ground.
    if (up > 0.9 && vertexTexCoord.y > 0.55 && field > 0.62 && climate.g > 0.45 && r2.x < 0.35)
        color = r.x < 0.4 ? vec3(0.75, 0.62, 0.10) : r.x < 0.7 ? vec3(0.75, 0.72, 0.70) : vec3(0.42, 0.16, 0.48);
    float shadow = 1.0 - 0.5 * plants.a;
    color *= lightOn(normalize(n + vec3(0.0, 0.5, 0.0)), sun, clamp(dot(n, sun) * 0.8 + 0.2, 0.0, 1.0) * surface.z * shadow, surface.w);
    gl_Position = project(worldPos);
}
)";
static const char* const GRASS_FRAGMENT_SHADER = WORLD_GLSL_COMMON SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
in vec3 color;
out vec4 finalColor;
void main() { finalColor = finish(color, worldPos); }
)";

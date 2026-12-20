#include "city_renderer.h"
#include "city_skins.h"
#include "sky_shaders.h"

#include <cstddef>

namespace {
constexpr int SHADOW_SIZE = 4096;            // Also in CITY_GLSL_SHADOW.
constexpr double SIGHT = 75000, CAR_SIGHT = 3500;
constexpr double LOW_SUN = 0.02;             // Below this sine of its height, the sun casts no shadows in the city.

// Where a part of a building is. `cityRound` is the radius of the planet at the height of the streets.
#define PART_GLSL R"(
layout(location = 0) in vec4 corner;   // -1 to 1 across and 0 to 1 up.
layout(location = 1) in vec3 outward;
layout(location = 2) in vec4 foot;     // As in CityPart.
layout(location = 3) in vec4 size;
layout(location = 4) in vec4 style;
uniform float cityRound;
vec2 turned_(vec2 p, float a) { float c = cos(a), s = sin(a); return vec2(p.x * c - p.y * s, p.x * s + p.y * c); }
float stretch() { return foot.z < 0.1 ? 5.0 : 0.0; } // Parts on the ground reach into it.
vec3 along(vec3 p) { // From upright to the way up at this part of the city.
    vec3 up = normalize(vec3(foot.x, cityRound, foot.y)), east = normalize(vec3(up.y, -up.x, 0.0));
    return east * p.x + up * p.y + cross(east, up) * p.z;
}
vec3 inCity() {
    float y = corner.y * (size.z + stretch()) - stretch();
    vec2 p = turned_(corner.xz * size.xy * mix(1.0, style.x, max(y, 0.0) / size.z), foot.w + style.y * max(y, 0.0) / size.z);
    return vec3(foot.x, -dot(foot.xy, foot.xy) / (2.0 * cityRound), foot.y) + along(vec3(p.x, foot.z + y, p.y));
}
)"

const char* const WALL_VERTEX_SHADER = "#version 330\n" SCENE_GLSL PART_GLSL R"(
uniform vec3 cityAt;
uniform mat3 cityAxes;
out vec3 worldPos, normal, part, side;
flat out vec4 what;  // Look, luck, height, and height of the foot.
flat out vec3 halfSize;
void main() {
    worldPos = cityAt + cityAxes * inCity();
    float y = max(corner.y * (size.z + stretch()) - stretch(), 0.0) / size.z;
    vec3 n = outward; if (abs(n.y) < 0.9) n.y += (1.0 - style.x) * min(size.x, size.y) / size.z;
    vec2 level = turned_(n.xz, foot.w + style.y * y); normal = cityAxes * along(normalize(vec3(level.x, n.y, level.y)));
    part = vec3(corner.x * size.x, corner.y * (size.z + stretch()) - stretch(), corner.z * size.y); side = outward;
    what = vec4(style.w, size.w, size.z, foot.z); halfSize = vec3(size.xy, style.z);
    gl_Position = project(worldPos);
    if (outward.y > 0.7 && style.x > 0.999 && style.x < 0.9999) gl_Position = vec4(0.0, 0.0, 2.0, 1.0); // There is a gable on it, see Cities::build.
}
)";
const char* const SHADOW_VERTEX_SHADER = "#version 330\n" PART_GLSL R"(
uniform mat4 sunMatrix;
void main() { gl_Position = sunMatrix * vec4(inCity(), 1.0); }
)";
const char* const SHADOW_FRAGMENT_SHADER = "#version 330\nvoid main() {}\n";

const char* const WALL_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL CLOUD_GLSL FINISH_GLSL CITY_GLSL_SHADOW R"(
in vec3 worldPos, normal, part, side;
flat in vec4 what;
flat in vec3 halfSize;
uniform sampler2D rockMap;
uniform sampler2DArray citySkins; // The layers are those of CitySkin in cities.h.
uniform float sunlight;
out vec4 finalColor;
// How many metres a picture of a wall shows, and how many windows and floors.
vec4 skinSize(int layer) {
    const vec4 SIZES[12] = vec4[12](vec4(25.6, 27.3, 7.0, 7.0), vec4(22.6, 19.5, 7.0, 5.0), vec4(25.6, 23.4, 7.0, 6.0), vec4(25.6, 27.3, 7.0, 7.0), vec4(11.5, 12.4, 4.0, 4.0), vec4(14.3, 12.4, 5.0, 4.0), vec4(11.6, 12.4, 4.0, 4.0), vec4(8.6, 12.4, 3.0, 4.0),
        vec4(7.8, 6.9, 2.0, 2.0), vec4(11.7, 6.9, 3.0, 2.0), vec4(7.8, 6.9, 2.0, 2.0), vec4(11.7, 6.9, 3.0, 2.0));
    return layer < 20 ? SIZES[layer - 8] : layer < 24 ? vec4(15.0, 12.0, 3.0, 1.0) : layer < 32 ? vec4(18.0, 4.6, 3.0, 1.0) : layer == 46 ? vec4(10.0, 8.0, 4.0, 4.0) : vec4(9.6, 2.4, 4.0, 1.0);
}
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
vec3 pick(float luck, vec3 a, vec3 b, vec3 c, vec3 d) { float k = fract(luck * 7.3) * 4.0; return k < 1.0 ? a : k < 2.0 ? b : k < 3.0 ? c : d; }
// The share of a pixel inside a band around the middle of each cell.
float band(float x, float wide) { float w = max(fwidth(x), 0.002), f = abs(fract(x) - 0.5), full = 1.0 - smoothstep(0.35, 0.8, w); return mix(wide, smoothstep(0.5 * wide + 0.7 * w, 0.5 * wide - 0.7 * w, f), full); }
void main() {
    vec3 n = normalize(normal), up = upAt(worldPos), view = normalize(worldPos); float mu = dot(up, sunDir);
    int look = int(what.x + 0.5); float luck = what.y, high = what.w + part.y, night = smoothstep(0.12, -0.06, mu);
    lightAt(radiusAt(worldPos), mu); underClouds(worldPos);
    bool roof = side.y > 0.7, round_ = halfSize.z > 0.5 && halfSize.z < 1.5;
    float u = round_ ? atan(part.z, part.x) * halfSize.x : abs(side.x) > abs(side.z) ? part.z : part.x, v = part.y;
    vec4 dirt = texture(rockMap, vec2(u + luck * 40.0, high) / 23.0), fine = texture(rockMap, (roof ? part.xz : vec2(u, high)) / 5.0);

    // The wall, its windows (width, height, and the share of glass), and how much it mirrors.
    vec3 wall = vec3(0.4), glass = vec3(0.020, 0.028, 0.038); vec4 grid = vec4(3.0, 3.5, 0.0, 0.0); float mirror = 0.0, neon = 0.0;
    if (look == 0) { wall = vec3(0.20, 0.23, 0.26); glass = pick(luck, vec3(0.020, 0.055, 0.085), vec3(0.015, 0.070, 0.085), vec3(0.030, 0.050, 0.075), vec3(0.035, 0.065, 0.070)); grid = vec4(1.7, 3.9, 0.92, 0.84); mirror = 1.0; }
    else if (look == 1) { wall = vec3(0.045, 0.045, 0.05); glass = pick(luck, vec3(0.012), vec3(0.030, 0.020, 0.012), vec3(0.010, 0.018, 0.026), vec3(0.02)); grid = vec4(1.6, 3.8, 0.88, 0.78); mirror = 0.9; }
    else if (look == 2) { wall = pick(luck, vec3(0.42, 0.40, 0.37), vec3(0.34, 0.34, 0.34), vec3(0.50, 0.46, 0.40), vec3(0.30, 0.31, 0.33)); grid = vec4(3.1, 3.3, 0.62, 0.50); mirror = 0.45; }
    else if (look == 3) { wall = pick(luck, vec3(0.30, 0.115, 0.075), vec3(0.24, 0.10, 0.08), vec3(0.36, 0.19, 0.11), vec3(0.20, 0.13, 0.11)); grid = vec4(2.7, 3.4, 0.42, 0.56); mirror = 0.4; }
    else if (look == 4) { wall = pick(luck, vec3(0.50, 0.44, 0.35), vec3(0.45, 0.43, 0.40), vec3(0.56, 0.50, 0.41), vec3(0.38, 0.35, 0.32)); grid = vec4(2.4, 3.8, 0.46, 0.72); mirror = 0.45; }
    else if (look == 5) { wall = pick(luck, vec3(0.64, 0.59, 0.50), vec3(0.62, 0.47, 0.30), vec3(0.70, 0.67, 0.62), vec3(0.56, 0.42, 0.33)); grid = vec4(3.6, 3.3, 0.32, 0.48); mirror = 0.3; }
    else if (look == 6) { wall = pick(luck, vec3(0.42, 0.44, 0.46), vec3(0.30, 0.36, 0.42), vec3(0.50, 0.50, 0.48), vec3(0.36, 0.30, 0.27)) * (0.85 + 0.3 * band(u / 1.2, 0.5)); }
    else if (look == 7) { wall = pick(luck, vec3(0.36, 0.14, 0.075), vec3(0.30, 0.12, 0.07), vec3(0.13, 0.13, 0.15), vec3(0.24, 0.15, 0.10)) * (0.72 + 0.5 * band(high / 0.55, 0.6)); }
    else if (look == 8) wall = vec3(0.04);
    else if (look == 9) wall = vec3(0.10, 0.17, 0.05) * (0.6 + fine.b);
    else if (look == 10) { wall = vec3(0.030, 0.034, 0.045); glass = vec3(0.010, 0.020, 0.030); grid = vec4(1.9, 4.2, 0.80, 0.55); mirror = 0.9; neon = 1.0; }
    else if (look == 12) { wall = pick(luck, vec3(0.62, 0.58, 0.50), vec3(0.42, 0.20, 0.14), vec3(0.50, 0.53, 0.55), vec3(0.66, 0.62, 0.42)); grid = vec4(3.1, 3.0, 0.36, 0.45); mirror = 0.3; }
    else if (look == 13) { wall = vec3(0.30, 0.30, 0.31); if (roof) wall = vec3(0.060, 0.061, 0.065); }
    else if (look == 14) { wall = vec3(0.60, 0.40, 0.10); mirror = 0.5; }

    float window = 0.0, shop = 0.0; vec2 cell = vec2(0.0); vec3 lit = vec3(0.0); int layer = look - 16;
    if (look == 7) { // Slates or clay, as the houses below have it. The ends are walls.
        int style = int(luck * 4.0);
        if (abs(side.z) > 0.7) wall = style == 3 ? vec3(0.52, 0.47, 0.35) : textureLod(citySkins, vec3(0.5, 0.5, float(16 + style)), 6.0).rgb * (0.85 + 0.25 * band(v / 0.30, 0.75) * (1.0 - smoothstep(0.1, 0.3, fwidth(v))));
        else { wall = texture(citySkins, vec3(vec2(part.z, length(vec2(halfSize.x - abs(part.x), part.y))) / 4.0, style == 3 && fract(luck * 4.0) < 0.6 ? 25.0 : 24.0)).rgb; if (style == 1) wall *= vec3(1.9, 1.55, 1.05); wall *= 0.8 + 0.4 * fract(luck * 29.0); }
    } else if (look == 15) { // The lattice of a crane: what is not steel is air.
        float thick = min(2.0 * (abs(side.x) > abs(side.z) ? halfSize.y : halfSize.x), what.z); vec2 t = vec2(abs(side.x) > abs(side.z) ? part.z + halfSize.y : part.x + halfSize.x, v); if (roof) t = part.xz + halfSize.xy; if (roof) thick = 2.0 * min(halfSize.x, halfSize.y);
        vec2 g = t / max(thick, 0.3), f = abs(fract(g) - 0.5); float w = max(fwidth(g.x), fwidth(g.y)), bar = min(min(0.5 - f.x, 0.5 - f.y), min(abs(fract(g.x + g.y) - 0.5), abs(fract(g.x - g.y) - 0.5)) * 0.7 );
        if (w < 0.35 && bar > 0.09 + 0.5 * w) discard; wall = vec3(0.62, 0.40, 0.03) * (0.8 + 0.4 * dirt.b);
    } else if (layer >= 0 && abs(side.y) < 0.7) {
        if (layer >= 40 && layer < 44) wall = vec3(0.36, 0.355, 0.34);
        else if (layer >= 16 && layer < 20 && abs(side.x) > 0.7) wall = textureLod(citySkins, vec3(0.5, 0.5, float(layer)), 6.0).rgb * (0.85 + 0.25 * band(v / 0.30, 0.75) * (1.0 - smoothstep(0.1, 0.3, fwidth(v)))); // The end of a row.
        else { // Whole windows on every wall.
            vec4 size = skinSize(layer); float half_ = round_ ? 3.14159 * halfSize.x : abs(side.x) > abs(side.z) ? halfSize.y : halfSize.x;
            vec2 g = vec2((u / half_ * 0.5 + 0.5) * max(floor(2.0 * half_ * size.z / size.x + 0.5), 1.0), max(v, 0.03) / what.z * max(floor(what.z * size.w / size.y + 0.5), 1.0)), dx = dFdx(g), dy = dFdy(g);
            if (round_) { if (abs(dx.x) > 3.0) dx.x = 0.0; if (abs(dy.x) > 3.0) dy.x = 0.0; }
            if (layer < 16) g += floor(vec2(luck * 70.0, fract(luck * 17.0) * 7.0)); else if (layer >= 20 && layer < 32) g.x += floor(luck * 30.0);
            vec4 picture = textureGrad(citySkins, vec3(g / size.zw, float(layer)), dx / size.zw, dy / size.zw); wall = glass = picture.rgb; window = clamp((1.0 - picture.a) / 0.8, 0.0, 1.0); cell = floor(g);
            shop = layer >= 28 && layer < 32 ? 1.0 : 0.0; mirror = layer == 8 || layer == 10 ? 1.0 : layer < 12 ? 0.7 : 0.45; if (layer >= 44) mirror = 0.0;
            float sharp = 1.0 - smoothstep(0.30, 0.75, max(length(dx), length(dy))), r = hash(cell + floor(luck * 900.0) + floor(side.xz * 2.0 + 0.5) * (round_ ? 0.0 : 17.0));
            float chance = shop > 0.5 ? 0.85 : layer < 12 ? 0.10 + 0.25 * fract(luck * 5.0) : layer < 16 ? 0.34 : layer < 20 ? 0.45 : layer < 24 ? 0.40 : 0.04; if (layer < 12 && hash(vec2(cell.y, luck * 300.0)) > 0.9) chance = 0.92;
            float bright = dot(picture.rgb, vec3(0.3, 0.6, 0.1)), on = mix(chance, step(r, chance), sharp); if (layer == 11) on = max(on, smoothstep(0.10, 0.25, picture.r));
            vec3 warm = mix(vec3(1.0, 0.66, 0.32), vec3(0.86, 0.93, 1.0), step(0.62, mix(0.4, hash(cell + 9.0 + luck), sharp) * (layer < 12 ? 1.5 : 0.8)));
            lit = warm * window * on * (0.25 + 0.55 * min(bright / max(dot(textureLod(citySkins, vec3(g / size.zw, float(layer)), 5.0).rgb, vec3(0.3, 0.6, 0.1)), 0.01), 2.5)) * (0.75 + 0.5 * mix(0.5, fract(r * 91.0), sharp)) * (1.0 + 0.6 * shop);
        }
        wall /= 1.22;
    } else if (layer >= 40 && layer < 44 && roof) { vec2 size = 2.0 * halfSize.xy, n_ = max(floor(size / vec2(30.0, 32.0) + 0.5), 1.0); wall = texture(citySkins, vec3((part.xz / size + 0.5) * n_, float(layer))).rgb / 1.22; }
    else if (roof && look != 6 && look != 7 && look != 9 && look != 13 && look != 14) { // Gravel behind a low wall.
        vec2 edge = halfSize.xy * (round_ ? vec2(1.0) : vec2(1.0)) - abs(part.xz); float rim = round_ ? halfSize.x - length(part.xz) : min(edge.x, edge.y);
        if (layer >= 0) wall = textureLod(citySkins, vec3(0.5, 0.5, float(layer)), 7.0).rgb;
        wall = mix(texture(citySkins, vec3(part.xz / 8.0 + luck, (layer >= 20 && layer < 24) || fract(luck * 3.0) < 0.25 ? 27.0 : 26.0)).rgb * (0.65 + 0.6 * fract(luck * 23.0)), wall * 0.85, smoothstep(0.9, 0.6, rim)); mirror = 0.0;
    } else if (grid.z > 0.0 && abs(side.y) < 0.7) {
        bool ground = what.w < 0.1 && v < 4.4 && what.z > 9.0;
        vec2 g = ground ? vec2(u / 5.2, v / 4.4) : vec2(u / grid.x, (what.w < 0.1 && what.z > 9.0 ? v - 4.4 : v) / grid.y); vec2 share = ground ? vec2(0.82, 0.66) : grid.zw;
        cell = floor(g); window = band(g.x, share.x) * band(g.y, share.y); shop = ground ? 1.0 : 0.0;
        if (v > what.z - 1.1) window = 0.0; // The edge of the roof.
        vec2 wide = fwidth(g); float sharp = 1.0 - smoothstep(0.30, 0.75, max(wide.x, wide.y)), chance = shop > 0.5 ? 0.75 : look == 12 ? 0.42 : 0.07 + 0.25 * fract(luck * 5.0);
        float r = hash(cell + floor(luck * 900.0) + floor(side.xz * 2.0 + 0.5) * (round_ ? 0.0 : 17.0)), floorLit = hash(vec2(cell.y, luck * 300.0)); // Some floors are lit all along.
        float on = mix(chance, step(r, floorLit > 0.9 ? 0.92 : chance), sharp);
        vec3 warm = mix(vec3(1.0, 0.66, 0.32), vec3(0.86, 0.93, 1.0), step(0.62, mix(0.4, hash(cell + 9.0 + luck), sharp) * (mirror > 0.8 ? 1.5 : 0.8)));
        lit = warm * window * on * (0.55 + 0.75 * mix(0.5, fract(r * 91.0), sharp)) * (1.0 + 0.8 * shop);
        // Blinds behind some of the glass.
        glass = mix(glass, vec3(0.30, 0.28, 0.24), sharp * step(0.72, fract(r * 37.0)) * (mirror > 0.8 ? 0.25 : 0.6));
    }
    wall *= layer >= 0 ? 0.80 + 0.45 * dirt.b : (0.72 + 0.45 * dirt.b) * (0.80 + 0.35 * fine.b);
    vec3 color = mix(wall * 1.22, glass, window);

    float shadow = sunlight > 0.0 ? min(sunlight, 1.0) * shadowOfCity(worldPos + n * 1.2) * cloudShade(normalize(camPlanet + toPlanet * worldPos), max(high, 0.0), mu) : 0.0;
    float open = 0.66 + 0.44 * smoothstep(0.0, 55.0, high);
    vec3 level = vec3(n.x, dot(n, up), n.z), light = color * lightOn(level, sunDir, max(dot(n, sunDir), 0.0) * shadow, open * (0.75 + 0.25 * level.y));
    light += color * lampOn(worldPos, n, lampAt - worldPos);
    if (mirror > 0.0) { // The sky in the windows, a little different in each.
        vec3 tilt = window > 0.0 && shop < 0.5 ? (vec3(hash(cell + 3.1), hash(cell + 7.7), hash(cell + 5.3)) - 0.5) * 0.035 * (1.0 - smoothstep(0.2, 0.6, fwidth(u) / grid.x)) : vec3(0.0);
        vec3 r = reflect(view, normalize(n + tilt)); float rise = dot(r, up), facing = 1.0 - abs(dot(view, n)), fresnel = 0.10 + 0.90 * pow(facing, 4.0);
        vec3 sky = skyTint * mix(vec3(1.97, 1.70, 1.32), vec3(0.44, 0.75, 0.92), clamp(rise * 1.6, 0.0, 1.0)) * 1.05, below = (skyTint * 0.35 + sunTint * 0.07 * sunlight) * vec3(0.55, 0.55, 0.50);
        vec3 seen = mix(below, sky, smoothstep(-0.06, 0.05 + 0.25 * exp(-high / 60.0), rise)) + sunTint * shadow * (9.0 * pow(max(dot(r, sunDir), 0.0), 900.0) + 0.5 * pow(max(dot(r, sunDir), 0.0), 40.0));
        light = mix(light, seen * (look == 14 ? vec3(1.0, 0.72, 0.28) : vec3(1.0)), (look == 14 ? 0.55 : window) * mirror * (look <= 1 || look == 10 ? max(fresnel, 0.42) : layer == 8 || layer == 10 ? max(fresnel, 0.26) : fresnel));
    }
    light += lit * 1.25 * night;
    light += color * vec3(1.0, 0.62, 0.30) * 0.75 * exp(-max(high, 0.0) / 14.0) * night; // From the lamps in the streets.
    if (neon > 0.0 && abs(side.y) < 0.7) { // Lines of light along floors and edges, by day too.
        vec3 tint = pick(luck, vec3(0.10, 0.75, 1.0), vec3(1.0, 0.16, 0.62), vec3(0.25, 1.0, 0.65), vec3(1.0, 0.55, 0.12));
        float line = band((v + luck * 30.0) / (34.0 + 30.0 * fract(luck * 11.0)), 0.035), post = round_ ? band(u / (halfSize.x * 1.5708), 0.03) : band(u / halfSize.x * 0.5 + 0.5, 0.02);
        light += tint * (line * 1.6 + post * 0.9) * (0.35 + 1.3 * night);
    }
    finalColor = finish(light, worldPos);
}
)";

const char* const CAR_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
layout(location = 0) in vec4 corner;
layout(location = 1) in vec3 outward;
layout(location = 2) in vec4 road;   // As in CityCar.
layout(location = 3) in vec4 drive;
uniform vec3 cityAt;
uniform mat3 cityAxes;
uniform float cityRound, flying;
out vec3 worldPos, normal, part;
flat out float luck;
void main() {
    float at = road.y + fract(drive.y + time * drive.x / road.z) * road.z, way = sign(drive.x), big = step(0.88, drive.w); luck = drive.w;
    vec3 size = mix(vec3(0.95, 1.45, 2.2), vec3(1.25, 3.0, 5.2), big); part = vec3(corner.x, corner.y, corner.z); bool cabin = corner.w > 0.5;
    if (cabin && big > 0.5) part.y = min(part.y, 0.6);
    vec3 p = part * size, n = outward; p.y += 0.25; p.xz *= way; n.xz *= way;
    if (road.w < 0.5) { p.xz = vec2(p.z, -p.x); n.xz = vec2(n.z, -n.x); }
    vec2 q = road.w > 0.5 ? vec2(road.x + drive.z, at) : vec2(at, road.x + drive.z);
    if (flying > 0.5 && abs(drive.x) > 0.1 && fract(luck * 13.0) < 0.6) p.y += 60.0 + 220.0 * fract(luck * 29.0); // Cars of the future have other roads.
    worldPos = cityAt + cityAxes * vec3(q.x + p.x, p.y + 0.1 - dot(q, q) / (2.0 * cityRound), q.y + p.z); normal = cityAxes * n;
    gl_Position = project(worldPos);
}
)";
const char* const CAR_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL CITY_GLSL_SHADOW R"(
in vec3 worldPos, normal, part;
flat in float luck;
uniform float sunlight;
out vec4 finalColor;
void main() {
    vec3 n = normalize(normal), up = upAt(worldPos); float mu = dot(up, sunDir), k = fract(luck * 17.0);
    lightAt(radiusAt(worldPos), mu); underClouds(worldPos);
    vec3 color = k < 0.25 ? vec3(0.50) : k < 0.48 ? vec3(0.03) : k < 0.72 ? vec3(0.20, 0.21, 0.23) : k < 0.81 ? vec3(0.26, 0.03, 0.02) : k < 0.92 ? vec3(0.03, 0.08, 0.20) : k < 0.94 ? vec3(0.50, 0.36, 0.05) : vec3(0.05, 0.16, 0.08);
    if (part.y > 0.58 && part.y < 0.92 && abs(dot(n, up)) < 0.7) color = vec3(0.02, 0.025, 0.03);
    if (part.y < 0.12) color = vec3(0.02);
    vec3 light = color * lightOn(vec3(n.x, dot(n, up), n.z), sunDir, max(dot(n, sunDir), 0.0) * sunlight * shadowOfCity(worldPos + n), 0.8);
    light += pow(max(dot(reflect(normalize(worldPos), n), sunDir), 0.0), 60.0) * sunTint * sunlight * 0.6 + skyTint * 0.08;
    float ends = step(0.97, abs(part.z)) * step(0.5, abs(part.x)) * step(0.28, part.y) * step(part.y, 0.52);
    light += ends * (part.z > 0.0 ? vec3(1.0, 0.95, 0.85) * 2.4 : vec3(1.0, 0.05, 0.03) * 1.5) * (0.12 + 0.88 * smoothstep(0.12, -0.02, mu));
    finalColor = finish(light, worldPos);
}
)";

// Street lamps, signs and red beacons: dots of light, also from far out in space.
const char* const LIGHT_VERTEX_SHADER = "#version 330\n" SCENE_GLSL CLOUD_GLSL R"(
layout(location = 0) in vec4 lamp; // As in CityLight.
uniform vec3 cityAt;
uniform mat3 cityAxes;
uniform float cityRound;
out vec3 worldPos;
flat out vec3 color;
void main() {
    worldPos = cityAt + cityAxes * vec3(lamp.x * (1.0 + lamp.z / cityRound), lamp.z - dot(lamp.xy, lamp.xy) / (2.0 * cityRound), lamp.y * (1.0 + lamp.z / cityRound));
    float luck = fract(sin(dot(lamp.xy, vec2(12.9898, 78.233))) * 43758.5453), far = length(worldPos), real = 3.2 * screen.y / far, small = mix(1.6, 1.25, outInSpace()) * screen.y / 1200.0;
    vec3 q = camPlanet + toPlanet * worldPos; float night = smoothstep(0.08, -0.06, dot(normalize(q), toPlanet * sunDir));
    color = lamp.w < 0.5 ? vec3(1.0, 0.56, 0.22) : lamp.w < 1.5 ? vec3(0.85, 0.92, 1.0) : lamp.w < 2.5 ? (luck < 0.33 ? vec3(1.0, 0.12, 0.45) : luck < 0.66 ? vec3(0.10, 0.65, 1.0) : vec3(0.30, 1.0, 0.45)) : vec3(1.0, 0.05, 0.03);
    float power = lamp.w > 2.5 ? 2.2 * smoothstep(0.0, 0.5, sin(time * 2.6 + luck * 6.0)) : lamp.w > 1.5 ? 1.5 : 1.15; if (lamp.w > 2.5) real *= 1.7;
    power *= mix(0.55, 1.0, smoothstep(1.0, 4.0, real)) * (0.6 + 0.8 * luck) * mix(1.0, 0.8, smoothstep(20000.0, 90000.0, far)) * night;
    if (camRadius - PLANET > 4500.0) { vec3 d = drifted(q); vec4 w = weatherAt(d); float base, top; cloudLimits(w, base, top); power *= 1.0 - 0.94 * smoothstep(0.02, 0.35, cloudDensity(d, base + 350.0, w, 1.5)); }
    color *= power; gl_PointSize = clamp(real, small, 26.0);
    gl_Position = night > 0.0 && power > 0.004 ? project(worldPos) : vec4(2.0, 2.0, 2.0, 1.0);
}
)";
const char* const LIGHT_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
flat in vec3 color;
out vec4 finalColor;
void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0; float d = dot(p, p); if (d > 1.0) discard;
    finalColor = finishGlow(color * mix(0.9, 2.2 * exp(-d * 5.0), smoothstep(0.35, 0.10, fwidth(gl_PointCoord.x))), worldPos);
}
)";

// ---------------------------------------------------------------- shapes
struct Corner { float x, y, z, w, nx, ny, nz; };
class Shape {
public:
    std::vector<Corner> corners;
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, float w = 0) { // Seen from outside, anticlockwise.
        const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a)));
        for (const Vector3 p : {a, b, c, a, c, d}) corners.push_back({p.x, p.y, p.z, w, n.x, n.y, n.z});
    }
    void smooth(Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc) {
        corners.push_back({a.x, a.y, a.z, 0, na.x, na.y, na.z}); corners.push_back({b.x, b.y, b.z, 0, nb.x, nb.y, nb.z}); corners.push_back({c.x, c.y, c.z, 0, nc.x, nc.y, nc.z});
    }
    void box(Vector3 low, Vector3 high, int steps = 1, float w = 0) {
        const float x0 = low.x, x1 = high.x, z0 = low.z, z1 = high.z;
        for (int i = 0; i < steps; ++i) {
            const float y0 = Lerp(low.y, high.y, float(i) / float(steps)), y1 = Lerp(low.y, high.y, float(i + 1) / float(steps));
            quad({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, w); quad({x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, w);
            quad({x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, w); quad({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, w);
        }
        quad({x0, high.y, z1}, {x1, high.y, z1}, {x1, high.y, z0}, {x0, high.y, z0}, w);
        quad({x0, low.y, z0}, {x1, low.y, z0}, {x1, low.y, z1}, {x0, low.y, z1}, w);
    }
};
Shape makeShape(PartShape kind) {
    Shape s;
    constexpr int AROUND = 24;
    const auto ring = [](int i) { const float a = float(i) * 2 * PI / AROUND; return Vector3{std::cos(a), 0, -std::sin(a)}; };
    if (kind == PartShape::Box) s.box({-1, 0, -1}, {1, 1, 1});
    else if (kind == PartShape::Twisted) s.box({-1, 0, -1}, {1, 1, 1}, 24);
    else if (kind == PartShape::Gable) {
        s.quad({1, 0, 1}, {1, 0, -1}, {0, 1, -1}, {0, 1, 1}); s.quad({-1, 0, -1}, {-1, 0, 1}, {0, 1, 1}, {0, 1, -1});
        s.smooth({-1, 0, 1}, {1, 0, 1}, {0, 1, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}); s.smooth({1, 0, -1}, {-1, 0, -1}, {0, 1, -1}, {0, 0, -1}, {0, 0, -1}, {0, 0, -1});
    } else if (kind == PartShape::Cylinder) for (int i = 0; i < AROUND; ++i) {
        const Vector3 a = ring(i), b = ring(i + 1), at{a.x, 1, a.z}, bt{b.x, 1, b.z}, up{0, 1, 0};
        s.smooth(a, b, bt, a, b, b); s.smooth(a, bt, at, a, b, a); s.smooth(at, bt, up, up, up, up);
    } else {
        constexpr int RISE = 8;
        const auto at = [&](int i, int j) { const float t = float(j) * PI / 2 / RISE; const Vector3 r = ring(i); return Vector3{r.x * std::cos(t), std::sin(t), r.z * std::cos(t)}; };
        for (int j = 0; j < RISE; ++j) for (int i = 0; i < AROUND; ++i) {
            const Vector3 a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
            s.smooth(a, b, c, a, b, c); if (j < RISE - 1) s.smooth(a, c, d, a, c, d);
        }
    }
    return s;
}
void attribute(unsigned place, int count, size_t stride, size_t offset, bool each) {
    glEnableVertexAttribArray(place);
    glVertexAttribPointer(place, count, GL_FLOAT, GL_FALSE, GLsizei(stride), reinterpret_cast<const void*>(offset));
    glVertexAttribDivisor(place, each ? 1 : 0);
}
unsigned buffer(const void* data, size_t bytes) {
    unsigned id = 0;
    glGenBuffers(1, &id);
    glBindBuffer(GL_ARRAY_BUFFER, id);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(bytes), data, GL_STATIC_DRAW);
    return id;
}
Matrix rows(Vector3 x, Vector3 y, Vector3 z, Vector3 move) { return {x.x, x.y, x.z, move.x, y.x, y.y, y.z, move.y, z.x, z.y, z.z, move.z, 0, 0, 0, 1}; }
Vector3 inAxes(const City& c, Vec3d v) { return {float(dot(v, c.x)), float(dot(v, c.up)), float(dot(v, c.z))}; }
} // namespace

CityRenderer::CityRenderer()
    : walls(WALL_VERTEX_SHADER, WALL_FRAGMENT_SHADER, "buildings"), shadows(SHADOW_VERTEX_SHADER, SHADOW_FRAGMENT_SHADER, "shadows of buildings"), cars(CAR_VERTEX_SHADER, CAR_FRAGMENT_SHADER, "traffic"),
      lights(LIGHT_VERTEX_SHADER, LIGHT_FRAGMENT_SHADER, "city lights") {
    const auto make = [](Solid& solid, const Shape& shape) { solid.count = int(shape.corners.size()); solid.buffer = buffer(shape.corners.data(), shape.corners.size() * sizeof(Corner)); };
    for (int i = 0; i < PART_SHAPES; ++i) make(shapes[i], makeShape(PartShape(i)));
    Shape car;
    car.box({-1, 0, -1}, {1, 0.56f, 1});
    car.box({-0.86f, 0.56f, -0.72f}, {0.86f, 1, 0.42f}, 1, 1);
    make(carShape, car);

    skins = makeCitySkins();
    glGenTextures(1, &shadowMap);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    for (const unsigned filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const unsigned axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowBuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap, 0);
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("Could not make the shadows of the cities");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    restoreRaylibState(SLOT_COUNT);
}

CityRenderer::~CityRenderer() {
    free();
    for (const Solid& s : shapes) glDeleteBuffers(1, &s.buffer);
    glDeleteBuffers(1, &carShape.buffer);
    glDeleteFramebuffers(1, &shadowBuffer);
    glDeleteTextures(1, &shadowMap);
    glDeleteTextures(1, &skins);
}
void CityRenderer::free() {
    for (const Loaded& l : loaded) {
        glDeleteVertexArrays(PART_SHAPES, l.partArrays); glDeleteVertexArrays(1, &l.carArray); glDeleteVertexArrays(1, &l.lightArray);
        glDeleteBuffers(3, l.buffers);
    }
    loaded.clear();
}
void CityRenderer::clear() { free(); seen.clear(); shadowed = nullptr; }

void CityRenderer::load(const Cities& cities) {
    for (const City& city : cities.all()) {
        Loaded l{&city};
        l.buffers[0] = buffer(city.parts.data(), city.parts.size() * sizeof(CityPart));
        l.buffers[1] = buffer(city.cars.data(), city.cars.size() * sizeof(CityCar));
        l.buffers[2] = buffer(city.lights.data(), city.lights.size() * sizeof(CityLight));
        const auto solid = [](const Solid& s) { glBindBuffer(GL_ARRAY_BUFFER, s.buffer); attribute(0, 4, sizeof(Corner), 0, false); attribute(1, 3, sizeof(Corner), 16, false); };
        glGenVertexArrays(PART_SHAPES, l.partArrays);
        for (int s = 0; s < PART_SHAPES; ++s) {
            glBindVertexArray(l.partArrays[s]);
            solid(shapes[s]);
            glBindBuffer(GL_ARRAY_BUFFER, l.buffers[0]);
            for (unsigned i = 0; i < 3; ++i) attribute(2 + i, 4, sizeof(CityPart), size_t(city.first[s]) * sizeof(CityPart) + i * 16, true);
        }
        glGenVertexArrays(1, &l.carArray);
        glBindVertexArray(l.carArray);
        solid(carShape);
        glBindBuffer(GL_ARRAY_BUFFER, l.buffers[1]);
        for (unsigned i = 0; i < 2; ++i) attribute(2 + i, 4, sizeof(CityCar), i * 16, true);
        glGenVertexArrays(1, &l.lightArray);
        glBindVertexArray(l.lightArray);
        glBindBuffer(GL_ARRAY_BUFFER, l.buffers[2]);
        attribute(0, 4, sizeof(CityLight), 0, false);
        loaded.push_back(l);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void CityRenderer::place(const GpuShader& shader, const SceneView& view, const City& c) const {
    shader.set("cityAt", view.relative(c.middle()));
    shader.set("cityAxes", view.frame.toLocal(c.x), view.frame.toLocal(c.up), view.frame.toLocal(c.z));
    shader.set("cityRound", float(c.round()));
}

// The sun stands still, so this is only needed when another city comes near.
void CityRenderer::castShadows(const Loaded& l) {
    const City& c = *l.city;
    shadowed = &c;
    const Vector3 sun = inAxes(c, SUN_DIRECTION), side = Vector3Normalize(Vector3CrossProduct({0, 1, 0}, sun)), up = Vector3CrossProduct(sun, side);
    const float reach = float(c.radius) * 1.02f + c.highest * 0.6f;
    sunMatrix = rows(Vector3Scale(side, 1 / reach), Vector3Scale(up, 1 / reach), Vector3Scale(sun, -0.9f / reach), {0, 0, 0});
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.5f, 4.0f);
    shadows.set("sunMatrix", sunMatrix);
    shadows.set("cityRound", float(c.round()));
    for (int s = 0; s < PART_SHAPES; ++s) if (const int count = c.first[s + 1] - c.first[s]; count > 0) {
        glBindVertexArray(l.partArrays[s]);
        glDrawArraysInstanced(GL_TRIANGLES, 0, shapes[s].count, count);
    }
    glBindVertexArray(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(0);
}

void CityRenderer::prepare(const TerrainSystem& terrain, SceneView& view) {
    if (loaded.empty()) load(terrain.cities());
    seen.clear();
    for (Loaded& l : loaded) {
        l.away = std::max(length(l.city->middle() - view.eye) - l.city->radius, 1.0);
        seen.push_back(&l);
    }
    std::sort(seen.begin(), seen.end(), [](const Loaded* a, const Loaded* b) { return a->away < b->away; });
    view.cityShadowMap = shadowMap;
    view.citySkins = skins;
    if (seen.empty()) return;
    const City& c = *seen[0]->city;
    view.city = &c;
    if (!(view.citySeen = seen[0]->away < SIGHT)) return;
    if (dot(c.up, SUN_DIRECTION) < LOW_SUN) return;
    if (shadowed != &c) { rlDrawRenderBatchActive(); castShadows(*seen[0]); }
    // From metres relative to the camera: first into the axes of the city.
    const Vector3 x = view.frame.toLocal(c.x), y = view.frame.toLocal(c.up), z = view.frame.toLocal(c.z), at = view.relative(c.middle());
    const auto row = [&](float a, float b, float d) { return Vector3Add(Vector3Add(Vector3Scale(x, a), Vector3Scale(y, b)), Vector3Scale(z, d)); };
    const Vector3 r0 = row(sunMatrix.m0, sunMatrix.m4, sunMatrix.m8), r1 = row(sunMatrix.m1, sunMatrix.m5, sunMatrix.m9), r2 = row(sunMatrix.m2, sunMatrix.m6, sunMatrix.m10);
    view.cityShadow = rows(r0, r1, r2, {-Vector3DotProduct(r0, at), -Vector3DotProduct(r1, at), -Vector3DotProduct(r2, at)});
    view.citySunny = true;
}

void CityRenderer::draw(const TerrainSystem& terrain, const SceneView& view, const AtmosphereRenderer& air, unsigned rockTexture) {
    if (view.underSea() || seen.empty() || seen[0]->away > SIGHT) return;
    for (const GpuShader* shader : {&walls, &cars}) {
        air.apply(*shader, view);
        shader->texture("cityShadowMap", SLOT_CITY_SHADOW, view.cityShadowMap);
        shader->set("cityShadow", view.cityShadow);
    }
    walls.texture("rockMap", 0, rockTexture);
    walls.texture("citySkins", SLOT_CITY_SKINS, skins, GL_TEXTURE_2D_ARRAY);
    glEnable(GL_CULL_FACE);
    for (const Loaded* l : seen) {
        const City& c = *l->city;
        if (l->away > SIGHT) break;
        if (!view.sees(view.relative(c.middle()), float(c.radius) * 1.1f + c.highest)) continue;
        const float sunlight = terrain.sunlightAt(c.place(0, 0, c.highest * 0.4 + 30));
        place(walls, view, c);
        walls.set("sunlight", sunlight);
        walls.set("cityShadowOn", view.citySunny && view.city == &c ? 1.0f : 0.0f);
        // Far away, only what is tall enough to be seen. Parts are sorted by height.
        const float least = float(l->away) * 0.0011f;
        for (int s = 0; s < PART_SHAPES; ++s) {
            const auto begin = c.parts.begin() + c.first[s], end = c.parts.begin() + c.first[s + 1];
            const int count = int(std::partition_point(begin, end, [&](const CityPart& p) { return p.height > least; }) - begin);
            if (count <= 0) continue;
            glBindVertexArray(l->partArrays[s]);
            glDrawArraysInstanced(GL_TRIANGLES, 0, shapes[s].count, count);
        }
        if (l->away > CAR_SIGHT || c.cars.empty()) continue;
        place(cars, view, c);
        cars.set("sunlight", sunlight);
        cars.set("flying", c.kind == CityKind::Future ? 1.0f : 0.0f);
        cars.set("cityShadowOn", view.citySunny && view.city == &c ? 1.0f : 0.0f);
        glBindVertexArray(l->carArray);
        glDrawArraysInstanced(GL_TRIANGLES, 0, carShape.count, int(c.cars.size()));
        walls.use();
    }
    glBindVertexArray(0);
}

void CityRenderer::drawLights(const SceneView& view, const AtmosphereRenderer& air) {
    if (view.underSea()) return;
    air.apply(lights, view);
    glEnable(GL_PROGRAM_POINT_SIZE);
    for (const Loaded* l : seen) {
        const City& c = *l->city;
        if (dot(c.up, SUN_DIRECTION) > 0.10 || c.lights.empty() || !view.sees(view.relative(c.middle()), float(c.radius) + 500)) continue;
        place(lights, view, c);
        glBindVertexArray(l->lightArray);
        glDrawArrays(GL_POINTS, 0, int(c.lights.size()));
    }
    glBindVertexArray(0);
    glDisable(GL_PROGRAM_POINT_SIZE);
}

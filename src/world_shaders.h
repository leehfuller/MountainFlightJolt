// GLSL that makes the world: climate, heights, light, plants, the map and all textures. The climate maps are made once per
// world for the whole planet. Heights, light and plants are made tile by tile, while flying.
#pragma once

// Shared by every shader.
#define WORLD_GLSL_COMMON R"(#version 330
const float RADIUS = 166886.0536;                      // PLANET_RADIUS
const float REGION = 32768.0;                          // Noise and texture repeats are counted per REGION.
const float HEIGHT_LOW = -1300.0, HEIGHT_SPAN = 5600.0; // Heights are stored as 16 bits over this range.
const float LAPSE = 1.0 / 3700.0;                      // Cooling per metre of height, on the 0 to 1 heat scale.
const float PLANT_CELL = 8.0;                          // One possible tree per cell.
// Samples along one side of a tile, and the extra ones around it. Height samples lie on the corners of the grid.
const float TILE_QUADS = 256.0, HEIGHT_SIZE = 273.0, HEIGHT_BORDER = 8.0, SURFACE_SIZE = 264.0, SURFACE_BORDER = 4.0;
const float COVER_CELLS = 128.0, COVER_SIZE = 136.0, COVER_BORDER = 4.0;
uint hashBits(ivec2 p, uint seed) {
    uint h = uint(p.x) * 0x9e3779b1u ^ uint(p.y) * 0x85ebca6bu ^ seed * 0xc2b2ae35u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h;
}
float hash1(ivec2 p, uint seed) { return float(hashBits(p, seed) & 0xffffffu) / 16777215.0; }
vec2 hash2(ivec2 p, uint seed) {
    uint h = hashBits(p, seed);
    return vec2(float(h & 0xffffu), float(h >> 16)) / 65535.0;
}
float readHeight(float stored) { return stored * HEIGHT_SPAN + HEIGHT_LOW; }
vec4 storeHeight(float height) { return vec4((height - HEIGHT_LOW) / HEIGHT_SPAN, 0.0, 0.0, 1.0); }
vec2 fade(vec2 f) { return f * f * f * (f * (f * 6.0 - 15.0) + 10.0); }
// Smooth noise in [0,1]. p is in cells and wraps every `cells`, a power of two.
float wrapNoise(vec2 p, int cells, uint seed) {
    ivec2 i = ivec2(floor(p)); vec2 u = fade(fract(p)); int m = cells - 1;
    return mix(mix(hash1(i & m, seed), hash1((i + ivec2(1, 0)) & m, seed), u.x),
               mix(hash1((i + ivec2(0, 1)) & m, seed), hash1((i + ivec2(1, 1)) & m, seed), u.x), u.y);
}
// A tile of the cube-sphere. Places on it are metres along the face from the middle of the tile, and directions are
// (east, out, north) of the face. tileTan is the tangent of the tile's middle.
uniform vec2 tileTan;
uniform float tileSize;
uniform int tileFace;
uniform ivec2 tileCell; // The first plant cell of the tile.
// The direction of a place, and how far it is from the direction of the tile's middle. Both are worked out without
// subtracting nearly equal numbers, so the ground does not shake.
vec3 tileDirection(vec2 m, out vec3 change) {
    vec2 t = tan(m / RADIUS), d = t * (1.0 + tileTan * tileTan) / (1.0 - tileTan * t);
    vec3 a = vec3(tileTan.x, 1.0, tileTan.y), e = vec3(d.x, 0.0, d.y), s = a + e;
    float la = length(a), ls = length(s);
    change = (e - a * (dot(2.0 * a + e, e) / ((ls + la) * la))) / ls;
    return s / ls;
}
// Level axes at a place: x and z along the ground and y up.
mat3 levelAxes(vec3 up) { vec3 x = normalize(vec3(1.0, 0.0, 0.0) - up * up.x); return mat3(x, up, cross(x, up)); }
vec2 heightUV(vec2 m, float size) { return ((m / size + 0.5) * TILE_QUADS + HEIGHT_BORDER + 0.5) / HEIGHT_SIZE; }
vec2 surfaceUV(vec2 m, float size) { return ((m / size + 0.5) * TILE_QUADS + SURFACE_BORDER + 0.5) / SURFACE_SIZE; }
vec2 coverUV(vec2 m) { return ((m / tileSize + 0.5) * COVER_CELLS + COVER_BORDER) / COVER_SIZE; }
// Random numbers of a plant cell, counted from the corner of its tile. They do not depend on the tile's size.
vec2 plantLuck(ivec2 cell, uint seed) { return hash2(cell + tileCell, seed + uint(tileFace) * 7919u); }
// Where the plant of a cell stands.
vec2 plantPosition(ivec2 cell) { return (vec2(cell) + 0.15 + 0.7 * plantLuck(cell, 301u)) * PLANT_CELL - 0.5 * tileSize; }
)"

// Noise in space. The surface of the planet cuts through it, so there are no seams or poles.
#define WORLD_GLSL_NOISE R"(
uniform uint worldSeed; // Every value gives a different world. Only the maps that shape the world use it.
uniform float texel;    // Metres between samples. Noise finer than this is left out, or it would flicker from afar.
uniform mat3 faceAxes;  // East, out and north of the tile's face in planet space.
uniform int cubeFace;   // 0 to 5 when making a map of the whole planet, and -1 for a tile.
uniform float cubeSize;
uint hashBits(ivec3 p, uint seed) {
    uint h = uint(p.x) * 0x9e3779b1u ^ uint(p.y) * 0x85ebca6bu ^ uint(p.z) * 0x27d4eb2fu ^ seed * 0xc2b2ae35u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h;
}
float hash1(ivec3 p, uint seed) { return float(hashBits(p, seed) & 0xffffffu) / 16777215.0; }
vec3 hash3(ivec3 p, uint seed) {
    uint h = hashBits(p, seed);
    return vec3(float(h & 0x7ffu), float((h >> 11) & 0x7ffu), float(h >> 22) * 2.0) / 2047.0;
}
float spaceNoise(vec3 p, uint seed) { // Smooth noise in [0,1]. p is in cells.
    ivec3 i = ivec3(floor(p)); vec3 f = fract(p), u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec4 a = vec4(hash1(i, seed), hash1(i + ivec3(1, 0, 0), seed), hash1(i + ivec3(0, 1, 0), seed), hash1(i + ivec3(1, 1, 0), seed));
    vec4 b = vec4(hash1(i + ivec3(0, 0, 1), seed), hash1(i + ivec3(1, 0, 1), seed), hash1(i + ivec3(0, 1, 1), seed), hash1(i + ivec3(1, 1, 1), seed));
    a = mix(a, b, u.z); a.xy = mix(a.xy, a.zw, u.y);
    return clamp(0.5 + 1.16 * (mix(a.x, a.y, u.x) - 0.5), 0.0, 1.0);
}
// Every octave is turned against the one before, which hides the grid, and is sqrt(5) times finer.
const mat3 TURN = 2.236 * mat3(0.80, 0.36, -0.48, -0.60, 0.48, -0.64, 0.0, 0.80, 0.60);
float kept(float size) { return smoothstep(1.5 * texel, 3.0 * texel, size); }
float cloudy(vec3 p, int cells, int octaves, uint seed) { // Fractal noise in [0,1]. p is in metres.
    float size = REGION / float(cells), sum = 0.0, total = 0.0, amplitude = 1.0;
    p /= size;
    for (int i = 0; i < octaves; ++i) {
        float keep = kept(size);
        sum += amplitude * (keep > 0.0 ? mix(0.5, spaceNoise(p, seed + uint(i) + worldSeed), keep) : 0.5);
        total += amplitude; amplitude *= 0.46; size /= 2.236; p = TURN * p;
    }
    return sum / total;
}
// The nearest of many points scattered over the planet, about one per size x size metres: offset and distance in metres,
// and a random number for that point.
vec4 scattered(vec3 p, float size, uint seed) {
    seed += worldSeed;
    vec3 up = normalize(p), at = up * RADIUS, offset = vec3(0.0);
    ivec3 cell = ivec3(floor(at / size)); float nearest = 1e9, id = 0.0; vec3 site = up;
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 c = cell + ivec3(x, y, z);
        vec3 q = (vec3(c) + 0.2 + 0.6 * hash3(c, seed)) * size; float r = length(q);
        if (abs(r - RADIUS) > 0.5 * size) continue;
        vec3 d = at - q * (RADIUS / r); float away = length(d);
        if (away < nearest) { nearest = away; offset = d; site = q / r; id = hash1(c, seed + 1u); }
    }
    mat3 level = levelAxes(site);
    return vec4(dot(offset, level[0]), dot(offset, level[2]), nearest, id);
}
// The place on the planet that this pixel stands for, at sea level.
vec2 tilePlace(float border) { return (gl_FragCoord.xy - 0.5 - border) * texel - 0.5 * tileSize; }
vec3 cubePlace() {
    vec2 s = gl_FragCoord.xy / cubeSize * 2.0 - 1.0;
    return RADIUS * normalize(cubeFace == 0 ? vec3(1.0, -s.y, -s.x) : cubeFace == 1 ? vec3(-1.0, -s.y, s.x) : cubeFace == 2 ? vec3(s.x, 1.0, s.y)
                            : cubeFace == 3 ? vec3(s.x, -1.0, -s.y) : cubeFace == 4 ? vec3(s.x, -s.y, 1.0) : vec3(-s.x, -s.y, -1.0));
}
vec3 planetPlace(vec2 m) { vec3 change; return faceAxes * tileDirection(m, change) * RADIUS; }
// The slope in space (in face axes) from the height changes per metre along the two directions of the face.
vec3 slopeFrom(vec2 m, float perU, float perV) {
    vec3 a, b, c, d; vec2 e = vec2(max(texel, 8.0), 0.0);
    tileDirection(m + e, a); tileDirection(m - e, b); tileDirection(m + e.yx, c); tileDirection(m - e.yx, d);
    vec3 u = (a - b) * RADIUS / (2.0 * e.x), v = (c - d) * RADIUS / (2.0 * e.x);
    float uu = dot(u, u), uv = dot(u, v), vv = dot(v, v);
    return ((perU * vv - perV * uv) * u + (perV * uu - perU * uv) * v) / (uu * vv - uv * uv);
}
const float VOLCANO_REACH = 4600.0, CRATER = 400.0;
float volcanoSize(float id) { return 0.8 + 0.8 * fract(id * 29.0); }
// The nearest volcano: offset, distance, and a random number that is 0 if there is none. Distances are stretched for
// their size, so that all of them can be treated alike.
vec4 volcano(vec3 p) {
    vec4 v = scattered(p, 19000.0, 401u);
    return v.w < 0.85 ? vec4(0.0, 0.0, 1e9, 0.0) : vec4(v.xyz / volcanoSize(v.w), v.w);
}
// The nearest hot spring: its distance in units of its own size, or a large number if there is none.
float hotSpring(vec3 p) {
    vec4 s = scattered(p, 380.0, 731u); if (s.w > 0.72) return 1e9;
    float a = atan(s.y, s.x), size = 34.0 + 78.0 * fract(s.w * 13.0);
    return s.z / size / (1.0 + 0.13 * sin(a * 3.0 + s.w * 40.0) + 0.08 * sin(a * 7.0 + s.w * 90.0));
}
// 1 inside the lava lake and the streams that run down from it.
float lavaAt(vec4 v) {
    if (v.w == 0.0 || v.z > 3400.0) return 0.0;
    float lava = smoothstep(CRATER * 0.66, CRATER * 0.60, v.z);
    if (v.z > CRATER * 0.5) for (int i = 0; i < 5; ++i) {
        float start = 6.2831853 * (float(i) + 0.7 * fract(v.w * 91.7 + float(i) * 0.37)) / 5.0;
        float bend = 0.35 * sin(v.z / 420.0 + float(i) * 2.1) + 0.12 * sin(v.z / 130.0 + float(i));
        vec2 dir = vec2(cos(start + bend), sin(start + bend));
        float side = abs(v.x * dir.y - v.y * dir.x), width = mix(16.0, 42.0, v.z / 3400.0);
        if (dot(v.xy, dir) > 0.0) lava = max(lava, smoothstep(width, width * 0.55, side) * smoothstep(3300.0 - 260.0 * float(i), 2500.0 - 260.0 * float(i), v.z));
    }
    return lava;
}
)"

// The maps of the whole planet. Places may have any length.
#define WORLD_GLSL_CLIMATE R"(
uniform samplerCube climateMap;
uniform samplerCube regionMap;
uniform samplerCube featureMap;
uniform samplerCube wildMap;
uniform samplerCube settledMap;
vec4 climateAt(vec3 p) { vec4 c = textureLod(climateMap, p, 0.0); c.a = c.a * 2.0 - 1.0; return c; }
vec4 regionAt(vec3 p) { return textureLod(regionMap, p, 0.0); }
vec4 featureAt(vec3 p) { return textureLod(featureMap, p, 0.0); }
vec4 wildAt(vec3 p) { return textureLod(wildMap, p, 0.0); }
vec2 settledAt(vec3 p) { return textureLod(settledMap, p, 0.0).rg; } // Town, and farmland.
)"

// The streets of a city, in metres along its own axes from its middle. One texel of the block map is one block of 128 m:
// its kind / 16 (0 nothing, 1 park, 2 square, 3 towers, 4 flats, 5 houses, 6 industry), how central it is, a random number.
#define CITY_GLSL_LAYOUT R"(
uniform sampler2D blockMap;
uniform float cityOn;        // 0 if there is no city near.
const float BLOCK = 128.0, PAVEMENT = 4.0;
vec4 blockAt(ivec2 c) { return any(lessThan(c, ivec2(0))) || any(greaterThan(c, ivec2(63))) ? vec4(0.0) : texelFetch(blockMap, c, 0); }
struct Streets {
    vec2 side;   // Distance from the middle of the nearest street in each direction,
    vec2 away;   // and from its kerb. Below 0 is on the street.
    bvec2 there; // Whether those streets exist.
    vec2 wide;   // Half their width.
    vec4 block;
    float kind;
};
Streets streetsAt(vec2 q) {
    Streets s; vec2 g = q / BLOCK, line = floor(g + 0.5); ivec2 cell = ivec2(floor(g)) + 32;
    s.side = (g - line) * BLOCK; s.wide = mix(vec2(8.0), vec2(16.0), lessThan(mod(line, 4.0), vec2(0.5))); s.away = abs(s.side) - s.wide;
    s.block = blockAt(cell); s.kind = floor(s.block.r * 16.0 + 0.5); ivec2 to = ivec2(s.side.x > 0.0 ? -1 : 1, s.side.y > 0.0 ? -1 : 1);
    s.there = bvec2(s.block.r + blockAt(cell + ivec2(to.x, 0)).r > 0.0, s.block.r + blockAt(cell + ivec2(0, to.y)).r > 0.0);
    return s;
}
// Where a place is between the pavements around its block, from 0 to 1, and how many metres that is. Builder::fill in cities.cpp does the same.
vec2 inBlock(vec2 q, out vec2 size) {
    vec2 c = floor(q / BLOCK), low = c * BLOCK + mix(vec2(8.0), vec2(16.0), lessThan(mod(c, 4.0), vec2(0.5))) + PAVEMENT + 1.5;
    size = (c + 1.0) * BLOCK - mix(vec2(8.0), vec2(16.0), lessThan(mod(c + 1.0, 4.0), vec2(0.5))) - PAVEMENT - 1.5 - low; return (q - low) / size;
}
int bitsOf(vec4 block) { return int(block.b * 255.0 + 0.5); } // The variation times 64, 32 if it is turned, 16 for villas.
bool plannedHouses(vec4 block) { return (int(block.a * 255.0 + 0.5) & 1) == 0; } // Rows of houses with gardens, as in Builder::houses.
// 1 on streets, pavements and anything else without earth.
float paved(Streets s) {
    if ((s.there.x && s.away.x < PAVEMENT) || (s.there.y && s.away.y < PAVEMENT)) return 1.0;
    return s.kind >= 2.0 && s.kind != 5.0 ? 1.0 : 0.0;
}
)"
// Cities flatten the land. Only for the shaders that make it.
#define CITY_GLSL_GROUND R"(
uniform vec4 cities[96];      // Direction, and radius in metres.
uniform float cityLevels[96]; // Height of the streets above the sea.
uniform int cityCount;
float cityGround(vec3 metres, out float level) {
    float most = 0.0; level = 0.0;
    for (int i = 0; i < cityCount; ++i) {
        float away = length(metres - cities[i].xyz * RADIUS) / cities[i].w; if (away > 1.7) continue;
        float inside = 1.0 - smoothstep(1.0, 1.42, away + 0.45 * (cloudy(metres, 18, 2, 601u) - 0.5) * smoothstep(0.5, 1.0, away));
        if (inside > most) { most = inside; level = cityLevels[i]; }
    }
    return most;
}
)"

// ---------------------------------------------------------------------------------------------
// Climate map: heat, moisture, mountains, continents. Everything else follows from it.
// ---------------------------------------------------------------------------------------------
static const char* const CLIMATE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
out vec4 result;
void main() {
    vec3 p = cubePlace(), wide = p * 0.21; // Continents and climates are wider than the landscapes in them.
    vec3 bent = wide + 1800.0 * (vec3(cloudy(wide, 8, 2, 201u), cloudy(wide, 8, 2, 211u), cloudy(wide, 8, 2, 216u)) - 0.5);
    float land = cloudy(bent, 3, 6, 221u) - 0.475;
    float across = p.y / RADIUS; // Sine of the latitude.
    float heat = 0.98 - 0.92 * across * across + 0.42 * (cloudy(bent, 6, 3, 231u) - 0.5);
    float wet = smoothstep(0.30, 0.68, cloudy(bent, 4, 3, 241u));
    float peaks = smoothstep(0.50, 0.66, cloudy(bent, 5, 2, 251u)) * smoothstep(0.015, 0.11, land);
    result = vec4(clamp(heat, 0.0, 1.0), wet, peaks, land * 0.5 + 0.5);
}
)";

// ---------------------------------------------------------------------------------------------
// Special landscapes that replace the ordinary one in places.
// Region map: volcano nearness, limestone towers, canyons, wetland (lakes where it is cold)
// Feature map: blossom woods, autumn woods, salt flats, painted hills
// Wild map: rice terraces, stone forests, hot springs, fjords
// ---------------------------------------------------------------------------------------------
static const char* const REGION_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
out vec4 result;
void main() {
    vec3 place = cubePlace(), metres = place * 0.6; // Regions are wider than the hills in them.
    vec4 climate = climateAt(place);
    float heat = climate.r, wet = climate.g, level = 1.0 - smoothstep(0.1, 0.5, climate.b), land = climate.a;
    float fire = clamp(1.0 - volcano(place).z / VOLCANO_REACH, 0.0, 1.0), calm = 1.0 - smoothstep(0.0, 0.25, fire);
    float towers = smoothstep(0.52, 0.60, cloudy(metres, 5, 3, 261u)) * smoothstep(0.50, 0.60, heat) * smoothstep(0.30, 0.45, wet) * smoothstep(-0.045, -0.03, land);
    float canyons = smoothstep(0.48, 0.54, cloudy(metres, 5, 3, 271u)) * smoothstep(0.42, 0.52, heat) * (1.0 - smoothstep(0.34, 0.50, wet)) * smoothstep(0.03, 0.07, land);
    float water = smoothstep(0.51, 0.58, cloudy(metres, 6, 3, 281u)) * smoothstep(0.38, 0.52, wet) * smoothstep(0.004, 0.02, land) * (1.0 - towers);
    result = vec4(fire, vec3(towers, canyons, water) * level * calm);
}
)";
static const char* const FEATURE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
out vec4 result;
void main() {
    vec3 place = cubePlace(), metres = place * 0.6;
    vec4 climate = climateAt(place), region = regionAt(place);
    float heat = climate.r, dry = 1.0 - smoothstep(0.26, 0.46, climate.g);
    float autumn = smoothstep(0.47, 0.55, cloudy(metres, 6, 4, 291u)) * smoothstep(0.30, 0.38, heat) * smoothstep(0.70, 0.60, heat);
    float salt = smoothstep(0.54, 0.58, cloudy(metres, 7, 4, 301u)) * smoothstep(0.56, 0.66, heat) * dry * smoothstep(0.02, 0.05, climate.a) * (1.0 - smoothstep(0.05, 0.2, climate.b)) * (1.0 - smoothstep(0.0, 0.2, region.b)) * (1.0 - smoothstep(0.0, 0.2, region.r));
    float painted = smoothstep(0.47, 0.55, cloudy(metres, 5, 4, 311u)) * smoothstep(0.40, 0.50, heat) * (1.0 - smoothstep(0.36, 0.52, climate.g));
    float blossom = smoothstep(0.49, 0.56, cloudy(metres, 7, 4, 321u)) * smoothstep(0.42, 0.50, heat) * smoothstep(0.76, 0.66, heat) * (1.0 - dry) * (1.0 - autumn);
    result = vec4(blossom, autumn, salt, painted);
}
)";
static const char* const WILD_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
out vec4 result;
void main() {
    vec3 place = cubePlace(), metres = place * 0.6;
    vec4 climate = climateAt(place), region = regionAt(place);
    float heat = climate.r, wet = climate.g, land = climate.a, quiet = (1.0 - smoothstep(0.0, 0.15, region.r)) * (1.0 - smoothstep(0.0, 0.3, max(region.b, max(region.g, region.a)))) * (1.0 - smoothstep(0.0, 0.2, featureAt(place).b));
    float terraces = smoothstep(0.50, 0.56, cloudy(metres, 6, 3, 371u)) * smoothstep(0.48, 0.55, heat) * smoothstep(0.45, 0.58, wet) * smoothstep(0.012, 0.03, land);
    float stone = smoothstep(0.50, 0.56, cloudy(metres, 6, 3, 381u)) * smoothstep(0.36, 0.44, heat) * (1.0 - smoothstep(0.42, 0.56, wet)) * smoothstep(0.015, 0.035, land);
    float springs = smoothstep(0.56, 0.61, cloudy(metres, 8, 3, 391u)) * smoothstep(0.20, 0.28, heat) * smoothstep(0.80, 0.70, heat) * smoothstep(0.02, 0.04, land) * (1.0 - smoothstep(0.05, 0.3, climate.b)) * (1.0 - terraces) * (1.0 - stone);
    float fjords = smoothstep(0.48, 0.54, cloudy(metres, 4, 3, 396u)) * smoothstep(0.20, 0.27, heat) * smoothstep(0.60, 0.52, heat) * smoothstep(-0.025, -0.005, land) * smoothstep(0.17, 0.12, land);
    result = vec4(terraces, stone, springs, fjords) * quiet;
}
)";
// Where a city could stand, and (heat, moisture) there. Read back by TerrainSystem.
static const char* const SITE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
out vec4 result;
void main() {
    vec3 place = cubePlace(); vec4 climate = climateAt(place), region = regionAt(place), wild = wildAt(place);
    float bad = max(max(region.g, region.b), max(region.a, max(wild.g, wild.b))); bad = max(bad, max(featureAt(place).b, max(wild.a, smoothstep(0.0, 0.1, region.r))));
    float fine = step(bad, 0.25) * step(climate.b, 0.22) * step(0.24, climate.r) * step(0.004, climate.a);
    result = vec4(fine, climate.r, climate.g, 1.0);
}
)";
// Towns in r and farmland in g.
static const char* const SETTLED_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
uniform vec4 allCities[96];
uniform int cityCount;
out vec4 result;
void main() {
    vec3 place = cubePlace(); vec4 climate = climateAt(place), region = regionAt(place), wild = wildAt(place), feature = featureAt(place);
    float town = 0.0, round_ = 0.0, ragged = cloudy(place, 18, 3, 601u) - 0.5;
    for (int i = 0; i < cityCount; ++i) {
        float away = length(place - allCities[i].xyz * RADIUS) / allCities[i].w; if (away > 5.0) continue;
        town = max(town, 1.0 - smoothstep(0.80, 1.05, away + 0.4 * ragged)); round_ = max(round_, 1.0 - smoothstep(1.8, 3.8, away + 1.5 * ragged));
    }
    float good = smoothstep(0.34, 0.42, climate.r) * smoothstep(0.90, 0.80, climate.r) * smoothstep(0.24, 0.36, climate.g) * (1.0 - smoothstep(0.02, 0.15, climate.b)) * smoothstep(0.002, 0.012, climate.a);
    float quiet = (1.0 - smoothstep(0.0, 0.3, max(region.r * 2.0, max(region.g, max(region.b, region.a))))) * (1.0 - smoothstep(0.0, 0.3, max(max(wild.r, wild.g), max(wild.b, max(wild.a, feature.b)))));
    float farm = max(round_, smoothstep(0.50, 0.55, cloudy(place * 0.6, 6, 3, 361u))) * good * quiet;
    result = vec4(town, farm * (1.0 - town), 0.0, 1.0);
}
)";

// ---------------------------------------------------------------------------------------------
// The lie of the land before erosion, in metres above the sea
// ---------------------------------------------------------------------------------------------
static const char* const LAND_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE CITY_GLSL_GROUND R"(
uniform mat3 planAxes;   // For the plan of a city: its axes in planet space,
uniform float planRound; // and the radius of the planet at the height of its streets. 0 for anything else.
out vec4 result;
const int BASE_CELLS = 5;   // The largest mountains are REGION / BASE_CELLS, about 6.5 km, across.
const int BASE_OCTAVES = 5; // Erosion adds everything smaller.
const float PEAK_HEIGHT = 3300.0;

// Ridged multifractal: folded noise gives crests, and each octave only adds detail where the last one was high.
float mountains(vec3 p) {
    float size = REGION / float(BASE_CELLS), sum = 0.0, amplitude = 1.0, weight = 1.0;
    p /= size;
    for (int i = 0; i < BASE_OCTAVES; ++i) {
        float centred = 2.0 * spaceNoise(p, uint(i) + 11u + worldSeed) - 1.0;
        float ridge = max(1.0 - sqrt(centred * centred + 0.008), 0.0);
        ridge = mix(0.4, ridge * ridge, kept(size));
        sum += amplitude * ridge * weight;
        weight = clamp(ridge * 1.9, 0.0, 1.0);
        amplitude *= 0.46; size /= 2.236; p = TURN * p;
    }
    return pow(sum / 1.834, 1.15);
}
// The sea floor. `off` grows with the way out from the coast: a shelf, a steep slope, and the deep.
float seaFloor(vec3 metres, float off) {
    float deep = smoothstep(0.040, 0.085, off), rough = cloudy(metres, 36, 4, 411u);
    float height = -1.0 - 800.0 * min(off, 0.06) - 340.0 * deep - min(900.0 * max(off - 0.085, 0.0), 110.0);
    height += deep * 150.0 * (rough - 0.5);
    // Rocky banks on the shelf.
    float banks = smoothstep(0.50, 0.62, cloudy(metres, 52, 3, 421u)), crags = 1.0 - abs(2.0 * cloudy(metres, 210, 2, 426u) - 1.0);
    height += smoothstep(0.008, 0.030, off) * (1.0 - 0.5 * deep) * banks * (10.0 + 16.0 * crags);
    // Mountain ranges in the deep, along which the sea floor is torn open.
    height += 620.0 * smoothstep(0.50, 0.62, cloudy(metres, 3, 2, 441u)) * deep * mountains(metres);
    // Canyons run down from the shelf. 
    vec3 bent = metres + 520.0 * (vec3(cloudy(metres, 30, 2, 431u), cloudy(metres, 30, 2, 433u), cloudy(metres, 30, 2, 435u)) - 0.5);
    float canyon = min(abs(2.0 * cloudy(bent, 8, 2, 437u) - 1.0), 0.03 + abs(2.0 * cloudy(bent, 19, 2, 439u) - 1.0));
    height -= 190.0 * (1.0 - smoothstep(0.015, 0.13, canyon)) * smoothstep(0.018, 0.050, off) * (1.0 - smoothstep(0.10, 0.16, off));
    // Trenches.
    float trench = abs(2.0 * cloudy(bent, 3, 2, 451u) - 1.0);
    height -= 720.0 * smoothstep(0.15, 0.015, trench) * smoothstep(0.070, 0.105, off);
    // Seamounts: drowned volcanoes, some with a flat top just below the light.
    vec4 s = scattered(metres, 4300.0, 461u);
    if (s.w < 0.5 && deep > 0.0) {
        float radius = 800.0 + 900.0 * fract(s.w * 23.0), away = s.z + 500.0 * (cloudy(metres, 26, 3, 464u) - 0.5);
        float rise = pow(clamp(1.22 * (1.0 - away / radius), 0.0, 1.0), 1.7);
        height = max(height, mix(height, -38.0 - 190.0 * fract(s.w * 57.0) + 20.0 * (rough - 0.5), rise * deep));
    }
    // Fields of rock needles.
    float field = smoothstep(0.52, 0.58, cloudy(metres, 10, 2, 471u)) * smoothstep(0.035, 0.05, off) * kept(50.0);
    if (field > 0.0) {
        vec4 n = scattered(metres, 175.0, 481u);
        float radius = 26.0 + 34.0 * fract(n.w * 13.0), edge = n.z + 34.0 * (cloudy(metres, 330, 2, 484u) - 0.5);
        if (n.w < 0.6) height = max(height, min(height + field * (35.0 + 120.0 * fract(n.w * 7.0)) * smoothstep(radius * 1.35, radius * 0.45, edge), -14.0));
    }
    return min(height, -1.0 - 260.0 * min(off, 0.03));
}
)" R"(
float ordinary(vec3 metres, vec4 climate) {
    float land = climate.a + 0.085 * (cloudy(metres, 24, 4, 21u) - 0.5); // Bays, headlands and islands.
    if (land < 0.0) return seaFloor(metres, -land);
    float inland = smoothstep(0.0, 0.07, land);
    float hot = smoothstep(0.60, 0.74, climate.r), dry = 1.0 - smoothstep(0.28, 0.48, climate.g), desert = hot * dry;

    // Gentle plains, then rolling hills.
    float rough = cloudy(metres, 12, 2, 31u);
    float height = 0.4 + 170.0 * land + inland * smoothstep(0.35, 0.75, rough) * 260.0 * cloudy(metres, 30, 3, 41u) * (1.0 - 0.75 * desert);
    // Some coasts are cliffs.
    float cliffs = smoothstep(0.52, 0.60, cloudy(metres, 14, 2, 51u));
    height += cliffs * 55.0 * smoothstep(0.004, 0.014, land);
    // Rivers wind through the lowlands at sea level.
    float river = abs(2.0 * cloudy(metres + 260.0 * (vec3(cloudy(metres, 48, 2, 61u), cloudy(metres, 48, 2, 64u), cloudy(metres, 48, 2, 69u)) - 0.5), 9, 2, 67u) - 1.0);
    float lowland = (1.0 - smoothstep(0.02, 0.35, climate.b)) * (1.0 - 0.9 * desert);
    height *= mix(1.0, smoothstep(0.0, 0.20, river) * 0.85 + 0.15, lowland);
    height = mix(height, -7.0, lowland * (1.0 - smoothstep(0.012, 0.030, river)) * (1.0 - smoothstep(60.0, 110.0, height)));
    // Sand dunes.
    float crest = 1.0 - abs(2.0 * cloudy(metres * vec3(1.0, 2.0, 1.0), 70, 2, 81u) - 1.0);
    height += desert * inland * (1.0 - smoothstep(0.05, 0.4, climate.b)) * 34.0 * crest * crest;
    // Mountain ranges. In deserts they wear into stepped mesas instead.
    float range = PEAK_HEIGHT * mountains(metres) * climate.b;
    float level = range / 125.0, part = fract(level);
    float mesa = 125.0 * (floor(level) + smoothstep(0.62, 0.95, part) * 0.9 + part * 0.1) * 0.75;
    return height + mix(range, mesa, desert);
}
float world(vec3 metres) {
    vec4 climate = climateAt(metres), region = regionAt(metres);
    float salt = featureAt(metres).b; vec4 wild = wildAt(metres);
    vec4 v = volcano(metres);
    climate.b *= 1.0 - smoothstep(0.05, 0.35, region.r); // Volcanoes stand alone.
    float height = ordinary(metres, climate);

    // Glaciers fill the valleys of cold mountains. Their ice is smooth, and torn by crevasses.
    float ice = smoothstep(0.36, 0.28, climate.r) * smoothstep(0.12, 0.45, climate.b);
    if (ice > 0.0) {
        float top = 2500.0 * climate.b * (cloudy(metres, 5, 2, 701u) - 0.24), torn = smoothstep(0.86, 0.97, 1.0 - abs(2.0 * cloudy(metres * vec3(1.0, 2.4, 1.0), 260, 2, 705u) - 1.0)) * kept(40.0);
        height = mix(height, max(height, top - 14.0 * torn), ice * smoothstep(0.0, 60.0, height));
    }
    // Fjords: arms of the sea between high cliffs.
    if (wild.a > 0.0) {
        vec3 bent = metres + 900.0 * (vec3(cloudy(metres, 16, 3, 711u), cloudy(metres, 16, 3, 714u), cloudy(metres, 16, 3, 717u)) - 0.5);
        float arm = min(abs(2.0 * cloudy(bent * vec3(1.0, 0.6, 1.0), 4, 2, 721u) - 1.0), 0.05 + 1.2 * abs(2.0 * cloudy(bent, 9, 2, 725u) - 1.0));
        float wall = smoothstep(0.045, 0.19, arm), high = 520.0 + 900.0 * cloudy(metres, 9, 3, 728u) + 0.5 * max(height, 0.0);
        height = mix(height, mix(-170.0, high, wall * (0.75 + 0.25 * wall)), smoothstep(0.15, 0.6, wild.a));
    }
    // Rice terraces: hills cut into level steps.
    if (wild.r > 0.0 && height > 2.0) {
        float hill = height + wild.r * 260.0 * smoothstep(0.30, 0.75, cloudy(metres, 22, 3, 735u)), step_ = hill / 7.0;
        float cut = 7.0 * (floor(step_) + smoothstep(0.80, 0.97, fract(step_))) + 2.5;
        height = mix(hill, cut, smoothstep(0.35, 0.75, wild.r) * kept(26.0));
    }
    // Stone forests: crowds of thin pillars in banded rock.
    if (wild.g > 0.0 && height > 2.0) {
        float ground = height, most = 0.0;
        for (int i = 0; i < 2; ++i) {
            vec4 s = scattered(metres, i == 0 ? 126.0 : 78.0, 741u + uint(i) * 10u);
            float radius = (i == 0 ? 25.0 : 15.0) * (0.7 + 0.7 * fract(s.w * 13.0)), edge = s.z + 14.0 * (cloudy(metres, 900, 2, 745u) - 0.5);
            if (s.w < 0.80) most = max(most, (i == 0 ? 38.0 + 75.0 * fract(s.w * 7.0) : 18.0 + 34.0 * fract(s.w * 7.0)) * smoothstep(radius * 1.2, radius * 0.55, edge));
        }
        height = ground + most * smoothstep(0.15, 0.7, wild.g) * smoothstep(0.40, 0.55, cloudy(metres, 34, 2, 748u) + 0.10) * kept(30.0);
    }
    // Hot springs: pools with raised rims on a plain of white crust.
    if (wild.b > 0.0 && height > 1.0) {
        float d = hotSpring(metres), mound = 5.5 * smoothstep(3.2, 1.05, d) - 4.0 * smoothstep(1.02, 0.80, d);
        height = mix(height, 9.0 + 0.10 * height + 7.0 * cloudy(metres, 60, 2, 751u) + mound * kept(40.0), smoothstep(0.1, 0.6, wild.b));
    }
    // Craters of meteorites: a few great ones anywhere, and fields of small ones in deserts.
    for (int i = 0; i < 2; ++i) {
        vec4 s = scattered(metres, i == 0 ? 26000.0 : 1500.0, 761u + uint(i) * 10u);
        float radius = i == 0 ? 900.0 + 2300.0 * fract(s.w * 17.0) : 70.0 + 260.0 * pow(fract(s.w * 17.0), 2.0), d = s.z / radius * (1.0 + 0.16 * (cloudy(metres, i == 0 ? 30 : 160, 2, 766u) - 0.5));
        float dry = (1.0 - smoothstep(0.24, 0.36, climate.g)) * smoothstep(0.40, 0.52, climate.r) * (1.0 - smoothstep(0.1, 0.4, climate.b)) * smoothstep(0.46, 0.54, cloudy(metres, 5, 2, 768u));
        float amount = (i == 0 ? step(s.w, 0.50) : step(s.w, 0.55) * dry) * smoothstep(0.004, 0.025, climate.a); if (amount <= 0.0 || d > 2.2) continue;
        float deep = min(radius * 0.22, 420.0), bowl = d < 1.0 ? -deep + deep * 1.32 * pow(d, 2.6) : 0.32 * deep * pow(clamp((2.2 - d) / 1.2, 0.0, 1.0), 2.2);
        if (i == 0) bowl = max(bowl, -deep * 0.88 + deep * 0.62 * smoothstep(0.24, 0.0, d)); // A level floor with a peak in the middle.
        height = mix(height, max(height, 0.0) * smoothstep(0.7, 1.5, d) + bowl + deep * 0.72 * (1.0 - smoothstep(0.7, 1.5, d)), amount);
    }

    // Cold wetlands are lakes with wooded islands. Warm ones are a maze of channels.
    if (region.a > 0.0) {
        float lakes = clamp((cloudy(metres, 26, 4, 101u) - 0.47) * 260.0, -24.0, 42.0);
        float maze = clamp((abs(2.0 * cloudy(metres, 52, 3, 111u) - 1.0) - 0.16) * 24.0, -4.0, 3.2);
        height = mix(height, mix(lakes, maze, smoothstep(0.46, 0.54, climate.r)), smoothstep(0.1, 0.7, region.a));
    }
    // A high plateau, cut down to sea level in steps by a river and its side valleys.
    if (region.b > 0.0) {
        vec3 bent = 0.72 * metres + 420.0 * (vec3(cloudy(metres, 26, 3, 121u), cloudy(metres, 26, 3, 124u), cloudy(metres, 26, 3, 137u)) - 0.5);
        float gorge = min(abs(2.0 * cloudy(bent, 5, 2, 127u) - 1.0), 0.045 + 1.1 * abs(2.0 * cloudy(bent, 13, 2, 131u) - 1.0));
        float climb = smoothstep(0.018, 0.21, gorge) * 5.0;
        climb = (floor(climb) + smoothstep(0.50, 0.92, fract(climb)) * 0.88 + fract(climb) * 0.12) / 5.0;
        float plateau = 680.0 + 0.5 * height + 50.0 * cloudy(metres, 30, 2, 134u);
        height = mix(height, mix(-9.0, plateau, climb), smoothstep(0.25, 0.60, region.b));
    }
    height = mix(height, 4.0, salt);
    // Limestone towers, on land and out in shallow bays.
    if (region.g > 0.0) {
        height = mix(height, clamp(height, -14.0, 60.0), smoothstep(0.0, 0.5, region.g));
        float foot = min(height, -14.0); // Where there is no tower, the sea floor stays as it is.
        for (int i = 0; i < 2; ++i) {
            vec4 s = scattered(metres, i == 0 ? 292.0 : 186.0, 141u + uint(i) * 10u);
            float radius = (i == 0 ? 62.0 : 38.0) * (0.75 + 0.7 * fract(s.w * 13.0));
            float edge = s.z + 46.0 * (cloudy(metres, 300, 2, 151u) - 0.5);
            float rise = smoothstep(radius * 1.25, radius * 0.62, edge) * (1.0 - 0.18 * smoothstep(0.0, radius, edge));
            if (s.w < 0.78) height = max(height, mix(foot, 5.0, smoothstep(radius * 1.9, radius * 1.1, edge) * smoothstep(0.1, 0.6, region.g))); // A ledge at the foot.
            if (s.w < 0.78) height = max(height, foot + (70.0 + 230.0 * fract(s.w * 7.0) * (i == 0 ? 1.0 : 0.6)) * rise * smoothstep(0.1, 0.6, region.g));
        }
    }
    // Icebergs in polar seas.
    if (climate.r < 0.24 && climate.a < -0.02) {
        vec4 s = scattered(metres, 585.0, 161u);
        float radius = 70.0 + 130.0 * fract(s.w * 11.0), edge = s.z + 90.0 * (cloudy(metres, 190, 3, 164u) - 0.5);
        float tall = (16.0 + 70.0 * fract(s.w * 5.0)) * (0.6 + 0.8 * cloudy(metres, 160, 2, 167u));
        float cold = smoothstep(0.24, 0.18, climate.r); // Most of the ice is under water, down to the sea floor.
        if (s.w < 0.42) height = max(height, mix(mix(min(height, -25.0), -25.0, smoothstep(radius * 1.7, radius * 0.95, edge) * cold), tall, smoothstep(radius, radius * 0.80, edge) * cold));
    }
    // Coral rings around shallow lagoons in warm seas.
    if (climate.r > 0.56 && climate.a < -0.035) {
        const float SPACING = 3277.0;
        float bend = 260.0 * (cloudy(metres, 30, 2, 174u) - 0.5), sand = 24.0 * smoothstep(0.36, 0.62, cloudy(metres, 60, 3, 177u)), reef = -1000.0;
        ivec3 cell = ivec3(floor(metres / SPACING));
        for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) { // Rings may touch, so look at all the near ones.
            ivec3 c = cell + ivec3(x, y, z);
            vec3 q = (vec3(c) + 0.2 + 0.6 * hash3(c, 171u + worldSeed)) * SPACING; float r = length(q);
            if (abs(r - RADIUS) > 0.5 * SPACING) continue;
            float id = hash1(c, 172u + worldSeed), ring = 420.0 + 620.0 * fract(id * 9.0), away = length(metres - q * (RADIUS / r)) + bend - ring;
            if (id < 0.26) reef = max(reef, -5.5 - 1.5 * smoothstep(-60.0, -300.0, away) - max(away - 60.0, 0.0) * 0.32 + exp(-away * away / 9000.0) * sand);
        }
        reef = mix(min(height, -70.0), reef, (1.0 - smoothstep(-0.050, -0.035, climate.a)) * smoothstep(0.56, 0.60, climate.r)); // No sudden edges.
        height = max(height, reef);
    }
    // Volcanoes rise from land or sea alike.
    if (v.w > 0.0 && v.z < VOLCANO_REACH) {
        float d = v.z * (1.0 + 0.22 * (cloudy(metres, 11, 3, 181u) - 0.5) * smoothstep(300.0, 1500.0, v.z));
        float top = (1300.0 + 600.0 * fract(v.w * 17.0)) * volcanoSize(v.w);
        float slope = pow(clamp(1.0 - max(d, CRATER) / VOLCANO_REACH, 0.0, 1.0), 2.5) / pow(1.0 - CRATER / VOLCANO_REACH, 2.5);
        float cone = mix(min(height, -280.0), top, slope);
        cone -= 240.0 * volcanoSize(v.w) * smoothstep(CRATER, CRATER * 0.62, d); // The crater, with a flat lake of lava.
        cone -= 9.0 * lavaAt(v) * smoothstep(CRATER, CRATER * 1.3, v.z);
        height = max(height, cone);
    }
    float level, city = cityGround(metres, level);
    if (city > 0.0) height = height > 0.0 ? mix(height, level, city) : mix(height, min(height, -7.0), city); // Quays along the water.
    return clamp(height, HEIGHT_LOW + 1.0, HEIGHT_LOW + HEIGHT_SPAN - 60.0);
}
void main() {
    if (planRound > 0.0) { // Heights around a city, 32 m apart.
        vec2 q = (gl_FragCoord.xy - 128.0) * 32.0;
        result = vec4(world(normalize(planAxes * vec3(q.x, sqrt(planRound * planRound - dot(q, q)), q.y)) * RADIUS)); return;
    }
    result = storeHeight(world(cubeFace >= 0 ? cubePlace() : planetPlace(tilePlace(HEIGHT_BORDER))));
}
)";

// ---------------------------------------------------------------------------------------------
// Height map: the same land with gullies worn into every slope
// ---------------------------------------------------------------------------------------------
static const char* const EROSION_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE CITY_GLSL_GROUND R"(
uniform sampler2D heightMap;
out vec4 result;
float land(ivec2 offset) { return readHeight(texelFetch(heightMap, clamp(ivec2(gl_FragCoord.xy) + offset, ivec2(0), ivec2(HEIGHT_SIZE - 1.0)), 0).r); }

// One octave of erosion: stripes that run downhill. Every cell has its own stripes around its own pivot, and
// neighbouring cells are blended. Returns the height in [-1,1] and, in yzw, its gradient per cell.
// After Clay John's "Eroded Terrain Noise" and Rune Skovbo Johansen's erosion filter.
vec4 gullies(vec3 p, vec3 across, uint seed) {
    const float TAU = 6.2831853;
    ivec3 i = ivec3(floor(p)); vec3 f = fract(p);
    vec4 sum = vec4(0.0); float total = 0.02;
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 o = ivec3(x, y, z);
        vec3 d = f - vec3(o) - hash3(i + o, seed);
        float w = 1.0 - dot(d, d);
        if (w <= 0.0) continue;
        w *= w * w;
        float phase = dot(d, across) * TAU;
        sum += w * vec4(cos(phase), -sin(phase) * TAU * across);
        total += w;
    }
    return sum / total;
}
void main() {
    vec2 m = tilePlace(HEIGHT_BORDER);
    float height = land(ivec2(0));
    if (height > 1.0 || height < -8.0) {
        bool dry = height > 0.0;
        vec3 change, up = tileDirection(m, change), p = faceAxes * up * RADIUS;
        int reach = texel < 6.0 ? 3 : texel < 12.0 ? 2 : 1;
        vec3 slope = slopeFrom(m, land(ivec2(reach, 0)) - land(ivec2(-reach, 0)), land(ivec2(0, reach)) - land(ivec2(0, -reach))) / (2.0 * float(reach) * texel);
        // Every octave follows the slopes left by the larger ones, so small gullies branch off big ones.
        float above = dry ? smoothstep(2.0, 40.0, height) : 0.8 * smoothstep(8.0, 60.0, -height), level; vec4 wild = wildAt(p);
        above *= (1.0 - cityGround(p, level)) * (1.0 - 0.95 * smoothstep(0.2, 0.6, max(wild.r, wild.b))); // Not where the ground has been levelled.
        float size = 512.0;
        float strength = 0.125; // Depth relative to width.
        for (int i = 0; i < 6; ++i) {
            float keep = kept(size);
            if (keep <= 0.0) break;
            float steepness = length(slope);
            vec3 downhill = slope / max(steepness, 1e-4);
            float amount = keep * size * strength * smoothstep(0.08, 0.75, steepness) * above;
            vec4 g = gullies(p / size, faceAxes * cross(up, downhill), uint(i) + 71u + worldSeed);
            vec3 steeper = transpose(faceAxes) * g.yzw;
            height += g.x * amount;
            slope += (steeper - up * dot(steeper, up)) * amount / size;
            size *= 0.5;
            strength *= 0.87;
        }
        // Broken rock on the steepest faces, and slight unevenness elsewhere.
        float steep = smoothstep(0.7, 1.4, length(slope));
        height += kept(32.0) * (steep * 5.0 + above * 2.0) * (spaceNoise(p / 32.0, 5u) - 0.5) + kept(16.0) * steep * 2.0 * (spaceNoise(p / 16.0, 6u) - 0.5);
        height = dry ? max(height, 0.5) : min(height, -1.0);
    }
    result = storeHeight(height);
}
)";

// A light blur of the height map. Without it, crests thinner than the grid turn into rows of saw teeth.
static const char* const SMOOTH_SHADER = WORLD_GLSL_COMMON R"(
uniform sampler2D heightMap;
out vec4 result;
void main() {
    float sum = 0.0;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x)
        sum += float((2 - abs(x)) * (2 - abs(z))) * texelFetch(heightMap, clamp(ivec2(gl_FragCoord.xy) + ivec2(x, z), ivec2(0), ivec2(HEIGHT_SIZE - 1.0)), 0).r;
    result = vec4(sum / 16.0, 0.0, 0.0, 1.0);
}
)";

// ---------------------------------------------------------------------------------------------
// Surface map: normal.x, normal.z, sunlight, ambient occlusion, all scaled to [0,1]
// ---------------------------------------------------------------------------------------------
static const char* const SURFACE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
uniform sampler2D heightMap;
uniform sampler2D widerMap;   // The heights of two larger tiles around this one, for ground outside it.
uniform sampler2D widestMap;
uniform samplerCube baseMap;  // Coarse heights of the whole planet, for everything further away.
uniform vec3 wider;           // Middle of the larger tile relative to this one, and its size.
uniform vec3 widest;
uniform vec2 tileMiddle;      // In metres along the face.
uniform vec3 sunDir;          // In planet space.
out vec4 result;
bool inside(vec2 m, float size) { return max(abs(m.x), abs(m.y)) < size * (0.5 + 5.0 / TILE_QUADS); }
// Height of a place (in face axes, any length) above the ground, or above `low` where the ground is lower.
float clearance(vec3 q, float low) {
    float stored;
    vec2 m = atan(q.xz / max(q.y, 1.0)) * RADIUS - tileMiddle;
    if (inside(m, tileSize)) stored = textureLod(heightMap, heightUV(m, tileSize), 0.0).r;
    else if (inside(m - wider.xy, wider.z)) stored = textureLod(widerMap, heightUV(m - wider.xy, wider.z), 0.0).r;
    else if (inside(m - widest.xy, widest.z)) stored = textureLod(widestMap, heightUV(m - widest.xy, widest.z), 0.0).r;
    else stored = textureLod(baseMap, faceAxes * q, 0.0).r;
    return length(q) - RADIUS - max(readHeight(stored), low);
}
float ground(vec2 m) { return readHeight(textureLod(heightMap, heightUV(m, tileSize), 0.0).r); }
void main() {
    vec2 m = tilePlace(SURFACE_BORDER), e = vec2(texel, 0.0);
    float h = ground(m);
    vec3 change, up = tileDirection(m, change);
    vec3 slope = slopeFrom(m, ground(m + e) - ground(m - e), ground(m + e.yx) - ground(m - e.yx)) / (2.0 * texel);
    mat3 level = levelAxes(up);
    vec3 n = normalize(vec3(-dot(slope, level[0]), 1.0, -dot(slope, level[2])));
    // Walk towards the sun to find mountain shadows. For the sea floor it is the light on the waves above.
    vec3 at = up * (RADIUS + max(h, 0.0)), sun = transpose(faceAxes) * sunDir;
    float grain = texel / 4.0, lit = smoothstep(-0.07, 0.03, dot(up, sun)), t = 6.0 * grain;
    for (int i = 0; i < 90 && lit > 0.0 && t < 16000.0; ++i) {
        lit = min(lit, 0.6 + 11.0 * clearance(at + sun * t, 0.0) / t);
        t += 4.0 * grain + t * 0.045;
    }
    // Measure how much sky the surrounding ground hides.
    float open = 0.0, low = h < 0.0 ? HEIGHT_LOW : 0.0;
    at = up * (RADIUS + h);
    for (int d = 0; d < 12; ++d) {
        float angle = (float(d) + 0.5) * 6.2831853 / 12.0;
        vec3 dir = level[0] * cos(angle) + level[2] * sin(angle);
        float horizon = 0.0, r = 6.0 * grain;
        for (int s = 0; s < 8; ++s) { horizon = max(horizon, -clearance(at + dir * r, low) / r); r *= 1.9; }
        open += 1.0 - horizon / sqrt(1.0 + horizon * horizon);
    }
    // Random rounding hides the steps of 8-bit storage.
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 noise = (vec4(hash2(p, 1u), hash2(p, 2u)) - 0.5) / 255.0;
    result = vec4(n.xz * 0.5 + 0.5, clamp(lit, 0.0, 1.0), open / 12.0) + noise;
}
)";

// ---------------------------------------------------------------------------------------------
// Cover map, one cell per possible tree: kind / 16, lava, grass cover, tree cover. Only the finest tiles have kinds.
// Kinds: 0 none, 1 conifer, 2 broadleaf, 3 palm, 4 bush, 5 acacia, 6 cactus. In the sea: 7 kelp, 8 branching coral,
// 9 table coral, 10 brain coral, 11 sea fan, 12 tube sponge, 13 vent chimney. There, the covers are sea grass and reef.
// ---------------------------------------------------------------------------------------------
static const char* const PLANT_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE CITY_GLSL_LAYOUT R"(
uniform mat3 cityPlan;   // The axes of the nearest city in planet space,
uniform float cityRound; // and the radius of the planet at the height of its streets.
uniform sampler2D heightMap;
uniform sampler2D surfaceMap;
out vec4 result;
vec3 underSea(vec3 metres, float depth, float heat, float flatness, vec4 region, vec2 luck, float mixing) { // Kind, sea grass, reef.
    float patches = 0.6 * cloudy(metres, 110, 3, 511u) + 0.4 * cloudy(metres, 460, 2, 521u), clean = 1.0 - smoothstep(0.1, 0.4, region.a);
    float warm = smoothstep(0.47, 0.56, heat), gentle = smoothstep(0.55, 0.80, flatness);
    float reef = warm * clean * smoothstep(0.46, 0.55, patches + 0.06 * (1.0 - gentle)) * smoothstep(3.0, 7.0, depth) * smoothstep(85.0, 50.0, depth) * smoothstep(0.35, 0.55, flatness);
    float kelp = smoothstep(0.20, 0.26, heat) * (1.0 - warm) * clean * gentle * smoothstep(0.49, 0.55, patches) * smoothstep(7.0, 11.0, depth) * smoothstep(58.0, 42.0, depth);
    float sponge = (0.04 + 0.12 * smoothstep(0.46, 0.56, patches) * smoothstep(60.0, 130.0, depth)) * smoothstep(12.0, 30.0, depth) * smoothstep(1300.0, 700.0, depth) * smoothstep(0.35, 0.55, flatness);
    float vents = smoothstep(0.60, 0.66, cloudy(metres, 44, 3, 531u)) * smoothstep(0.50, 0.58, cloudy(metres, 3, 2, 441u)) * smoothstep(170.0, 260.0, depth) * gentle;
    float grass = smoothstep(0.50, 0.42, patches) * gentle * clean * smoothstep(1.8, 3.5, depth) * smoothstep(34.0, 20.0, depth) * smoothstep(0.24, 0.34, heat);
    float kind = 0.0;
    if (luck.x < reef * 0.85) kind = mixing < 0.40 ? 8.0 : mixing < 0.60 ? 9.0 : mixing < 0.80 ? 10.0 : mixing < 0.93 ? 11.0 : 12.0;
    else if (luck.x < kelp * 0.8) kind = 7.0;
    else if (luck.x < vents * 0.22) kind = 13.0;
    else if (luck.y < sponge) kind = mixing < 0.5 ? 12.0 : 11.0;
    return vec3(kind, grass, max(reef, vents));
}
void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy) - ivec2(COVER_BORDER);
    bool finest = tileSize < COVER_CELLS * PLANT_CELL * 1.5;
    vec2 m = finest ? plantPosition(cell) : (vec2(cell) + 0.5) / COVER_CELLS * tileSize - 0.5 * tileSize;
    vec2 uv = surfaceUV(m, tileSize);
    vec3 metres = planetPlace(m);
    float height = readHeight(textureLod(heightMap, heightUV(m, tileSize), 0.0).r);
    vec4 region = regionAt(metres), feature = featureAt(metres);
    feature.r = lavaAt(volcano(metres)); vec4 wild = wildAt(metres); vec2 settled = settledAt(metres);
    if (wild.b > 0.3) feature.r = clamp(1.0 - hotSpring(metres) / 3.0, 0.0, 1.0); // Where the fragment shader paints hot springs.
    vec2 tilt = textureLod(surfaceMap, uv, 0.0).xy * 2.0 - 1.0;
    float flatness = sqrt(max(1.0 - dot(tilt, tilt), 0.0));
    vec4 climate = climateAt(metres);
    float heat = climate.r - max(height, 0.0) * LAPSE, wet = climate.g;
    float swamp = smoothstep(0.2, 0.6, region.a);
    float dryland = mix(smoothstep(2.5, 5.0, height), smoothstep(0.4, 1.4, height), swamp);
    float gentle = max(smoothstep(0.76, 0.86, flatness), smoothstep(0.2, 0.6, region.g) * smoothstep(0.30, 0.60, flatness));
    float barren = (1.0 - smoothstep(0.20, 0.50, region.r)) * (1.0 - smoothstep(0.1, 0.35, feature.b)) * (1.0 - smoothstep(0.0, 0.1, feature.r)) * (1.0 - smoothstep(0.15, 0.4, wild.b)) * (1.0 - 0.75 * smoothstep(0.2, 0.5, wild.g));
    float savanna = smoothstep(0.56, 0.64, heat) * smoothstep(0.14, 0.24, wet) * smoothstep(0.62, 0.50, wet);

    float patches = 0.6 * cloudy(metres, 96, 3, 311u) + 0.4 * cloudy(metres, 420, 2, 321u);
    float cover = smoothstep(0.555, 0.615, patches * 0.80 + wet * 0.22 + 0.10 * max(region.g, region.a) - 0.09 * savanna - 0.5 * smoothstep(0.30, 0.18, heat));
    cover *= gentle * dryland * barren * smoothstep(0.15, 0.22, heat) * (1.0 - 0.93 * smoothstep(0.3, 0.6, settled.g)) * (1.0 - 0.85 * smoothstep(0.3, 0.6, wild.r));
    cover = max(cover, 0.8 * smoothstep(0.3, 0.6, featureAt(metres).r) * smoothstep(0.50, 0.56, patches) * gentle * dryland * barren * (1.0 - settled.g));
    float lone = (0.02 + 0.035 * savanna) * gentle * dryland * barren * smoothstep(0.16, 0.24, heat); // Lone trees and bushes.
    bool thorny = savanna > 0.25 + 0.5 * plantLuck(cell, 361u).x, arid = wet < 0.30 && heat > 0.56;
    float beach = (1.0 - smoothstep(6.0, 10.0, height)) * dryland * smoothstep(0.58, 0.68, heat) * gentle * barren * (1.0 - swamp) * 0.22;
    vec2 luck = plantLuck(cell, 331u); float size = plantLuck(cell, 341u).x, mixing = heat + 0.14 * (plantLuck(cell, 351u).x - 0.5);

    float kind = 0.0;
    if (luck.x < cover * 0.92) kind = thorny ? 5.0 : mixing < 0.44 ? 1.0 : mixing > 0.80 && luck.y < 0.45 ? 3.0 : 2.0;
    else if (luck.x < cover * 0.92 + beach) kind = 3.0;
    else if (luck.y < lone) kind = thorny && size > 0.3 ? 5.0 : arid && size > 0.35 ? 6.0 : wet > 0.35 && size > 0.5 ? (mixing < 0.44 ? 1.0 : 2.0) : 4.0;
    else if (luck.y < lone + cover * 0.4) kind = 4.0;

    float grass = smoothstep(0.16, 0.36, wet + 0.35 * (patches - 0.5)) * smoothstep(0.74, 0.84, flatness) * mix(smoothstep(3.0, 6.0, height), smoothstep(0.5, 1.5, height), swamp) * smoothstep(0.17, 0.26, heat);
    grass = max(grass, savanna * smoothstep(0.74, 0.84, flatness) * smoothstep(3.0, 6.0, height)) * barren;
    grass = max(grass, smoothstep(0.2, 0.6, region.g) * smoothstep(0.30, 0.60, flatness) * dryland);
    if (cityOn > 0.5 && height > 0.0) {
        Streets s = streetsAt((metres / RADIUS * cityPlan).xz * cityRound);
        bool street = any(s.there) && ((s.there.x && s.away.x < PAVEMENT) || (s.there.y && s.away.y < PAVEMENT));
        if (s.kind > 0.0 || street) {
            vec2 size, p = inBlock((metres / RADIUS * cityPlan).xz * cityRound, size); int variation = bitsOf(s.block) / 64; bool planned = plannedHouses(s.block);
            float kerb = min(s.there.x ? s.away.x : 99.0, s.there.y ? s.away.y : 99.0), leafy = heat > 0.74 ? 3.0 : heat < 0.42 ? 1.0 : 2.0; kind = 0.0;
            bool row = kerb > 0.6 && kerb < 3.6 && (s.kind == 5.0 || s.kind == 4.0 || s.kind == 1.0 || max(s.wide.x, s.wide.y) > 10.0);
            if (row && luck.x < 0.8) kind = leafy;
            else if (s.kind == 1.0 && variation == 1 && kerb > 6.0 && luck.x < 0.75) { // A wood, with the path of its picture left free.
                const vec2 PATH[9] = vec2[9](vec2(0.10, -0.02), vec2(0.18, 0.12), vec2(0.36, 0.20), vec2(0.43, 0.42), vec2(0.53, 0.51), vec2(0.72, 0.56), vec2(0.82, 0.72), vec2(0.76, 0.88), vec2(0.77, 1.02)); float off = 9.0;
                for (int i = 0; i < 8; ++i) { vec2 a = p - PATH[i], b = PATH[i + 1] - PATH[i]; off = min(off, length(a - b * clamp(dot(a, b) / dot(b, b), 0.0, 1.0))); } if (off > 0.055) kind = luck.y < 0.25 ? 4.0 : leafy;
            }
            else if (s.kind == 1.0 && variation == 2 && kerb > 6.0 && length(p - 0.5) > 0.53 && luck.x < 0.6) kind = leafy;
            else if (s.kind == 1.0 && variation == 3 && kerb > 7.0 && length(p - vec2(0.5, 0.48)) > 0.30 && luck.x < 0.16) kind = luck.y < 0.5 ? 4.0 : leafy;
            else if (s.kind == 5.0 && planned) { // In the gardens behind the houses.
                vec2 m = p * size; if ((bitsOf(s.block) & 32) != 0) { m = m.yx; size = size.yx; } float t = min(m.y, size.y - m.y); if (all(greaterThan(p, vec2(0.0))) && all(lessThan(p, vec2(1.0))) && t > 18.0 && t < size.y * 0.5 - 19.0 && luck.x < 0.16) kind = luck.y < 0.6 ? 4.0 : leafy;
            }
            else if (s.kind == 5.0 && kerb > 4.0 && kerb < 11.0 && luck.x < 0.22) kind = luck.y < 0.5 ? 4.0 : leafy;
            cover = s.kind == 1.0 && variation == 1 ? 0.3 : 0.0; grass = paved(s) > 0.5 || arid || (s.kind == 5.0 && planned) || (s.kind == 1.0 && variation != 3 && kerb > PAVEMENT) ? 0.0 : s.kind == 1.0 ? 0.6 * smoothstep(0.24, 0.30, length(p - vec2(0.5, 0.48))) : 1.0;
        }
    }
    if (height < -1.5) {
        vec3 sea = underSea(metres, -height, climate.r, flatness, region, luck, size);
        kind = sea.x; grass = sea.y; cover = sea.z;
    }
    result = vec4(finest ? kind / 16.0 : 0.0, feature.r, grass, cover);
}
)";

// ---------------------------------------------------------------------------------------------
// The mini map: the whole planet, with the north pole along the top and the south pole along the bottom
// ---------------------------------------------------------------------------------------------
static const char* const MAP_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE WORLD_GLSL_CLIMATE R"(
uniform samplerCube baseMap;
uniform vec3 sunDir;
out vec4 result;
float heightOf(vec3 p) { return readHeight(textureLod(baseMap, p, 0.0).r); }
void main() {
    // x runs from 180 degrees west to 180 degrees east and y from the north pole down.
    vec2 angle = vec2(gl_FragCoord.x / 2048.0 * 2.0 - 1.0, 0.5 - gl_FragCoord.y / 1024.0) * 3.14159265;
    vec3 up = vec3(sin(angle.x) * cos(angle.y), sin(angle.y), cos(angle.x) * cos(angle.y)), p = up * RADIUS;
    vec3 east = vec3(cos(angle.x), 0.0, -sin(angle.x)), north = cross(up, east);
    float height = heightOf(p), step = 130.0;
    vec4 climate = climateAt(p), region = regionAt(p), feature = featureAt(p);
    feature.r = lavaAt(volcano(p)); vec2 settled = settledAt(p); vec4 wild = wildAt(p);
    vec2 slope = vec2(max(heightOf(p + east * step), 0.0) - max(heightOf(p - east * step), 0.0), max(heightOf(p + north * step), 0.0) - max(heightOf(p - north * step), 0.0)) / (2.0 * step);
    vec3 normal = normalize(vec3(-slope, 1.0)); float flatness = normal.z;
    float heat = climate.r - max(height, 0.0) * LAPSE;
    float patches = 0.6 * cloudy(p, 96, 3, 311u) + 0.4 * cloudy(p, 420, 2, 321u);
    float trees = smoothstep(0.53, 0.64, patches * 0.80 + climate.g * 0.22 + 0.10 * max(region.g, region.a) - 0.5 * smoothstep(0.30, 0.18, heat)) * smoothstep(0.76, 0.90, flatness);
    float grass = smoothstep(0.16, 0.36, climate.g) * smoothstep(0.17, 0.26, heat) * smoothstep(0.74, 0.90, flatness);
    vec3 sand = mix(vec3(0.80, 0.74, 0.58), vec3(0.85, 0.66, 0.42), smoothstep(0.6, 0.75, climate.r));
    vec3 color = mix(sand, mix(vec3(0.62, 0.60, 0.34), vec3(0.42, 0.56, 0.26), smoothstep(0.3, 0.6, climate.g)), grass);
    color = mix(color, mix(vec3(0.74, 0.72, 0.36), vec3(0.50, 0.62, 0.30), cloudy(p, 220, 2, 371u)), 0.7 * settled.g);
    color = mix(color, vec3(0.50, 0.48, 0.40), (1.0 - smoothstep(0.18, 0.32, heat)) * 0.8);
    color = mix(color, mix(vec3(0.17, 0.33, 0.15), vec3(0.72, 0.36, 0.12), feature.g), trees * 0.9);
    vec3 cliff = mix(vec3(0.50, 0.45, 0.41), vec3(0.70, 0.36, 0.22), max(region.b, feature.a));
    color = mix(color, cliff, (1.0 - smoothstep(0.74, 0.90, flatness)) * (1.0 - 0.7 * region.g));
    color = mix(color, vec3(0.93, 0.91, 0.88), max(feature.b, 0.7 * wild.b));
    color = mix(color, vec3(0.66, 0.44, 0.30), 0.7 * wild.g); color = mix(color, vec3(0.46, 0.66, 0.36), 0.6 * wild.r);
    color = mix(color, vec3(0.95, 0.60, 0.68), 0.6 * featureAt(p).r * trees);
    color = mix(color, vec3(0.60, 0.60, 0.62), settled.r);
    color = mix(color, vec3(0.20, 0.18, 0.18), smoothstep(0.15, 0.45, region.r));
    color = mix(color, vec3(0.95, 0.97, 1.0), smoothstep(0.20, 0.12, heat));
    color *= 0.62 + 0.55 * clamp(0.75 + dot(normal.xy, vec2(-0.6, 0.6)), 0.0, 1.5); // Lit from the top left, like a printed map.
    color = mix(color, vec3(1.0, 0.42, 0.08), min(feature.r * 1.6, 1.0));
    vec2 fall = vec2(heightOf(p + east * step) - heightOf(p - east * step), heightOf(p + north * step) - heightOf(p - north * step)) / (2.0 * step);
    vec3 sea = mix(mix(vec3(0.25, 0.56, 0.64), vec3(0.10, 0.27, 0.44), smoothstep(0.0, 110.0, -height)), vec3(0.025, 0.075, 0.18), smoothstep(150.0, 950.0, -height));
    sea *= 0.80 + 0.35 * clamp(0.6 + dot(normalize(vec3(-fall, 1.0)).xy, vec2(-0.6, 0.6)), 0.0, 1.5);
    sea = mix(sea, vec3(0.80, 0.89, 0.94), smoothstep(0.17, 0.10, climate.r));
    result = vec4(mix(color, sea, smoothstep(0.6, -0.6, height)), 1.0);
}
)";

// ---------------------------------------------------------------------------------------------
// Close-up materials, one tiling texture each: normal.x, normal.y, height, tint
// ---------------------------------------------------------------------------------------------
static const char* const DETAIL_SHADER = WORLD_GLSL_COMMON R"(
uniform int kind; // 0 rock, 1 soil, 2 tree canopy, 3 grass, 4 water
out vec4 result;
float fbm(vec2 p, int cells, int octaves, uint seed) {
    float sum = 0.0, a = 0.5;
    for (int i = 0; i < octaves; ++i) { sum += a * wrapNoise(p * float(cells), cells, seed + uint(i)); cells *= 2; a *= 0.5; }
    return sum;
}
float ridged(vec2 p, int cells, int octaves, uint seed) {
    float sum = 0.0, a = 0.5;
    for (int i = 0; i < octaves; ++i) {
        sum += a * (1.0 - abs(2.0 * wrapNoise(p * float(cells), cells, seed + uint(i)) - 1.0)); cells *= 2; a *= 0.5;
    }
    return sum;
}
// Distance to the nearest and second nearest random point, plus a random value for the nearest.
vec3 cellular(vec2 p, int cells, uint seed) {
    p *= float(cells);
    ivec2 i = ivec2(floor(p)); vec2 f = fract(p); vec3 best = vec3(9.0, 9.0, 0.0);
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec2 c = (i + ivec2(x, y)) & (cells - 1);
        float d = length(vec2(x, y) + hash2(c, seed) - f);
        if (d < best.x) best = vec3(d, best.x, hash1(c, seed + 9u)); else if (d < best.y) best.y = d;
    }
    return best;
}
// Overlapping blades of grass seen from above.
vec2 blades(vec2 p) {
    vec2 best = vec2(0.12 * fbm(p, 32, 4, 111u), 0.4);
    for (int layer = 0; layer < 3; ++layer) {
        int cells = 40 + 12 * layer * 2; vec2 q = p * float(cells);
        ivec2 i = ivec2(floor(q)); vec2 f = fract(q);
        for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
            ivec2 c = ivec2(mod(vec2(i + ivec2(x, y)), float(cells)));
            vec2 from = f - vec2(x, y) - hash2(c, 121u + uint(layer)); vec2 r = hash2(c, 131u + uint(layer));
            vec2 dir = vec2(cos(r.x * 6.283), sin(r.x * 6.283)); float len = 0.9 + 0.8 * r.y;
            float t = clamp(dot(from, dir) / len, 0.0, 1.0);
            float side = length(from - dir * len * t) / (0.16 * (1.0 - 0.85 * t));
            if (side < 1.0) { float h = 0.25 + 0.7 * t * (0.6 + 0.4 * r.y) + 0.06 * (1.0 - side); if (h > best.x) best = vec2(h, r.y); }
        }
    }
    return best;
}
vec2 surface(vec2 p) { // Height and tint.
    if (kind == 0) {
        vec2 q = p + 0.035 * vec2(fbm(p, 4, 4, 1u), fbm(p, 4, 4, 21u));
        vec3 big = cellular(q, 8, 3u), small = cellular(q, 32, 4u);
        float stones = big.z * 0.16 + small.z * 0.05;
        float cracks = smoothstep(0.0, 0.14, big.y - big.x) * 0.7 + smoothstep(0.0, 0.16, small.y - small.x) * 0.3;
        float crags = ridged(q + 0.02 * vec2(fbm(q, 16, 3, 33u), 0.0), 4, 8, 41u);
        return vec2(stones + 0.07 * cracks + 1.15 * crags * crags, fbm(p, 8, 5, 61u));
    }
    if (kind == 1) {
        vec3 stones = cellular(p, 64, 7u);
        float stone = stones.z > 0.86 ? smoothstep(0.36, 0.10, stones.x) : 0.0;
        return vec2(0.75 * fbm(p, 16, 6, 81u) + 0.18 * stone, fbm(p, 4, 6, 91u));
    }
    if (kind == 3) return blades(p);
    if (kind == 4) return vec2(0.65 * fbm(p, 8, 6, 141u) + 0.35 * ridged(p + 0.03 * fbm(p, 8, 2, 151u), 8, 4, 161u), fbm(p, 16, 5, 171u));
    vec3 trees = cellular(p, 16, 13u);
    float dome = sqrt(max(1.0 - trees.x * trees.x * 1.5, 0.0)) * (0.55 + 0.45 * trees.z);
    return vec2(dome * 0.85 + 0.15 * fbm(p, 64, 3, 14u), trees.z);
}
void main() {
    const float TEXEL = 1.0 / 1024.0;
    vec2 p = gl_FragCoord.xy * TEXEL;
    vec2 s = surface(p);
    float relief = kind == 0 ? 0.11 : kind == 1 ? 0.035 : kind == 2 ? 0.10 : kind == 3 ? 0.012 : 0.05; // Height as a fraction of the tile size.
    vec2 d = vec2(surface(p - vec2(TEXEL, 0)).x - surface(p + vec2(TEXEL, 0)).x,
                  surface(p - vec2(0, TEXEL)).x - surface(p + vec2(0, TEXEL)).x) * relief / (2.0 * TEXEL);
    vec3 n = normalize(vec3(d, 1.0));
    result = vec4(n.xy * 0.5 + 0.5, s);
}
)";

// ---------------------------------------------------------------------------------------------
// Leaves with see-through gaps, four pictures in one texture: leaf cluster, conifer branch, palm frond, bush
// Brightness, tint, unused, opacity
// ---------------------------------------------------------------------------------------------
static const char* const FOLIAGE_SHADER = WORLD_GLSL_COMMON R"(
out vec4 result;
vec3 cluster(vec2 q, int count, float size, uint seed) {
    vec3 best = vec3(0.55, 0.5, 0.0);
    for (int i = 0; i < count; ++i) {
        vec2 a = hash2(ivec2(i, 0), seed), b = hash2(ivec2(i, 1), seed);
        float radius = 0.40 * sqrt(a.x), turn = a.y * 6.2831853, angle = turn + (b.x - 0.5) * 2.4;
        vec2 d = q - 0.5 - radius * vec2(cos(turn), sin(turn)), dir = vec2(cos(angle), sin(angle));
        vec2 l = vec2(dot(d, dir), dot(d, vec2(-dir.y, dir.x))) / size;
        float edge = 0.45 * (1.0 - l.x * l.x) * (1.0 - 0.35 * l.x);
        if (abs(l.x) < 1.0 && abs(l.y) < edge)
            best = vec3((0.45 + 0.55 * float(i) / float(count)) * (0.85 + 0.3 * step(0.0, l.y)) - 0.15 * smoothstep(0.06, 0.0, abs(l.y)), b.y, 1.0);
    }
    return best;
}
vec3 feather(vec2 q, float twigs, float width, float slant, float filled) { // Twigs on both sides of a stem along x.
    float y = q.y - 0.5, side = abs(y), along = (q.x - side * slant) * twigs;
    float r = hash1(ivec2(int(floor(along)), int(y > 0.0)), 401u);
    float inside = step(side, width * (0.78 + 0.22 * r)) * step(abs(fract(along) - 0.5), filled * (1.0 - 0.55 * side / max(width, 0.01)));
    float stem = step(side, 0.012 + 0.012 * (1.0 - q.x));
    return vec3(stem > 0.0 ? 0.5 : 0.60 + 0.40 * (1.0 - abs(fract(along) - 0.5) * 2.0) * (0.7 + 0.3 * r), r, max(inside, stem) * step(q.x, 0.985));
}
void main() {
    vec2 uv = gl_FragCoord.xy / 1024.0 * 2.0, q = fract(uv);
    int id = int(uv.x) + 2 * int(uv.y);
    vec3 leaf = id == 0 ? cluster(q, 110, 0.085, 411u) : id == 3 ? cluster(q, 170, 0.060, 421u)
              : id == 1 ? feather(q, 26.0, (0.40 * pow(1.0 - q.x, 0.75) + 0.05) * smoothstep(0.0, 0.12, q.x), 0.7, 0.40)
                        : feather(q, 34.0, 0.44 * sin(3.14159 * pow(clamp(q.x * 0.96 + 0.02, 0.0, 1.0), 0.65)), 0.6, 0.36);
    result = vec4(leaf.xy, 0.0, leaf.z);
}
)";

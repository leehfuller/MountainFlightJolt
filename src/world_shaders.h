// GLSL that runs once per world to generate it: climate, heights, light, plants, the map and all textures.
#pragma once

// Shared by every shader. All noise is built from cells whose count across the map is a whole number, so it wraps.
#define WORLD_GLSL_COMMON R"(#version 330
const float PERIOD = 65536.0; // TERRAIN_PERIOD
const float REGION = 32768.0; // Noise and tile counts are given per REGION. PERIOD must be a whole number of these.
const float STEP = 4.0;       // TERRAIN_STEP
const int GRID = 16384;       // TERRAIN_GRID
const int PLANT_GRID = 8192;  // Plant cells along one side of the map.
const float HEIGHT_LOW = -300.0, HEIGHT_SPAN = 3200.0; // Heights are stored as 16 bits: TERRAIN_LOW and TERRAIN_SPAN.
const float PLANT_CELL = PERIOD / float(PLANT_GRID);
const float LAPSE = 1.0 / 2600.0; // Cooling per metre of height, on the 0 to 1 heat scale.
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
vec2 mapUV(vec2 metres) { return (metres / STEP + 0.5) / float(GRID); }
float readHeight(sampler2D map, vec2 metres) { return textureLod(map, mapUV(metres), 0.0).r * HEIGHT_SPAN + HEIGHT_LOW; }
float readHeight(sampler2D map, ivec2 p) { return texelFetch(map, p & (GRID - 1), 0).r * HEIGHT_SPAN + HEIGHT_LOW; }
vec4 storeHeight(float height) { return vec4((height - HEIGHT_LOW) / HEIGHT_SPAN, 0.0, 0.0, 1.0); }
vec2 fade(vec2 f) { return f * f * f * (f * (f * 6.0 - 15.0) + 10.0); }
// Smooth noise in [0,1]. p is in cells and wraps every `cells`, a power of two.
float wrapNoise(vec2 p, int cells, uint seed) {
    ivec2 i = ivec2(floor(p)); vec2 u = fade(fract(p)); int m = cells - 1;
    return mix(mix(hash1(i & m, seed), hash1((i + ivec2(1, 0)) & m, seed), u.x),
               mix(hash1((i + ivec2(0, 1)) & m, seed), hash1((i + ivec2(1, 1)) & m, seed), u.x), u.y);
}
// Where the plant of a cell stands, in metres. The cell is not wrapped, so the result stays near the viewer.
vec2 plantPosition(ivec2 cell) { return (vec2(cell) + 0.15 + 0.7 * hash2(cell & (PLANT_GRID - 1), 301u)) * PLANT_CELL; }
)"

#define WORLD_GLSL_NOISE R"(
uniform uint worldSeed; // Every value gives a different world. Only the maps that shape the world use it.
int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
// Each octave is the previous one multiplied by the integer matrix [2 -1; 1 2]: a rotation by 26.6 degrees and
// a scale of sqrt(5). Rotating hides grid-aligned artefacts, and integers keep the map repeating exactly.
float cornerValue(ivec2 p, int cells, int a, int b, uint seed) {
    int size = cells * (a * a + b * b);
    int tx = floorDiv(a * p.x + b * p.y, size) * cells;
    int tz = floorDiv(a * p.y - b * p.x, size) * cells;
    return hash1(p - ivec2(a * tx - b * tz, b * tx + a * tz), seed + worldSeed);
}
float rotatedNoise(vec2 p, int cells, int a, int b, uint seed) {
    vec2 q = vec2(float(a) * p.x - float(b) * p.y, float(b) * p.x + float(a) * p.y);
    ivec2 i = ivec2(floor(q)); vec2 u = fade(fract(q));
    return mix(mix(cornerValue(i, cells, a, b, seed), cornerValue(i + ivec2(1, 0), cells, a, b, seed), u.x),
               mix(cornerValue(i + ivec2(0, 1), cells, a, b, seed), cornerValue(i + ivec2(1, 1), cells, a, b, seed), u.x), u.y);
}
float cloudy(vec2 metres, int cells, int octaves, uint seed) { // Fractal noise in [0,1].
    vec2 p = metres / REGION * float(cells);
    cells *= int(PERIOD / REGION);
    float sum = 0.0, total = 0.0, amplitude = 1.0; int a = 1, b = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += amplitude * rotatedNoise(p, cells, a, b, seed + uint(i)); total += amplitude; amplitude *= 0.46;
        int c = a * 2 - b; b = a + b * 2; a = c;
    }
    return sum / total;
}
// The nearest of many scattered points, `cells` of them across the whole map: offset and distance in metres, and a
// random number for that point.
vec4 scattered(vec2 metres, int cells, uint seed) {
    seed += worldSeed;
    float size = PERIOD / float(cells);
    vec2 p = metres / size; ivec2 i = ivec2(floor(p)); vec4 best = vec4(0.0, 0.0, 1e9, 0.0);
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        ivec2 o = i + ivec2(x, z), c = ivec2(mod(vec2(o), float(cells)));
        vec2 d = (p - vec2(o) - 0.2 - 0.6 * hash2(c, seed)) * size;
        if (dot(d, d) < best.z * best.z) best = vec4(d, length(d), hash1(c, seed + 1u));
    }
    return best;
}
const float VOLCANO_REACH = 4600.0, CRATER = 400.0;
float volcanoSize(float id) { return 0.55 + 0.45 * fract(id * 29.0); }
// The nearest volcano: offset, distance, and a random number that is 0 if there is none. Distances are stretched for
// smaller volcanoes, so that all of them can be treated alike.
vec4 volcano(vec2 metres) {
    vec4 v = scattered(metres, 6, 401u);
    return v.w < 0.72 ? vec4(0.0, 0.0, 1e9, 0.0) : vec4(v.xyz / volcanoSize(v.w), v.w);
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

// ---------------------------------------------------------------------------------------------
// Climate map: heat, moisture, mountains, continents. Everything else follows from it.
// ---------------------------------------------------------------------------------------------
static const char* const CLIMATE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
out vec4 result;
void main() {
    vec2 metres = gl_FragCoord.xy * PERIOD / 2048.0;
    vec2 bent = metres + 1800.0 * (vec2(cloudy(metres, 8, 2, 201u), cloudy(metres, 8, 2, 211u)) - 0.5);
    float land = cloudy(bent, 3, 4, 221u) - 0.455;
    // The equator is at z = 0 and the poles are half a map away, like on a planet.
    float heat = 0.52 + 0.46 * cos(6.2831853 * metres.y / PERIOD) + 0.42 * (cloudy(bent, 6, 3, 231u) - 0.5);
    float wet = smoothstep(0.30, 0.68, cloudy(bent, 4, 3, 241u));
    float peaks = smoothstep(0.50, 0.66, cloudy(bent, 5, 2, 251u)) * smoothstep(0.015, 0.11, land);
    result = vec4(clamp(heat, 0.0, 1.0), wet, peaks, land);
}
)";

// ---------------------------------------------------------------------------------------------
// Special landscapes that replace the ordinary one in places.
// Region map: volcano nearness, limestone towers, canyons, wetland (lakes where it is cold)
// Feature map: lava, autumn woods, salt flats, painted hills
// ---------------------------------------------------------------------------------------------
static const char* const REGION_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
uniform sampler2D climateMap;
out vec4 result;
void main() {
    vec2 metres = gl_FragCoord.xy * PERIOD / 2048.0;
    vec4 climate = textureLod(climateMap, metres / PERIOD, 0.0);
    float heat = climate.r, wet = climate.g, level = 1.0 - smoothstep(0.1, 0.5, climate.b), land = climate.a;
    float fire = clamp(1.0 - volcano(metres).z / VOLCANO_REACH, 0.0, 1.0), calm = 1.0 - smoothstep(0.0, 0.25, fire);
    float towers = smoothstep(0.52, 0.60, cloudy(metres, 5, 3, 261u)) * smoothstep(0.50, 0.60, heat) * smoothstep(0.30, 0.45, wet) * smoothstep(-0.045, -0.03, land);
    float canyons = smoothstep(0.48, 0.54, cloudy(metres, 5, 3, 271u)) * smoothstep(0.42, 0.52, heat) * (1.0 - smoothstep(0.34, 0.50, wet)) * smoothstep(0.03, 0.07, land);
    float water = smoothstep(0.51, 0.58, cloudy(metres, 6, 3, 281u)) * smoothstep(0.38, 0.52, wet) * smoothstep(0.004, 0.02, land) * (1.0 - towers);
    result = vec4(fire, vec3(towers, canyons, water) * level * calm);
}
)";
static const char* const FEATURE_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
uniform sampler2D climateMap;
uniform sampler2D regionMap;
out vec4 result;
void main() {
    vec2 metres = gl_FragCoord.xy * PERIOD / 4096.0;
    vec4 climate = textureLod(climateMap, metres / PERIOD, 0.0), region = textureLod(regionMap, metres / PERIOD, 0.0);
    float heat = climate.r, dry = 1.0 - smoothstep(0.26, 0.46, climate.g);
    float autumn = smoothstep(0.47, 0.55, cloudy(metres, 6, 4, 291u)) * smoothstep(0.30, 0.38, heat) * smoothstep(0.70, 0.60, heat);
    float salt = smoothstep(0.54, 0.58, cloudy(metres, 7, 4, 301u)) * smoothstep(0.56, 0.66, heat) * dry * smoothstep(0.02, 0.05, climate.a) * (1.0 - smoothstep(0.05, 0.2, climate.b)) * (1.0 - smoothstep(0.0, 0.2, region.b)) * (1.0 - smoothstep(0.0, 0.2, region.r));
    float painted = smoothstep(0.47, 0.55, cloudy(metres, 5, 4, 311u)) * smoothstep(0.40, 0.50, heat) * (1.0 - smoothstep(0.36, 0.52, climate.g));
    result = vec4(lavaAt(volcano(metres)), autumn, salt, painted);
}
)";

// ---------------------------------------------------------------------------------------------
// The lie of the land before erosion, in metres above the sea
// ---------------------------------------------------------------------------------------------
static const char* const LAND_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
uniform sampler2D climateMap;
uniform sampler2D regionMap;
uniform sampler2D featureMap;
out vec4 result;
const int BASE_CELLS = 8;   // The largest mountains are REGION / BASE_CELLS, about 4 km, across.
const int BASE_OCTAVES = 4; // Erosion adds everything smaller.
const float PEAK_HEIGHT = 2100.0;

// Ridged multifractal: folded noise gives crests, and each octave only adds detail where the last one was high.
float mountains(vec2 metres) {
    vec2 p = metres / REGION * float(BASE_CELLS);
    float sum = 0.0, amplitude = 1.0, weight = 1.0; int a = 1, b = 0;
    for (int i = 0; i < BASE_OCTAVES; ++i) {
        float centred = 2.0 * rotatedNoise(p, BASE_CELLS * int(PERIOD / REGION), a, b, uint(i) + 11u) - 1.0;
        float ridge = max(1.0 - sqrt(centred * centred + 0.008), 0.0);
        ridge *= ridge;
        sum += amplitude * ridge * weight;
        weight = clamp(ridge * 1.9, 0.0, 1.0);
        amplitude *= 0.46;
        int c = a * 2 - b; b = a + b * 2; a = c;
    }
    return pow(sum / 1.834, 1.1);
}
float ordinary(vec2 metres, vec4 climate) {
    float land = climate.a + 0.085 * (cloudy(metres, 24, 4, 21u) - 0.5); // Bays, headlands and islands.
    if (land < 0.0) return max(-900.0 * -land - 1.0, -260.0);
    float inland = smoothstep(0.0, 0.07, land);
    float hot = smoothstep(0.60, 0.74, climate.r), dry = 1.0 - smoothstep(0.28, 0.48, climate.g), desert = hot * dry;

    // Gentle plains, then rolling hills.
    float rough = cloudy(metres, 12, 2, 31u);
    float height = 0.4 + 170.0 * land + inland * smoothstep(0.35, 0.75, rough) * 190.0 * cloudy(metres, 40, 3, 41u) * (1.0 - 0.75 * desert);
    // Some coasts are cliffs.
    float cliffs = smoothstep(0.52, 0.60, cloudy(metres, 14, 2, 51u));
    height += cliffs * 55.0 * smoothstep(0.004, 0.014, land);
    // Rivers wind through the lowlands at sea level.
    float river = abs(2.0 * cloudy(metres + 260.0 * (vec2(cloudy(metres, 48, 2, 61u), cloudy(metres, 48, 2, 64u)) - 0.5), 9, 2, 67u) - 1.0);
    float lowland = (1.0 - smoothstep(0.02, 0.35, climate.b)) * (1.0 - 0.9 * desert);
    height *= mix(1.0, smoothstep(0.0, 0.20, river) * 0.85 + 0.15, lowland);
    height = mix(height, -7.0, lowland * (1.0 - smoothstep(0.012, 0.030, river)) * (1.0 - smoothstep(60.0, 110.0, height)));
    // Sand dunes.
    float crest = 1.0 - abs(2.0 * cloudy(metres * vec2(1.0, 2.0), 70, 2, 81u) - 1.0);
    height += desert * inland * (1.0 - smoothstep(0.05, 0.4, climate.b)) * 34.0 * crest * crest;
    // Mountain ranges. In deserts they wear into stepped mesas instead.
    float range = PEAK_HEIGHT * mountains(metres) * climate.b;
    float level = range / 95.0, part = fract(level);
    float mesa = 95.0 * (floor(level) + smoothstep(0.62, 0.95, part) * 0.9 + part * 0.1) * 0.75;
    return height + mix(range, mesa, desert);
}
float world(vec2 metres) {
    vec4 climate = textureLod(climateMap, metres / PERIOD, 0.0), region = textureLod(regionMap, metres / PERIOD, 0.0);
    float salt = textureLod(featureMap, metres / PERIOD, 0.0).b;
    vec4 v = volcano(metres);
    climate.b *= 1.0 - smoothstep(0.05, 0.35, region.r); // Volcanoes stand alone.
    float height = ordinary(metres, climate);

    // Cold wetlands are lakes with wooded islands. Warm ones are a maze of channels.
    if (region.a > 0.0) {
        float lakes = clamp((cloudy(metres, 26, 4, 101u) - 0.47) * 260.0, -24.0, 42.0);
        float maze = clamp((abs(2.0 * cloudy(metres, 52, 3, 111u) - 1.0) - 0.16) * 24.0, -4.0, 3.2);
        height = mix(height, mix(lakes, maze, smoothstep(0.46, 0.54, climate.r)), smoothstep(0.1, 0.7, region.a));
    }
    // A high plateau, cut down to sea level in steps by a river and its side valleys.
    if (region.b > 0.0) {
        vec2 bent = metres + 420.0 * (vec2(cloudy(metres, 34, 3, 121u), cloudy(metres, 34, 3, 124u)) - 0.5);
        float gorge = min(abs(2.0 * cloudy(bent, 5, 2, 127u) - 1.0), 0.045 + 1.1 * abs(2.0 * cloudy(bent, 13, 2, 131u) - 1.0));
        float climb = smoothstep(0.018, 0.21, gorge) * 5.0;
        climb = (floor(climb) + smoothstep(0.50, 0.92, fract(climb)) * 0.88 + fract(climb) * 0.12) / 5.0;
        float plateau = 430.0 + 0.5 * height + 50.0 * cloudy(metres, 30, 2, 134u);
        height = mix(height, mix(-9.0, plateau, climb), smoothstep(0.25, 0.60, region.b));
    }
    height = mix(height, 4.0, salt);
    // Limestone towers, on land and out in shallow bays.
    if (region.g > 0.0) {
        height = mix(height, clamp(height, -14.0, 60.0), smoothstep(0.0, 0.5, region.g));
        float foot = min(height, -14.0); // Where there is no tower, the sea floor stays as it is.
        for (int i = 0; i < 2; ++i) {
            vec4 s = scattered(metres, i == 0 ? 224 : 352, 141u + uint(i) * 10u);
            float radius = (i == 0 ? 62.0 : 38.0) * (0.75 + 0.7 * fract(s.w * 13.0));
            float edge = s.z + 46.0 * (cloudy(metres, 300, 2, 151u) - 0.5);
            float rise = smoothstep(radius * 1.25, radius * 0.62, edge) * (1.0 - 0.18 * smoothstep(0.0, radius, edge));
            if (s.w < 0.78) height = max(height, mix(foot, 5.0, smoothstep(radius * 1.9, radius * 1.1, edge) * smoothstep(0.1, 0.6, region.g))); // A ledge at the foot.
            if (s.w < 0.78) height = max(height, foot + (70.0 + 230.0 * fract(s.w * 7.0) * (i == 0 ? 1.0 : 0.6)) * rise * smoothstep(0.1, 0.6, region.g));
        }
    }
    // Icebergs in polar seas.
    if (climate.r < 0.24 && climate.a < -0.02) {
        vec4 s = scattered(metres, 112, 161u);
        float radius = 70.0 + 130.0 * fract(s.w * 11.0), edge = s.z + 90.0 * (cloudy(metres, 190, 3, 164u) - 0.5);
        float tall = (16.0 + 70.0 * fract(s.w * 5.0)) * (0.6 + 0.8 * cloudy(metres, 160, 2, 167u));
        if (s.w < 0.42) height = max(height, mix(-60.0, tall, smoothstep(radius, radius * 0.80, edge) * smoothstep(0.24, 0.18, climate.r)));
    }
    // Coral rings around shallow lagoons in warm seas.
    if (climate.r > 0.56 && climate.a < -0.035) {
        const float SPACING = PERIOD / 20.0;
        float bend = 260.0 * (cloudy(metres, 30, 2, 174u) - 0.5), sand = 24.0 * smoothstep(0.36, 0.62, cloudy(metres, 60, 3, 177u)), reef = -1000.0;
        ivec2 cell = ivec2(floor(metres / SPACING));
        for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) { // Rings may touch, so look at all the near ones.
            ivec2 o = cell + ivec2(x, z), c = ivec2(mod(vec2(o), 20.0));
            float id = hash1(c, 172u + worldSeed), ring = 420.0 + 620.0 * fract(id * 9.0);
            float away = length(metres - (vec2(o) + 0.2 + 0.6 * hash2(c, 171u + worldSeed)) * SPACING) + bend - ring;
            if (id < 0.62) reef = max(reef, -5.5 - 1.5 * smoothstep(-60.0, -300.0, away) - max(away - 60.0, 0.0) * 0.32 + exp(-away * away / 9000.0) * sand);
        }
        reef = mix(-70.0, reef, (1.0 - smoothstep(-0.050, -0.035, climate.a)) * smoothstep(0.56, 0.60, climate.r)); // No sudden edges.
        height = max(height, reef);
    }
    // Volcanoes rise from land or sea alike.
    if (v.w > 0.0 && v.z < VOLCANO_REACH) {
        float d = v.z * (1.0 + 0.22 * (cloudy(metres, 14, 3, 181u) - 0.5) * smoothstep(300.0, 1500.0, v.z));
        float top = (1350.0 + 600.0 * fract(v.w * 17.0)) * volcanoSize(v.w);
        float slope = pow(clamp(1.0 - max(d, CRATER) / VOLCANO_REACH, 0.0, 1.0), 2.5) / pow(1.0 - CRATER / VOLCANO_REACH, 2.5);
        float cone = mix(-280.0, top, slope);
        cone -= 240.0 * smoothstep(CRATER, CRATER * 0.62, d); // The crater, with a flat lake of lava.
        cone -= 9.0 * lavaAt(v) * smoothstep(CRATER, CRATER * 1.3, v.z);
        height = max(height, cone);
    }
    return clamp(height, HEIGHT_LOW + 1.0, HEIGHT_LOW + HEIGHT_SPAN - 60.0);
}
void main() { result = storeHeight(world((gl_FragCoord.xy - 0.5) * STEP)); }

)";

// ---------------------------------------------------------------------------------------------
// Height map: the same land with gullies worn into every slope
// ---------------------------------------------------------------------------------------------
static const char* const EROSION_SHADER = WORLD_GLSL_COMMON R"(
uniform sampler2D heightMap;
out vec4 result;
float land(ivec2 offset) { return readHeight(heightMap, ivec2(gl_FragCoord.xy) + offset); }

// One octave of erosion: stripes that run downhill. Every cell has its own stripes around its own pivot, and
// neighbouring cells are blended. Returns the height in [-1,1] and its gradient per cell.
// After Clay John's "Eroded Terrain Noise" and Rune Skovbo Johansen's erosion filter.
vec3 gullies(vec2 p, int cells, vec2 across, uint seed) {
    const float TAU = 6.2831853;
    ivec2 i = ivec2(floor(p)); vec2 f = fract(p);
    vec3 sum = vec3(0.0); float total = 0.0;
    for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) {
        ivec2 o = ivec2(x, z);
        vec2 d = f - vec2(o) - hash2((i + o) & (cells - 1), seed);
        float w = exp(-2.0 * dot(d, d));
        float phase = dot(d, across) * TAU;
        sum += w * vec3(cos(phase), -sin(phase) * TAU * across);
        total += w;
    }
    return sum / total;
}
void main() {
    vec2 metres = (gl_FragCoord.xy - 0.5) * STEP;
    float height = land(ivec2(0));
    if (height > 1.0) {
        vec2 slope = vec2(land(ivec2(3, 0)) - land(ivec2(-3, 0)), land(ivec2(0, 3)) - land(ivec2(0, -3))) / (6.0 * STEP);
        // Every octave follows the slopes left by the larger ones, so small gullies branch off big ones.
        float above = smoothstep(2.0, 40.0, height);
        int cells = 128;        // 512 m
        float strength = 0.125; // Depth relative to width.
        for (int i = 0; i < 6; ++i) {
            float size = PERIOD / float(cells);
            float steepness = length(slope);
            vec2 downhill = slope / max(steepness, 1e-4);
            float amount = size * strength * smoothstep(0.08, 0.75, steepness) * above;
            vec3 g = gullies(metres / size, cells, vec2(-downhill.y, downhill.x), uint(i) + 71u);
            height += g.x * amount;
            slope += g.yz * amount / size;
            cells *= 2;
            strength *= 0.87;
        }
        // Broken rock on the steepest faces, and slight unevenness elsewhere.
        float steep = smoothstep(0.7, 1.4, length(slope));
        height += steep * 5.0 * (wrapNoise(metres / 32.0, 1024, 5u) - 0.5) + steep * 2.0 * (wrapNoise(metres / 16.0, 2048, 6u) - 0.5);
        height += above * 2.0 * (wrapNoise(metres / 32.0, 1024, 7u) - 0.5);
        height = max(height, 0.5);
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
        sum += float((2 - abs(x)) * (2 - abs(z))) * texelFetch(heightMap, (ivec2(gl_FragCoord.xy) + ivec2(x, z)) & (GRID - 1), 0).r;
    result = vec4(sum / 16.0, 0.0, 0.0, 1.0);
}
)";

// ---------------------------------------------------------------------------------------------
// Surface map: normal.x, normal.z, sunlight, ambient occlusion, all scaled to [0,1]
// ---------------------------------------------------------------------------------------------
static const char* const SURFACE_SHADER = WORLD_GLSL_COMMON R"(
uniform sampler2D heightMap;
uniform vec3 sunDir;
out vec4 result;
const float CELL = PERIOD / 8192.0; // Half as fine as the heights. Close up, the ground shader works out finer slopes itself.
float groundAt(vec2 metres) { return max(readHeight(heightMap, metres), 0.0); }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec2 metres = gl_FragCoord.xy * CELL - 0.5 * STEP;
    float h = groundAt(metres); vec2 e = vec2(CELL * 0.75, 0.0);
    vec3 n = normalize(vec3(groundAt(metres - e) - groundAt(metres + e), 2.0 * e.x, groundAt(metres - e.yx) - groundAt(metres + e.yx)));
    // Walk towards the sun to find mountain shadows.
    vec2 toSun = normalize(sunDir.xz);
    float rise = sunDir.y / length(sunDir.xz);
    float lit = 1.0, t = 6.0;
    for (int i = 0; i < 90 && lit > 0.0; ++i) {
        lit = min(lit, 0.6 + 11.0 * (h + t * rise - groundAt(metres + toSun * t)) / t);
        t += 4.0 + t * 0.045;
    }
    // Measure how much sky the surrounding ground hides.
    float open = 0.0;
    for (int d = 0; d < 12; ++d) {
        float angle = (float(d) + 0.5) * 6.2831853 / 12.0;
        vec2 dir = vec2(cos(angle), sin(angle));
        float horizon = 0.0, r = 6.0;
        for (int s = 0; s < 8; ++s) { horizon = max(horizon, (groundAt(metres + dir * r) - h) / r); r *= 1.9; }
        open += 1.0 - horizon / sqrt(1.0 + horizon * horizon);
    }
    // Random rounding hides the steps of 8-bit storage.
    vec4 noise = (vec4(hash2(p, 1u), hash2(p, 2u)) - 0.5) / 255.0;
    result = vec4(n.xz * 0.5 + 0.5, clamp(lit, 0.0, 1.0), open / 12.0) + noise;
}
)";

// ---------------------------------------------------------------------------------------------
// Plant map, one cell per possible tree: kind / 8, size, grass cover, tree cover
// Kinds: 0 none, 1 conifer, 2 broadleaf, 3 palm, 4 bush, 5 acacia, 6 cactus
// ---------------------------------------------------------------------------------------------
static const char* const PLANT_SHADER = WORLD_GLSL_COMMON WORLD_GLSL_NOISE R"(
uniform sampler2D heightMap;
uniform sampler2D surfaceMap;
uniform sampler2D climateMap;
uniform sampler2D regionMap;
uniform sampler2D featureMap;
out vec4 result;
void main() {
    ivec2 cell = ivec2(gl_FragCoord.xy);
    vec2 metres = plantPosition(cell);
    vec2 uv = mapUV(metres);
    float height = readHeight(heightMap, metres);
    vec4 region = textureLod(regionMap, metres / PERIOD, 0.0), feature = textureLod(featureMap, metres / PERIOD, 0.0);
    vec2 tilt = textureLod(surfaceMap, uv, 0.0).xy * 2.0 - 1.0;
    float flatness = sqrt(max(1.0 - dot(tilt, tilt), 0.0));
    vec4 climate = textureLod(climateMap, metres / PERIOD, 0.0);
    float heat = climate.r - max(height, 0.0) * LAPSE, wet = climate.g;
    float swamp = smoothstep(0.2, 0.6, region.a);
    float dryland = mix(smoothstep(2.5, 5.0, height), smoothstep(0.4, 1.4, height), swamp);
    float gentle = max(smoothstep(0.76, 0.86, flatness), smoothstep(0.2, 0.6, region.g) * smoothstep(0.30, 0.60, flatness));
    float barren = (1.0 - smoothstep(0.20, 0.50, region.r)) * (1.0 - smoothstep(0.1, 0.35, feature.b)) * (1.0 - smoothstep(0.0, 0.1, feature.r));
    float savanna = smoothstep(0.56, 0.64, heat) * smoothstep(0.14, 0.24, wet) * smoothstep(0.62, 0.50, wet);

    float patches = 0.6 * cloudy(metres, 96, 3, 311u) + 0.4 * cloudy(metres, 420, 2, 321u);
    float cover = smoothstep(0.555, 0.615, patches * 0.80 + wet * 0.22 + 0.10 * max(region.g, region.a) - 0.09 * savanna - 0.5 * smoothstep(0.30, 0.18, heat));
    cover *= gentle * dryland * barren * smoothstep(0.15, 0.22, heat);
    float lone = (0.02 + 0.035 * savanna) * gentle * dryland * barren * smoothstep(0.16, 0.24, heat); // Lone trees and bushes.
    bool thorny = savanna > 0.25 + 0.5 * hash1(cell, 361u), arid = wet < 0.30 && heat > 0.56;
    float beach = (1.0 - smoothstep(6.0, 10.0, height)) * dryland * smoothstep(0.58, 0.68, heat) * gentle * barren * (1.0 - swamp) * 0.22;
    vec2 luck = hash2(cell, 331u); float size = hash1(cell, 341u), mixing = heat + 0.14 * (hash1(cell, 351u) - 0.5);

    float kind = 0.0;
    if (luck.x < cover * 0.92) kind = thorny ? 5.0 : mixing < 0.44 ? 1.0 : mixing > 0.80 && luck.y < 0.45 ? 3.0 : 2.0;
    else if (luck.x < cover * 0.92 + beach) kind = 3.0;
    else if (luck.y < lone) kind = thorny && size > 0.3 ? 5.0 : arid && size > 0.35 ? 6.0 : wet > 0.35 && size > 0.5 ? (mixing < 0.44 ? 1.0 : 2.0) : 4.0;
    else if (luck.y < lone + cover * 0.4) kind = 4.0;

    float grass = smoothstep(0.16, 0.36, wet + 0.35 * (patches - 0.5)) * smoothstep(0.74, 0.84, flatness) * mix(smoothstep(3.0, 6.0, height), smoothstep(0.5, 1.5, height), swamp) * smoothstep(0.17, 0.26, heat);
    grass = max(grass, savanna * smoothstep(0.74, 0.84, flatness) * smoothstep(3.0, 6.0, height)) * barren;
    grass = max(grass, smoothstep(0.2, 0.6, region.g) * smoothstep(0.30, 0.60, flatness) * dryland);
    result = vec4(kind / 8.0, size, grass, cover);
}
)";

// ---------------------------------------------------------------------------------------------
// The mini map, which also covers the planet seen from high up
// ---------------------------------------------------------------------------------------------
static const char* const MAP_SHADER = WORLD_GLSL_COMMON R"(
uniform sampler2D heightMap;
uniform sampler2D surfaceMap;
uniform sampler2D climateMap;
uniform sampler2D plantMap;
uniform sampler2D regionMap;
uniform sampler2D featureMap;
out vec4 result;
void main() {
    vec4 surface = vec4(0.0), plants = vec4(0.0); float height = 0.0;
    vec2 corner = floor(gl_FragCoord.xy) * PERIOD / 2048.0;
    for (int i = 0; i < 16; ++i) { // Average the ground inside this pixel.
        vec2 metres = corner + (vec2(i % 4, i / 4) + 0.5) * 8.0, uv = metres / PERIOD;
        surface += textureLod(surfaceMap, uv, 0.0) / 16.0; plants += textureLod(plantMap, uv, 0.0) / 16.0;
        height += readHeight(heightMap, metres) / 16.0;
    }
    vec4 climate = textureLod(climateMap, gl_FragCoord.xy / 2048.0, 0.0), region = textureLod(regionMap, gl_FragCoord.xy / 2048.0, 0.0), feature = textureLod(featureMap, gl_FragCoord.xy / 2048.0, 0.0);
    vec2 tilt = surface.xy * 2.0 - 1.0; float flatness = sqrt(max(1.0 - dot(tilt, tilt), 0.0));
    float heat = climate.r - max(height, 0.0) * LAPSE;
    vec3 sand = mix(vec3(0.80, 0.74, 0.58), vec3(0.85, 0.66, 0.42), smoothstep(0.6, 0.75, climate.r));
    vec3 color = mix(sand, mix(vec3(0.62, 0.60, 0.34), vec3(0.42, 0.56, 0.26), smoothstep(0.3, 0.6, climate.g)), plants.b);
    color = mix(color, vec3(0.50, 0.48, 0.40), (1.0 - smoothstep(0.18, 0.32, heat)) * 0.8);
    color = mix(color, mix(vec3(0.17, 0.33, 0.15), vec3(0.72, 0.36, 0.12), feature.g), plants.a * 0.9);
    vec3 cliff = mix(vec3(0.50, 0.45, 0.41), vec3(0.70, 0.36, 0.22), max(region.b, feature.a));
    color = mix(color, cliff, (1.0 - smoothstep(0.74, 0.90, flatness)) * (1.0 - 0.7 * region.g));
    color = mix(color, vec3(0.93, 0.91, 0.88), feature.b);
    color = mix(color, vec3(0.20, 0.18, 0.18), smoothstep(0.15, 0.45, region.r));
    color = mix(color, vec3(0.95, 0.97, 1.0), smoothstep(0.20, 0.12, heat));
    color *= 0.62 + 0.55 * surface.z * clamp(0.75 - tilt.x * 0.9, 0.0, 1.4);
    color = mix(color, vec3(1.0, 0.42, 0.08), min(feature.r * 1.6, 1.0));
    vec3 sea = mix(vec3(0.25, 0.56, 0.64), vec3(0.07, 0.20, 0.36), smoothstep(0.0, 90.0, -height));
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

// GLSL for the air: how sunlight scatters in it, the sky, and the clouds. After Sebastien Hillaire, "A Scalable and
// Production Ready Sky and Atmosphere Rendering Technique" (2020).
#pragma once

// For every shader that draws something in the scene. Positions are metres relative to the camera.
#define SCENE_GLSL R"(
const float PLANET = 83443.0268;         // PLANET_RADIUS
const float AIR_HEIGHT = 16000.0, AIR_TOP = PLANET + AIR_HEIGHT;
const float AIR_REACH = 110000.0;        // The longest way through the air to the ground.
const float AIR_SLICES = 32.0;
const vec3 RAYLEIGH = vec3(13.6e-6, 31.8e-6, 77.6e-6); // Blue light scatters most.
const float MIE = 16.0e-6, RAYLEIGH_SCALE = 2800.0, MIE_SCALE = 1100.0;
const vec3 OZONE = vec3(2.0e-6, 5.6e-6, 0.3e-6);
const float SUN_POWER = 11.0;
const float CLOUD_LOW = 1500.0, CLOUD_HIGH = 3000.0;
uniform mat4 viewProjection;
uniform vec3 sunDir;
uniform vec3 camUp;        // Away from the planet, at the camera.
uniform float camRadius;   // Distance of the camera from the middle of the planet.
uniform vec3 camPlanet;    // The camera in planet space.
uniform mat3 toPlanet;     // From the axes of the scene to planet space.
uniform vec2 screen;
uniform float time;
uniform sampler2D sunlightMap;
uniform sampler3D airVolume;
uniform sampler3D cloudNoise;

// Depth grows with the logarithm of the distance, so that both a hull plate and a far mountain have enough of it.
vec4 project(vec3 p) { vec4 q = viewProjection * vec4(p, 1.0); q.z = (log2(max(q.w, 0.0) + 1.0) * 0.1 - 1.0) * q.w; return q; }
vec3 upAt(vec3 p) { return normalize(camUp * camRadius + p); }
float radiusAt(vec3 p) { return sqrt(camRadius * camRadius + 2.0 * camRadius * dot(camUp, p) + dot(p, p)); }
// Sunlight that is left after its way through the air, for a distance from the middle of the planet and the sine of the
// sun's height above the horizon.
vec3 sunThroughAir(float r, float mu) {
    float h = clamp((r - PLANET) / AIR_HEIGHT, 0.0, 1.0), low = PLANET / max(r, PLANET + 1.0);
    float horizon = -sqrt(max(1.0 - low * low, 0.0));
    return textureLod(sunlightMap, vec2((mu + 0.56) / 1.56, sqrt(h)), 0.0).rgb * smoothstep(-0.02, 0.015, mu - horizon);
}
// Light on the ground. These are set by lightAt() and used by lightOn().
vec3 sunTint, skyTint;
void lightAt(float r, float mu) {
    sunTint = vec3(2.22, 2.12, 2.04) * sunThroughAir(r, mu);
    float day = smoothstep(-0.14, 0.26, mu), thin = exp(-max(r - PLANET, 0.0) / 9000.0);
    skyTint = (vec3(0.34, 0.46, 0.66) * day + vec3(0.17, 0.085, 0.09) * exp(-mu * mu / 0.012)) * (0.35 + 0.65 * thin) + vec3(0.250, 0.340, 0.540) * (1.0 - day);
}
// Warm sun, blue sky, and a little light bounced off the ground. n is in level axes, and `shade` is how much sky is visible.
vec3 lightOn(vec3 n, vec3 sun, float direct, float shade) {
    float fill = 0.75 + 0.5 * dot(n, normalize(vec3(-sun.x, 0.6, -sun.z))); // Keeps relief visible in shadow.
    return sunTint * direct + skyTint * (0.55 + 0.45 * n.y) * fill * shade + (sunTint * 0.06 + skyTint * 0.10) * (0.8 - 0.5 * n.y) * shade;
}
vec3 tone(vec3 color) { return pow(1.0 - exp(-1.45 * max(color, 0.0)), vec3(1.0 / 1.45)); }
float airEntry(vec3 dir) { // Distance to the top of the air for a camera out in space.
    if (camRadius <= AIR_TOP) return 0.0;
    float b = camRadius * dot(camUp, dir), inside = b * b - (camRadius - AIR_TOP) * (camRadius + AIR_TOP);
    return inside < 0.0 ? 1e9 : max(-b - sqrt(inside), 0.0);
}
)"
// How cloudy it is around a place in planet space.
#define CLOUD_GLSL R"(
float cloudiness(vec3 q) { return smoothstep(0.42, 0.72, textureLod(cloudNoise, q / 61000.0, 0.0).r * 0.62 + textureLod(cloudNoise, q / 23000.0 + 0.37, 0.0).r * 0.38); }
float cloudShape(vec3 q, float lod) { return textureLod(cloudNoise, (q + vec3(time * 9.0, 0.0, time * 5.0)) / 8200.0, lod).r; }
float cloudBase(vec3 q, float part, float lod) { // part is the height inside the layer.
    float cover = cloudiness(q), profile = smoothstep(0.0, 0.12, part) * smoothstep(1.0, 0.25, part);
    return clamp((cloudShape(q, lod) * profile - (1.0 - 0.72 * cover)) / 0.30, 0.0, 1.0);
}
)"
// For fragment shaders: the air between the camera and what is drawn.
#define FINISH_GLSL R"(
// The light that the air adds before a place, and (in a) the share of green light that still gets through.
vec4 airBefore(vec3 p) {
    float dist = length(p), w = sqrt(clamp((dist - airEntry(p / dist)) / AIR_REACH, 0.0, 1.0)), near = clamp(w * AIR_SLICES * 2.0, 0.0, 1.0);
    vec4 air = textureLod(airVolume, vec3(gl_FragCoord.xy / screen, w), 0.0);
    return vec4(air.rgb * near * near, mix(1.0, air.a, near * near));
}
vec3 throughAir(float a) { return pow(vec3(max(a, 1e-4)), vec3(0.62, 1.0, 1.85)); }
vec4 finish(vec3 color, vec3 p) { vec4 air = airBefore(p); return vec4(tone(color * throughAir(air.a) + air.rgb), 1.0); }
// For see-through light. Brighter light covers more of what is behind it.
vec4 finishGlow(vec3 light, vec3 p) { vec3 c = tone(light * throughAir(airBefore(p).a)); return vec4(c, max(c.r, max(c.g, c.b)) * 0.9); }
)"

#define AIR_GLSL R"(
vec3 density(float h) { return vec3(exp(-h / RAYLEIGH_SCALE), exp(-h / MIE_SCALE), max(1.0 - abs(h - 8000.0) / 5000.0, 0.0)); }
vec3 extinction(vec3 d) { return RAYLEIGH * d.x + vec3(MIE * 1.11 * d.y) + OZONE * d.z; }
uniform sampler2D bounceMap;
vec3 bounced(float r, float mu) { return textureLod(bounceMap, vec2(mu * 0.5 + 0.5, clamp((r - PLANET) / AIR_HEIGHT, 0.0, 1.0)), 0.0).rgb; }
float miePhase(float c) { const float g = 0.76; return 0.1194 * (1.0 - g * g) / (2.0 + g * g) * (1.0 + c * c) / pow(1.0 + g * g - 2.0 * g * c, 1.5); }
// Walks from `start` to `end` along a ray from the camera and adds up the light scattered towards it.
vec4 gather(vec3 dir, float start, float end, int steps) {
    float c = dot(dir, sunDir), rayleigh = 0.0597 * (1.0 + c * c), mie = miePhase(c), climb = dot(camUp, dir), before = start;
    vec3 light = vec3(0.0), through = vec3(1.0);
    for (int i = 0; i < steps; ++i) {
        float part = (float(i) + 1.0) / float(steps), next = mix(start, end, part * part), t = 0.5 * (before + next), len = next - before;
        before = next;
        float r = sqrt(camRadius * camRadius + 2.0 * camRadius * climb * t + t * t), mu = dot(camUp * camRadius + dir * t, sunDir) / r;
        vec3 d = density(max(r - PLANET, 0.0)), lost = max(extinction(d), 1e-9), step = exp(-lost * len);
        vec3 scattered = sunThroughAir(r, mu) * (RAYLEIGH * d.x * rayleigh + MIE * d.y * mie) + bounced(r, mu) * (RAYLEIGH * d.x + MIE * d.y);
        light += through * scattered * (1.0 - step) / lost;
        through *= step;
    }
    return vec4(light * SUN_POWER, through.g);
}
)"

static const char* const SUNLIGHT_SHADER = "#version 330\n" SCENE_GLSL AIR_GLSL R"(
out vec4 result;
void main() {
    float v = (gl_FragCoord.y - 0.5) / 63.0, r = PLANET + v * v * AIR_HEIGHT, mu = (gl_FragCoord.x - 0.5) / 511.0 * 1.56 - 0.56;
    float b = r * mu, end = -b + sqrt(max(b * b - (r - AIR_TOP) * (r + AIR_TOP), 0.0)), len = end / 64.0;
    vec3 depth = vec3(0.0);
    for (int i = 0; i < 64; ++i) { float t = (float(i) + 0.5) * len; depth += extinction(density(max(sqrt(r * r + 2.0 * b * t + t * t) - PLANET, 0.0))) * len; }
    result = vec4(exp(-depth), 1.0);
}
)";
// Light that has been scattered more than once, as if it came equally from everywhere.
static const char* const BOUNCE_SHADER = "#version 330\n" SCENE_GLSL AIR_GLSL R"(
out vec4 result;
void main() {
    float muSun = (gl_FragCoord.x - 0.5) / 31.0 * 2.0 - 1.0, r = PLANET + 10.0 + (gl_FragCoord.y - 0.5) / 31.0 * (AIR_HEIGHT - 20.0);
    vec3 sun = vec3(sqrt(max(1.0 - muSun * muSun, 0.0)), muSun, 0.0), light = vec3(0.0), again = vec3(0.0);
    for (int i = 0; i < 64; ++i) {
        float y = 1.0 - (float(i) + 0.5) / 32.0, a = float(i) * 2.39996, s = sqrt(1.0 - y * y); vec3 dir = vec3(s * cos(a), y, s * sin(a));
        float b = r * y, end = -b + sqrt(max(b * b - (r - AIR_TOP) * (r + AIR_TOP), 0.0)), hit = b * b - (r - PLANET) * (r + PLANET);
        bool ground = y < 0.0 && hit > 0.0; if (ground) end = -b - sqrt(hit);
        vec3 through = vec3(1.0); float len = end / 20.0;
        for (int k = 0; k < 20; ++k) {
            float t = (float(k) + 0.5) * len, q = sqrt(r * r + 2.0 * b * t + t * t);
            vec3 d = density(max(q - PLANET, 0.0)), lost = max(extinction(d), 1e-9), step = exp(-lost * len), scatter = RAYLEIGH * d.x + MIE * d.y, part = (1.0 - step) / lost;
            light += through * scatter * sunThroughAir(q, (r * muSun + t * dot(dir, sun)) / q) * 0.0796 * part / 64.0;
            again += through * scatter * part / 64.0;
            through *= step;
        }
        if (ground) { float mu = (r * muSun + end * dot(dir, sun)) / PLANET; light += through * sunThroughAir(PLANET, mu) * max(mu, 0.0) * 0.25 / 3.1416 / 64.0; }
    }
    result = vec4(light / (1.0 - min(again, 0.95)), 1.0);
}
)";

#define RAY_GLSL R"(
uniform vec3 rayX, rayY, rayZ; // Directions to the right, top and middle of the screen.
vec3 rayOf(vec2 pixel) { vec2 s = pixel / screen * 2.0 - 1.0; return normalize(rayZ + rayX * s.x + rayY * s.y); }
float groundAhead(vec3 dir, float radius) { // Distance to a sphere around the planet, or -1.
    float b = camRadius * dot(camUp, dir), hit = b * b - (camRadius - radius) * (camRadius + radius);
    return hit < 0.0 || b > 0.0 ? -1.0 : -b - sqrt(hit);
}
)"

// One slice of the air between the camera and the scene. Everything that is drawn looks up its haze here.
static const char* const AIR_VOLUME_SHADER = "#version 330\n" SCENE_GLSL AIR_GLSL RAY_GLSL R"(
uniform vec2 volumeSize;
uniform float slice;
out vec4 result;
void main() {
    vec3 dir = rayOf(gl_FragCoord.xy / volumeSize * screen);
    float w = (slice + 0.5) / AIR_SLICES, start = airEntry(dir);
    result = start > 1e8 ? vec4(0.0, 0.0, 0.0, 1.0) : gather(dir, start, start + w * w * AIR_REACH, 4 + int(slice * 1.25));
}
)";

static const char* const SKY_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL AIR_GLSL RAY_GLSL R"(
out vec4 finalColor;
uint bits(ivec3 p) { uint h = uint(p.x) * 0x9e3779b1u ^ uint(p.y) * 0x85ebca6bu ^ uint(p.z) * 0x27d4eb2fu; h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
vec3 stars(vec3 dir) {
    vec3 q = dir * 170.0, light = vec3(0.0); ivec3 cell = ivec3(floor(q));
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 c = cell + ivec3(x, y, z); uint h = bits(c);
        if ((h & 63u) != 0u) continue;
        vec3 at = vec3(c) + 0.2 + 0.6 * vec3(float((h >> 6) & 255u), float((h >> 14) & 255u), float((h >> 22) & 255u)) / 255.0;
        float d = length(normalize(at) - dir) * 170.0, size = float((h >> 10) & 255u) / 255.0;
        light += mix(vec3(1.0, 0.80, 0.62), vec3(0.70, 0.82, 1.0), float((h >> 18) & 255u) / 255.0) * exp(-d * d * 260.0) * (0.15 + 1.6 * size * size * size * size);
    }
    float band = dot(dir, normalize(vec3(0.35, 0.55, -0.76))); // A faint milky way.
    float dust = textureLod(cloudNoise, dir * 1.3, 0.0).r * 0.7 + textureLod(cloudNoise, dir * 3.7, 0.0).r * 0.3;
    return light + vec3(0.020, 0.022, 0.032) * exp(-band * band * 22.0) * smoothstep(0.25, 0.9, dust);
}
void main() {
    vec3 dir = rayOf(gl_FragCoord.xy);
    float start = airEntry(dir), end = groundAhead(dir, PLANET); bool ground = end > 0.0;
    vec4 air = vec4(0.0, 0.0, 0.0, 1.0);
    if (start < 1e8) {
        if (!ground) { float b = camRadius * dot(camUp, dir); end = -b + sqrt(max(b * b - (camRadius - AIR_TOP) * (camRadius + AIR_TOP), 0.0)); }
        air = gather(dir, start, end, 28);
    }
    vec3 color = air.rgb, through = throughAir(air.a);
    if (!ground) {
        float toSun = length(dir - sunDir);
        vec3 sun = vec3(26.0, 24.0, 21.0) * smoothstep(0.0115, 0.0095, toSun) + vec3(1.0, 0.85, 0.65) * (0.50 * exp(-toSun * 38.0) + 0.06 * exp(-toSun * 7.0));
        color += through * sun + through * stars(toPlanet * dir) * exp(-14.0 * dot(air.rgb, vec3(0.3, 0.5, 0.2)));
    }
    float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); // Hides the steps between 8-bit colours.
    finalColor = vec4(tone(color) + (grain - 0.5) / 255.0, 1.0);
}
)";

// ---------------------------------------------------------------------------------------------
// Clouds
// ---------------------------------------------------------------------------------------------
// A block of noise that repeats in every direction: billows in r and fine wisps in g.
static const char* const CLOUD_NOISE_SHADER = R"(#version 330
uniform float slice;
uniform float size;
out vec4 result;
uint bits(ivec3 p, uint seed) { uint h = uint(p.x) * 0x9e3779b1u ^ uint(p.y) * 0x85ebca6bu ^ uint(p.z) * 0x27d4eb2fu ^ seed * 0xc2b2ae35u; h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; return h ^ (h >> 16); }
float hash1(ivec3 p, uint seed) { return float(bits(p, seed) & 0xffffffu) / 16777215.0; }
float smoothNoise(vec3 p, int cells, uint seed) {
    p *= float(cells); ivec3 i = ivec3(floor(p)); vec3 f = fract(p), u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0); float v[8];
    for (int k = 0; k < 8; ++k) v[k] = hash1((i + ivec3(k & 1, (k >> 1) & 1, k >> 2)) & (cells - 1), seed);
    return mix(mix(mix(v[0], v[1], u.x), mix(v[2], v[3], u.x), u.y), mix(mix(v[4], v[5], u.x), mix(v[6], v[7], u.x), u.y), u.z);
}
float puffs(vec3 p, int cells, uint seed) { // 1 in the middle of round puffs.
    p *= float(cells); ivec3 i = ivec3(floor(p)); vec3 f = fract(p); float best = 9.0;
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 c = (i + ivec3(x, y, z)) & (cells - 1);
        vec3 d = vec3(x, y, z) + vec3(hash1(c, seed), hash1(c, seed + 1u), hash1(c, seed + 2u)) - f; best = min(best, dot(d, d));
    }
    return 1.0 - clamp(sqrt(best), 0.0, 1.0);
}
void main() {
    vec3 p = vec3(gl_FragCoord.xy, slice + 0.5) / size;
    float cloud = smoothNoise(p, 4, 1u) * 0.53 + smoothNoise(p, 8, 2u) * 0.27 + smoothNoise(p, 16, 3u) * 0.13 + smoothNoise(p, 32, 4u) * 0.07;
    float lumps = puffs(p, 4, 11u) * 0.6 + puffs(p, 8, 21u) * 0.27 + puffs(p, 16, 31u) * 0.13;
    float fine = puffs(p, 8, 41u) * 0.55 + puffs(p, 16, 51u) * 0.30 + puffs(p, 32, 61u) * 0.15;
    result = vec4(clamp((cloud * 0.55 + lumps * 0.62 - 0.24) * 1.75, 0.0, 1.0), clamp(fine * 1.25, 0.0, 1.0), 0.0, 1.0);
}
)";

// Walks through the cloud layer, stopping at whatever the scene has drawn there. Runs at half size.
static const char* const CLOUD_SHADER = "#version 330\n" SCENE_GLSL CLOUD_GLSL FINISH_GLSL RAY_GLSL R"(
uniform sampler2D depthMap;
out vec4 result;
float puffiness(vec3 q, float part, float lod) {
    float d = cloudBase(q, part, lod);
    if (d <= 0.0 || lod > 2.5) return d;
    float wisps = textureLod(cloudNoise, q / 1150.0 + vec3(time * 0.006), lod).g;
    return clamp((d - wisps * 0.55 * (1.0 - d)) / 0.75, 0.0, 1.0);
}
float phase(float c, float g) { return 0.0796 * (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * c, 1.5); }
void shell(vec3 dir, float radius, out float a, out float b) { // Where a ray enters and leaves a sphere.
    float m = camRadius * dot(camUp, dir), hit = m * m - (camRadius - radius) * (camRadius + radius);
    if (hit < 0.0) { a = 1e9; b = -1e9; return; }
    a = -m - sqrt(hit); b = -m + sqrt(hit);
}
void main() {
    vec2 pixel = floor(gl_FragCoord.xy) * 2.0 + 1.0;
    vec3 dir = rayOf(pixel);
    float stored = texelFetch(depthMap, min(ivec2(pixel), ivec2(screen) - 1), 0).r;
    float depth = stored >= 1.0 ? 1e9 : (exp2(20.0 * stored) - 1.0) / dot(dir, normalize(rayZ));
    float a0, a1, b0, b1; shell(dir, PLANET + CLOUD_HIGH, a0, a1); shell(dir, PLANET + CLOUD_LOW, b0, b1);
    result = vec4(0.0);
    if (a1 < 0.0) return;
    float start, end, ground = groundAhead(dir, PLANET);
    if (camRadius < PLANET + CLOUD_LOW) { start = b1; end = a1; if (ground > 0.0) return; }
    else { start = max(a0, 0.0); end = b0 > 0.0 && b1 > b0 ? b0 : a1; }
    end = min(end, min(depth, start + 45000.0));
    if (end <= start || start > 260000.0) return;

    int steps = int(mix(28.0, 64.0, smoothstep(1000.0, 16000.0, end - start)));
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3; // An ordered pattern that the 4x4 blur later removes exactly.
    const float ORDER[16] = float[](0., 8., 2., 10., 12., 4., 14., 6., 3., 11., 1., 9., 15., 7., 13., 5.);
    float shift = (ORDER[cell.y * 4 + cell.x] + 0.5) / 16.0, len = (end - start) / float(steps);
    float through = 1.0, middle = 0.0, weight = 0.0; vec3 light = vec3(0.0);
    float c = dot(dir, sunDir), glow = 0.65 * phase(c, 0.72) + 0.35 * phase(c, -0.18) + 0.045;
    vec3 sunPlanet = toPlanet * sunDir, dirPlanet = toPlanet * dir;
    for (int i = 0; i < steps && through > 0.02; ++i) {
        float t = start + (float(i) + shift) * len; vec3 q = camPlanet + dirPlanet * t;
        float r = sqrt(camRadius * camRadius + 2.0 * camRadius * dot(camUp, dir) * t + t * t), part = (r - PLANET - CLOUD_LOW) / (CLOUD_HIGH - CLOUD_LOW);
        float lod = clamp(log2(max(t * 0.0016, len * 0.25) / 64.0), 0.0, 4.0), d = puffiness(q, part, lod);
        d *= smoothstep(0.0, 250.0, t); // No hard cut while flying through.
        if (d <= 0.001) continue;
        float shade = 0.0, reach = 60.0; // How much cloud lies towards the sun.
        for (int k = 0; k < 4; ++k) { vec3 s = q + sunPlanet * reach; shade += cloudBase(s, (length(s) - PLANET - CLOUD_LOW) / (CLOUD_HIGH - CLOUD_LOW), lod + 0.5) * reach; reach *= 1.9; }
        lightAt(r, dot(q, sunPlanet) / r);
        float dark = shade * 0.011, sunny = max(exp(-dark), 0.45 * exp(-dark * 0.28)) * (1.0 - 0.45 * exp(-d * 5.0) * (0.5 - 0.5 * c));
        vec3 bright = sunTint * sunny * glow * 5.2 + skyTint * (0.62 + 0.60 * part);
        float step = exp(-d * 0.016 * len);
        light += through * (1.0 - step) * bright; middle += through * (1.0 - step) * t; weight += through * (1.0 - step);
        through *= step;
    }
    float cover = weight; if (cover < 0.003) return;
    vec3 at = dir * (middle / weight);
    float dist = length(at), w = sqrt(clamp((dist - airEntry(dir)) / AIR_REACH, 0.0, 1.0)), near = clamp(w * AIR_SLICES * 2.0, 0.0, 1.0);
    vec4 air = textureLod(airVolume, vec3(pixel / screen, w), 0.0); air = vec4(air.rgb * near * near, mix(1.0, air.a, near * near));
    result = vec4(tone(light / cover * throughAir(air.a) + air.rgb) * cover, cover);
}
)";

// Puts the clouds over the scene. Half-size cloud pixels that belong to something nearer or further are left out.
static const char* const COMPOSITE_SHADER = "#version 330\n" SCENE_GLSL R"(
uniform sampler2D sceneMap;
uniform sampler2D depthMap;
uniform sampler2D cloudMap;
out vec4 finalColor;
float distanceAt(ivec2 p) { return exp2(20.0 * texelFetch(depthMap, clamp(p, ivec2(0), ivec2(screen) - 1), 0).r); }
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy), corner = ivec2(floor((gl_FragCoord.xy - 1.0) * 0.5)) - 1, last = textureSize(cloudMap, 0) - 1;
    float here = distanceAt(pixel), total = 1e-5; vec4 cloud = vec4(0.0);
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        ivec2 p = corner + ivec2(x, y);
        float there = distanceAt(p * 2 + 1), w = 1.0 / (0.02 + abs(here - there) / min(here, there));
        cloud += texelFetch(cloudMap, clamp(p, ivec2(0), last), 0) * w; total += w;
    }
    cloud /= total;
    finalColor = vec4(texelFetch(sceneMap, pixel, 0).rgb * (1.0 - cloud.a) + cloud.rgb, 1.0);
}
)";
static const char* const PRESENT_SHADER = R"(#version 330
uniform sampler2D sceneMap;
uniform vec2 screen;
uniform float flash; // Reddens the edges after an impact.
out vec4 finalColor;
void main() {
    vec2 s = gl_FragCoord.xy / screen * 2.0 - 1.0;
    finalColor = vec4(mix(texelFetch(sceneMap, ivec2(gl_FragCoord.xy), 0).rgb, vec3(0.75, 0.06, 0.03), flash * smoothstep(0.5, 1.7, dot(s, s)) * 0.8), 1.0);
}
)";

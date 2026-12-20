// GLSL for the air: how sunlight scatters in it, the sky, and the clouds. After Sebastien Hillaire, "A Scalable and
// Production Ready Sky and Atmosphere Rendering Technique" (2020).
#pragma once

// For every shader that draws something in the scene. Positions are metres relative to the camera.
#define SCENE_GLSL R"(
const float PLANET = 166886.0536;        // PLANET_RADIUS
const float AIR_HEIGHT = 16000.0, AIR_TOP = PLANET + AIR_HEIGHT;
const float AIR_REACH = 155000.0;        // The longest way through the air to the ground.
const float AIR_SLICES = 32.0;
const vec3 RAYLEIGH = vec3(13.6e-6, 31.8e-6, 77.6e-6); // Blue light scatters most.
const float MIE = 16.0e-6, RAYLEIGH_SCALE = 2800.0, MIE_SCALE = 1100.0;
const vec3 OZONE = vec3(2.0e-6, 5.6e-6, 0.3e-6);
const float SUN_POWER = 11.0;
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
uniform samplerCube weatherMap;
uniform vec2 cloudTurn;    // Cosine and sine of the angle that the wind has turned the clouds by.
uniform float cloudTime;   // Seconds. Unlike `time` it never starts again.
uniform float lightning;   // How bright the sky flashes.
uniform vec3 seaTint;      // The colour of deep water seen from above.
uniform vec3 lampAt, lampDir; // The ship's searchlight, relative to the camera.
uniform float lampPower;
const vec3 WATER_DIM = vec3(0.0130, 0.0036, 0.0028); // Share of the daylight lost per metre of depth.

// Places turned with the wind, for looking up clouds.
vec3 drifted(vec3 p) { return vec3(cloudTurn.x * p.x - cloudTurn.y * p.z, p.y, cloudTurn.x * p.z + cloudTurn.y * p.x); }
vec4 weatherAt(vec3 q) { return textureLod(weatherMap, q, 0.0); } // Cover, tallness, storm, height of the base.
float rainOf(vec4 w) { return smoothstep(0.36, 0.66, w.b); }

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
float outInSpace() { return smoothstep(13000.0, 62000.0, camRadius - PLANET); } // 0 in the air, 1 in orbit.
// Light on the ground. These are set by lightAt() and used by lightOn().
vec3 sunTint, skyTint;
void lightAt(float r, float mu) {
    sunTint = vec3(2.22, 2.12, 2.04) * sunThroughAir(r, mu);
    float day = smoothstep(-0.14, 0.26, mu), thin = exp(-max(r - PLANET, 0.0) / 9000.0);
    float night = 1.0 - 0.94 * outInSpace() * smoothstep(20000.0, 14000.0, r - PLANET); // From space the night side is as dark as it should be.
    skyTint = (vec3(0.34, 0.46, 0.66) * day + vec3(0.17, 0.085, 0.09) * exp(-mu * mu / 0.012)) * (0.35 + 0.65 * thin) + vec3(0.250, 0.340, 0.540) * (1.0 - day) * night;
    if (r < PLANET) { // Under water it gets blue, soft and dark.
        vec3 left = exp(-(PLANET - r) * WATER_DIM);
        skyTint = (skyTint * 0.80 + sunTint * 0.18) * left + vec3(0.016, 0.034, 0.050); sunTint *= left * 0.85;
    }
}
// The searchlight on a surface. `toLamp` and `n` may be in any axes, as long as they are the same.
vec3 lampOn(vec3 p, vec3 n, vec3 toLamp) {
    if (lampPower <= 0.0) return vec3(0.0);
    float far = length(toLamp), cone = smoothstep(0.72, 0.97, dot(normalize(p - lampAt), lampDir));
    return vec3(1.0, 0.93, 0.80) * lampPower * cone * (0.25 + 0.75 * max(dot(n, toLamp / far), 0.0)) * exp(-far * vec3(0.009, 0.004, 0.0035)) / (1.0 + far * far / 40000.0);
}
// Storm clouds take away most of the light below them. Call after lightAt().
void underClouds(vec3 p) {
    vec3 q = camPlanet + toPlanet * p; float h = length(q) - PLANET;
    float storm = smoothstep(0.10, 0.50, weatherAt(drifted(q)).b) * smoothstep(9500.0, 4300.0, h);
    sunTint *= 1.0 - 0.93 * storm;
    skyTint = skyTint * mix(vec3(1.0), vec3(0.42, 0.47, 0.47), storm) + vec3(0.55, 0.62, 0.90) * lightning * (0.25 + 0.75 * storm);
}
// Warm sun, blue sky, and a little light bounced off the ground. n is in level axes, and `shade` is how much sky is visible.
vec3 lightOn(vec3 n, vec3 sun, float direct, float shade) {
    float fill = 0.75 + 0.5 * dot(n, normalize(vec3(-sun.x, 0.6, -sun.z))); // Keeps relief visible in shadow.
    return sunTint * direct + skyTint * (0.55 + 0.45 * n.y) * fill * shade + (sunTint * 0.06 + skyTint * 0.10) * (0.8 - 0.5 * n.y) * shade;
}
vec3 tone(vec3 color) {
    float space = outInSpace();
    if (space > 0.0) { // Without haze around the eye, colours are deeper and shadows darker.
        float grey = dot(color, vec3(0.25, 0.60, 0.15));
        color = max(mix(vec3(grey), color, 1.0 + 0.42 * space), 0.0) * pow(max(grey, 1e-4) / 0.55, 0.42 * space);
    }
    return pow(1.0 - exp(-1.45 * max(color, 0.0)), vec3(1.0 / 1.45));
}
float airEntry(vec3 dir) { // Distance to the top of the air for a camera out in space.
    if (camRadius <= AIR_TOP) return 0.0;
    float b = camRadius * dot(camUp, dir), inside = b * b - (camRadius - AIR_TOP) * (camRadius + AIR_TOP);
    return inside < 0.0 ? 1e9 : max(-b - sqrt(inside), 0.0);
}
)"
// How cloudy it is around a place in planet space.
#define CLOUD_GLSL R"(
// Where the clouds over a place begin and end, in metres above the sea. Even the lowest are above the mountains. w is from weatherAt().
const float STORM_TOP = 12500.0;
float fairTop(vec4 w, float base) { return base + 380.0 + 4700.0 * w.g * w.g; }
void cloudLimits(vec4 w, out float base, out float top) {
    base = mix(4000.0 + 1300.0 * w.a, 3800.0, smoothstep(0.10, 0.40, w.b));
    top = w.b > 0.02 ? STORM_TOP : fairTop(w, base);
}
// q is from drifted(), and h is its height above the sea.
float cloudDensity(vec3 q, float h, vec4 w, float lod) {
    float base, top; cloudLimits(w, base, top);
    if (h <= base || h >= top) return 0.0;
    float fair = fairTop(w, base), part = (h - base) / (fair - base), d = 0.0;
    vec3 s = q * (1.0 - cloudTime * 3.5 / PLANET); // The billows keep rising.
    float shape = textureLod(cloudNoise, s / 8200.0, lod).r, heaps = shape;
    if (top - base > 1800.0) heaps = textureLod(cloudNoise, s / 3100.0 + 0.4, lod + 1.0).r;
    if (part < 1.0) // Fair clouds get narrower towards the top.
        d = (mix(shape, heaps, 0.42) * smoothstep(0.0, min(340.0, 0.45 * (fair - base)), h - base - min(260.0, 0.25 * (fair - base)) * (1.0 - heaps)) * smoothstep(1.0, 0.30, part) - (1.0 - 0.74 * w.r + 0.20 * part)) / 0.28;
    if (w.b > 0.02) { // A storm is a tower that spreads out into an anvil where it can rise no further.
        part = (h - base) / (STORM_TOP - base);
        float b = w.b + (shape - 0.5) * 0.40 + (heaps - 0.5) * 0.42; // Great bulges on its sides.
        float tower = b - mix(0.26, 0.56, smoothstep(0.0, 0.35, part)) - 0.45 * smoothstep(0.80, 1.0, part);
        float anvil = w.b + (shape - 0.5) * 0.34 + (heaps - 0.5) * 0.10 - mix(0.75, 0.14, smoothstep(0.45, 0.78, part)) - 0.75 * smoothstep(0.78, 0.97, part);
        // Pouches hang from the bottom.
        d = max(d, max(tower / 0.16, anvil / 0.22) * smoothstep(0.0, 300.0, h - base - 420.0 * heaps));
    }
    return clamp(d, 0.0, 1.0);
}
// How much sunlight gets through the clouds to a place. `climb` is the sine of the sun's height.
float cloudShade(vec3 planetUp, float h, float climb) {
    if (climb < 0.02) return 1.0;
    float high = max(4600.0, h); // The storms themselves are dealt with in underClouds().
    vec3 q = drifted(planetUp * (PLANET + h) + toPlanet * sunDir * (high - h) / max(climb, 0.15)); vec4 w = weatherAt(q);
    float base, top; cloudLimits(w, base, top);
    return 1.0 - 0.74 * cloudDensity(q, max(base + 260.0, high), w, 1.5) * smoothstep(top, base, h);
}
)"
// The shadows of the buildings in the nearest city.
#define CITY_GLSL_SHADOW R"(
uniform sampler2DShadow cityShadowMap;
uniform mat4 cityShadow;     // From metres relative to the camera to the shadow map.
uniform float cityShadowOn;
float shadowOfCity(vec3 p) {
    if (cityShadowOn <= 0.0) return 1.0;
    vec3 s = (cityShadow * vec4(p, 1.0)).xyz; if (any(greaterThan(abs(s.xy), vec2(0.998)))) return 1.0;
    s = s * 0.5 + 0.5; float light = 0.0; const float E = 1.0 / 4096.0;
    for (int i = 0; i < 4; ++i) light += textureLod(cityShadowMap, vec3(s.xy + E * (vec2(i & 1, i >> 1) - 0.5), s.z), 0.0);
    return light / 4.0;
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
vec4 finishAir(vec3 color, vec3 p) { vec4 air = airBefore(p); return vec4(tone(color * throughAir(air.a) + air.rgb), 1.0); }

// The sea between the camera and what is drawn. Looking into it from above is murkier than flying in it, or the sea would
// look like glass.
const vec3 LOSS_ABOVE = vec3(0.150, 0.050, 0.042), LOSS_UNDER = vec3(0.0130, 0.0046, 0.0034);
vec3 seaColor = vec3(-1.0); // A shader may set it to something murkier.
vec3 lightOnSea(vec3 p) {
    vec3 sun = sunTint, sky = skyTint; lightAt(PLANET, dot(upAt(p), sunDir)); underClouds(p);
    vec3 light = skyTint * 0.75 + sunTint * 0.36; sunTint = sun; skyTint = sky; return light;
}
vec3 sunInWater() { return normalize(camUp * sqrt(max(1.0 - (1.0 - pow(dot(camUp, sunDir), 2.0)) / 1.77, 0.0)) + (sunDir - camUp * dot(camUp, sunDir)) / 1.33); }
vec3 underGlow(vec3 dir) { // What an endless sea looks like from inside.
    float depth = max(PLANET - camRadius, 0.0), up = dot(camUp, dir);
    vec3 light = lightOnSea(vec3(0.0)) * exp(-max(depth - up * 130.0, 0.0) * WATER_DIM);
    float halo = pow(max(dot(dir, sunInWater()), 0.0), 10.0);
    return seaTint * vec3(0.55, 1.30, 2.10) * light * (0.62 + 0.55 * up * abs(up) + 1.1 * halo) + vec3(0.0016, 0.0062, 0.0120);
}
vec3 throughSea(vec3 color, vec3 p) {
    float here = camRadius - PLANET, there = radiusAt(p) - PLANET, len = length(p);
    if (here >= 0.0 && there >= 0.0) return color;
    if (here < 0.0) {
        vec3 left = exp(-LOSS_UNDER * (there < 0.0 ? len : len * here / (here - there)));
        return color * left + underGlow(p / len) * (1.0 - left);
    }
    vec3 left = exp(-LOSS_ABOVE * len * there / (there - here));
    return color * left + (seaColor.r < 0.0 ? seaTint : seaColor) * 1.6 * lightOnSea(p) * (1.0 - left);
}
vec4 finish(vec3 color, vec3 p) {
    color = throughSea(color, p);
    return camRadius < PLANET ? vec4(tone(color), 1.0) : finishAir(color, p);
}
// For see-through light. Brighter light covers more of what is behind it.
vec4 finishGlow(vec3 light, vec3 p) {
    if (camRadius < PLANET) light *= exp(-LOSS_UNDER * length(p)); else light *= throughAir(airBefore(p).a);
    vec3 c = tone(light); return vec4(c, max(c.r, max(c.g, c.b)) * 0.9);
}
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
// Stars of one size, about one in each `rare` cells. More of them show where `crowd` is high.
vec3 starField(vec3 dir, float cells, uint rare, float sharp, float crowd) {
    vec3 q = dir * cells, light = vec3(0.0); ivec3 cell = ivec3(floor(q));
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 c = cell + ivec3(x, y, z); uint h = bits(c);
        if (h % rare != 0u) continue;
        uint k = bits(c + 71); vec3 r = vec3(float(k & 255u), float((k >> 8) & 255u), float((k >> 16) & 255u)) / 255.0;
        vec3 at = vec3(c) + 0.2 + 0.6 * r; if (float((k >> 24) & 255u) / 255.0 > crowd) continue;
        float d = length(normalize(at) - dir) * cells, size = fract(r.x * 7.0 + r.y * 13.0), warm = fract(r.z * 11.0 + r.x * 5.0);
        vec3 tint = warm < 0.25 ? vec3(1.0, 0.66, 0.42) : warm < 0.6 ? vec3(1.0, 0.92, 0.80) : vec3(0.66, 0.80, 1.0);
        light += tint * exp(-d * d * sharp) * (0.16 + 4.2 * pow(size, 6.0));
    }
    return light;
}
// The milky way, with its bright middle and dark lanes of dust, and a few glowing nebulae.
vec3 stars(vec3 dir) {
    const vec3 POLE = normalize(vec3(0.35, 0.55, -0.76)), CORE = normalize(cross(vec3(0.35, 0.55, -0.76), vec3(0.8, -0.1, 0.5)));
    float high = dot(dir, POLE), core = smoothstep(0.35, 1.0, dot(dir, CORE));
    vec3 bend = vec3(textureLod(cloudNoise, dir * 0.9, 0.0).r, textureLod(cloudNoise, dir * 0.9 + 0.5, 0.0).r, 0.5) - 0.5;
    float soft = textureLod(cloudNoise, dir * 0.8 + bend * 0.2, 0.0).r, fine = textureLod(cloudNoise, dir * 2.6 + bend * 0.5, 0.0).r, wisps = textureLod(cloudNoise, dir * 7.0 + bend, 0.0).r;
    float band = exp(-pow((high + bend.x * 0.10) / mix(0.13, 0.22, core), 2.0)) * (0.35 + 0.9 * soft);
    float lane = exp(-pow((high + bend.y * 0.16 + 0.01) / mix(0.030, 0.060, core), 2.0)) * smoothstep(0.30, 0.62, fine * 0.7 + wisps * 0.3);
    vec3 glow = mix(vec3(0.066, 0.078, 0.112), vec3(0.190, 0.155, 0.125), core) * band * (0.55 + 0.9 * fine) * (1.0 - 0.88 * lane);
    float cloudA = smoothstep(0.985, 0.999, dot(dir, normalize(vec3(-0.62, 0.30, -0.72))) + 0.012 * fine), cloudB = smoothstep(0.975, 0.999, dot(dir, normalize(vec3(0.30, -0.45, -0.84))) + 0.02 * soft);
    glow += (vec3(0.16, 0.035, 0.055) * cloudA * wisps + vec3(0.03, 0.075, 0.12) * cloudB * fine) * (1.0 - 0.5 * lane);
    return glow + starField(dir, 170.0, 47u, 210.0, 1.0) + 0.65 * starField(dir, 420.0, 17u, 170.0, 0.10 + 0.90 * band * (1.0 - 0.8 * lane));
}
// The moon: a ball with grey seas and craters, lit by the same sun.
const vec3 MOON = normalize(vec3(-0.35, 0.42, 0.84));
const float MOON_SIZE = 0.052; // Half of its width, in radians.
float crater(vec3 n, float cells) { // Height of bowls with raised edges.
    vec3 q = n * cells; ivec3 cell = ivec3(floor(q)); float height = 0.0;
    for (int z = -1; z <= 1; ++z) for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec3 c = cell + ivec3(x, y, z); uint h = bits(c + int(cells) * 131); if ((h & 3u) == 0u) continue;
        vec3 at = vec3(c) + 0.2 + 0.6 * vec3(float((h >> 6) & 255u), float((h >> 14) & 255u), float((h >> 22) & 255u)) / 255.0;
        float size = 0.16 + 0.42 * pow(float((h >> 10) & 255u) / 255.0, 2.0), d = length(q - at) / size;
        if (d < 1.6) height += size / cells * (d < 1.0 ? 0.75 * d * d - 0.5 : 0.25 * pow((1.6 - d) / 0.6, 2.0));
    }
    return height;
}
float moonHeight(vec3 n) { return crater(n, 3.0) * 0.8 + crater(n, 8.0) + crater(n, 21.0) + 0.012 * textureLod(cloudNoise, n * 1.7, 0.0).r; }
vec4 moon(vec3 dir) { // In planet axes. a is how much of the pixel it covers.
    vec3 off = dir - MOON * dot(dir, MOON); float r = length(off) / MOON_SIZE;
    if (r > 1.02 || dot(dir, MOON) < 0.0) return vec4(0.0);
    vec3 n = normalize(off / MOON_SIZE - MOON * sqrt(max(1.0 - r * r, 0.0))), sun = toPlanet * sunDir;
    vec3 x = normalize(cross(n, vec3(0.1, 0.9, 0.2))), y = cross(n, x); const float E = 0.006; float h = moonHeight(n);
    vec3 bumped = normalize(n - 1.5 * (x * (moonHeight(n + x * E) - h) + y * (moonHeight(n + y * E) - h)) / E);
    float seas = smoothstep(0.46, 0.66, textureLod(cloudNoise, n * 0.33 + 0.2, 0.0).r), lit = max(dot(bumped, sun), 0.0) * smoothstep(-0.05, 0.10, dot(n, sun));
    vec3 color = mix(vec3(0.92, 0.89, 0.84), vec3(0.40, 0.40, 0.43), seas) * (0.80 + 0.35 * textureLod(cloudNoise, n * 2.9, 0.0).r);
    return vec4(color * (1.25 * lit + vec3(0.006, 0.009, 0.014)), smoothstep(1.005, 0.985, r));
}
// A thin shell of air that glows by itself at night, seen edge on.
vec3 airglow(vec3 dir) {
    float b = dot(camUp, dir), low = camRadius * sqrt(max(1.0 - b * b, 0.0)) - PLANET;
    if (b > 0.0 || camRadius < PLANET + 19000.0) return vec3(0.0);
    float night = smoothstep(0.12, -0.12, dot(normalize(camUp * camRadius - dir * camRadius * b), sunDir));
    return (vec3(0.028, 0.062, 0.030) * exp(-pow((low - 17200.0) / 520.0, 2.0)) + vec3(0.024, 0.011, 0.009) * exp(-pow((low - 19300.0) / 1300.0, 2.0))) * (0.04 + 0.96 * night);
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
        vec3 far = toPlanet * dir; vec4 disc = moon(far); float dark = exp(-14.0 * dot(air.rgb, vec3(0.3, 0.5, 0.2))) * (1.0 - disc.a);
        if (dark > 0.003) sun += stars(far) * dark;
        color += through * (sun + disc.rgb * disc.a) + airglow(dir);
        color += vec3(0.013, 0.021, 0.040) * (0.6 + 0.8 * exp(-4.0 * max(dot(camUp, dir), 0.0))) * smoothstep(0.02, -0.18, dot(camUp, sunDir)) * (1.0 - outInSpace()); // Moonlit air.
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
// A map of the weather on one face of a cube: how cloudy, how tall, how stormy, and how high the clouds begin. The map
// turns with the wind.
static const char* const WEATHER_SHADER = R"(#version 330
const float PLANET = 166886.0536;
uniform int cubeFace;
uniform float cubeSize, cloudTime;
uniform sampler3D cloudNoise;
uniform vec4 storms[48];     // Direction of the middle, and radius in metres.
uniform vec4 strengths[12];
uniform vec4 cyclones[10];   // Great whirls of cloud. The radius is negative if they turn the other way.
out vec4 result;
float field(vec3 p, float size, float shift) { return textureLod(cloudNoise, p / size + shift, 0.0).r; }
void main() {
    vec2 s = gl_FragCoord.xy / cubeSize * 2.0 - 1.0;
    vec3 dir = normalize(cubeFace == 0 ? vec3(1.0, -s.y, -s.x) : cubeFace == 1 ? vec3(-1.0, -s.y, s.x) : cubeFace == 2 ? vec3(s.x, 1.0, s.y) :
                         cubeFace == 3 ? vec3(s.x, -1.0, -s.y) : cubeFace == 4 ? vec3(s.x, -s.y, 1.0) : vec3(-s.x, -s.y, -1.0));
    vec3 p = dir * (PLANET + cloudTime * 5.0), still = p; // Moving outwards through the noise changes the weather without pushing it along.
    float whirl = 0.0, eye = 0.0;
    for (int i = 0; i < 10; ++i) { // The weather is wound up around the middle of every cyclone, in arms that get lost further out.
        vec3 middle = cyclones[i].xyz, off = dir - middle; float reach = abs(cyclones[i].w), way = sign(cyclones[i].w), d = length(off) * PLANET / reach;
        if (d > 1.5) continue;
        float near = 1.0 - d / 1.5, turn = way * (3.4 * near * near - cloudTime * 0.0012); vec3 side = cross(middle, off);
        p = mix(p, normalize(middle * dot(dir, middle) + (off - middle * dot(off, middle)) * cos(turn) + side * sin(turn)) * length(p), smoothstep(1.5, 1.0, d));
        vec3 x = normalize(cross(middle, vec3(0.31, 0.2, 0.93))), y = cross(middle, x);
        float arms = 0.5 + 0.5 * cos(2.0 * atan(dot(off, y), dot(off, x)) + way * 7.5 * log(d + 0.10) - way * cloudTime * 0.004 + 3.0 * (field(still, 52000.0, 0.1) - 0.5));
        float ragged = field(still, 21000.0, 0.6) * 0.6 + field(still, 9000.0, 0.3) * 0.4;
        whirl = max(whirl, smoothstep(1.25, 0.30, d + (ragged - 0.5) * 0.5) * mix(smoothstep(0.30, 0.95, arms + (ragged - 0.5) * 0.9), 1.0, smoothstep(0.34, 0.12, d)));
        eye = max(eye, smoothstep(0.085, 0.045, d));
    }
    // Wind draws the rest out into long bands and fronts.
    p += 34000.0 * (vec3(field(p, 170000.0, 0.15), field(p, 170000.0, 0.45), field(p, 170000.0, 0.8)) - 0.5); vec3 drawn = p * vec3(1.0, 1.9, 1.0);
    float region = field(p, 330000.0, 0.7), local = field(p, 16000.0, 0.2);
    float cover = smoothstep(0.45, 0.80, field(drawn, 95000.0, 0.0) * 0.58 + field(drawn, 31000.0, 0.37) * 0.30 + field(p, 11000.0, 0.9) * 0.12 + (region - 0.5) * 0.50);
    cover = max(cover, whirl) * (1.0 - eye);
    float tall = clamp(smoothstep(0.42, 0.85, local) * 0.85 + smoothstep(0.50, 0.80, region) * 0.35 + whirl * 0.20, 0.0, 1.0) * sqrt(cover);
    float storm = 0.0, ragged = (field(still, 34000.0, 0.5) - 0.5) * 0.55 + (field(still, 16000.0, 0.2) - 0.5) * 0.18;
    for (int i = 0; i < 48; ++i) storm = max(storm, strengths[i / 4][i % 4] * smoothstep(1.0, 0.25, length(dir - storms[i].xyz) * PLANET / storms[i].w + ragged));
    result = vec4(max(cover, smoothstep(0.02, 0.30, storm) * 0.85), tall, storm, field(still, 60000.0, 0.15));
}
)";
static const char* const CLOUD_SHADER = "#version 330\n" SCENE_GLSL CLOUD_GLSL FINISH_GLSL RAY_GLSL R"(
const float CLOUD_LOW = 3800.0, CLOUD_HIGH = 12500.0, VEIL = 14000.0;
uniform sampler2D depthMap;
uniform vec4 flashes[6];  // Lightning inside the clouds: middle relative to the camera, and brightness.
uniform vec2 traced;      // Which pixel of each block of four is traced in this frame.
uniform int frameNumber;  // Moves the samples along the rays from frame to frame.
layout(location = 0) out vec4 result;
layout(location = 1) out vec4 distanceOut;
float phase(float c, float g) { return 0.0796 * (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * c, 1.5); }
void shell(vec3 dir, float radius, out float a, out float b) { // Where a ray enters and leaves a sphere.
    float m = camRadius * dot(camUp, dir), hit = m * m - (camRadius - radius) * (camRadius + radius);
    if (hit < 0.0) { a = 1e9; b = -1e9; return; }
    a = -m - sqrt(hit); b = -m + sqrt(hit);
}
vec4 airAt(vec2 pixel, vec3 dir, float dist) {
    float w = sqrt(clamp((dist - airEntry(dir)) / AIR_REACH, 0.0, 1.0)), near = clamp(w * AIR_SLICES * 2.0, 0.0, 1.0);
    vec4 air = textureLod(airVolume, vec3(pixel / screen, w), 0.0);
    return vec4(air.rgb * near * near, mix(1.0, air.a, near * near));
}
vec4 layer(vec2 pixel, vec3 dir, vec3 light, float cover, float dist) { // Light is already multiplied by cover.
    if (cover < 0.003) return vec4(0.0);
    vec4 air = airAt(pixel, dir, dist);
    return vec4(tone(light / cover * throughAir(air.a) + air.rgb) * cover, cover);
}
vec4 over(vec4 front, vec4 back) { return front + back * (1.0 - front.a); }
vec3 fromFlashes(vec3 p) {
    vec3 light = vec3(0.0);
    for (int i = 0; i < 6; ++i) if (flashes[i].w > 0.0) { vec3 d = p - flashes[i].xyz; light += vec3(0.75, 0.85, 1.35) * flashes[i].w / (1.0 + dot(d, d) / 1.1e6); }
    return light;
}
float shift;        // Differs from pixel to pixel and from frame to frame. The history evens it out.
float seen = 0.0, seenTotal = 1e-4; // The average distance of all that is seen.
void see(float dist, float cover) { seen += dist * cover; seenTotal += cover; }
float cloudsAt = 0.0, rainFrom = 0.0; // How far away the clouds and the rain of this pixel are.
float limit;        // What is further away than this is hidden.
vec3 sunCloud;      // The sun as the clouds see it.
float heightOf(float mu, float t) { return sqrt(camRadius * camRadius + 2.0 * camRadius * mu * t + t * t) - PLANET; }

vec4 drawClouds(vec2 pixel, vec3 dir) {
    float mu = dot(camUp, dir), a0, a1, b0, b1, start, end, gap = 1e9, ground = groundAhead(dir, PLANET);
    shell(dir, PLANET + CLOUD_HIGH, a0, a1); shell(dir, PLANET + CLOUD_LOW, b0, b1);
    if (a1 < 0.0) return vec4(0.0);
    if (camRadius < PLANET + CLOUD_LOW) { if (ground > 0.0) return vec4(0.0); start = b1; end = a1; }
    else { // Near the horizon a ray can dip below the clouds, miss the ground, and meet the clouds beyond.
        start = max(a0, 0.0); end = a1;
        if (b0 > 0.0 && b1 > b0) { if (ground > 0.0) end = b0; else gap = b0; }
    }
    end = min(end, min(limit, start + 95000.0));
    if (end <= start || start > 900000.0) return vec4(0.0);

    float c = dot(dir, sunDir), glow = 0.62 * phase(c, 0.75) + 0.38 * phase(c, -0.18) + 0.045;
    // Seen from above, thin clouds need short steps, or the steps would jump over them.
    float sink = abs(start + camRadius * mu) / (PLANET + CLOUD_HIGH), most = 300.0 / max(sink, 0.02);
    vec3 dirPlanet = toPlanet * dir, q0 = drifted(camPlanet), along = drifted(dirPlanet), light = vec3(0.0);
    float through = 1.0, middle = 0.0, weight = 0.0, t = start + 2.2 * min(clamp(24.0 + start * 0.0150, 24.0, 950.0), most) * fract(shift * 13.0), first = shift, skipped = 0.0; int careful = 0; bool flash = false;
    for (int i = 0; i < 6; ++i) flash = flash || flashes[i].w > 0.0;
    for (int i = 0; i < 160 && t < end && through > 0.02; ++i) {
        if (t > gap) { t = max(t, b1 + 400.0 * fract(shift * 13.0)); gap = 1e9; skipped = 0.0; if (t >= end) break; }
        float len = min(clamp(24.0 + t * 0.0150, 24.0, 950.0), most) * (1.0 + 0.02 * max(float(i) - 90.0, 0.0)); // Longer at last, to get to the horizon.
        float at = t + len * first, h = heightOf(mu, at), base, top;
        vec3 q = q0 + along * at;
        vec4 w = weatherAt(q);
        cloudLimits(w, base, top);
        if (h < base || h > top || w.r < 0.04) { float far = careful > 0 ? 1.0 : 2.2; --careful; skipped = len * (far - 1.0); t += len * far; continue; }
        float lod = clamp(log2(max(at * 0.0011, len * 0.18) / 64.0), 0.0, 4.0), d = cloudDensity(q, h, w, lod), creases = 1.0;
        if (d > 0.0 && lod < 2.8) { // Curls at the edges: ragged below and round above.
            float part = (h - base) / (top - base), fine = textureLod(cloudNoise, q * (1.0 - cloudTime * 5.0 / PLANET) / 1250.0, lod).g;
            if (lod < 1.6) fine = mix(fine, textureLod(cloudNoise, q / 390.0 + cloudTime * 0.012, lod + 1.0).g, 0.36 * smoothstep(1.6, 0.6, lod));
            if (at < 6000.0) fine = mix(fine, textureLod(cloudNoise, q / 118.0 + cloudTime * 0.03, clamp(log2(at * 0.0011 / 0.9), 0.0, 5.0)).g, 0.24 * smoothstep(6000.0, 1500.0, at));
            fine = mix(fine, 1.0 - fine, smoothstep(0.10, 0.35, part) * 0.85);
            d = clamp((d - fine * 0.80 * (1.0 - d)) / 0.45, 0.0, 1.0);
            creases = mix(1.0, 1.28 - 0.85 * fine, smoothstep(2.8, 1.2, lod));
        }
        d *= smoothstep(0.0, 250.0, at); // No hard cut while flying through.
        if (d <= 0.001) { float far = careful > 0 ? 1.0 : 1.25; --careful; skipped = len * (far - 1.0); t += len * far; continue; }
        if (skipped > 0.0) { t -= skipped; skipped = 0.0; careful = 4; continue; } // A long stride may have missed the edge, which would show as rings.
        float shade = 0.0, reach = 50.0 + 40.0 * fract(shift * 7.0), before = 0.0; // How much cloud lies towards the sun.
        for (int k = 0; k < 5; ++k) {
            float s = before + reach * 0.5, up = length(q + sunCloud * s) - PLANET;
            if (up < CLOUD_HIGH) { vec3 p = q + sunCloud * s; shade += cloudDensity(p, up, weatherAt(p), lod + 0.6) * reach; }
            before += reach; reach *= 2.0;
        }
        lightAt(PLANET + h, dot(q, sunCloud) / (PLANET + h));
        float part = clamp((h - base) / (top - base), 0.0, 1.0), dark = shade * 0.012, storm = smoothstep(0.04, 0.34, w.b);
        // Light that has been scattered many times gets deeper into a cloud.
        float sunny = max(max(exp(-dark), 0.45 * exp(-dark * 0.28)), 0.16 * (1.0 - 0.75 * storm) * exp(-dark * 0.06)) * (1.0 - 0.45 * exp(-d * 5.0) * (0.5 - 0.5 * c)) * creases;
        vec3 sky = skyTint * (0.50 + 0.72 * part) * mix(1.0, creases, 0.6) * mix(1.0, 0.07 + 0.80 * part * part, storm) * mix(vec3(1.0), mix(vec3(0.55, 1.05, 0.80), vec3(1.05, 0.74, 1.12), smoothstep(0.05, 0.45, part)), storm * (1.0 - part)); // Storms are dark and a little green below, and violet further up.
        vec3 bright = sunTint * sunny * glow * 5.4 * mix(1.0, 0.25 + 0.60 * smoothstep(0.05, 0.55, part), storm) + sky;
        bright *= mix(1.0, 0.42, smoothstep(0.0, -0.18, dot(q, sunCloud) / (PLANET + h)) * (1.0 - outInSpace()));
        bright *= 1.0 + 0.75 * outInSpace(); // White against the darker picture from orbit.
        if (flash) bright += fromFlashes(dir * at) * 1.6;
        float left = exp(-d * mix(0.024, 0.030, storm) * len);
        light += through * (1.0 - left) * bright; middle += through * (1.0 - left) * at; weight += through * (1.0 - left);
        through *= left; t += len;
    }
    cloudsAt = middle / max(weight, 1e-4); see(middle, 1.0); seenTotal += weight - 1.0;
    return layer(pixel, dir, light, weight, weight > 0.0 ? middle / weight : 1.0);
}

// Curtains of rain between the storm clouds and the ground, with a rainbow opposite the sun.
vec4 drawRain(vec2 pixel, vec3 dir) {
    float mu = dot(camUp, dir), a, b, start = 0.0, end, ground = groundAhead(dir, PLANET); shell(dir, PLANET + CLOUD_LOW + 250.0, a, b);
    if (b < 0.0) return vec4(0.0);
    if (camRadius > PLANET + CLOUD_LOW + 250.0) start = max(a, 0.0);
    end = min(min(b, ground > 0.0 ? ground : 1e9), min(limit, start + 48000.0));
    if (end <= start || start > 180000.0) return vec4(0.0);
    vec3 q0 = drifted(camPlanet), along = drifted(toPlanet * dir), light = vec3(0.0);
    float through = 1.0, middle = 0.0, weight = 0.0, c = dot(dir, sunDir);
    float bow = acos(clamp(-c, -1.0, 1.0)) * 57.2958, inside = smoothstep(42.6, 40.0, bow);
    vec3 colors = exp(-pow(vec3(bow) - vec3(42.1, 41.3, 40.4), vec3(2.0)) * 3.2);
    const int STEPS = 22;
    for (int i = 0; i < STEPS && through > 0.03; ++i) {
        float x0 = float(i) / float(STEPS), x1 = float(i + 1) / float(STEPS), len = (x1 * x1 - x0 * x0) * (end - start), t = start + mix(x0 * x0, x1 * x1, shift) * (end - start);
        vec3 q = q0 + along * t; vec4 w = weatherAt(q); float rain = rainOf(w); if (rain <= 0.0) continue;
        float h = heightOf(mu, t);
        // Falling streaks: the noise hardly changes with height, and the wind bends it.
        vec3 s = normalize(q) * PLANET + vec3(0.35 * h, 0.0, 0.15 * h);
        float streaks = textureLod(cloudNoise, s / 5200.0, 0.0).r * 0.6 + textureLod(cloudNoise, s / 1500.0 + vec3(0.0, cloudTime * 0.01, 0.0), 0.0).r * 0.5;
        float d = rain * smoothstep(0.22, 0.75, streaks) * 0.00060;
        lightAt(PLANET + h, dot(q, sunCloud) / (PLANET + h));
        float lit = smoothstep(0.75, 0.40, w.b); // Sunshine reaches the edge of the rain.
        vec3 bright = skyTint * mix(0.20, 0.60, lit) + sunTint * lit * (0.10 + 0.25 * phase(c, 0.8) + 0.05 * inside + 0.38 * colors) + fromFlashes(dir * t) * 0.35;
        float left = exp(-d * len);
        light += through * (1.0 - left) * bright; middle += through * (1.0 - left) * t; weight += through * (1.0 - left); through *= left;
    }
    rainFrom = middle / max(weight, 1e-4); see(middle, 1.0); seenTotal += weight - 1.0;
    return layer(pixel, dir, light, weight, weight > 0.0 ? middle / weight : 1.0);
}

// Thin, frozen clouds far above all others.
vec4 drawVeil(vec2 pixel, vec3 dir) {
    float a, b; shell(dir, PLANET + VEIL, a, b);
    float t = a > 0.0 ? a : b; if (t < 0.0 || t > limit || t > 900000.0) return vec4(0.0);
    vec3 q = drifted(camPlanet + toPlanet * dir * t); q *= 1.0 - cloudTime * 2.0 / PLANET;
    vec3 s = q * vec3(1.0, 3.2, 1.0) / 64000.0, bend = vec3(textureLod(cloudNoise, q / 47000.0, 0.0).r, textureLod(cloudNoise, q / 47000.0 + 0.5, 0.0).r, 0.0) * 0.35;
    float lod = clamp(log2(t / 30000.0), 0.0, 3.0), where = smoothstep(0.48, 0.80, textureLod(cloudNoise, q / 190000.0 + 0.3, 0.0).r);
    float cover = where * smoothstep(0.40, 1.0, textureLod(cloudNoise, s + bend, lod).r * 0.6 + textureLod(cloudNoise, s * 4.3 + bend * 2.0, lod).g * 0.55) * 0.55;
    cover *= 1.0 - 0.75 * outInSpace() * (1.0 - smoothstep(0.10, 0.45, abs(t + camRadius * dot(camUp, dir)) / (PLANET + VEIL))); // Not piled up along the edge of the planet.
    if (cover < 0.004) return vec4(0.0);
    see(t * cover, 1.0); seenTotal += cover - 1.0;
    lightAt(PLANET + VEIL, dot(q, sunCloud) / length(q));
    return layer(pixel, dir, (sunTint * (0.22 + 1.6 * phase(dot(dir, sunDir), 0.7)) + skyTint * 0.6) * cover, cover, t);
}
// Northern and southern lights: curtains in a ring around each magnetic pole, on the night side.
const float AURORA_LOW = 15500.0, AURORA_HIGH = 29000.0;
const vec3 MAGNETIC = normalize(vec3(-0.16, 0.97, -0.18));
vec4 drawAurora(vec3 dir) {
    float a, b, c, d, start = 0.0, end; shell(dir, PLANET + AURORA_HIGH, a, b); shell(dir, PLANET + AURORA_LOW, c, d);
    if (b < 0.0) return vec4(0.0);
    float ground = groundAhead(dir, PLANET + 3000.0);
    start = max(a, 0.0); end = b;
    if (camRadius < PLANET + AURORA_LOW) { if (ground > 0.0) return vec4(0.0); start = d; } else if (d > c && c > 0.0) end = c;
    end = min(end, min(limit, start + 190000.0)); if (end <= start) return vec4(0.0);
    vec3 along = toPlanet * dir, light = vec3(0.0), sun = toPlanet * sunDir; const int STEPS = 34; float len = (end - start) / float(STEPS);
    for (int i = 0; i < STEPS; ++i) {
        float t = start + (float(i) + shift) * len; vec3 q = camPlanet + along * t; float r = length(q), h = (r - PLANET - AURORA_LOW) / (AURORA_HIGH - AURORA_LOW); vec3 up = q / r;
        float pole = abs(dot(up, MAGNETIC)), ring = exp(-pow((pole - 0.885) / 0.040, 2.0)), night = smoothstep(0.08, -0.22, dot(up, sun));
        if (ring * night < 0.02 || h < 0.0 || h > 1.0) continue;
        vec3 s = up * 5.2; // The same at every height, so that the curtains hang straight down.
        vec3 bend = vec3(textureLod(cloudNoise, s * 0.35 + cloudTime * 0.0007, 0.0).r, textureLod(cloudNoise, s * 0.35 + 0.5 - cloudTime * 0.0005, 0.0).r, textureLod(cloudNoise, s * 0.35 + 0.25, 0.0).r) - 0.5;
        float fold = textureLod(cloudNoise, s * 0.42 + bend * 0.55 + cloudTime * 0.0004, 0.0).r, sheet = pow(max(1.0 - abs(fold - 0.5) * 9.0, 0.0), 2.0);
        float rays = 0.45 + 0.9 * textureLod(cloudNoise, s * 6.5 + bend * 2.0 + cloudTime * 0.004, 0.0).g;
        vec3 tint = mix(mix(vec3(0.10, 1.0, 0.38), vec3(0.10, 0.75, 0.60), smoothstep(0.15, 0.45, h)), vec3(0.70, 0.12, 0.55), smoothstep(0.40, 0.85, h));
        light += tint * sheet * rays * ring * night * smoothstep(0.0, 0.05, h) * exp(-h * 2.6) * len;
    }
    vec3 c3 = tone(light * 0.00034); return vec4(c3, max(c3.g, c3.r) * 0.35);
}
void main() {
    vec2 pixel = floor(gl_FragCoord.xy) * 2.0 + traced + 0.5;
    vec3 dir = rayOf(pixel);
    float stored = texelFetch(depthMap, min(ivec2(pixel), ivec2(screen) - 1), 0).r;
    limit = stored >= 1.0 ? 1e9 : (exp2(20.0 * stored) - 1.0) / dot(dir, normalize(rayZ));
    // Turning the pattern around in every frame keeps its lines from showing.
    vec2 grain = floor(gl_FragCoord.xy); if ((frameNumber & 1) == 1) grain = grain.yx; if ((frameNumber & 2) == 2) grain.x = 4096.0 - grain.x;
    shift = fract(52.9829189 * fract(dot(grain + 5.588238 * float(frameNumber), vec2(0.06711056, 0.00583715))));
    sunCloud = drifted(toPlanet * sunDir);
    vec4 clouds = drawClouds(pixel, dir), rain = drawRain(pixel, dir), veil = drawVeil(pixel, dir);
    result = mix(over(rain, clouds), over(clouds, rain), smoothstep(1.15, 0.85, cloudsAt / max(rainFrom, 1.0))); // The nearer one in front.
    result = camRadius < PLANET + VEIL ? over(result, veil) : over(veil, result);
    vec4 aurora = drawAurora(dir); // Above everything else.
    if (aurora.g > 0.004) { see(60000.0 * aurora.g, 1.0); seenTotal += aurora.g - 1.0; result = camRadius < PLANET + AURORA_LOW ? over(result, aurora) : over(aurora, result); }
    distanceOut = vec4(seenTotal > 0.003 ? seen / seenTotal * 0.001 : 30.0);
}
)";

// Puts the clouds over the scene. Half-size cloud pixels that belong to something nearer or further are left out.
// Builds up a cloud picture in full resolution. Every frame only one of each four pixels is traced, another one each
// time, and what was seen before is moved along with the clouds and kept.
static const char* const CLOUD_HISTORY_SHADER = "#version 330\n" SCENE_GLSL RAY_GLSL R"(
uniform sampler2D depthMap;
uniform sampler2D cloudMap;      // This frame: a quarter of the pixels.
uniform sampler2D distanceMap;   // How far away the clouds in them are, in kilometres.
uniform sampler2D historyMap;
uniform sampler2D historyDepth;  // The base 2 logarithm of the distance of solid things.
uniform mat4 lastViewProjection;
uniform mat3 lastToPlanet;
uniform vec3 moved;              // The way the camera has come since the last frame, in planet axes.
uniform vec2 traced;             // Which of the four pixels this frame has.
uniform float keep;              // 0 if there is no history.
layout(location = 0) out vec4 result;
layout(location = 1) out vec4 depthOut;
float depthAt(ivec2 p) { return 20.0 * texelFetch(depthMap, clamp(p, ivec2(0), ivec2(screen) - 1), 0).r; }
vec4 history(vec2 p) { // Catmull-Rom, which stays sharp when it is done again every frame.
    vec2 middle = floor(p - 0.5) + 0.5, f = p - middle;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w = w1 + w2, size = vec2(textureSize(historyMap, 0)), last = screen - 0.5; // The picture may fill only a part of the texture.
    vec2 a = clamp(middle - 1.0, vec2(0.5), last) / size, b = clamp(middle + w2 / w, vec2(0.5), last) / size, c = min(middle + 2.0, last) / size;
    vec4 sum = textureLod(historyMap, b, 0.0) * w.x * w.y + textureLod(historyMap, vec2(b.x, a.y), 0.0) * w.x * w0.y + textureLod(historyMap, vec2(b.x, c.y), 0.0) * w.x * w3.y
             + textureLod(historyMap, vec2(a.x, b.y), 0.0) * w0.x * w.y + textureLod(historyMap, vec2(c.x, b.y), 0.0) * w3.x * w.y;
    return max(sum / (w.x * w.y + w.x * w0.y + w.x * w3.y + w0.x * w.y + w3.x * w.y), 0.0);
}
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy), cell = pixel / 2, last = (ivec2(screen) + 1) / 2 - 1;
    float here = depthAt(pixel), total = 0.0, weights = 0.0, far = 0.0, farTotal = 0.0;
    vec4 now = vec4(0.0), mean = vec4(0.0), square = vec4(0.0);
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
        ivec2 c = clamp(cell + ivec2(x, y), ivec2(0), last), p = c * 2 + ivec2(traced);
        vec2 off = vec2(p - pixel); float same = 1.0 / (0.02 + abs(depthAt(p) - here)), w = same * exp(-0.42 * dot(off, off));
        vec4 cloud = texelFetch(cloudMap, c, 0); float away = texelFetch(distanceMap, c, 0).r, sure = same * (cloud.a + 0.001);
        now += cloud * w; total += w; mean += cloud * same; square += cloud * cloud * same; weights += same; far += away * sure; farTotal += sure;
    }
    now /= total; mean /= weights; far = far / farTotal * 1000.0;
    vec4 spread = sqrt(max(square / weights - mean * mean, 0.0)) * 1.5 + 0.004;
    result = now; depthOut = vec4(here);
    if (keep <= 0.0) return;
    vec3 before = transpose(lastToPlanet) * (toPlanet * (rayOf(gl_FragCoord.xy) * far) + moved);
    vec4 q = lastViewProjection * vec4(before, 1.0); if (q.w <= 0.0) return;
    vec2 place = (q.xy / q.w * 0.5 + 0.5) * screen;
    if (any(lessThan(place, vec2(0.5))) || any(greaterThan(place, screen - 0.5))) return;
    if (abs(texelFetch(historyDepth, ivec2(place), 0).r - here) > 0.35) return; // Something solid was in the way, or is now.
    vec4 old = clamp(history(place), mean - spread, mean + spread);
    bool fresh = all(equal(pixel - cell * 2, ivec2(traced)));
    result = mix(old, now, max(fresh ? 0.14 : 0.035, 1.0 - keep));
}
)";
static const char* const COMPOSITE_SHADER = R"(#version 330
uniform sampler2D sceneMap;
uniform sampler2D cloudMap;
out vec4 finalColor;
void main() {
    vec4 cloud = texelFetch(cloudMap, ivec2(gl_FragCoord.xy), 0);
    finalColor = vec4(texelFetch(sceneMap, ivec2(gl_FragCoord.xy), 0).rgb * (1.0 - min(cloud.a, 1.0)) + cloud.rgb, 1.0);
}
)";
// Under water: what is seen where there is nothing to see, and the rays of light that come down through the waves.
static const char* const DEEP_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL RAY_GLSL R"(
out vec4 finalColor;
void main() { finalColor = vec4(tone(underGlow(rayOf(gl_FragCoord.xy))), 1.0); }
)";
static const char* const SHAFT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL RAY_GLSL R"(
uniform sampler2D depthMap;
out vec4 finalColor;
void main() {
    vec3 dir = rayOf(gl_FragCoord.xy), sun = sunInWater(), light = vec3(0.0);
    float end = min((exp2(texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r * 20.0) - 1.0) / dot(dir, rayZ), 420.0), depth = PLANET - camRadius;
    float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), before = 0.0;
    vec3 above = lightOnSea(vec3(0.0)), up = toPlanet * camUp, along = toPlanet * sun;
    float climb = max(dot(up, along), 0.2);
    float toSun = 0.35 + 1.5 * pow(max(dot(dir, sun), 0.0), 5.0);
    for (int i = 0; i < 20; ++i) {
        float part = (float(i) + grain) / 20.0, t = end * part * part, len = t - before; before = t;
        vec3 p = dir * t; float down = depth - dot(camUp, p);
        if (down > 0.0 && down < 260.0) { // Follow the light back up to the waves it came through.
            vec3 wave = camPlanet + toPlanet * p + along * (down / climb);
            float gap = textureLod(cloudNoise, wave / 640.0 + up * time * 0.010, 0.0).g * 0.6 + textureLod(cloudNoise, wave / 1500.0 - up * time * 0.006, 0.0).g * 0.4;
            light += above * vec3(0.25, 0.75, 1.0) * smoothstep(0.50, 0.78, gap) * exp(-WATER_DIM * down * 1.6 - LOSS_UNDER * t) * smoothstep(0.0, 8.0, down) * len * 0.0042 * toSun;
        }
        if (lampPower > 0.0) {
            vec3 from = p - lampAt; float far = length(from), cone = smoothstep(0.93, 0.995, dot(from / max(far, 0.01), lampDir));
            light += vec3(0.55, 0.85, 1.0) * lampPower * cone * exp(-0.012 * far) / (1.0 + far * far / 2500.0) * exp(-LOSS_UNDER * t) * len * 0.0016;
        }
    }
    finalColor = vec4(tone(light), 0.0);
}
)";
static const char* const PRESENT_SHADER = R"(#version 330
uniform sampler2D sceneMap;
uniform float wet, time; // Water runs down the window after a dive.
uniform vec2 screen, window; // The size of the scene, and of the window that it is stretched to.
uniform float flash; // Reddens the edges after an impact.
uniform vec4 sunAt;  // The sun in pixels, the size of its disc, and how much it dazzles.
out vec4 finalColor;
// Light that spreads out in the lens around the sun, and its reflections between the glass.
vec3 glare(vec2 pixel) {
    if (sunAt.w <= 0.0) return vec3(0.0);
    float seen = 0.0;
    for (int i = 0; i < 12; ++i) { // How much of the sun is not behind anything.
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 12.0) * 0.8; ivec2 p = ivec2(sunAt.xy + sunAt.z * r * vec2(cos(a), sin(a)));
        if (p.x < 0 || p.y < 0 || p.x >= int(screen.x) || p.y >= int(screen.y)) { seen += 0.5; continue; }
        vec3 c = texelFetch(sceneMap, p, 0).rgb; seen += step(0.985, min(c.r, min(c.g, c.b)));
    }
    seen = seen / 12.0 * sunAt.w; if (seen <= 0.0) return vec3(0.0);
    vec2 d = (pixel - sunAt.xy) / screen.y, middle = (screen * 0.5 - sunAt.xy) / screen.y; float r = length(d), a = atan(d.y, d.x);
    float star = pow(abs(cos(a * 3.0 + 0.35)), 60.0) * exp(-r * 6.5) + 0.5 * pow(abs(cos(a * 7.0 + 1.1)), 26.0) * exp(-r * 13.0);
    vec3 light = vec3(1.0, 0.90, 0.76) * (0.55 * exp(-r * 16.0) + 0.16 * exp(-r * 4.2) + 0.42 * star) + vec3(0.35, 0.55, 1.0) * 0.15 * exp(-abs(d.y) * 130.0) * exp(-abs(d.x) * 2.3);
    for (int i = 0; i < 6; ++i) {
        float k = i == 0 ? 0.55 : i == 1 ? 0.85 : i == 2 ? 1.28 : i == 3 ? 1.55 : i == 4 ? 1.95 : 2.35, size = i == 0 ? 0.020 : i == 1 ? 0.045 : i == 2 ? 0.016 : i == 3 ? 0.075 : i == 4 ? 0.035 : 0.12;
        float far = length(d - middle * k) / size; vec3 tint = i % 3 == 0 ? vec3(0.35, 0.75, 1.0) : i % 3 == 1 ? vec3(1.0, 0.62, 0.30) : vec3(0.50, 1.0, 0.62);
        light += tint * 0.040 * smoothstep(1.0, 0.85, far) * (0.35 + 0.65 * smoothstep(0.4, 1.0, far));
    }
    return light * seen;
}
vec3 stretched(vec2 p) { // Catmull-Rom, which looks sharper than blending the nearest pixels.
    vec2 middle = floor(p - 0.5) + 0.5, f = p - middle;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w = w1 + w2, size = vec2(textureSize(sceneMap, 0)), last = screen - 0.5; // The picture may fill only a part of the texture.
    vec2 a = clamp(middle - 1.0, vec2(0.5), last) / size, b = clamp(middle + w2 / w, vec2(0.5), last) / size, c = min(middle + 2.0, last) / size;
    vec3 sum = textureLod(sceneMap, b, 0.0).rgb * w.x * w.y + textureLod(sceneMap, vec2(b.x, a.y), 0.0).rgb * w.x * w0.y + textureLod(sceneMap, vec2(b.x, c.y), 0.0).rgb * w.x * w3.y
             + textureLod(sceneMap, vec2(a.x, b.y), 0.0).rgb * w0.x * w.y + textureLod(sceneMap, vec2(c.x, b.y), 0.0).rgb * w3.x * w.y;
    return clamp(sum / (w.x * w.y + w.x * w0.y + w.x * w3.y + w0.x * w.y + w3.x * w.y), 0.0, 1.0);
}
void main() {
    vec2 at = gl_FragCoord.xy * screen / window, s = at / screen * 2.0 - 1.0;
    if (wet > 0.01) {
        vec2 shift = vec2(sin(s.y * 9.0 + time * 5.0) + sin(s.y * 23.0 - time * 7.0 + s.x * 6.0), sin(s.x * 11.0 + s.y * 5.0 + time * 4.0)) * 5.0 * smoothstep(0.55, 1.0, wet);
        for (int k = 0; k < 2; ++k) { // Drops, each in its own cell, slide down and dry up.
            vec2 size = screen.y * (k == 0 ? vec2(0.10, 0.22) : vec2(0.045, 0.08)), q = at / size; q.x += float(k) * 0.37;
            float column = fract(sin(floor(q.x) * 91.7 + float(k) * 17.0) * 4375.5); q.y += time * (0.15 + 0.9 * column) * (k == 0 ? 1.0 : 0.15) + column * 7.0;
            vec2 cell = floor(q), r = fract(sin(vec2(dot(cell, vec2(127.1, 311.7)), dot(cell, vec2(269.5, 183.3)))) * 43758.5453);
            vec2 d = (fract(q) - 0.25 - 0.5 * r) * size / size.x; d.y *= d.y > 0.0 ? 0.55 : 1.0; // Pointed at the top.
            float radius = (0.10 + 0.13 * r.x) * smoothstep(r.y * 0.85, r.y * 0.85 + 0.2, wet), far = length(d) / max(radius, 0.001);
            if (far < 1.0) shift -= d / max(radius, 0.001) * far * screen.y * (k == 0 ? 0.075 : 0.035);
        }
        at = clamp(at + shift, vec2(0.5), screen - 0.5);
    }
    // The picture has finer steps of colour than a screen. A little noise hides the steps.
    float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) - 0.5;
    vec3 picture = screen == window ? texelFetch(sceneMap, ivec2(at), 0).rgb : stretched(at); picture = 1.0 - (1.0 - picture) * (1.0 - min(glare(gl_FragCoord.xy * screen / window), 1.0));
    finalColor = vec4(mix(picture, vec3(0.75, 0.06, 0.03), flash * smoothstep(0.5, 1.7, dot(s, s)) * 0.8) + noise / 255.0, 1.0);
}
)";

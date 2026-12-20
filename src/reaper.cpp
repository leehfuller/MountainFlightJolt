#include "reaper.h"
#include "eclipse_builder.h"
#include "leviathan_builder.h"
#include "parallel.h"
#include "props.h"
#include "reaper_builder.h"
#include "sky_shaders.h"

#include <string>
#include <utility>

namespace {
constexpr double ROAM = 16000;         // How far from home they wander.
constexpr float CLEARANCE = 260;       // Metres above the highest ground ahead.
constexpr float TURN_RATE = 0.34f;     // Radians per second.
constexpr double CHASE_RANGE = 9000;   // Interceptors come after a ship that is this near...
constexpr double CHASE_CEILING = 9000; // ...and not higher than this.
constexpr double LOST = 26000;         // When the ship is further away, they look for it.
constexpr double SEA_ROAM = 8000;      // How far Leviathans wander.
constexpr double DEEP_ENOUGH = -38;    // The sea floor has to be this low where they swim.
constexpr double FLOATING = 7.0;       // Height of the middle of a Leviathan on the surface.
constexpr double HUNTS_WITHIN = 4500;  // It comes after a ship that is this near and low over the sea, or in it.
constexpr double WATCH = 5200;         // The Eclipse on watch circles above the ship at this distance.

struct Kind {
    const char *name, *picture;
    float size, radius;
    double sight;
    std::array<Vector4, 9> balls; // Its shape for the physics: places in the model, and radius in metres.
};
const Kind KINDS[] = {
    {"REAPER", "reaper.png", 1, 45, 14000, {{{0, 0, 0, 15}}}},
    {"LEVIATHAN", "leviathan.png", 1.2f, 72, 12000, {{{0, 6, -8, 11}, {18.5f, 0, 0, 9}, {-18.5f, 0, 0, 9}, {17, 0, 22, 7}, {-17, 0, 22, 7}, {12.5f, -3, 41, 4}, {-12.5f, -3, 41, 4}, {13.5f, 0, -32, 8}, {-13.5f, 0, -32, 8}}}},
    {"ECLIPSE", "eclipse.png", 2.5f, 250, 120000, {{{0, 2, 20, 24}, {22, 0, 20, 17}, {-22, 0, 20, 17}, {22, -4, 52, 13}, {-22, -4, 52, 13}, {0, 0, 0, 20}, {0, 0, -22, 15}, {0, 0, -46, 15}, {0, 0, -74, 28}}}},
};
const Kind& kindOf(const Reaper& r) { return KINDS[int(r.breed)]; }
// Their weapons. `ahead` is the cosine of the widest angle between the nose and the ship.
struct Gun { Vector3 muzzle; double range, ahead; float speed, chargeTime, reload, damage, size; };
const Gun GUNS[] = {
    {ReaperBuilder::MUZZLE, 2600, 0.80, 1400, 2.6f, 3.5f, 0.14f, 1.0f},
    {{0, 0, 44}, 2200, 0.30, 800, 3.0f, 7, 0.14f, 1.5f},
    {{0, -5, 72}, 14000, -0.2, 4200, 4.0f, 8, 0.20f, 4.0f},
};

// Works out from the picture of an armour how its surface leans and where it glows, so that it needs no more pictures. Returns an
// image with the lean in rg, the glow in b and the brightness in a.
Image reliefOf(const Image& picture, Breed breed) {
    const int w = picture.width, h = picture.height;
    const auto* from = static_cast<const unsigned char*>(picture.data); // RGB, see ReaperModel.
    const auto pixel = [&](int x, int y) { return from + (size_t((y + h) % h) * size_t(w) + size_t((x + w) % w)) * 3; };
    const auto bright = [&](int x, int y) { const unsigned char* c = pixel(x, y); return (0.35f * float(c[0]) + 0.40f * float(c[1]) + 0.25f * float(c[2])) / 255; };
    // How much a place looks like a glowing vein: red, turquoise or amber.
    const auto vein = [&](int x, int y) {
        const unsigned char* c = pixel(x, y);
        const float r = float(c[0]) / 255, g = float(c[1]) / 255, b = float(c[2]) / 255;
        return breed == Breed::Interceptor ? r - std::max(g, b) * 1.05f : breed == Breed::Leviathan ? std::min(g, b) - r : std::min(r, g * 1.8f) - b;
    };
    const auto smooth = [](float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); };
    Image image{MemAlloc(unsigned(w * h * 4)), w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    auto* to = static_cast<unsigned char*>(image.data);
    constexpr int STEP = 3;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float here = bright(x, y), dx = bright(x + STEP, y) - here, dy = bright(x, y + STEP) - here;
        float glow = vein(x, y);
        if (breed == Breed::Leviathan) { // The armour shines in the same colour, but only veins stand out from what is around them.
            const float around = (vein(x - 14, y) + vein(x + 14, y) + vein(x, y - 14) + vein(x, y + 14)) / 4;
            glow = smooth(0.12f, 0.34f, glow - around) * smooth(0.30f, 0.52f, glow);
        } else glow = breed == Breed::Interceptor ? smooth(0.045f, 0.22f, glow) : smooth(0.22f, 0.50f, glow);
        unsigned char* out = to + (size_t(y) * size_t(w) + size_t(x)) * 4;
        const auto byte = [](float v) { return static_cast<unsigned char>(std::clamp(v, 0.0f, 1.0f) * 255 + 0.5f); };
        out[0] = byte(0.5f + dx); out[1] = byte(0.5f + dy); out[2] = byte(glow); out[3] = byte(here);
    }
    return image;
}

const char* const SKIN_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;        // Edge, random value of the plate, whether it belongs to the turning ring, material.
uniform mat3 axes;          // Also makes it as large as it is.
uniform vec3 offset;
uniform float phase;
uniform int breed;          // 0 interceptor, 1 Leviathan, 2 Eclipse, 3 ground forces.
out vec3 local, worldPos, normal;
out vec2 uv;
out vec4 look;
flat out float around;      // Angle of a part of the ring.
void main() {
    local = vertexPosition; vec3 n = vertexNormal; around = atan(local.y, local.x);
    int material = int(vertexColor.a * 10.2 + 0.5);
    if (vertexColor.b > 0.5) { // The ring turns.
        float a = mod(time * 0.30, 6.2831853), c = cos(a), s = sin(a); mat2 spin = mat2(c, s, -s, c);
        local.xy = spin * local.xy; n.xy = spin * n.xy;
    }
    // It breathes: plates lift a little, one after the other, and sinew swells as a pulse runs through it.
    float breath = sin(time * 1.5 + phase - local.z * 0.10 + vertexColor.g * 1.5), pulse = pow(0.5 + 0.5 * sin(time * 3.1 + phase - local.z * 0.42), 3.0);
    float swell = material == 1 ? 0.06 * breath + 0.13 * pulse : material == 0 ? 0.085 * breath * smoothstep(42.0, 24.0, local.z) : 0.0;
    local += n * swell * (vertexColor.b > 0.5 ? 0.0 : 1.0);
    if (breed != 3) local.y += 0.10 * sin(time * 1.5 + phase) * smoothstep(8.0, 40.0, local.z);
    worldPos = offset + axes * local;
    if (breed == 1) { // Seen through the waves, whatever is on the other side of them sways and looks nearer to the surface.
        float h = radiusAt(worldPos) - PLANET;
        if ((h < 0.0) != (camRadius < PLANET)) {
            float far = smoothstep(0.0, 4.0, abs(h)); vec3 up = upAt(worldPos), side = normalize(cross(up, axes[2])), along = cross(side, up);
            worldPos += (side * sin(time * 2.3 + local.z * 0.45 + h * 0.8) + along * sin(time * 1.7 + local.x * 0.6 + h * 0.6)) * far * 0.38 - up * h * 0.22 * far;
        }
    }
    normal = axes * n;
    uv = vertexTexCoord;
    look = vec4(vertexColor.rgb, float(material));
    gl_Position = project(worldPos);
}
)";
const char* const SKIN_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 local, worldPos, normal;
in vec2 uv;
in vec4 look;
flat in float around;
uniform sampler2D armour, relief;
uniform mat3 axes;
uniform vec3 offset;
uniform int breed;
uniform float phase, charge, flash, sunlight;
uniform float travel;      // How far the tracks have run.
uniform vec3 muzzle;       // Where the plasma gathers.
out vec4 finalColor;
float bright(vec2 p) { return texture(relief, p).a; }
float noise(vec3 p) { return textureLod(cloudNoise, p, 0.0).g; }
// Metres along the surface of the sea.
vec2 flatOf(vec3 p) { vec3 a = camPlanet + toPlanet * p, u = abs(normalize(a)); a = mod(a, 4096.0); return u.x > u.y && u.x > u.z ? a.yz : u.y > u.z ? a.xz : a.xy; }
// Sunlight that the waves gather into bright, moving lines.
float caustics(vec2 q) {
    float a = noise(vec3(q * 0.021, time * 0.045)), b = noise(vec3(q.yx * 0.027 + 0.3, 0.5 - time * 0.038));
    return pow(1.0 - min(abs(a - b) * 5.0, 1.0), 5.0);
}
// A thread of lightning. x goes along it and y across it.
float thread(float x, float y, float s) { return exp(-abs(y - (noise(vec3(x * 0.35, s, floor(time * 12.0) * 0.17)) - 0.5) * 1.6) * 16.0); }
void main() {
    int material = int(look.a + 0.5);
    vec3 view = -normalize(worldPos), n = normalize(normal), up = upAt(offset);
    if (dot(n, view) < 0.0) n = -n;
    lightAt(radiusAt(offset), dot(up, sunDir)); underClouds(offset);
    float beat = pow(0.5 + 0.5 * sin(time * 3.1 + phase - local.z * 0.42), 3.0); // Runs from the heart to the blades.
    vec3 color, glow = vec3(0.0); float gloss = 60.0, shine = 0.5;
    bool red = breed == 0 || breed == 3;
    vec3 veinTint = red ? vec3(2.6, 0.10, 0.06) : breed == 1 ? vec3(0.10, 2.1, 1.75) : vec3(3.0, 1.02, 0.10);
    float surge = 0.0; // An electric pulse that travels from the engines of the Eclipse to its claws.
    if (breed == 2) { float x = fract(time * 0.16 + phase - local.z * 0.0065); surge = exp(-pow((x - 0.5) * 16.0, 2.0)) + 0.6 * exp(-pow((fract(x + 0.37) - 0.5) * 26.0, 2.0)); beat = 0.15 * beat + 1.1 * surge; }

    if (material == 4) { // Gills: light comes in waves from between soft folds.
        float along = uv.y, across = abs(uv.x - 0.5) * 2.0, fold = 0.5 + 0.5 * sin(along * 88.0 + across * 2.5 + 1.2 * sin(time * 1.3 + phase));
        float breath = 0.55 + 0.45 * sin(time * (1.5 + 1.6 * charge) + phase - along * 5.0), rim = smoothstep(1.0, 0.45, across) * smoothstep(0.0, 0.08, along) * smoothstep(1.0, 0.92, along);
        float grain = noise(vec3(along * 3.0, uv.x * 0.8 - time * 0.12, 0.3));
        glow = mix(vec3(0.0, 0.16, 0.15), vec3(0.22, 2.9, 2.35), fold * fold * (0.35 + 0.9 * grain)) * (0.25 + 0.75 * rim) * (0.45 + 0.75 * breath + 0.6 * charge);
        finalColor = finish(glow, worldPos);
        return;
    }
    if (material == 5) { // Panels of the ring: bright threads in them, and a pulse that runs around.
        float along = uv.y, s = (uv.x - 0.5) * 2.0, wide = abs(s), chase = pow(0.5 + 0.5 * cos(around - time * 1.9 + phase), 6.0) + pow(0.5 + 0.5 * cos(around * 2.0 + time * 1.1), 12.0) * 0.5;
        float braid = exp(-abs(s - 0.55 * sin(along * 15.0 + time * 0.8)) * 7.0) + exp(-abs(s + 0.55 * sin(along * 15.0 + time * 0.8)) * 7.0) + 0.8 * thread(along * 9.0, s, look.g);
        float edge = smoothstep(1.0, 0.7, wide) * smoothstep(0.0, 0.07, along) * smoothstep(1.0, 0.93, along);
        glow = (vec3(0.70, 0.17, 0.010) + vec3(3.2, 1.25, 0.16) * braid) * (0.55 + 2.2 * chase) * edge + vec3(0.02, 0.008, 0.0);
        finalColor = finish(glow, worldPos);
        return;
    }

    if (material == 2) { // The eye: a burning slit that widens and brightens as the weapon charges.
        float across = abs(uv.x - 0.5) * 2.0, high = uv.y, wander = 0.16 * sin(time * 0.9 + phase) + 0.07 * sin(time * 2.3 + phase);
        float ends = smoothstep(0.0, 0.18, high) * smoothstep(1.0, 0.82, high);
        float pupil = exp(-pow((uv.x - 0.5 - wander * 0.35) / (0.055 + 0.11 * charge), 2.0)), fibre = texture(armour, vec2(uv.x * 0.6, uv.y * 0.25 + time * 0.01)).r;
        float power = 0.75 + 0.25 * sin(time * 2.1 + phase) + 3.2 * charge * charge + 5.0 * flash;
        glow = (vec3(1.4, 0.035, 0.012) * (0.25 + 1.8 * fibre) * (1.0 - across * 0.75) + vec3(3.4, 1.15, 0.45) * pupil) * ends * power;
        finalColor = finish(glow + vec3(0.02, 0.0, 0.0), worldPos);
        return;
    }
    if (material == 3) { // Inside the engines.
        float deep = uv.y, crack = texture(armour, vec2(uv.x * 2.0, uv.y * 0.6 - time * 0.15)).r;
        glow = mix(vec3(0.75, 0.02, 0.01), vec3(5.0, 1.3, 0.55), smoothstep(0.25, 1.0, deep)) * (0.55 + 2.2 * crack) * (0.85 + 0.15 * sin(time * 31.0 + uv.x * 12.0));
        if (breed == 3) glow *= 0.55 + 1.6 * charge + 3.0 * flash;
        finalColor = finish(glow, worldPos);
        return;
    }
    if (material == 8) { // Cracks and slits, with embers in them. They flare when the weapon charges.
        float slit = pow(0.5 + 0.5 * cos(uv.x * 25.13), 1.5), ember = noise(vec3(uv * vec2(1.3, 0.7), time * 0.16 + look.g)), hot = smoothstep(0.25, 0.75, ember);
        glow = mix(vec3(0.30, 0.010, 0.006), vec3(4.2, 0.55, 0.16), hot * slit) * (0.45 + 0.75 * beat + 1.6 * charge * charge + 2.0 * flash);
        finalColor = finish(glow, worldPos);
        return;
    }
    vec2 p = uv * (red ? 1.0 : 0.5) + look.g * vec2(0.37, 0.71); // Larger ships have larger plates.
    vec3 skin = texture(armour, p).rgb;
    // The picture doubles as relief.
    vec3 px = dFdx(worldPos), py = dFdy(worldPos); vec2 ux = dFdx(p), uy = dFdy(p); float det = ux.x * uy.y - ux.y * uy.x;
    if (abs(det) > 1e-12) {
        vec3 t = normalize((px * uy.y - py * ux.y) * sign(det)), b = normalize((py * ux.x - px * uy.x) * sign(det)); vec2 lean = texture(relief, p).rg - 0.50196;
        n = normalize(n - (t * lean.x + b * lean.y) * (material == 0 ? 5.5 : 3.0));
    }
    float high = breed == 1 ? radiusAt(worldPos) - PLANET : 1e6, wet = breed == 1 ? 1.0 : 0.0; // Metres above the waves.
    vec3 q = transpose(axes) * (worldPos - offset);
    if (wet > 0.0 && high > 0.0) { // Water runs down the hull in films.
        float a = noise(vec3(q.xz * 0.022, q.y * 0.010 + time * 0.10)), c = noise(vec3(q.zx * 0.05 + 0.4, q.y * 0.022 + time * 0.17));
        n = normalize(n + (vec3(a, c, a * c * 2.0) - 0.5) * 0.28);
    }
    float facing = clamp(dot(n, view), 0.0, 1.0), rim = 1.0 - facing;
    vec3 level = vec3(dot(n, vec3(1.0, 0.0, 0.0)), dot(n, up), dot(n, vec3(0.0, 0.0, 1.0))), around = reflect(-view, n);
    float sky = smoothstep(-0.35, 0.45, dot(around, up));
    if (material == 6) { // The links of a track, which run as it drives.
        float link = uv.y * 0.72 - travel * 0.72, f = fract(link), pad = smoothstep(0.06, 0.16, f) * smoothstep(0.94, 0.84, f), ridge = exp(-pow((f - 0.5) * 9.0, 2.0)), wide = abs(uv.x - 0.5) * 2.0;
        float guide = smoothstep(0.02, 0.06, abs(wide - 0.55)), wear = bright(vec2(uv.x * 0.5, floor(link) * 0.137 + f * 0.1));
        color = vec3(0.030, 0.028, 0.034) * (0.25 + pad) * (0.6 + 1.6 * wear) * (0.5 + 0.5 * guide) + vec3(0.16, 0.14, 0.15) * ridge * pad * wear;
        n = normalize(n + normalize(axes[2]) * (f - 0.5) * 0.5 * pad); gloss = 40.0; shine = 0.45 * pad;
        glow = vec3(0.55, 0.018, 0.008) * (1.0 - pad) * (0.25 + beat) * 0.6;
    } else if (material == 7) { // Wheels: dark steel with spokes, and a red hub.
        float a = uv.x * 6.2831853 + travel * 0.36, spoke = smoothstep(0.1, 0.5, cos(a * 5.0)), rimmed = smoothstep(0.30, 0.22, uv.y);
        color = vec3(0.035, 0.032, 0.040) * (0.5 + 0.9 * max(spoke, rimmed)) * (0.6 + 2.0 * bright(uv * 0.6 + look.g));
        glow = vec3(1.5, 0.05, 0.02) * smoothstep(0.90, 0.98, uv.y) * (0.4 + beat); gloss = 50.0; shine = 0.5;
    } else if (material == 1) { // Wet sinew.
        float fibre = 0.5 + 0.5 * sin(uv.x * 44.0 + 6.0 * skin.g + uv.y * 3.0);
        color = mix(vec3(0.060, 0.008, 0.014), vec3(0.34, 0.040, 0.060), fibre * 0.55 + 0.45 * bright(p * 1.7) * 3.0);
        glow = (breed == 1 ? vec3(0.02, 0.55, 0.48) : breed == 2 ? vec3(1.0, 0.16, 0.02) : vec3(0.85, 0.030, 0.018)) * (0.05 + 0.75 * beat + 0.8 * charge) * smoothstep(0.62, 0.98, fibre) * 0.45;
        gloss = 90.0; shine = 0.65;
    } else { // Armour. Its colour depends on the angle it is seen from, like oil on water.
        color = skin * skin * 1.5 + vec3(0.006, 0.005, 0.010);
        float film = rim * 1.15 + 0.55 * look.g + 0.10 * sin(local.z * 0.45 + local.x * 0.3) + bright(p * 0.5) * 1.1 + 0.03 * time * 0.3;
        vec3 hue = 0.5 + 0.5 * cos(6.2831853 * (film * vec3(1.0, 1.0, 1.0) + vec3(0.08, 0.42, 0.78)));
        if (breed == 1) hue = mix(hue, vec3(0.10, 0.78, 0.74), 0.42) * vec3(0.78, 1.05, 1.05); // Like mother-of-pearl: turquoise and violet.
        else hue = mix(hue, vec3(0.42, 0.16, 1.0), 0.27) * vec3(0.85, 0.80, 1.15); // Mostly purple and blue, with flashes of green.
        float patches = smoothstep(0.42, 0.70, textureLod(cloudNoise, local * 0.035 + look.g, 0.0).g); // Oily where it has been polished.
        float fresnel = 0.05 + 0.10 * patches + 0.85 * pow(rim, 3.2);
        color += hue * (0.012 + 0.24 * patches * smoothstep(0.06, 0.28, bright(p)));
        color = mix(color, vec3(0.42, 0.34, 0.46), look.r * look.r * 0.40); // Worn edges.
        glow = hue * fresnel * (skyTint * 1.1 * sky + sunTint * 0.06 * sunlight) * 0.62;
        float vein = texture(relief, p).b;
        glow += veinTint * vein * ((breed == 1 ? 0.28 : 0.10) + 1.25 * beat + (red ? 1.6 : 0.5) * charge);
        if (breed == 2) color *= 0.60;
        if (breed == 2) glow += vec3(3.4, 1.7, 0.45) * surge * thread(local.z * 0.35, sin(atan(local.y, local.x) * 2.0 + 0.7 * look.g) * 1.1, look.g);
        gloss = 70.0; shine = 0.10 + 0.5 * patches * bright(p) * 2.0;
    }
    if (wet > 0.0) { // Darker, and it mirrors the sky and the sun.
        color *= 0.62; gloss = material == 1 ? 120.0 : 260.0; shine += 1.1;
        glow += skyTint * mix(vec3(0.25, 0.42, 0.46), vec3(1.5, 1.6, 1.6), sky) * (0.03 + 0.97 * pow(rim, 5.0)) * 0.55 * step(0.0, high);
        glow += vec3(0.03, 0.60, 0.52) * exp(-abs(high) * 0.30) * 0.10 * (1.0 + charge); // The gills shine on the water.
    }
    float direct = max(dot(n, sunDir), 0.0) * sunlight, open = 0.45 + 0.55 * smoothstep(-0.8, 0.8, level.y);
    vec3 result = color * (lightOn(level, sunDir, direct, open) + skyTint * 0.35);
    vec3 middle = normalize(view + sunDir);
    result += sunTint * pow(max(dot(n, middle), 0.0), gloss) * shine * sunlight * smoothstep(0.0, 0.1, dot(n, sunDir));
    // The gathering plasma lights up the blades.
    vec3 from = muzzle - local; float near = 1.0 / (1.0 + dot(from, from) * 0.030);
    if (breed == 2) { // The ring shines on the spine, and the planet from below.
        vec3 inner = normalize(transpose(axes) * n);
        result += (color + 0.04) * vec3(1.3, 0.48, 0.06) * exp(-pow((local.z + 67.0) / 13.0, 2.0)) * (0.35 + 0.65 * max(dot(inner.xy, normalize(local.xy + 0.001)), 0.0));
        result += color * vec3(0.16, 0.30, 0.50) * max(-level.y, 0.0) * smoothstep(-0.1, 0.4, dot(up, sunDir)) * outInSpace();
    }
    if (breed == 1) {
        if (high < 0.0) result += color * sunTint * 3.2 * caustics(flatOf(worldPos) + high * 0.4) * max(level.y + 0.35, 0.0) * exp(high * 0.02) * sunlight + (color + 0.01) * lampOn(worldPos, n, lampAt - worldPos);
        // Foam clings to the hull at the water line.
        float line = high - 1.8 * (noise(vec3(q.xz * 0.05, time * 0.22)) - 0.25), lace = noise(vec3(q.xz * 0.19, time * 0.15 + q.y * 0.1));
        result = mix(result, vec3(0.82, 0.90, 0.92) * (skyTint * 0.9 + sunTint * 0.35 * sunlight), smoothstep(1.3, 0.0, line) * smoothstep(-1.3, -0.1, high) * smoothstep(0.30, 0.62, lace + 0.25 * smoothstep(0.8, 0.0, line)) * 0.85);
    }
    if (red) result += (color + 0.05) * vec3(5.0, 0.75, 1.5) * near * (charge * charge * 0.8 + flash * 2.0) * (0.35 + 0.65 * max(dot(transpose(axes) * n, normalize(from)), 0.0));
    finalColor = finish(result + glow, worldPos);
}
)";

const char* const PLASMA_VERTEX_SHADER = "#version 330\n" SCENE_GLSL R"(
in vec3 vertexPosition;
uniform vec3 offset, sideways, upwards;
out vec3 worldPos;
out vec2 at;
void main() { at = vertexPosition.xy; worldPos = offset + sideways * at.x + upwards * at.y; gl_Position = project(worldPos); }
)";
const char* const PLASMA_FRAGMENT_SHADER = "#version 330\n" SCENE_GLSL FINISH_GLSL R"(
in vec3 worldPos;
in vec2 at;
uniform int kind;      // 0 ball, 1 arc from a blade, 2 exhaust, 3 plain glow, 4 amber arc, 5 turquoise glow, 6 amber glow, 7 rocket flame.
uniform float power;
uniform float seed;
out vec4 finalColor;
float wave(float x, float s) { return textureLod(cloudNoise, vec3(x * 0.21, s * 0.37 + floor(time * 18.0) * 0.137, seed), 0.0).g - 0.5; }
void main() {
    vec3 light = vec3(0.0); float d = length(at);
    if (kind == 0) {
        float a = atan(at.y, at.x), swirl = textureLod(cloudNoise, vec3(at * 0.35 / (0.35 + d) + vec2(cos(time * 2.0), sin(time * 1.7)) * 0.08, time * 0.23 + seed), 0.0).g;
        float core = exp(-d * d * 22.0), shell = exp(-pow((d - 0.42 - 0.05 * sin(a * 5.0 + time * 9.0)) * 9.0, 2.0)) * smoothstep(0.35, 0.8, swirl);
        light = vec3(5.0, 3.1, 2.7) * core + vec3(2.6, 0.22, 0.55) * shell + vec3(1.1, 0.06, 0.16) * exp(-d * 4.2) * (0.5 + swirl);
        light *= smoothstep(1.0, 0.7, d);
    } else if (kind == 1 || kind == 4) {
        float x = at.y * 0.5 + 0.5, hold = x * (1.0 - x) * 4.0, off = at.x - (wave(x * 3.0, 1.0) * 1.5 + wave(x * 9.0, 2.0) * 0.5) * hold;
        light = vec3(3.4, 1.4, 1.9) * exp(-abs(off) * 42.0) + vec3(1.2, 0.08, 0.26) * exp(-abs(off) * 9.0);
        if (kind == 4) light = vec3(3.6, 2.1, 0.75) * exp(-abs(off) * 42.0) + vec3(1.2, 0.42, 0.04) * exp(-abs(off) * 9.0);
        light *= smoothstep(1.0, 0.8, abs(at.x)) * step(0.35, fract(seed * 7.1 + floor(time * 18.0) * 0.618));
    } else if (kind == 2) {
        float x = at.y * 0.5 + 0.5, wide = mix(0.75, 0.12, x), flow = textureLod(cloudNoise, vec3(at.x * 0.3, x * 0.5 - time * 0.9, seed), 0.0).g;
        light = mix(vec3(3.2, 0.75, 0.35), vec3(0.9, 0.03, 0.02), smoothstep(0.0, 0.5, x)) * exp(-pow(at.x / wide, 2.0) * 4.0) * pow(1.0 - x, 1.6) * (0.55 + flow);
    } else if (kind == 7) { // Shock waves stand in the flame.
        float x = at.y * 0.5 + 0.5, wide = mix(0.62, 0.10, pow(x, 0.7)), flow = textureLod(cloudNoise, vec3(at.x * 0.3, x * 0.9 - time * 1.3, seed), 0.0).g;
        float knots = pow(0.5 + 0.5 * cos(x * 62.0 - 1.0), 5.0) * exp(-x * 4.5), core = exp(-pow(at.x / (wide * 0.30), 2.0)), edge = exp(-pow(at.x / wide, 2.0) * 3.0);
        light = (vec3(1.5, 0.10, 0.05) * edge * (0.45 + flow) + vec3(4.2, 1.9, 1.1) * core * (0.45 + 1.5 * knots)) * pow(1.0 - x, 1.5) * smoothstep(0.0, 0.02, x);
    } else light = (kind == 5 ? vec3(0.03, 0.80, 0.68) : kind == 6 ? vec3(1.1, 0.40, 0.04) : vec3(1.3, 0.06, 0.04)) * exp(-d * d * 5.0) * smoothstep(1.0, 0.6, d);
    if (camRadius > PLANET && camRadius < PLANET + 20000.0) light *= smoothstep(-0.5, 5.0, radiusAt(worldPos) - PLANET); // Fades towards the sea, instead of being cut off by it.
    finalColor = finishGlow(light * power, worldPos);
}
)";
} // namespace

Vector3 Reaper::up() const {
    const Vector3 right{-std::cos(yaw), 0, -std::sin(yaw)};
    return Vector3Add(Vector3Scale(Vector3CrossProduct(right, forward()), std::cos(roll)), Vector3Scale(right, std::sin(roll)));
}
Pose Reaper::pose() const {
    const Vector3 y = toFloat(frame.toPlanet(up())), z = toFloat(frame.toPlanet(forward())), x = Vector3CrossProduct(y, z);
    return {place, QuaternionFromMatrix({x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1})};
}
Vec3d Reaper::at(Vector3 p) const {
    const Vector3 y = up(), z = forward(), x = Vector3CrossProduct(y, z);
    return place + frame.toPlanet(Vector3Scale(Vector3Add(Vector3Add(Vector3Scale(x, p.x), Vector3Scale(y, p.y)), Vector3Scale(z, p.z)), size()));
}
Swimmer Reaper::swimmer() const {
    Swimmer s;
    s.middle = place;
    s.forward = frame.toPlanet({-std::sin(yaw), 0, std::cos(yaw)});
    s.velocity = frame.toPlanet(Vector3Scale(forward(), speed));
    s.curve = turn / std::max(speed, 10.0f);
    for (int i = 0; i < 2; ++i) {
        const float x = i ? 1.0f : -1.0f;
        s.bows[i] = at({LeviathanBuilder::TIP.x * x, LeviathanBuilder::TIP.y, LeviathanBuilder::TIP.z - 2});
        s.shoulders[i] = at({24.5f * x, -4, 8});
        s.jets[i] = at({LeviathanBuilder::NOZZLE.x * x, LeviathanBuilder::NOZZLE.y, LeviathanBuilder::NOZZLE.z - 4});
    }
    return s;
}
float Reaper::size() const { return kindOf(*this).size; }
float Reaper::radius() const { return kindOf(*this).radius; }
double Reaper::sight() const { return kindOf(*this).sight; }
const char* Reaper::name() const { return kindOf(*this).name; }

ReaperModel::ReaperModel() : skin(SKIN_VERTEX_SHADER, SKIN_FRAGMENT_SHADER, "the Reapers"), plasma(PLASMA_VERTEX_SHADER, PLASMA_FRAGMENT_SHADER, "plasma") {
    // Pictures and models do not depend on each other, so they are made at the same time. Then they go to the graphics card.
    const std::string folder = std::string(GetApplicationDirectory()) + "assets/";
    Image pictures[BREEDS]{}, reliefs[BREEDS]{};
    parallelFor(BREEDS * 2, [&](int i) {
        const int b = i / 2;
        if (i % 2) { body[b] = b == 0 ? ReaperBuilder().build() : b == 1 ? LeviathanBuilder().build() : EclipseBuilder().build(); return; }
        pictures[b] = LoadImage((folder + KINDS[b].picture).c_str());
        if (!pictures[b].data) return;
        ImageFormat(&pictures[b], PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        reliefs[b] = reliefOf(pictures[b], Breed(b));
    });
    for (int b = 0; b < BREEDS; ++b) {
        if (!pictures[b].data) throw std::runtime_error("Could not load " + folder + KINDS[b].picture);
        armour[b] = LoadTextureFromImage(pictures[b]);
        relief[b] = LoadTextureFromImage(reliefs[b]);
        UnloadImage(pictures[b]);
        UnloadImage(reliefs[b]);
        for (Texture2D* t : {&armour[b], &relief[b]}) {
            GenTextureMipmaps(t);
            SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR);
            SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_8X);
            SetTextureWrap(*t, TEXTURE_WRAP_REPEAT);
        }
        UploadMesh(&body[b], false);
    }
    SolidBuilder b;
    b.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, WHITE);
    card = b.upload();
}
ReaperModel::~ReaperModel() {
    for (int b = 0; b < BREEDS; ++b) { UnloadMesh(body[b]); UnloadTexture(armour[b]); UnloadTexture(relief[b]); }
    UnloadMesh(card);
}

void ReaperModel::draw(const Reaper& r, const SceneView& view, const AtmosphereRenderer& air) const {
    const Vector3 at = view.relative(r.place);
    if (Vector3Length(at) > r.sight() || !view.sees(at, r.radius())) return;
    const auto axis = [&](Vector3 v) { return Vector3Scale(view.frame.toLocal(r.frame.toPlanet(v)), r.size()); };
    const Vector3 y = r.up(), z = r.forward();
    air.apply(skin, view);
    skin.set("axes", axis(Vector3CrossProduct(y, z)), axis(y), axis(z));
    skin.set("offset", at);
    skin.set("breed", int(r.breed));
    skin.set("phase", r.phase);
    skin.set("charge", std::max(r.charge, r.load));
    skin.set("muzzle", GUNS[int(r.breed)].muzzle);
    skin.set("flash", r.flash);
    skin.set("sunlight", r.sunlight);
    skin.texture("armour", 0, armour[int(r.breed)].id);
    skin.texture("relief", 1, relief[int(r.breed)].id);
    glDisable(GL_CULL_FACE);
    drawVertices(body[int(r.breed)]);
    glEnable(GL_CULL_FACE);
}

void ReaperModel::beginParts(const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(skin, view);
    skin.set("breed", 3);
    skin.texture("armour", 0, armour[0].id);
    skin.texture("relief", 1, relief[0].id);
    glDisable(GL_CULL_FACE);
}
void ReaperModel::drawPart(const Mesh& mesh, Vector3 offset, Vector3 x, Vector3 y, Vector3 z, Vector3 muzzle, float phase, float charge, float flash, float sunlight, float travel) const {
    skin.set("axes", x, y, z);
    skin.set("offset", offset);
    skin.set("muzzle", muzzle);
    skin.set("phase", phase);
    skin.set("charge", charge);
    skin.set("flash", flash);
    skin.set("sunlight", sunlight);
    skin.set("travel", travel);
    drawVertices(mesh);
}
void ReaperModel::endParts() const { glEnable(GL_CULL_FACE); }

void ReaperModel::bendLight(const std::vector<Reaper>& pack, SceneView& view) {
    float nearest = 12000;
    for (const Reaper& r : pack) {
        if (r.breed != Breed::Eclipse) continue;
        const Vector3 ring = view.relative(r.at({0, 0, EclipseBuilder::RING_Z}));
        if (Vector3Length(ring) >= nearest) continue;
        nearest = Vector3Length(ring);
        view.lensAt = ring;
        view.flameFrom = view.relative(r.at({0, 0, EclipseBuilder::TAIL}));
        view.flameTo = view.relative(r.at({0, 0, EclipseBuilder::TAIL - 60}));
        view.lensRadius = EclipseBuilder::RING_RADIUS * r.size();
    }
}

void ReaperModel::beginGlow(const SceneView& view, const AtmosphereRenderer& air) const { air.apply(plasma, view); seen = &view; }
void ReaperModel::ball(Vec3d place, float size, float power, int kind, float seed) const {
    const Vector3 at = seen->relative(place);
    if (!seen->sees(at, size)) return;
    plasma.set("kind", kind); plasma.set("power", power); plasma.set("seed", seed);
    plasma.set("offset", at); plasma.set("sideways", Vector3Scale(seen->right, size)); plasma.set("upwards", Vector3Scale(seen->up, size));
    drawVertices(card);
}
void ReaperModel::ribbon(Vec3d from, Vec3d to, float width, float power, int kind, float seed) const { // Along a line, turned to the viewer.
    const Vector3 a = seen->relative(from), b = seen->relative(to), half = Vector3Scale(Vector3Subtract(b, a), 0.5f), at = Vector3Add(a, half);
    const Vector3 side = Vector3Normalize(Vector3CrossProduct(half, at));
    plasma.set("kind", kind); plasma.set("power", power); plasma.set("seed", seed);
    plasma.set("offset", at); plasma.set("sideways", Vector3Scale(side, width)); plasma.set("upwards", half);
    drawVertices(card);
}

void ReaperModel::drawGlow(const std::vector<Reaper>& pack, const std::vector<PlasmaBolt>& bolts, const SceneView& view, const AtmosphereRenderer& air) const {
    beginGlow(view, air);
    for (const Reaper& r : pack) {
        const Vector3 at = view.relative(r.place);
        if (Vector3Length(at) > r.sight() || !view.sees(at, r.radius() * 2)) continue;
        const float seed = r.phase * 0.13f;
        if (r.breed == Breed::Leviathan) {
            for (const float s : {-1.0f, 1.0f}) {
                const Vector3 n{LeviathanBuilder::NOZZLE.x * s, LeviathanBuilder::NOZZLE.y, LeviathanBuilder::NOZZLE.z};
                ribbon(r.at(n), r.at(Vector3Add(n, {0, 0, -10 - r.speed * 0.16f})), 5.5f, 0.9f, 2, seed + s * 0.3f);
                ball(r.at(Vector3Add(n, {0, 0, -0.5f})), 12, 0.40f, 3, seed);
                ball(r.at({27 * s, -3, 9}), 17, 0.09f + 0.08f * r.charge, 5, seed); // The gills.
            }
            ball(r.at({0, 4.8f, 14.5f}), 5, 0.05f + 0.12f * r.charge, 3, seed);
            if (r.load > 0.02f || r.flash > 0.02f) ball(r.at(GUNS[1].muzzle), 3 + 10 * r.load + 14 * r.flash, 0.3f + 0.8f * r.load + r.flash, 0, seed);
            continue;
        }
        if (r.breed == Breed::Eclipse) {
            for (int i = 0; i < 3; ++i) {
                const Vector3 n = EclipseBuilder::NOZZLES[i];
                ribbon(r.at(n), r.at(Vector3Add(n, {0, 0, -48 - 0.05f * r.speed})), 15, 1.1f, 7, seed + float(i) * 0.31f);
                ball(r.at(Vector3Add(n, {0, 0, -1})), 30, 0.55f, 3, seed);
            }
            ball(r.at(EclipseBuilder::EYE_AT), 16 + 20 * r.load, 0.16f + 0.5f * r.load, 3, seed);
            if (r.load > 0.02f || r.flash > 0.02f) ball(r.at(GUNS[2].muzzle), 10 + 40 * r.load + 60 * r.flash, 0.3f + 0.9f * r.load + r.flash, 0, seed);
            const float spin = std::fmod(view.time * 0.30f, 2 * PI), t = std::floor(view.time * 1.7f); // The ring turns as in the shader.
            for (int i = 0; i < EclipseBuilder::SEGMENTS; ++i) {
                const float a = spin + (float(i) + 0.5f) * 2 * PI / float(EclipseBuilder::SEGMENTS);
                const Vector3 on{std::cos(a) * EclipseBuilder::RING_RADIUS, std::sin(a) * EclipseBuilder::RING_RADIUS, EclipseBuilder::RING_Z};
                ball(r.at(on), 22, 0.16f, 6, seed);
                // Now and then lightning jumps from a part of the ring to the spine.
                const float luck = std::fabs(std::fmod(std::sin(t * 12.9898f + float(i) * 78.233f) * 43758.5453f, 1.0f));
                if (luck > 0.62f) ribbon(r.at(Vector3Multiply(on, {0.93f, 0.93f, 1})), r.at({on.x * 0.30f, on.y * 0.30f, on.z + (luck - 0.8f) * 60}), 9, 0.9f, 4, seed + luck);
            }
            continue;
        }
        for (const float s : {-1.0f, 1.0f}) {
            const Vector3 n{ReaperBuilder::NOZZLE.x * s, ReaperBuilder::NOZZLE.y, ReaperBuilder::NOZZLE.z};
            ribbon(r.at(n), r.at(Vector3Add(n, {0, 0, -9 - 12 * r.speed / 260})), 2.9f, 1, 2, seed + s * 0.3f);
            ball(r.at(Vector3Add(n, {0, 0, -0.5f})), 8, 0.5f, 3, seed);
        }
        ball(r.at({0, 3.6f, 12.4f}), 3.5f + 3 * r.charge, 0.16f + 0.35f * r.charge * r.charge + r.flash, 3, seed); // Around the eye.
        if (r.charge > 0.02f || r.flash > 0.02f) {
            ball(r.at(ReaperBuilder::MUZZLE), 2 + 6.0f * r.charge + 9 * r.flash, 0.25f + 0.7f * r.charge + r.flash, 0, seed);
            for (const float s : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) {
                const Vector3 from = Vector3Lerp({ReaperBuilder::TIP.x * s, ReaperBuilder::TIP.y, ReaperBuilder::TIP.z - 1}, {10.2f * s, -2.2f, 31.0f}, float(i) / 2);
                ribbon(r.at(from), r.at(ReaperBuilder::MUZZLE), 2.2f, r.charge * 0.9f, 1, seed + float(i) * 0.31f + s);
            }
        }
    }
    for (const PlasmaBolt& b : bolts) {
        const Vec3d back = toDouble(Vector3Normalize(b.velocity)) * -60;
        ribbon(b.place, b.place + back * double(b.size), 3.5f * b.size, 1.4f, 2, b.age);
        ball(b.place, 9 * b.size, 1.6f, 0, b.age);
    }
}

ReaperPack::ReaperPack(const TerrainSystem& t, uint32_t seed, Vec3d start, Vec3d heading) : terrain(t), random(seed + 4242) {
    const Vec3d home = normalize(start), side = cross(home, heading);
    const double ahead[INTERCEPTORS] = {2300, 6500, -5000}, across[INTERCEPTORS] = {700, -5200, 4200};
    for (int i = 0; i < INTERCEPTORS; ++i) {
        Reaper r;
        const Vec3d up = normalize(home + (heading * ahead[i] + side * across[i]) * (1 / PLANET_RADIUS));
        r.home = home;
        r.place = up * (PLANET_RADIUS + terrain.clearAt(up) + CLEARANCE);
        r.frame = LocalFrame::at(r.place, i == 0 ? side * -1 : heading);
        r.phase = float(i) * 2.1f;
        r.wait = 5 + 4 * float(i);
        newGoal(r);
        pack.push_back(r);
    }
    for (int i = 0; i < LEVIATHANS; ++i) {
        Reaper r;
        r.breed = Breed::Leviathan;
        r.place = home * PLANET_RADIUS;
        if (!findSea(r, heading)) break; // Hardly possible: a world without a sea.
        r.phase = 1.3f + float(i) * 2.7f;
        r.speed = 40;
        r.wait = 30 + 20 * float(i);
        newGoal(r);
        pack.push_back(r);
    }
    for (int i = 0; i < ECLIPSES; ++i) {
        Reaper r;
        r.breed = Breed::Eclipse;
        r.home = i == 0 ? normalize(home + heading * (WATCH / PLANET_RADIUS)) : normalize(home * -0.3 + side * 0.8 + heading * 0.4);
        r.place = r.home * (PLANET_RADIUS + ORBIT + 6000 * i);
        r.frame = LocalFrame::at(r.place, heading);
        r.speed = 260;
        r.phase = 0.7f + float(i) * 1.9f;
        newGoal(r);
        pack.push_back(r);
    }
    before = pack;
}

// Looks for deep water as near to the start as possible, rather ahead than behind, and away from the other Leviathans.
bool ReaperPack::findSea(Reaper& r, Vec3d heading) {
    const LocalFrame f = LocalFrame::at(r.place, heading);
    double best = 1e18;
    for (int i = 0; i < 6000; ++i) {
        const double a = i * 2.39996323, away = 1600 + 3.2 * std::pow(double(i), 1.35), cost = away * (1.5 - std::cos(a));
        if (cost >= best) continue;
        const Vec3d up = normalize(f.y + (f.x * std::sin(a) + f.z * std::cos(a)) * (away / PLANET_RADIUS));
        bool good = std::fabs(up.y) < 0.86; // Not where the sea is frozen.
        for (const Reaper& other : pack) if (other.breed == Breed::Leviathan && length(other.home - up) * PLANET_RADIUS < 9000) good = false;
        for (int k = -1; k < 8 && good; ++k) {
            const double b = k * PI / 4, d = k < 0 ? 0 : 1300;
            good = terrain.roughFloorAt(up + (f.x * std::sin(b) + f.z * std::cos(b)) * (d / PLANET_RADIUS)) < -75;
        }
        if (!good) continue;
        best = cost;
        r.home = up;
    }
    if (best > 1e17) return false;
    r.place = r.home * (PLANET_RADIUS + FLOATING);
    r.frame = LocalFrame::at(r.place, heading);
    return true;
}

void ReaperPack::newGoal(Reaper& r) {
    std::uniform_real_distribution<double> part(-1, 1);
    const LocalFrame f = LocalFrame::at(r.home, northAt(r.home));
    const double roam = r.breed == Breed::Leviathan ? SEA_ROAM : r.breed == Breed::Eclipse ? PLANET_RADIUS : ROAM;
    for (int i = 0; i < 60; ++i) {
        r.goal = normalize(r.home + (f.x * part(random) + f.z * part(random)) * (roam / PLANET_RADIUS));
        if (length(r.goal - normalize(r.place)) * PLANET_RADIUS < 2500) continue;
        if (r.breed != Breed::Leviathan || terrain.roughFloorAt(r.goal) < DEEP_ENOUGH * 1.5) return;
    }
}

void ReaperPack::step(PhysicsWorld& physics, PlasmaFire& fire, const Prey& prey, float dt) {
    const Vec3d ship = prey.place;
    before = pack;
    bool watching = false;
    for (Reaper& r : pack) {
        if (r.breed == Breed::Interceptor) { follow(r, prey); fly(r, prey, dt); }
        else if (r.breed == Breed::Leviathan) swim(r, ship, prey.there, dt);
        else orbit(r, !std::exchange(watching, true), ship, dt);
        shoot(r, fire, prey, dt);
        touch(r, physics, ship);
        const float light = r.breed == Breed::Eclipse ? 1.0f : terrain.sunlightAt(r.place); // Up there only the planet can be in the way, and the shader knows.
        r.sunlight += (light - r.sunlight) * (1 - std::exp(-4 * dt));
    }
}

// The sky is large. An interceptor that has lost the ship turns up again at the edge of its sight.
void ReaperPack::follow(Reaper& r, const Prey& prey) {
    if (!prey.there || nearMoon(prey.place) || altitudeOf(prey.place) > CHASE_CEILING || length(r.place - prey.place) < LOST) return;
    const double a = std::uniform_real_distribution<double>(-2.6, 2.6)(random), away = 15000;
    const LocalFrame f = LocalFrame::at(prey.place, length(prey.velocity) > 1 ? prey.velocity : northAt(prey.place));
    r.home = normalize(prey.place);
    const Vec3d up = normalize(r.home + (f.x * std::sin(a) + f.z * std::cos(a)) * (away / PLANET_RADIUS));
    r.place = up * (PLANET_RADIUS + terrain.roughHeightAt(up) + CLEARANCE * 2);
    r.frame = LocalFrame::at(r.place, prey.place - r.place);
    r.yaw = r.pitch = r.roll = 0;
    r.reload = 8;
    r.burst = 0;
    newGoal(r);
    before[size_t(&r - pack.data())] = r;
}

void ReaperPack::fly(Reaper& r, const Prey& prey, float dt) {
    const Vec3d up = normalize(r.place), ship = prey.place;
    if (length(r.goal - up) * PLANET_RADIUS < 900) newGoal(r);
    const double away = length(ship - r.place), shipHeight = altitudeOf(ship), shipSpeed = length(prey.velocity);
    // After a few shots it breaks off for a while. Then it comes back.
    r.wait -= dt;
    if (r.burst >= 3) { r.burst = 0; r.wait = 14 + 10 * std::uniform_real_distribution<float>(0, 1)(random); newGoal(r); }
    r.hunting = prey.there && r.wait < 0 && away < CHASE_RANGE && shipHeight > 0 && shipHeight < CHASE_CEILING;
    // Turn towards the goal, or towards where the ship will be, and away from the ship and the others if they are too close.
    Vector3 to = r.frame.toLocal(r.goal - up);
    if (r.hunting) to = r.frame.toLocal(ship + prey.velocity * std::min(away / 700, 4.0) - r.place);
    const auto keepAway = [&](Vec3d other, double distance) {
        const Vec3d off = r.place - other; const double d = length(off);
        if (d > 1 && d < distance) to = Vector3Add(Vector3Scale(Vector3Normalize(to), float(d / distance)), Vector3Scale(r.frame.toLocal(off * (1 / d)), 1.5f));
    };
    keepAway(ship, 220);
    for (const Reaper& other : pack) if (&other != &r && other.breed == r.breed) keepAway(other.place, 500);
    const float turn = std::remainder(std::atan2(-to.x, to.z) - r.yaw, 2 * PI);
    const float agile = r.hunting ? TURN_RATE * 1.9f : TURN_RATE, rate = std::clamp(turn * (r.hunting ? 1.4f : 0.8f), -agile, agile);
    r.yaw += rate * dt;
    r.roll += (rate / TURN_RATE * 0.95f + 0.05f * std::sin(float(GetTime()) * 0.7f + r.phase) - r.roll) * (1 - std::exp(-1.6f * dt));
    // Stay above the highest ground of the next seconds.
    const Vec3d level = r.frame.toPlanet({-std::sin(r.yaw), 0, std::cos(r.yaw)});
    double highest = 0;
    for (int i = 0; i <= 8; ++i) highest = std::max(highest, terrain.clearAt(r.place + level * (i * 200.0)) - i * 45.0);
    double height = highest + CLEARANCE + 60 * std::sin(GetTime() * 0.21 + r.phase);
    if (r.hunting) height = std::max(shipHeight + 25 * std::sin(GetTime() * 0.5 + r.phase), highest + 60); // It comes down to the ship, or up.
    const float error = float(height - altitudeOf(r.place));
    const float wanted = std::clamp(error / (r.hunting ? 260.0f : 420.0f), -0.55f, 0.85f);
    r.pitch += (wanted - r.pitch) * (1 - std::exp(-1.3f * dt));
    // It is faster than a ship that only looks at the view, but not than one that runs away.
    const float pace = r.hunting ? std::clamp(float(shipSpeed * 0.85 + (away - 500) * 0.16), 130.0f, 520.0f) : 190 + 50 * std::sin(float(GetTime()) * 0.13f + r.phase);
    r.speed += (pace - 40 * r.charge - r.speed) * (1 - std::exp(-0.8f * dt));
    r.place = r.place + r.frame.toPlanet(Vector3Scale(r.forward(), r.speed * dt));
    const double floor = terrain.clearAt(r.place) + 45;
    if (altitudeOf(r.place) < floor) r.place = normalize(r.place) * (PLANET_RADIUS + floor);
    r.frame.moveTo(r.place);
}

// Gathers plasma between its blades or claws when the ship is in front of it, and lets go.
void ReaperPack::shoot(Reaper& r, PlasmaFire& fire, const Prey& prey, float dt) {
    const Gun& gun = GUNS[int(r.breed)];
    float& charge = r.breed == Breed::Interceptor ? r.charge : r.load; // The charge of a Leviathan is its excitement.
    r.flash *= std::exp(-4 * dt);
    r.reload -= dt;
    const Vec3d muzzle = r.at(gun.muzzle), off = prey.place - muzzle;
    const double away = length(off);
    if (r.breed == Breed::Eclipse) r.hunting = prey.there && altitudeOf(prey.place) > 30000 && !nearMoon(prey.place) && away < gun.range;
    const bool good = r.hunting && away < gun.range && away > 60 && dot(off, r.frame.toPlanet(r.forward())) > gun.ahead * away;
    if (charge <= 0) {
        if (!good || r.reload > 0 || !fire.mayCharge()) return;
        fire.charged();
    }
    charge = std::max(charge + (good ? 1 : -1) * dt / gun.chargeTime, 0.0f);
    if (charge < 1) return;
    fire.fire(muzzle, fire.aim(muzzle, prey, gun.speed), gun.speed, gun.damage, gun.size);
    charge = 0; r.flash = 1; ++r.burst;
    r.reload = gun.reload * (0.8f + 0.6f * fire.part());
}

void ReaperPack::swim(Reaper& r, Vec3d ship, bool prey, float dt) {
    const Vec3d up = normalize(r.place), off = ship - r.place;
    const double away = std::max(length(off), 1.0), shipHeight = altitudeOf(ship), here = altitudeOf(r.place);
    const bool hunting = away < HUNTS_WITHIN && shipHeight < 500 && terrain.floorAt(ship) < DEEP_ENOUGH && prey;
    r.hunting = hunting;
    r.charge += ((hunting ? 1.0f : 0.0f) - r.charge) * (1 - std::exp(-0.7f * dt));
    if (length(r.goal - up) * PLANET_RADIUS < 700) newGoal(r);
    if ((r.thinking -= dt) < 0) { // Looks ahead a few times per second, for a way where the sea stays deep.
        r.thinking = 0.2f;
        Vector3 to = r.frame.toLocal(hunting ? off * (1 / away) : r.goal - up);
        if (hunting && away < 420) // Circles around the ship.
            to = Vector3Add(Vector3Scale(Vector3Normalize(to), float(away / 420) - 0.5f), Vector3Scale(r.frame.toLocal(cross(up, off) * (1 / away)), 0.9f));
        const float wish = std::atan2(-to.x, to.z);
        float best = 1e9f;
        for (const float side : {0.0f, 0.35f, -0.35f, 0.8f, -0.8f, 1.4f, -1.4f, 2.2f, -2.2f, 3.1f}) {
            const float yaw = r.yaw + std::remainder(wish - r.yaw, 2 * PI) + side;
            const Vec3d ahead = r.frame.toPlanet({-std::sin(yaw), 0, std::cos(yaw)});
            float cost = std::fabs(side) + 0.15f * std::fabs(std::remainder(yaw - r.yaw, 2 * PI));
            const Vec3d across = cross(up, ahead);
            for (int i = 1; i <= 18; ++i) // As wide as it is, so that it does not miss a rock.
                if (const double floor = terrain.floorAt(r.place + ahead * (i * 62.0) + across * ((i % 3 - 1) * 26.0)); floor > DEEP_ENOUGH) cost += float(std::min(floor - DEEP_ENOUGH, 40.0)) * 0.008f * float(19 - i);
            if (cost < best) { best = cost; r.course = yaw; }
        }
    }
    const float rate = std::clamp(std::remainder(r.course - r.yaw, 2 * PI) * 0.6f, -0.20f, 0.20f);
    r.turn += (rate - r.turn) * (1 - std::exp(-1.1f * dt));
    r.yaw += r.turn * dt;
    const float t = float(std::fmod(GetTime(), 3600.0));
    r.roll += (r.turn * 1.1f + 0.035f * std::sin(t * 0.8f + r.phase) - r.roll) * (1 - std::exp(-1.5f * dt));

    // Now and then it dives, and it follows a ship under water.
    double floor = terrain.floorAt(r.place);
    for (const float d : {150.0f, 350.0f}) floor = std::max(floor, terrain.floorAt(r.place + r.frame.toPlanet(Vector3Scale(r.forward(), d))));
    if ((r.wait -= dt) < 0) { r.dived = !r.dived; r.wait = (r.dived ? 14.0f : 35.0f) + 14 * std::uniform_real_distribution<float>(0, 1)(random); }
    const bool below = floor < -75 && (hunting ? shipHeight < -18 : r.dived);
    const double wanted = below ? std::max(hunting ? std::min(shipHeight, -24.0) : -45.0, floor + 34) : FLOATING + 0.9 * std::sin(t * 0.9 + r.phase);
    const float error = float(wanted - here);
    r.pitch += (std::clamp(error / 75, -0.34f, 0.30f) + (below ? 0.0f : 0.020f * std::sin(t * 1.1f + r.phase)) - r.pitch) * (1 - std::exp(-1.5f * dt));
    const float speed = (hunting ? std::clamp(float(away - 300) * 0.16f, 48.0f, 125.0f) : 42.0f + 8 * std::sin(t * 0.13f + r.phase)) * (1 - 0.35f * std::min(std::fabs(r.turn) * 5, 1.0f));
    r.speed += (speed - r.speed) * (1 - std::exp(-0.5f * dt));
    r.place = r.place + r.frame.toPlanet(Vector3Scale(r.forward(), r.speed * dt));
    // Its weight does not let it leap out, and its fins stay off the ground.
    const double now = std::clamp(altitudeOf(r.place), std::min(terrain.floorAt(r.place) + 26, FLOATING), FLOATING + 3.5);
    r.place = normalize(r.place) * (PLANET_RADIUS + now);
    r.frame.moveTo(r.place);
    constexpr double ROOF = -7; // Here its back goes through the waves.
    if ((here < ROOF) != (now < ROOF)) plunges.push_back({r.at({0, 0, now < ROOF ? 0.0f : 20.0f}), r.frame.toPlanet(Vector3Scale(r.forward(), r.speed)), now < ROOF ? 0.55f : 0.9f});
}

void ReaperPack::orbit(Reaper& r, bool onWatch, Vec3d ship, float dt) {
    const Vec3d up = normalize(r.place);
    double height = ORBIT + (onWatch ? 0 : 6000);
    float speed = 420;
    if (onWatch) { // Circles above the ship, and hurries if that is far away.
        const Vec3d over = normalize(ship), flat = up - over * dot(up, over);
        const double away = std::acos(std::clamp(dot(up, over), -1.0, 1.0)) * PLANET_RADIUS;
        const Vec3d outwards = away > 50 ? normalize(flat) : r.frame.x;
        r.goal = normalize(over + (outwards * std::cos(0.7) + cross(over, outwards) * std::sin(0.7)) * (WATCH / PLANET_RADIUS));
        if (altitudeOf(ship) > 30000) height = std::clamp(altitudeOf(ship) - 900, 45000.0, 150000.0);
        speed = std::clamp(float(away - WATCH) * 0.03f + 240, 240.0f, 2400.0f);
    } else if (length(r.goal - up) < 0.08) newGoal(r);
    const Vector3 to = r.frame.toLocal(r.goal - up);
    const float rate = std::clamp(std::remainder(std::atan2(-to.x, to.z) - r.yaw, 2 * PI) * 0.3f, -0.055f, 0.055f);
    r.turn += (rate - r.turn) * (1 - std::exp(-0.5f * dt));
    r.yaw += r.turn * dt;
    r.roll += (r.turn * 5.0f - r.roll) * (1 - std::exp(-0.4f * dt));
    r.pitch += (std::clamp(float(height - altitudeOf(r.place)) / 6000, -0.30f, 0.30f) - r.pitch) * (1 - std::exp(-0.4f * dt));
    r.speed += (speed - r.speed) * (1 - std::exp(-0.10f * dt));
    r.place = r.place + r.frame.toPlanet(Vector3Scale(r.forward(), r.speed * dt));
    r.frame.moveTo(r.place);
}

void ReaperPack::meet(PhysicsWorld& physics, Vec3d ship, Vec3d heading) {
    const auto found = std::find_if(pack.begin(), pack.end(), [](const Reaper& r) { return r.breed == Breed::Eclipse; });
    if (found == pack.end()) return;
    Reaper& r = *found;
    letGo(r, physics);
    const LocalFrame f = LocalFrame::at(ship, heading);
    r.place = ship + f.z * 4300 - f.y * 3600 - f.x * 500;
    r.frame = LocalFrame::at(r.place, f.z);
    r.yaw = -0.75f;
    r.pitch = r.roll = r.turn = 0;
    r.speed = 620;
    before = pack;
}

void ReaperPack::letGo(Reaper& r, PhysicsWorld& physics) {
    for (int& body : r.bodies) if (body) { physics.remove(body); body = 0; }
}
void ReaperPack::touch(Reaper& r, PhysicsWorld& physics, Vec3d ship) {
    if (length(r.place - ship) > 2500) { letGo(r, physics); return; }
    const auto& balls = kindOf(r).balls;
    Pose pose = r.pose();
    for (size_t i = 0; i < balls.size() && balls[i].w > 0; ++i) {
        pose.place = r.at({balls[i].x, balls[i].y, balls[i].z});
        if (!r.bodies[i]) r.bodies[i] = physics.add(Thing::Enemy, pose, balls[i].w);
        else physics.moveEnemy(r.bodies[i], pose);
    }
}

std::vector<Reaper> ReaperPack::between(double t) const {
    std::vector<Reaper> result = pack;
    for (size_t i = 0; i < pack.size(); ++i) {
        Reaper& r = result[i]; const Reaper& a = before[i];
        r.place = a.place + (r.place - a.place) * t;
        r.yaw = Lerp(a.yaw, r.yaw, float(t)); r.pitch = Lerp(a.pitch, r.pitch, float(t)); r.roll = Lerp(a.roll, r.roll, float(t));
    }
    return result;
}
std::vector<ReaperPack::Plunge> ReaperPack::takePlunges() { return std::exchange(plunges, {}); }

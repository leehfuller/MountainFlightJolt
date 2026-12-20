// What the cities are covered with: one texture with 48 layers of 512 x 512, four variations each of twelve kinds. The first six
// kinds are pictures from assets/city. The others are painted by the graphics card when the game starts. Every layer repeats
// without a seam (but for the parks, which fill a block). Alpha is 1 on walls and goes down to 0.2 on glass and water.
#pragma once
#include "cities.h"
#include "gpu.h"

#include <future>

static const char* const CITY_PAINT_SHADER = R"(#version 330
uniform int layer;
out vec4 result; // As it would be seen on a screen, not linear.
const float SIZE = 512.0;
float hash(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33 + float(layer)); return fract((q.x + q.y) * q.z); }
// Smooth noise that repeats after `cells`.
float noise(vec2 uv, float cells) {
    vec2 p = uv * cells, i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); vec2 a = mod(i, cells), b = mod(i + 1.0, cells); float k = cells * 7.0;
    return mix(mix(hash(a + k), hash(vec2(b.x, a.y) + k), f.x), mix(hash(vec2(a.x, b.y) + k), hash(b + k), f.x), f.y);
}
float cloudy(vec2 uv, float cells) { float s = 0.0, a = 0.5; for (int i = 0; i < 5; ++i) { s += a * noise(uv, cells); cells *= 2.0; a *= 0.5; } return s / 0.97; }
float box(vec2 p, vec2 low, vec2 high) { vec2 a = step(low, p) * step(p, high); return a.x * a.y; }
// 1 in the joints of a grid of `count` stones, every other row moved by `shift`. `id` is the stone.
float joints(vec2 uv, vec2 count, float shift, float wide, out vec2 id, out vec2 f) {
    vec2 g = uv * count; g.x += shift * mod(floor(g.y), 2.0); id = vec2(mod(floor(g.x), count.x), mod(floor(g.y), count.y)); f = fract(g);
    vec2 d = min(f, 1.0 - f) / count * SIZE; return 1.0 - smoothstep(wide * 0.5, wide * 0.5 + 1.0, min(d.x, d.y));
}
float grain(vec2 uv) { return hash(floor(uv * SIZE)); }

vec4 roof(int v, vec2 uv) { // 4 m, 8 m for the flat ones.
    vec2 id, f; vec3 c;
    if (v == 0) { // Slates.
        float j = joints(uv, vec2(14.0, 18.0), 0.5, 1.2, id, f); c = mix(vec3(0.30, 0.32, 0.36), vec3(0.42, 0.43, 0.47), hash(id)); c = mix(c, vec3(0.40, 0.36, 0.40), 0.5 * step(0.8, hash(id + 9.0)));
        c *= (0.72 + 0.32 * f.y) * (1.0 - 0.45 * j) * (0.85 + 0.3 * cloudy(uv, 8.0)); c = mix(c, vec3(0.42, 0.45, 0.30), 0.45 * smoothstep(0.60, 0.75, cloudy(uv + 0.3, 6.0)));
    } else if (v == 1) { // Clay pantiles.
        float j = joints(uv, vec2(16.0, 14.0), 0.0, 1.0, id, f); c = mix(vec3(0.62, 0.30, 0.18), vec3(0.76, 0.42, 0.26), hash(id)) * mix(0.8, 1.1, hash(id + 3.0));
        c *= (0.55 + 0.5 * sin(f.x * 3.14159)) * (0.65 + 0.4 * smoothstep(0.0, 0.25, f.y)) * (0.8 + 0.4 * cloudy(uv, 6.0)); c = mix(c, vec3(0.45, 0.43, 0.30), 0.35 * smoothstep(0.60, 0.75, cloudy(uv + 0.6, 5.0)));
    } else if (v == 2) { // Gravel on felt, with a path of slabs.
        c = vec3(0.52, 0.51, 0.48) * (0.62 + 0.5 * grain(uv)) * (0.75 + 0.45 * cloudy(uv, 5.0)); c = mix(c, vec3(0.30, 0.31, 0.32), 0.5 * smoothstep(0.58, 0.70, cloudy(uv + 0.4, 3.0)));
        float j = joints(uv, vec2(16.0, 16.0), 0.0, 1.5, id, f); if (id.x == 5.0 || id.y == 11.0) c = vec3(0.60, 0.59, 0.56) * (0.8 + 0.25 * hash(id)) * (1.0 - 0.5 * j) * (0.9 + 0.15 * grain(uv));
    } else { // Sheets with raised seams.
        c = vec3(0.50, 0.53, 0.55) * (0.85 + 0.3 * cloudy(uv, 4.0)); float d = abs(fract(uv.x * 14.0) - 0.5) * 2.0; c *= 0.94 + 0.12 * hash(vec2(floor(uv.x * 14.0), 1.0)); c = mix(c, vec3(0.72), smoothstep(0.90, 0.95, d)); c *= 1.0 - 0.5 * smoothstep(0.80, 0.88, d) * (1.0 - smoothstep(0.88, 0.92, d));
        c *= 1.0 - 0.35 * (1.0 - smoothstep(0.0, 0.006, abs(uv.y - 0.5))); c = mix(c, vec3(0.46, 0.33, 0.24), 0.45 * smoothstep(0.62, 0.8, cloudy(uv + 0.2, 7.0)));
    }
    return vec4(c, 1.0);
}
vec4 road(int v, vec2 uv) { // 16 m
    vec2 id, f; vec3 c = vec3(0.27, 0.275, 0.285) * (0.80 + 0.22 * grain(uv) + 0.22 * cloudy(uv, 4.0));
    if (v == 0) c *= 0.88;
    else if (v == 1) { // Old, with patches, cracks and manholes.
        c = mix(c * 1.22, c, cloudy(uv + 0.5, 3.0));
        for (int i = 0; i < 4; ++i) { vec2 at = vec2(hash(vec2(i, 1)), hash(vec2(i, 2))), s = 0.02 + vec2(0.14, 0.05) * vec2(hash(vec2(i, 3)), hash(vec2(i, 4))), d = abs(fract(uv - at + 0.5) - 0.5) - s; float e = max(d.x, d.y) * SIZE; c = mix(c, vec3(0.255, 0.26, 0.27) * (0.85 + 0.2 * grain(uv)), 1.0 - smoothstep(-1.0, 0.5, e)); c *= 1.0 - 0.22 * (1.0 - smoothstep(0.5, 2.0, abs(e))); }
        float crack = abs(cloudy(uv, 5.0) - 0.5); c *= 1.0 - 0.45 * (1.0 - smoothstep(0.002, 0.008, crack)) * smoothstep(0.45, 0.6, cloudy(uv + 0.25, 3.0));
        for (int i = 0; i < 2; ++i) { float d = length(fract(uv - vec2(hash(vec2(i, 7)), hash(vec2(i, 8))) + 0.5) - 0.5) * 16.0; c = mix(c, vec3(0.33, 0.31, 0.29) * (0.7 + 0.5 * step(0.5, fract(d * 9.0))), 1.0 - smoothstep(0.34, 0.38, d)); }
    } else if (v == 2) { float j = joints(uv, vec2(4.0, 3.0), 0.0, 2.0, id, f); c = vec3(0.56, 0.55, 0.52) * (0.86 + 0.1 * hash(id)) * (0.78 + 0.16 * grain(uv) + 0.25 * cloudy(uv, 5.0)) * (1.0 - 0.55 * j); }
    else { float j = joints(uv, vec2(64.0, 96.0), 0.5, 1.0, id, f); c = mix(vec3(0.34, 0.35, 0.37), vec3(0.50, 0.49, 0.47), hash(id)) * (1.0 - 0.50 * j) * (0.75 + 0.45 * cloudy(uv, 5.0)); }
    return vec4(c, 1.0);
}
vec4 pavement(int v, vec2 uv) { // 8 m
    vec2 id, f; vec3 c;
    if (v == 0) { // Worn slabs of sandstone in rows of different width.
        float row = floor(uv.y * 12.0), n = 7.0 + floor(hash(vec2(row, 5.0)) * 4.0); float j = joints(vec2(fract(uv.x + hash(vec2(row, 6.0))), uv.y), vec2(n, 12.0), 0.0, 1.6, id, f);
        c = mix(vec3(0.60, 0.54, 0.43), vec3(0.70, 0.66, 0.57), hash(id + row)) * (0.78 + 0.35 * cloudy(uv, 9.0)) * (1.0 - 0.45 * j);
    } else if (v == 1) { float j = joints(uv, vec2(13.0, 9.0), 0.5, 1.5, id, f); c = vec3(0.60, 0.60, 0.585) * (0.85 + 0.2 * hash(id)) * (0.82 + 0.1 * grain(uv) + 0.2 * cloudy(uv, 6.0)) * (1.0 - 0.45 * j); c *= 1.0 - 0.25 * step(0.95, hash(id + 4.0)); }
    else if (v == 2) { // Small blocks laid crosswise.
        vec2 g = uv * 20.0, cell = floor(g); f = fract(g); bool turned = mod(cell.x + cell.y, 2.0) > 0.5; if (turned) f = f.yx; float half_ = floor(f.y * 2.0), e = min(min(f.x, 1.0 - f.x), min(fract(f.y * 2.0), 1.0 - fract(f.y * 2.0)) * 0.5) * 25.6;
        float h = hash(mod(cell, 20.0) * 2.0 + half_); c = mix(vec3(0.52, 0.33, 0.27), vec3(0.62, 0.45, 0.38), h); c = mix(c, vec3(0.46, 0.43, 0.42), step(0.75, h)); c *= (0.55 + 0.45 * smoothstep(0.3, 1.5, e)) * (0.82 + 0.3 * cloudy(uv, 6.0));
    } else { float j = joints(uv, vec2(40.0, 40.0), 0.5, 1.3, id, f); c = mix(vec3(0.46, 0.46, 0.48), vec3(0.64, 0.62, 0.60), hash(id)) * (1.0 - 0.45 * j) * (0.80 + 0.35 * cloudy(uv, 5.0)); }
    return vec4(c, 1.0);
}
)" R"(
// Twelve bays of 2.5 m on both sides of a lane: 30 m x 16 m, twice. Cities::build puts cars in them.
vec4 carPark(int v, vec2 uv) {
    vec2 id, f; vec3 c, line = vec3(0.86, 0.86, 0.83);
    float y = fract(uv.y * 2.0) * 16.0, x = uv.x * 30.0, bay = abs(fract(x / 2.5 + 0.5) - 0.5) * 2.5; bool parked = y < 5.0 || y > 11.0;
    if (v == 0) c = vec3(0.26, 0.265, 0.275) * (0.82 + 0.2 * grain(uv) + 0.22 * cloudy(uv, 4.0));
    else if (v == 1) { float j = joints(uv, vec2(4.0, 4.0), 0.0, 2.0, id, f); c = vec3(0.58, 0.57, 0.54) * (0.80 + 0.12 * grain(uv) + 0.2 * cloudy(uv, 5.0)) * (1.0 - 0.45 * j); line = vec3(0.90, 0.72, 0.12); }
    else if (v == 2) { // Grass grows through the bays.
        c = vec3(0.50, 0.47, 0.42) * (0.75 + 0.3 * grain(uv) + 0.2 * cloudy(uv, 6.0));
        if (parked) { vec2 g = abs(fract(uv * vec2(60.0, 64.0)) - 0.5); c = mix(vec3(0.60, 0.58, 0.55), vec3(0.30, 0.42, 0.18), step(max(g.x, g.y), 0.33)) * (0.75 + 0.35 * cloudy(uv, 8.0)); }
    } else { float j = joints(uv, vec2(96.0, 110.0), 0.5, 0.9, id, f); c = mix(vec3(0.50, 0.30, 0.25), vec3(0.60, 0.42, 0.35), hash(id)) * (1.0 - 0.30 * j) * (0.8 + 0.35 * cloudy(uv, 5.0)); }
    if (parked) c *= 1.0 - 0.35 * smoothstep(0.55, 0.75, cloudy(uv + 0.37, 11.0)); // Oil.
    float paint = parked ? 1.0 - smoothstep(0.05, 0.11, bay) : 0.0; paint = max(paint, 1.0 - smoothstep(0.05, 0.11, abs(y - 16.0 * step(8.0, y)) ));
    float lane = y - 8.0, way = uv.x * 4.0, a = fract(way) * 7.5 - 3.75; // Arrows along the lane.
    if (abs(lane) < 1.2) { float s = mod(floor(way), 2.0) < 0.5 ? 1.0 : -1.0; a *= s; paint = max(paint, a > 0.3 && a < 1.5 ? step(abs(lane), (1.5 - a) * 0.45) : a > -1.3 && a <= 0.3 ? step(abs(lane), 0.12) : 0.0); }
    return vec4(mix(c, line * (0.85 + 0.15 * cloudy(uv, 9.0)), paint * (0.55 + 0.4 * noise(uv, 90.0))), 1.0);
}
vec4 site(int v, vec2 uv) {
    vec2 id, f; vec3 c; float a = 1.0;
    if (v == 0) { // 32 m of mud and gravel with the tracks of diggers.
        c = mix(vec3(0.47, 0.37, 0.26), vec3(0.60, 0.51, 0.39), cloudy(uv, 4.0)) * (0.75 + 0.2 * grain(uv) + 0.25 * cloudy(uv, 16.0));
        for (int i = 0; i < 4; ++i) { float bend = 0.06 * sin(uv.x * 6.28318 + float(i) * 2.0), y = i < 2 ? uv.y - bend - 0.2 - 0.45 * float(i) : uv.x - 0.05 * sin(uv.y * 6.28318 + float(i)) - 0.3 - 0.4 * float(i - 2), t = i < 2 ? uv.x : uv.y, d = abs(abs(fract(y + 0.5) - 0.5) * 32.0 - 1.1); c *= 1.0 - (0.22 + 0.22 * step(0.5, fract(t * 64.0))) * (1.0 - smoothstep(0.25, 0.4, d)); }
        c = mix(c, vec3(0.33, 0.33, 0.33), 0.8 * smoothstep(0.68, 0.72, cloudy(uv + 0.7, 3.0)));
    } else if (v == 1) { // 16 m of foundations: bars of steel on boards between strips of concrete.
        float j = joints(uv, vec2(2.0, 2.0), 0.0, 34.0, id, f); c = vec3(0.50, 0.44, 0.36) * (0.8 + 0.3 * cloudy(uv, 6.0)); vec2 g = abs(fract(uv * 80.0) - 0.5); c = mix(c, vec3(0.42, 0.24, 0.16), step(0.36, max(g.x, g.y)) * 0.9);
        c = mix(c, vec3(0.66, 0.65, 0.62) * (0.8 + 0.12 * grain(uv) + 0.2 * cloudy(uv, 5.0)), j);
    } else if (v == 2) { // A scaffold 10 m wide with four lifts of 2 m, and green netting on some of it.
        vec2 g = uv * vec2(4.0, 4.0); id = floor(g); f = fract(g); c = vec3(0.55, 0.54, 0.51) * (0.35 + 0.35 * cloudy(uv, 5.0)); // The unfinished wall in the shade.
        if (box(f, vec2(0.22, 0.25), vec2(0.78, 0.82)) > 0.0) { c = vec3(0.10, 0.10, 0.11); a = 0.6; }
        float net = step(0.45, hash(id)); vec2 m = abs(fract(uv * 128.0) - 0.5); c = mix(c, vec3(0.20, 0.44, 0.30) * (0.8 + 0.3 * cloudy(uv * vec2(1.0, 1.0), 12.0)) * (0.85 + 0.3 * step(0.3, max(m.x, m.y))), 0.82 * net); a = mix(a, 1.0, net);
        c = mix(c, vec3(0.72, 0.55, 0.33) * (0.8 + 0.3 * noise(uv, 64.0)), step(f.y, 0.07)); // Planks.
        float pole = min(min(f.x, 1.0 - f.x) * 2.5, abs(f.y - 0.52) * 2.0), brace = abs(f.y - (mod(id.x, 2.0) < 0.5 ? f.x : 1.0 - f.x)) * 1.5; c = mix(c, vec3(0.74, 0.75, 0.77) * (0.8 + 0.3 * hash(id + 2.0)), 1.0 - smoothstep(0.035, 0.06, min(pole, mod(id.x + id.y, 2.0) < 0.5 ? brace : 1.0))); a = mix(a, 1.0, 1.0 - smoothstep(0.035, 0.06, pole));
    } else { // A fence of painted boards: 9.6 m x 2.4 m.
        float j = joints(uv, vec2(8.0, 1.0), 0.0, 3.0, id, f); c = mix(vec3(0.10, 0.28, 0.52), vec3(0.13, 0.33, 0.58), hash(id)) * (0.85 + 0.25 * cloudy(uv, 6.0)) * (1.0 - 0.5 * j); c = mix(c, vec3(0.92), box(uv, vec2(0.0, 0.80), vec2(1.0, 0.88)));
        if (id.x == 2.0 || id.x == 6.0) { vec2 p = (f - vec2(0.5, 0.48)) * vec2(1.2, 2.4); float s = box(f, vec2(0.25, 0.30), vec2(0.75, 0.66)); c = mix(c, vec3(0.95, 0.78, 0.08), s); c = mix(c, vec3(0.08), s * step(abs(p.x) * 1.6 + p.y, 0.22) * step(-0.20, p.y) * step(0.14, abs(p.x) * 1.6 + p.y + 0.16 * step(p.y, -0.14))); }
        c *= 0.7 + 0.3 * smoothstep(0.0, 0.12, uv.y);
    }
    return vec4(c, a);
}
)" R"(
// Three shops of 6 m, 4.6 m high. The first two layers are old and new streets, then cafes and pubs with awnings, then arcades.
vec4 shop(int v, vec2 uv) {
    float n = floor(uv.x * 3.0), luck = hash(vec2(n, 3.0)); vec2 p = vec2(fract(uv.x * 3.0) * 6.0, uv.y * 4.6), id, f; vec3 c, glass = vec3(0.17, 0.19, 0.21); float a = 1.0, g = 0.0;
    vec3 paint = n < 0.5 ? (v == 2 ? vec3(0.42, 0.10, 0.12) : vec3(0.09, 0.24, 0.20)) : n < 1.5 ? (v == 2 ? vec3(0.12, 0.17, 0.32) : vec3(0.45, 0.11, 0.13)) : (v == 2 ? vec3(0.13, 0.30, 0.18) : vec3(0.13, 0.20, 0.36));
    // What stands behind the glass.
    vec2 shelf = vec2(p.x * 2.2, p.y * 2.4), k = floor(shelf); vec3 goods = mix(vec3(0.40, 0.32, 0.24), vec3(hash(k + n * 5.0), hash(k + 40.0), hash(k + 80.0)), 0.20) * (0.45 + 0.6 * hash(k + 7.0)); glass = mix(glass, goods, 0.65 * step(0.12, fract(shelf.y)) * step(0.15, fract(shelf.x)) * step(p.y, 2.4));
    glass = mix(glass, vec3(0.80, 0.70, 0.50), 0.5 * (1.0 - smoothstep(0.02, 0.06, abs(p.y - 2.85))) * step(0.5, fract(p.x * 0.8))); // Lamps at the ceiling.
    if (v == 0 || v == 2) { // Painted wood: pillars, a fascia with its sign, panels below the windows, and a door.
        c = paint * (0.85 + 0.25 * cloudy(uv, 8.0)); g = box(p, vec2(0.45, 0.75), vec2(3.55, 3.15)) + box(p, vec2(4.15, 0.95), vec2(5.05, 3.15));
        float bars = min(abs(fract((p.x - 0.45) / 1.0333 + 0.5) - 0.5) * 1.0333, abs(p.y - 2.55)); if (p.x < 3.6 && bars < 0.035) g = 0.0; if (p.x > 4.1 && abs(p.y - 2.45) < 0.05) g = 0.0;
        c *= 1.0 - 0.35 * box(p, vec2(0.6, 0.18), vec2(3.4, 0.60)) * (1.0 - box(p, vec2(0.66, 0.24), vec2(3.34, 0.54))); c *= 1.0 - 0.4 * (1.0 - smoothstep(0.02, 0.05, min(abs(p.x - 4.1), abs(p.x - 5.1)))) * step(p.y, 3.2);
        c = mix(c, vec3(0.80, 0.65, 0.25), box(p, vec2(4.22, 1.05), vec2(4.30, 1.35)));
        c *= 1.0 + 0.5 * (1.0 - smoothstep(0.03, 0.06, min(abs(p.y - 3.25), abs(p.y - 4.15)))); // Mouldings.
        if (p.y > 3.32 && p.y < 4.08) { c = paint * 0.75; vec2 t = vec2((p.x - 1.0) / 4.0, (p.y - 3.5) / 0.4); float letter = floor(t.x * 13.0), in_ = fract(t.x * 13.0); if (t.x > 0.0 && t.x < 1.0 && t.y > 0.0 && t.y < 1.0 && hash(vec2(letter, n + 60.0)) > 0.18) { float h = hash(vec2(letter, n + 20.0)), stroke = max(step(in_, 0.28) * step(0.08, in_), max(step(abs(t.y - (h < 0.5 ? 0.9 : 0.5)), 0.11), h > 0.6 ? step(t.y, 0.18) : step(0.60, in_) * step(in_, 0.78)) * step(0.08, in_) * step(in_, 0.78)); c = mix(c, vec3(0.92, 0.84, 0.60), stroke); } }
        if (p.y > 4.2) c = vec3(0.70, 0.66, 0.58) * (0.8 + 0.25 * cloudy(uv, 9.0));
        if (v == 2 && p.y > 2.35 && p.y < 3.30 && p.x > 0.25 && p.x < 5.75) { g = 0.0; float stripe = step(0.5, fract(p.x * 1.6)); c = mix(paint * 1.7, vec3(0.93, 0.91, 0.85), stripe) * (0.62 + 0.40 * (p.y - 2.35) / 0.95); if (p.y < 2.50 + 0.08 * sin(p.x * 20.1)) c *= 0.72; } // Striped awnings.
        else if (v == 2 && p.y < 2.35 && p.y > 1.9) glass *= 0.6;
    } else if (v == 1) { // Frames of steel and one long lit sign.
        c = vec3(0.30, 0.31, 0.33); g = box(p, vec2(0.10, 0.18), vec2(5.90, 3.35)); if (abs(fract(p.x / 1.5 + 0.5) - 0.5) * 1.5 < 0.04 || abs(p.y - 2.65) < 0.035) g = 0.0;
        if (p.x > 3.0 && p.x < 4.5 && p.y < 2.65 && abs(p.x - 3.75) < 0.03) g = 0.0;
        if (p.y > 3.45 && p.y < 4.25) { vec3 sign = luck < 0.33 ? vec3(0.50, 0.15, 0.15) : luck < 0.66 ? vec3(0.13, 0.27, 0.38) : vec3(0.22, 0.23, 0.24); c = sign; float letter = floor(p.x * 3.4), in_ = fract(p.x * 3.4); if (p.x > 1.2 && p.x < 4.6 && p.y > 3.65 && p.y < 4.05 && hash(vec2(letter, n + 30.0)) > 0.15) c = mix(c, vec3(0.95, 0.93, 0.88), step(0.15, in_) * step(in_, 0.80) * (1.0 - box(vec2(in_, p.y), vec2(0.38, 3.75 + 0.1 * hash(vec2(letter, 9.0))), vec2(0.80, 3.95)))); }
        if (p.y > 4.25) c = vec3(0.62, 0.62, 0.60);
    } else { // Arches of brick with stone around them.
        float j = joints(uv, vec2(72.0, 58.0), 0.5, 1.0, id, f); c = mix(vec3(0.50, 0.26, 0.19), vec3(0.62, 0.34, 0.25), hash(id)) * (1.0 - 0.3 * j); vec2 q = p - vec2(3.0, 2.0); float r = q.y > 0.0 ? length(q) : abs(q.x); if (p.y < 0.1) r = 9.0;
        if (r < 2.20) c = vec3(0.78, 0.73, 0.62) * (0.85 + 0.15 * step(0.1, fract(q.y > 0.0 ? atan(q.y, q.x) * 4.0 : p.y * 2.0))); if (r < 1.85) { g = 1.0; float bars = min(abs(fract(q.x + 0.5) - 0.5), min(abs(p.y - 2.0), abs(p.y - 0.6))); if (bars < 0.04) { g = 0.0; c = vec3(0.16, 0.18, 0.17); } }
        if (p.y > 4.3) c = vec3(0.78, 0.73, 0.62);
    }
    c *= 0.75 + 0.25 * smoothstep(0.0, 0.5, p.y); return mix(vec4(c, 1.0), vec4(glass, 0.2), clamp(g, 0.0, 1.0));
}
void main() {
    vec2 uv = gl_FragCoord.xy / SIZE; int v = layer % 4, kind = layer / 4;
    result = kind == 6 ? roof(v, uv) : kind == 7 ? shop(v, uv) : kind == 8 ? road(v, uv) : kind == 9 ? pavement(v, uv) : kind == 10 ? carPark(v, uv) : site(v, uv);
    result.rgb = clamp(result.rgb, 0.0, 1.0);
}
)";

// Returns the texture array. Needs an open window and assets/city. Throws std::runtime_error on failure.
inline unsigned makeCitySkins() {
    constexpr int SIZE = 512, PICTURES = SKIN_ROOFS;
    static const char* const KINDS[] = {"PARK", "SQUARE", "TOWERS", "FLATS", "HOUSES", "INDUSTRY"};
    const std::string folder = std::string(GetApplicationDirectory()) + "assets/city/";
    std::vector<std::string> paths;
    for (int i = 0; i < PICTURES; ++i) paths.push_back(folder + KINDS[i / 4] + "/" + KINDS[i / 4] + "_0" + std::to_string(i % 4 + 1) + ".png");
    std::vector<std::future<Image>> pictures; // Reading them takes a moment, so many threads do it.
    for (const std::string& path : paths) pictures.push_back(std::async(std::launch::async, [&path] {
        Image image = LoadImage(path.c_str());
        if (!image.data) return image;
        ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        if (image.width != SIZE || image.height != SIZE) ImageResize(&image, SIZE, SIZE);
        ImageFlipVertical(&image);
        return image;
    }));
    unsigned id = 0, target = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_SRGB8_ALPHA8, SIZE, SIZE, SKIN_COUNT, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    std::string missing;
    for (int i = 0; i < PICTURES; ++i) {
        const Image image = pictures[size_t(i)].get();
        if (image.data) glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, SIZE, SIZE, 1, GL_RGBA, GL_UNSIGNED_BYTE, image.data);
        else missing = paths[size_t(i)];
        UnloadImage(image);
    }
    if (!missing.empty()) { glDeleteTextures(1, &id); throw std::runtime_error("Could not load " + missing); }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    const GpuShader paint(FULLSCREEN_VERTEX_SHADER, CITY_PAINT_SHADER, "roofs and streets");
    glGenFramebuffers(1, &target);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, SIZE, SIZE);
    for (int i = PICTURES; i < SKIN_COUNT; ++i) {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, id, 0, i);
        paint.set("layer", i);
        drawFullscreen();
    }
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &target);
    glEnable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D_ARRAY, id);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (const unsigned axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D_ARRAY, axis, GL_REPEAT);
    glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, 8.0f);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glUseProgram(0);
    if (!ok) { glDeleteTextures(1, &id); throw std::runtime_error("This graphics card or driver could not paint the cities"); }
    return id;
}

#include "moon.h"
#include "parallel.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {
constexpr double QUARTER = 3.14159265358979323846 / 4;
constexpr int ACROSS = MoonTerrain::QUADS + 1, SAMPLES = MoonTerrain::FINE + 1, CORNERS = ACROSS * ACROSS + 4 * ACROSS;
constexpr double HIGHEST = 4200; // No ground is higher than this above MOON_RADIUS...
constexpr double LOWEST = -3400; // ...or lower.

uint32_t bits(int x, int y, int z, uint32_t seed) {
    uint32_t h = uint32_t(x) * 0x9e3779b1u ^ uint32_t(y) * 0x85ebca6bu ^ uint32_t(z) * 0x27d4eb2fu ^ seed * 0xc2b2ae35u;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}
double part(uint32_t h, int shift) { return double((h >> shift) & 1023u) / 1023.0; }
double smooth(double low, double high, double x) { const double t = std::clamp((x - low) / (high - low), 0.0, 1.0); return t * t * (3 - 2 * t); }
double mix(double a, double b, double t) { return a + (b - a) * t; }

// Smooth noise from -1 to 1.
double noise(Vec3d p, uint32_t seed) {
    const double fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int x = int(fx), y = int(fy), z = int(fz);
    const auto ease = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const double u = ease(p.x - fx), v = ease(p.y - fy), w = ease(p.z - fz);
    const auto at = [&](int i, int j, int k) { return double(bits(x + i, y + j, z + k, seed) >> 8) / 8388607.5 - 1; };
    return mix(mix(mix(at(0, 0, 0), at(1, 0, 0), u), mix(at(0, 1, 0), at(1, 1, 0), u), v), mix(mix(at(0, 0, 1), at(1, 0, 1), u), mix(at(0, 1, 1), at(1, 1, 1), u), v), w);
}

// How far apart craters of each size are, in metres.
constexpr double CELLS[] = {30000, 12000, 5200, 2300, 1000, 440, 190, 84, 37, 16};
constexpr int OCTAVES = int(std::size(CELLS));
} // namespace

Vec3d MoonShape::directionOf(int face, double a, double b) {
    const FaceAxes& f = FACES[face];
    return normalize(f.out + f.east * std::tan(a * QUARTER) + f.north * std::tan(b * QUARTER));
}
void MoonShape::onFace(int face, Vec3d d, double& a, double& b) {
    const FaceAxes& f = FACES[face];
    const double out = std::max(dot(d, f.out), 1e-9);
    a = std::atan(dot(d, f.east) / out) / QUARTER;
    b = std::atan(dot(d, f.north) / out) / QUARTER;
}

// The cells are cubes. Only those that the surface runs through hold a crater, so they are spread evenly without seams.
bool MoonShape::craterIn(int x, int y, int z, int octave, Crater& c) const {
    const double cell = CELLS[octave], radius = MOON_RADIUS / cell;
    // Cells that the surface does not come near can be left out before any other work.
    const double mx = x + 0.5, my = y + 0.5, mz = z + 0.5, away = mx * mx + my * my + mz * mz;
    if (away > (radius + 1.4) * (radius + 1.4) || (radius > 1.4 && away < (radius - 1.4) * (radius - 1.4))) return false;
    const uint32_t h = bits(x, y, z, seed + 101u + uint32_t(octave));
    const Vec3d at{x + 0.15 + 0.7 * part(h, 0), y + 0.15 + 0.7 * part(h, 10), z + 0.15 + 0.7 * part(h, 20)};
    if (std::fabs(length(at) - radius) > 0.5) return false;
    const uint32_t g = bits(x, y, z, seed + 907u + uint32_t(octave));
    c.middle = normalize(at);
    const double size = part(g, 0), age = part(g, 10);
    c.radius = cell * (0.08 + 0.33 * size * size * size);
    const double shallow = c.radius > 1500 ? 0.5 * std::pow(1500 / c.radius, 0.45) : 0.5; // Large ones are flatter, and old ones are worn down.
    const double wear = 0.25 + 0.75 * age;
    c.depth = c.radius * 0.42 * shallow * wear;
    c.rim = c.depth * 0.26;
    c.fresh = float(smooth(0.86, 1.0, age));
    return true;
}
template <class Use>
void MoonShape::cratersNear(Vec3d direction, int octave, const Use& use) const {
    const double cell = CELLS[octave], radius = MOON_RADIUS / cell;
    const Vec3d q = direction * radius;
    const int x = int(std::floor(q.x)), y = int(std::floor(q.y)), z = int(std::floor(q.z));
    for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        Crater c;
        if (!craterIn(x + i, y + j, z + k, octave, c)) continue;
        if (const double off = length(direction - c.middle) * MOON_RADIUS; off <= c.radius * 2.4) use(c, off / c.radius);
    }
}
double MoonShape::bowl(const Crater& c, double d) {
    if (d >= 2.4) return 0;
    if (d >= 1) { const double t = (2.4 - d) / 1.4; return c.rim * t * t * t * (1 / d); }
    const double floor = c.radius > 2500 ? 0.62 : c.radius > 600 ? 0.35 : 0.0; // Larger craters have a flat floor.
    const double t = std::clamp((d - floor) / (1 - floor), 0.0, 1.0), wall = floor > 0 ? t * t * (2.2 - 1.2 * t) : t * t;
    const double peak = c.radius > 2500 ? c.depth * 0.42 * std::exp(-d * d * 70) : 0; // And a mountain in the middle.
    return -c.depth + (c.depth + c.rim) * wall + peak;
}

double MoonShape::ground(Vec3d d, double finest) const {
    const double seas = noise(d * 1.7, seed) * 0.6 + noise(d * 3.9, seed + 1) * 0.3 + noise(d * 8.3, seed + 2) * 0.1, high = smooth(-0.10, 0.16, seas);
    double h = mix(-650, 250, high), size = 11000, tall = 620, rugged = 1;
    for (int i = 0; size > finest * 2 && i < 13; ++i) {
        const double n = noise(d * (MOON_RADIUS / size), seed + 10 + uint32_t(i));
        const double share = mix(i < 4 ? 0.10 : 0.35, 1.0, high);
        h += tall * share * rugged * (i < 5 ? 0.55 - 1.1 * std::fabs(n) : n * 0.6); // Ridges, and smaller lumps on them.
        if (i == 1) rugged = 0.45 + 0.9 * std::fabs(n);
        size *= 0.47; tall *= i < 5 ? 0.46 : 0.40;
    }
    return h;
}

MoonShape::MoonShape(uint32_t s) : seed(s * 7919u + 13u) {
    // The first site is in the morning sun, with the planet above the horizon. The others are anywhere, also where it is night.
    const Vec3d home = normalize(MOON_PLACE) * -1, aside = normalize(cross(home, SUN_DIRECTION));
    std::mt19937 random(seed);
    std::uniform_real_distribution<double> any(-1, 1);
    std::vector<Vec3d> chosen{normalize(SUN_DIRECTION * 0.50 + home * 0.52 + aside * (any(random) < 0 ? -0.62 : 0.62))};
    for (int tries = 0; chosen.size() < 5 && tries < 4000; ++tries) {
        Vec3d d{any(random), any(random), any(random)};
        if (length(d) > 1 || length(d) < 0.2) continue;
        d = normalize(d);
        const double sun = dot(d, SUN_DIRECTION);
        if (chosen.size() == 1 ? sun > -0.08 || sun < -0.4 || dot(d, home) < 0.35 : sun < 0.15) continue; // The second one is in the dark, with the planet above it.
        bool free = true;
        for (const Vec3d& c : chosen) free = free && dot(c, d) < 0.85;
        if (free) chosen.push_back(d);
    }
    for (const Vec3d& up : chosen) places.push_back({up, ground(up, 8000) * 0.5 - 500});

    constexpr int SIDE = MAP + 1;
    rough.resize(size_t(6) * SIDE * SIDE);
    parallelFor(6 * SIDE, [&](int row) {
        const int face = row / SIDE, j = row % SIDE;
        for (int i = 0; i < SIDE; ++i) rough[size_t(row) * SIDE + size_t(i)] = float(heightAt(directionOf(face, i * 2.0 / MAP - 1, j * 2.0 / MAP - 1), 130));
    }, 8); // Leave CPU time for the loading animation and graphics driver.
}

double MoonShape::heightAt(Vec3d d, double finest) const {
    double h = ground(d, finest);
    for (int i = 0; i < OCTAVES && CELLS[i] * 0.3 > finest; ++i) {
        double add = 0;
        cratersNear(d, i, [&](const Crater& c, double away) { add += bowl(c, away); });
        h += add;
    }
    return withSites(d, h);
}

void MoonShape::heightsOver(const std::vector<Vec3d>& d, int wide, double finest, std::vector<float>& heights, std::vector<float>& fresh) const {
    std::vector<double> h(d.size()), seen(d.size());
    Vec3d low{9, 9, 9}, high{-9, -9, -9};
    for (size_t i = 0; i < d.size(); ++i) {
        h[i] = ground(d[i], finest);
        low = {std::min(low.x, d[i].x), std::min(low.y, d[i].y), std::min(low.z, d[i].z)};
        high = {std::max(high.x, d[i].x), std::max(high.y, d[i].y), std::max(high.z, d[i].z)};
    }
    // Each crater goes to the directions that it reaches, instead of every direction looking for its craters.
    const size_t last = size_t(wide) - 1;
    const Vec3d first = d[0], across = d[last] - first, down = d[last * size_t(wide)] - first, normal = cross(across, down);
    for (int octave = 0; octave < OCTAVES; ++octave) {
        const bool deep = CELLS[octave] * 0.3 > finest, bright = octave < 5;
        if (!deep && !bright) continue;
        const double radius = MOON_RADIUS / CELLS[octave];
        const auto from = [&](double v) { return int(std::floor(v * radius)) - 1; };
        const auto to = [&](double v) { return int(std::floor(v * radius)) + 1; };
        for (int z = from(low.z); z <= to(high.z); ++z) for (int y = from(low.y); y <= to(high.y); ++y) for (int x = from(low.x); x <= to(high.x); ++x) {
            Crater c;
            if (!craterIn(x, y, z, octave, c)) continue;
            // Roughly where it is in the square. Wide squares are bent, so there the whole square is searched.
            const double reach = c.radius * 2.4 / MOON_RADIUS, area = dot(normal, normal);
            int i0 = 0, i1 = wide - 1, j0 = 0, j1 = wide - 1;
            if (length(across) < 0.25) {
                const Vec3d off = c.middle * (dot(first, normal) / dot(c.middle, normal)) - first;
                const double u = dot(cross(off, down), normal) / area, v = dot(cross(across, off), normal) / area, du = reach * 1.7 / length(across) + 0.03, dv = reach * 1.7 / length(down) + 0.03;
                if (!(std::fabs(u) < 1e6 && std::fabs(v) < 1e6)) continue;
                i0 = std::max(i0, int((u - du) * double(last))); i1 = std::min(i1, int((u + du) * double(last)) + 1);
                j0 = std::max(j0, int((v - dv) * double(last))); j1 = std::min(j1, int((v + dv) * double(last)) + 1);
            }
            for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
                const size_t at = size_t(j) * size_t(wide) + size_t(i);
                const Vec3d o = d[at] - c.middle;
                const double square = dot(o, o);
                if (square > reach * reach) continue;
                const double away = std::sqrt(square) * MOON_RADIUS / c.radius;
                if (deep) h[at] += bowl(c, away);
                if (bright && c.fresh > 0) seen[at] += c.fresh * smooth(2.2, 0.7, away);
            }
        }
    }
    heights.resize(d.size());
    fresh.resize(d.size());
    for (size_t i = 0; i < d.size(); ++i) { heights[i] = float(withSites(d[i], h[i])); fresh[i] = float(seen[i]); }
}

double MoonShape::withSites(Vec3d d, double h) const {
    for (const Site& s : places) { // The wall of an old crater with a wide, level floor.
        const double c = dot(d, s.up);
        if (c < 0.94) continue;
        const double off = length(cross(d, s.up)) * MOON_RADIUS;
        if (off > WALL * 1.7) continue;
        const double turn = noise(d * (MOON_RADIUS / 1700), seed + 77) * 0.6 + noise(d * (MOON_RADIUS / 600), seed + 78) * 0.25, wide = WALL * (1 + 0.10 * turn);
        const double plain = s.floor + (h - s.floor) * 0.05 * smooth(FLAT, PLAIN, off);
        const double wall = s.floor + 900 * (1 + 0.5 * turn) * smooth(0.55, 1.0, off / wide) + (h - s.floor) * 0.30 * smooth(0.55, 1.0, off / wide);
        const double inside = off < wide ? mix(plain, wall, smooth(0.45, 0.70, off / wide)) : mix(h, wall, smooth(1.65, 1.0, off / wide));
        h = inside;
        if (off < FLAT * 1.35) { // Perfectly flat, not bent like the rest of the moon, so that long buildings stand well on it.
            const double flat = (MOON_RADIUS + s.floor) / c - MOON_RADIUS;
            h = mix(flat, h, smooth(FLAT, FLAT * 1.35, off));
        }
    }
    return std::clamp(h, LOWEST, HIGHEST);
}

double MoonShape::roughAt(Vec3d d) const {
    const int face = faceOf(d);
    double a, b;
    onFace(face, d, a, b);
    const double x = std::clamp((a + 1) * MAP / 2, 0.0, MAP - 1e-6), y = std::clamp((b + 1) * MAP / 2, 0.0, MAP - 1e-6);
    const int i = int(x), j = int(y);
    const auto at = [&](int p, int q) { return double(rough[(size_t(face) * (MAP + 1) + size_t(q)) * (MAP + 1) + size_t(p)]); };
    return mix(mix(at(i, j), at(i + 1, j), x - i), mix(at(i, j + 1), at(i + 1, j + 1), x - i), y - j);
}

double MoonShape::freshAt(Vec3d d) const {
    double sum = 0;
    for (int i = 0; i < 5; ++i) cratersNear(d, i, [&](const Crater& c, double away) { sum += c.fresh * smooth(2.2, 0.7, away); });
    return sum;
}
float MoonShape::brightness(Vec3d d, double fresh) const {
    const double seas = noise(d * 1.7, seed) * 0.6 + noise(d * 3.9, seed + 1) * 0.3 + noise(d * 8.3, seed + 2) * 0.1;
    double b = mix(0.30, 0.62, smooth(-0.12, 0.14, seas + 0.05 * noise(d * 31, seed + 3)));
    b += 0.07 * noise(d * 15, seed + 4) + 0.04 * noise(d * 70, seed + 5);
    b += 0.22 * fresh;
    return float(std::clamp(b, 0.05, 1.0));
}

float MoonShape::sunlightAt(Vec3d d, double height) const {
    const double climb = dot(d, SUN_DIRECTION);
    if (climb < -0.35) return 0;
    const Vec3d at = d * (MOON_RADIUS + height);
    double light = 1;
    for (double t = 150; t < 45000; t *= 1.22) {
        const Vec3d p = at + SUN_DIRECTION * t;
        const double r = length(p), up = r - MOON_RADIUS;
        if (up > HIGHEST) break;
        light = std::min(light, 0.5 + (up - roughAt(p * (1 / r))) / (t * 0.03));
        if (light <= 0) return 0;
    }
    return float(light);
}

// ------------------------------------------------------------------------------------------------------------------------ Tiles

MoonTerrain::MoonTerrain(const MoonShape& s, unsigned mesh, unsigned normals) : shape(s), rockMesh(mesh), rockNormals(normals) {
    std::vector<uint16_t> all;
    const auto corner = [](int i, int j) { return uint16_t(j * ACROSS + i); };
    for (int j = 0; j < QUADS; ++j) for (int i = 0; i < QUADS; ++i)
        for (const uint16_t k : {corner(i, j), corner(i + 1, j), corner(i + 1, j + 1), corner(i, j), corner(i + 1, j + 1), corner(i, j + 1)}) all.push_back(k);
    for (int edge = 0; edge < 4; ++edge) for (int i = 0; i < QUADS; ++i) {
        const auto top = [&](int k) { return edge == 0 ? corner(k, 0) : edge == 1 ? corner(QUADS, k) : edge == 2 ? corner(QUADS - k, QUADS) : corner(0, QUADS - k); };
        const auto low = [&](int k) { return uint16_t(ACROSS * ACROSS + edge * ACROSS + k); };
        for (const uint16_t k : {top(i), low(i), low(i + 1), top(i), low(i + 1), top(i + 1)}) all.push_back(k);
    }
    glGenBuffers(1, &indices);
    glBindVertexArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(all.size() * 2), all.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int i = std::clamp(int(std::thread::hardware_concurrency()) - 3, 2, 16); i > 0; --i) workers.emplace_back([this] { work(); });
}
MoonTerrain::~MoonTerrain() {
    { const std::lock_guard hold(lock); stopping = true; }
    wake.notify_all();
    for (std::thread& t : workers) t.join();
    for (auto& [key, tile] : tiles) drop(tile);
    glDeleteBuffers(1, &indices);
}
int MoonTerrain::indexCount() { return QUADS * QUADS * 6 + 4 * QUADS * 6; }
void MoonTerrain::drop(Tile& t) {
    glDeleteVertexArrays(1, &t.shape);
    glDeleteBuffers(1, &t.buffer);
    glDeleteTextures(1, &t.shading);
    if (t.rockShape) { glDeleteVertexArrays(1, &t.rockShape); glDeleteBuffers(1, &t.rockBuffer); }
}

std::shared_ptr<const MoonTerrain::Data> MoonTerrain::make(const MoonTileKey& key, const std::shared_ptr<const Data>& parent) const {
    auto result = std::make_shared<Data>();
    Data& d = *result;
    d.key = key;
    d.parent = parent;
    const double spacing = key.size() / FINE;
    const Vec3d centre = key.at(0.5, 0.5);
    constexpr int WIDE = SAMPLES + 2; // With a border, for the slopes at the edges.
    std::vector<float> h, fresh;
    std::vector<Vec3d> way(size_t(WIDE) * WIDE);
    const auto index = [](int i, int j) { return size_t(j + 1) * WIDE + size_t(i + 1); };
    for (int j = -1; j <= SAMPLES; ++j) for (int i = -1; i <= SAMPLES; ++i) way[index(i, j)] = key.at(double(i) / FINE, double(j) / FINE);
    shape.heightsOver(way, WIDE, spacing * 1.5, h, fresh);
    d.middle = centre * (MOON_RADIUS + double(h[index(QUADS, QUADS)]));
    const auto place = [&](int i, int j) { return toFloat(way[index(i, j)] * (MOON_RADIUS + double(h[index(i, j)])) - d.middle); };

    // The grid, and how much the parent's grid differs from it.
    d.heights.resize(size_t(SAMPLES) * SAMPLES);
    for (int j = 0; j < SAMPLES; ++j) for (int i = 0; i < SAMPLES; ++i) d.heights[size_t(j) * SAMPLES + size_t(i)] = h[index(i, j)];
    const int px = (key.x & 1) * QUADS, py = (key.y & 1) * QUADS;
    const auto above = [&](int i, int j) { // Height of the parent's grid at a corner of this one.
        if (!parent) return h[index(i * 2, j * 2)];
        const auto at = [&](int a, int b) { return parent->heights[size_t(py + b) * SAMPLES + size_t(px + a)]; };
        const int a = i & ~1, b = j & ~1;
        if (!(i & 1) && !(j & 1)) return at(i, j);
        if (!(j & 1)) return 0.5f * (at(a, j) + at(a + 2, j));
        if (!(i & 1)) return 0.5f * (at(i, b) + at(i, b + 2));
        return 0.5f * (at(a, b) + at(a + 2, b + 2));
    };
    d.corners.reserve(size_t(CORNERS));
    d.axes = LocalFrame::at(centre, FACES[key.face].north);
    d.low = {1e9f, 1e9f, 1e9f}; d.high = {-1e9f, -1e9f, -1e9f};
    for (int j = 0; j < ACROSS; ++j) for (int i = 0; i < ACROSS; ++i) {
        const Vector3 p = place(i * 2, j * 2), box = d.axes.toLocal(toDouble(p));
        d.corners.push_back({p.x, p.y, p.z, h[index(i * 2, j * 2)] - above(i, j)});
        d.low = Vector3Min(d.low, box); d.high = Vector3Max(d.high, box);
    }
    const double skirt = key.size() * 0.03 + 3;
    for (int edge = 0; edge < 4; ++edge) for (int k = 0; k < ACROSS; ++k) {
        const int i = edge == 0 ? k : edge == 1 ? QUADS : edge == 2 ? QUADS - k : 0, j = edge == 0 ? 0 : edge == 1 ? k : edge == 2 ? QUADS : QUADS - k;
        Data::Corner c = d.corners[size_t(j) * ACROSS + size_t(i)];
        const Vector3 down = toFloat(way[index(i * 2, j * 2)] * -skirt);
        c.x += down.x; c.y += down.y; c.z += down.z;
        d.corners.push_back(c);
    }

    // Sunlight, at every second sample. It looks along the way to the sun, with longer and longer steps and coarser and coarser tiles.
    const auto groundAt = [&](Vec3d dir, double step) {
        const int face = faceOf(dir);
        for (const Data* t = &d; t && face == t->key.face; t = t->parent.get()) {
            if (t->key.size() / FINE < step * 0.12 && t->parent) continue;
            double a, b;
            MoonShape::onFace(face, dir, a, b);
            const double s = double(1 << t->key.level) / 2, x = ((a + 1) * s - t->key.x) * FINE, y = ((b + 1) * s - t->key.y) * FINE;
            if (x < 0 || y < 0 || x >= FINE || y >= FINE) continue;
            if (!t->parent && t->key.size() / FINE > 150) break; // The map is better than this.
            const int i = int(x), j = int(y);
            const auto at = [&](int p, int q) { return double(t->heights[size_t(q) * SAMPLES + size_t(p)]); };
            return mix(mix(at(i, j), at(i + 1, j), x - i), mix(at(i, j + 1), at(i + 1, j + 1), x - i), y - j);
        }
        return shape.roughAt(dir);
    };
    std::vector<float> light(size_t(ACROSS) * ACROSS);
    for (int j = 0; j < ACROSS; ++j) for (int i = 0; i < ACROSS; ++i) {
        const size_t here = index(i * 2, j * 2);
        const double climb = dot(way[here], SUN_DIRECTION);
        double lit = climb < -0.34 ? 0 : 1;
        const Vec3d from = way[here] * (MOON_RADIUS + double(h[here]));
        for (double t = std::max(spacing * 1.5, 2.0); lit > 0 && t < 40000; t *= 1.33) {
            const Vec3d p = from + SUN_DIRECTION * t;
            const double r = length(p), up = r - MOON_RADIUS;
            if (up > HIGHEST || climb * t > 2.6 * (HIGHEST - LOWEST)) break;
            lit = std::min(lit, 0.5 + (up - groundAt(p * (1 / r), t)) / (t * 0.022 + spacing * 0.35));
        }
        light[size_t(j) * ACROSS + size_t(i)] = float(std::clamp(lit, 0.0, 1.0));
    }

    std::vector<float> bright(size_t(ACROSS) * ACROSS);
    for (int j = 0; j < ACROSS; ++j) for (int i = 0; i < ACROSS; ++i) bright[size_t(j) * ACROSS + size_t(i)] = shape.brightness(way[index(i * 2, j * 2)], fresh[index(i * 2, j * 2)]);
    const auto between = [](const std::vector<float>& from, int i, int j) {
        const int a = i / 2, b = j / 2, a2 = (i + 1) / 2, b2 = (j + 1) / 2;
        const auto at = [&](int p, int q) { return from[size_t(q) * ACROSS + size_t(p)]; };
        return 0.25f * (at(a, b) + at(a2, b) + at(a, b2) + at(a2, b2));
    };
    d.shading.resize(size_t(SAMPLES) * SAMPLES * 4);
    for (int j = 0; j < SAMPLES; ++j) for (int i = 0; i < SAMPLES; ++i) {
        const Vector3 u = Vector3Subtract(place(i + 1, j), place(i - 1, j)), v = Vector3Subtract(place(i, j + 1), place(i, j - 1));
        const Vector3 n = d.axes.toLocal(toDouble(Vector3Normalize(Vector3CrossProduct(v, u))));
        const Vector3 up = n.y < 0 ? Vector3Negate(n) : n;
        uint16_t* out = &d.shading[(size_t(j) * SAMPLES + size_t(i)) * 4];
        const auto store = [](float x) { return uint16_t(std::clamp(x, 0.0f, 1.0f) * 65535 + 0.5f); };
        out[0] = store(up.x * 0.5f + 0.5f); out[1] = store(up.z * 0.5f + 0.5f); out[2] = store(between(bright, i, j)); out[3] = store(between(light, i, j));
    }

    if (key.level == FINEST) { // Rocks lie in groups, and more of them around craters.
        std::mt19937 random(uint32_t(key.packed() * 2654435761u >> 7));
        std::uniform_real_distribution<float> any(0, 1);
        for (int n = 0; n < 150; ++n) {
            const float u = any(random), v = any(random), luck = any(random), size = 0.22f + 2.6f * std::pow(any(random), 7.0f);
            const Vec3d dir = key.at(u, v);
            const double crowd = noise(dir * (MOON_RADIUS / 130), 5) * 0.5 + noise(dir * (MOON_RADIUS / 37), 6) * 0.5;
            if (luck > 0.12 + 1.5 * std::max(crowd, 0.0)) continue;
            bool free = true;
            for (const MoonShape::Site& s : shape.sites()) free = free && length(dir - s.up) * MOON_RADIUS > (size < 0.6f ? 60 : 300);
            if (!free) continue;
            const Vector3 p = toFloat(dir * (MOON_RADIUS + shape.heightAt(dir)) - d.middle);
            d.rocks.push_back({p.x, p.y, p.z, size});
        }
    }
    return result;
}

void MoonTerrain::work() {
    std::unique_lock hold(lock);
    for (;;) {
        wake.wait(hold, [&] { return stopping || !todo.empty(); });
        if (stopping) return;
        const Wish wish = std::move(todo.back());
        todo.pop_back();
        const uint64_t id = wish.key.packed();
        if (!busy.insert(id).second) continue;
        hold.unlock();
        std::shared_ptr<const Data> data = make(wish.key, wish.parent);
        hold.lock();
        ready.push_back(std::move(data));
        done.notify_all();
    }
}

void MoonTerrain::upload(std::shared_ptr<const Data> data) {
    Tile t;
    glGenVertexArrays(1, &t.shape);
    glBindVertexArray(t.shape);
    glGenBuffers(1, &t.buffer);
    glBindBuffer(GL_ARRAY_BUFFER, t.buffer);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data->corners.size() * sizeof(Data::Corner)), data->corners.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Data::Corner), nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
    if (!data->rocks.empty()) {
        glGenVertexArrays(1, &t.rockShape);
        glBindVertexArray(t.rockShape);
        glBindBuffer(GL_ARRAY_BUFFER, rockMesh);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindBuffer(GL_ARRAY_BUFFER, rockNormals);
        glEnableVertexAttribArray(2); // The places that raylib gives to normals and tangents.
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
        glGenBuffers(1, &t.rockBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, t.rockBuffer);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data->rocks.size() * sizeof(Vector4)), data->rocks.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
        glVertexAttribDivisor(4, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    t.shading = makeTexture2D(SAMPLES, SAMPLES, GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT);
    glBindTexture(GL_TEXTURE_2D, t.shading);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SAMPLES, SAMPLES, GL_RGBA, GL_UNSIGNED_SHORT, data->shading.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    t.born = GetTime();
    t.lastUsed = frame;
    t.data = std::move(data);
    const uint64_t id = t.data->key.packed();
    if (const auto old = tiles.find(id); old != tiles.end()) { drop(old->second); tiles.erase(old); }
    tiles.emplace(id, std::move(t));
}

double MoonTerrain::distanceTo(const Data& d, Vec3d viewer) {
    const Vector3 p = d.axes.toLocal(viewer - d.middle);
    return Vector3Length(Vector3Subtract(p, Vector3Min(Vector3Max(p, d.low), d.high)));
}
// Whether the moon itself hides a tile.
bool MoonTerrain::overHorizon(const Data& d, Vec3d viewer) {
    const double low = MOON_RADIUS + LOWEST * 0.6, eye = length(viewer), far = length(d.middle), reach = Vector3Length(Vector3Subtract(d.high, d.low)) * 0.5;
    if (eye <= low) return false;
    const double between = std::acos(std::clamp(dot(viewer, d.middle) / (eye * far), -1.0, 1.0)) - std::min(reach / far, 1.5);
    return between > std::acos(low / eye) + std::acos(std::min(low / std::max(far + reach, low), 1.0));
}

void MoonTerrain::look(const MoonTileKey& key, const Tile& tile, const Tile* parent, Vec3d viewer, Vec3d ahead) {
    const_cast<Tile&>(tile).lastUsed = frame;
    if (overHorizon(*tile.data, viewer)) return;
    const double away = std::min(distanceTo(*tile.data, viewer), key.level > 3 ? distanceTo(*tile.data, ahead) : 1e18);
    if (key.level < FINEST && away < REACH * key.size()) {
        const Tile* children[4]{};
        bool all = true;
        for (int i = 0; i < 4; ++i) {
            const MoonTileKey child{key.face, key.level + 1, key.x * 2 + (i & 1), key.y * 2 + i / 2};
            const auto found = tiles.find(child.packed());
            if (found != tiles.end()) { children[i] = &found->second; found->second.lastUsed = frame; continue; }
            all = false;
            wishes.push_back({child, away / key.size() + key.level * 0.02, tile.data});
        }
        if (all && distanceTo(*tile.data, viewer) < REACH * key.size()) {
            for (int i = 0; i < 4; ++i) look(children[i]->data->key, *children[i], &tile, viewer, ahead);
            return;
        }
        if (all) for (const Tile* c : children) if (key.level + 1 < FINEST) { // Not needed yet, but the ship is on its way there.
            const double soon = distanceTo(*c->data, ahead);
            if (soon < REACH * c->data->key.size()) for (int i = 0; i < 4; ++i) {
                const MoonTileKey next{key.face, key.level + 2, c->data->key.x * 2 + (i & 1), c->data->key.y * 2 + i / 2};
                if (const auto found = tiles.find(next.packed()); found != tiles.end()) found->second.lastUsed = frame;
                else wishes.push_back({next, soon / c->data->key.size() + 1, c->data});
            }
        }
    }
    visible.push_back({&tile, parent});
}

void MoonTerrain::update(Vec3d viewer, Vec3d velocity) {
    ++frame;
    std::vector<std::shared_ptr<const Data>> fresh;
    {
        const std::lock_guard hold(lock);
        const size_t most = std::min<size_t>(ready.size(), 10); // The rest waits for the next frame.
        fresh.assign(ready.begin(), ready.begin() + std::ptrdiff_t(most));
        ready.erase(ready.begin(), ready.begin() + std::ptrdiff_t(most));
    }
    for (std::shared_ptr<const Data>& d : fresh) upload(d);
    visible.clear();
    wishes.clear();
    const Vec3d ahead = viewer + velocity * 1.2;
    for (int face = 0; face < 6; ++face) {
        const MoonTileKey key{face, 0, 0, 0};
        const auto found = tiles.find(key.packed());
        if (found == tiles.end()) wishes.push_back({key, 0, nullptr});
        else look(key, found->second, nullptr, viewer, ahead);
    }
    std::sort(wishes.begin(), wishes.end(), [](const Wish& a, const Wish& b) { return a.urgency > b.urgency; });
    {
        const std::lock_guard hold(lock);
        for (const std::shared_ptr<const Data>& d : fresh) busy.erase(d->key.packed());
        todo.clear();
        for (const Wish& w : wishes) if (!busy.contains(w.key.packed())) todo.push_back(w);
    }
    wake.notify_all();
    if (tiles.size() > 900 || frame % 600 == 0)
        std::erase_if(tiles, [&](auto& entry) {
            if (entry.second.data->key.level == 0 || frame - entry.second.lastUsed < (tiles.size() > 1500 ? 60u : 400u)) return false;
            drop(entry.second);
            return true;
        });
}

void MoonTerrain::prepare(Vec3d viewer) {
    for (const double began = GetTime(); GetTime() - began < 1.2;) {
        update(viewer, {});
        std::unique_lock hold(lock);
        if (wishes.empty() && ready.empty() && busy.empty()) return;
        if (ready.empty()) done.wait_for(hold, std::chrono::milliseconds(50), [&] { return !ready.empty(); });
    }
}

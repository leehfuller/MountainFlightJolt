#include "cities.h"

#include <algorithm>
#include <array>
#include <random>

namespace {
constexpr int N = City::BLOCKS;
constexpr float B = float(City::BLOCK);
constexpr float STREET = 8, AVENUE = 16, PAVEMENT = 4; // Half widths, as in CITY_GLSL_LAYOUT.
enum Use { NOTHING, PARK, SQUARE, TOWERS, FLATS, HOUSES, INDUSTRY };

std::string makeName(std::mt19937& random) {
    static const char* const FIRST[] = {"Al", "Bar", "Cal", "Dor", "El", "Fen", "Gar", "Hal", "Is", "Jor", "Kel", "Lor", "Mar", "Nor", "Or", "Pel", "Quin", "Ros", "Sol", "Tar", "Ul", "Ver", "Wes", "Yar", "Zan"};
    static const char* const MIDDLE[] = {"a", "e", "i", "o", "an", "en", "ar", "il", "on", "u"};
    static const char* const LAST[] = {"dale", "gate", "haven", "mar", "mere", "port", "ria", "stad", "ton", "vale", "wick", "polis", "bay", "dor", "grad", "ford"};
    const auto pick = [&](const auto& from) { return std::string(from[random() % std::size(from)]); };
    return pick(FIRST) + (random() % 3 ? pick(MIDDLE) : "") + pick(LAST);
}

// Puts buildings on blocks.
class Builder {
public:
    Builder(City& c, const std::vector<float>& h) : city(c), heights(h), random(c.seed) {}
    void run() {
        useBlocks();
        landmark();
        for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) fill(i, j);
        bridges();
        traffic();
    }

private:
    City& city;
    const std::vector<float>& heights;
    std::mt19937 random;
    std::array<uint8_t, N * N> use{};
    std::array<float, N * N> core{};
    std::array<bool, N * N> taken{};

    float part() { return float(random() >> 8) / 16777216.0f; }
    float between(float a, float b) { return a + (b - a) * part(); }
    PartLook oneOf(std::initializer_list<PartLook> looks) { return looks.begin()[random() % looks.size()]; }
    int useAt(int i, int j) const { return i < 0 || j < 0 || i >= N || j >= N ? NOTHING : use[size_t(j * N + i)]; }
    float heightAt(float x, float z) const {
        const int i = std::clamp(int(std::floor(x / 32 + 128)), 0, 255), j = std::clamp(int(std::floor(z / 32 + 128)), 0, 255);
        return heights[size_t(j * 256 + i)];
    }
    static float lineWidth(int line) { return line % 4 == 0 ? AVENUE : STREET; }
    void add(PartShape shape, float x, float z, float bottom, float halfX, float halfZ, float height, float turn, PartLook look, float taper = 1, float twist = 0) {
        city.parts.push_back({x, z, bottom, turn, halfX, halfZ, height, part(), taper, twist, float(shape), float(look)});
    }
    void beacon(float x, float z, float height) { city.lights.push_back({x, z, height, 3}); }

    void useBlocks() {
        const float radius = float(city.radius);
        const bool village = radius < 1100, old = city.kind == CityKind::Old;
        const Vector2 second{radius * between(-0.55f, 0.55f), radius * between(-0.55f, 0.55f)};
        const float works = part() * 2 * PI;
        for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) {
            const float x = (float(i - N / 2) + 0.5f) * B, z = (float(j - N / 2) + 0.5f) * B, away = std::sqrt(x * x + z * z) / radius, way = std::atan2(z, x);
            const float edge = 0.86f + 0.09f * std::sin(way * 3 + works) + 0.06f * std::sin(way * 7 + works * 3);
            if (away > edge) continue;
            int dry = 0, level = 0;
            for (int b = 0; b < 4; ++b) for (int a = 0; a < 4; ++a) {
                const float h = heightAt(x + (float(a) - 1.5f) * 32, z + (float(b) - 1.5f) * 32);
                dry += h > 0; level += std::fabs(h - float(city.level)) < 1;
            }
            if (level < 9) continue;
            const float d = std::sqrt((x - second.x) * (x - second.x) + (z - second.y) * (z - second.y)) / radius;
            const float middle = std::clamp(std::max(std::exp(-away * away * 9), 0.62f * std::exp(-d * d * 28)), 0.0f, 1.0f), luck = part();
            uint8_t kind = HOUSES;
            if (level < 16) kind = SQUARE; // Along the water.
            else if (luck < 0.065f) kind = PARK;
            else if (luck < 0.085f) kind = SQUARE;
            else if (!village && !old && middle > 0.34f + 0.2f * part()) kind = TOWERS;
            else if (middle > (village ? 0.75f : 0.13f) + 0.10f * part()) kind = FLATS;
            else if (!village && std::cos(way - works) > 0.80f && away > 0.40f) kind = INDUSTRY;
            use[size_t(j * N + i)] = kind; core[size_t(j * N + i)] = middle;
        }
        // Great parks of four blocks.
        for (int k = 0; k < int(radius / 900); ++k) {
            const int i = N / 2 + int(between(-0.5f, 0.5f) * radius / B), j = N / 2 + int(between(-0.5f, 0.5f) * radius / B);
            for (int a = 0; a < 4; ++a) if (useAt(i + a % 2, j + a / 2) >= TOWERS) use[size_t((j + a / 2) * N + i + a % 2)] = PARK;
        }
        city.blocks.resize(size_t(N) * N * 4);
        writeBlocks();
    }
    void writeBlocks() {
        for (size_t k = 0; k < use.size(); ++k) {
            city.blocks[k * 4] = uint8_t(use[k] * 255 / 16 + (use[k] ? 1 : 0)); city.blocks[k * 4 + 1] = uint8_t(core[k] * 255);
            city.blocks[k * 4 + 2] = uint8_t(random() & 255); city.blocks[k * 4 + 3] = 255;
        }
    }

    // Something to steer by in the middle of the city.
    void landmark() {
        for (int ring = 0; ring < 8; ++ring) for (int dj = -ring; dj <= ring; ++dj) for (int di = -ring; di <= ring; ++di) {
            const int i = N / 2 + di, j = N / 2 + dj;
            if (std::max(std::abs(di), std::abs(dj)) != ring || useAt(i, j) < TOWERS) continue;
            const bool big = city.kind == CityKind::Future && city.radius > 1500 && i % 4 != 3 && j % 4 != 3 && useAt(i + 1, j) >= TOWERS && useAt(i, j + 1) >= TOWERS && useAt(i + 1, j + 1) >= TOWERS;
            const float x = (float(i - N / 2) + (big ? 1.0f : 0.5f)) * B, z = (float(j - N / 2) + (big ? 1.0f : 0.5f)) * B;
            for (int a = 0; a < (big ? 4 : 1); ++a) { const size_t k = size_t((j + a / 2) * N + i + a % 2); use[k] = SQUARE; taken[k] = true; }
            writeBlocks();
            const float scale = std::clamp(float(city.radius) / 2800, 0.35f, 1.15f);
            if (city.kind == CityKind::Modern) { // A television tower.
                const float h = 430 * scale;
                add(PartShape::Cylinder, x, z, 0, 24 * scale, 24 * scale, 8, 0, PartLook::Stone);
                add(PartShape::Cylinder, x, z, 0, 12 * scale, 12 * scale, h * 0.74f, 0, PartLook::Deck, 0.45f);
                add(PartShape::Cylinder, x, z, h * 0.68f, 10 * scale, 10 * scale, h * 0.035f, 0, PartLook::Metal, 2.7f);
                add(PartShape::Cylinder, x, z, h * 0.715f, 27 * scale, 27 * scale, h * 0.035f, 0, PartLook::BlueGlass, 1.06f);
                add(PartShape::Dome, x, z, h * 0.75f, 28 * scale, 28 * scale, h * 0.035f, 0, PartLook::Metal);
                add(PartShape::Cylinder, x, z, h * 0.78f, 3.5f * scale, 3.5f * scale, h * 0.22f, 0, PartLook::Metal, 0.15f);
                beacon(x, z, h + 1);
            } else if (city.kind == CityKind::Desert) { // A great dome with four thin towers.
                const float s = std::max(scale, 0.6f);
                add(PartShape::Box, x, z, 0, 34 * s, 34 * s, 20 * s, 0, PartLook::Plaster);
                add(PartShape::Cylinder, x, z, 20 * s, 25 * s, 25 * s, 10 * s, 0, PartLook::Plaster);
                add(PartShape::Dome, x, z, 30 * s, 26 * s, 26 * s, 30 * s, 0, PartLook::Gold);
                add(PartShape::Cylinder, x, z, 59 * s, 1.2f, 1.2f, 12 * s, 0, PartLook::Gold, 0.2f);
                for (const float a : {-1.0f, 1.0f}) for (const float b : {-1.0f, 1.0f}) {
                    add(PartShape::Cylinder, x + a * 39 * s, z + b * 39 * s, 0, 4.2f * s, 4.2f * s, 78 * s, 0, PartLook::Plaster, 0.72f);
                    add(PartShape::Cylinder, x + a * 39 * s, z + b * 39 * s, 62 * s, 5.4f * s, 5.4f * s, 3 * s, 0, PartLook::Stone);
                    add(PartShape::Dome, x + a * 39 * s, z + b * 39 * s, 78 * s, 3.4f * s, 3.4f * s, 8 * s, 0, PartLook::Gold);
                }
            } else if (city.kind == CityKind::Old) { // A cathedral.
                const float s = std::max(scale, 0.55f);
                add(PartShape::Box, x, z, 0, 11 * s, 40 * s, 26 * s, 0, PartLook::Stone);
                add(PartShape::Gable, x, z, 26 * s, 12 * s, 41 * s, 13 * s, 0, PartLook::Tiles);
                add(PartShape::Box, x, z - 12 * s, 0, 27 * s, 9 * s, 25 * s, 0, PartLook::Stone);
                add(PartShape::Gable, x, z - 12 * s, 25 * s, 10 * s, 28 * s, 11 * s, PI / 2, PartLook::Tiles);
                for (const float a : {-1.0f, 1.0f}) {
                    add(PartShape::Box, x + a * 12 * s, z + 38 * s, 0, 7 * s, 7 * s, 58 * s, 0, PartLook::Stone, 0.92f);
                    add(PartShape::Box, x + a * 12 * s, z + 38 * s, 58 * s, 6.4f * s, 6.4f * s, 46 * s, 0, PartLook::Tiles, 0.02f);
                }
                beacon(x, z + 38 * s, 106 * s);
            } else if (big) { // A city in a single pyramid.
                add(PartShape::Box, x, z, 0, 104, 104, 22, 0, PartLook::Stone);
                add(PartShape::Box, x, z, 22, 94, 94, 330, 0, PartLook::Neon, 0.10f);
                add(PartShape::Box, x, z, 352, 10, 10, 60, 0, PartLook::Metal, 0.1f);
                beacon(x, z, 413);
            } else {
                add(PartShape::Cylinder, x, z, 0, 26 * scale, 26 * scale, 300 * scale, 0, PartLook::Neon, 0.35f);
                add(PartShape::Dome, x, z, 300 * scale, 24 * scale, 24 * scale, 24 * scale, 0, PartLook::BlueGlass);
                beacon(x, z, 326 * scale);
            }
            return;
        }
    }

    void roofThings(float x, float z, float y, float halfX, float halfZ, float turn) {
        for (int k = 0, n = 1 + int(part() * 2.6f); k < n; ++k) {
            const float a = between(-0.55f, 0.55f) * halfX, b = between(-0.55f, 0.55f) * halfZ, c = std::cos(turn), s = std::sin(turn), size = std::min(halfX, halfZ);
            add(PartShape::Box, x + a * c - b * s, z + a * s + b * c, y, size * between(0.12f, 0.30f), size * between(0.12f, 0.30f), between(2.2f, 5), turn, PartLook::Metal);
        }
    }
    void tower(float x, float z, float halfX, float halfZ, float middle) {
        const bool future = city.kind == CityKind::Future, desert = city.kind == CityKind::Desert;
        const float size = std::clamp(float(city.radius) / 3000, 0.55f, 1.15f) * (future ? 1.25f : desert ? 0.75f : 1.0f);
        const float h = (45 + 300 * std::pow(middle, 1.5f)) * between(0.55f, 1.30f) * size, narrow = std::min(halfX, halfZ);
        const PartLook look = future ? oneOf({PartLook::Neon, PartLook::BlueGlass, PartLook::DarkGlass, PartLook::Neon}) : desert ? oneOf({PartLook::BlueGlass, PartLook::Plaster, PartLook::Concrete})
                                     : oneOf({PartLook::BlueGlass, PartLook::BlueGlass, PartLook::DarkGlass, PartLook::Concrete, PartLook::Stone, PartLook::Stone});
        const float foot = between(6, 16);
        add(PartShape::Box, x, z, 0, halfX, halfZ, foot, 0, oneOf({PartLook::Stone, PartLook::DarkGlass, PartLook::Concrete}));
        float style = part();
        if (future) style = style * 0.6f + 0.4f;
        float top = h;
        if (style < 0.30f) { // Steps back twice on the way up.
            const float a = between(0.80f, 0.95f), b = a * between(0.62f, 0.80f), c = b * between(0.55f, 0.75f), p = between(0.42f, 0.60f), q = between(0.76f, 0.88f);
            add(PartShape::Box, x, z, foot, halfX * a, halfZ * a, h * p - foot, 0, look);
            add(PartShape::Box, x, z, h * p, halfX * b, halfZ * b, h * (q - p), 0, look);
            add(PartShape::Box, x, z, h * q, halfX * c, halfZ * c, h * (1 - q), 0, look);
            if (look == PartLook::Stone) { add(PartShape::Box, x, z, h, halfX * c * 0.75f, halfZ * c * 0.75f, h * 0.14f, 0, PartLook::Metal, 0.05f); top = h * 1.14f; }
            else roofThings(x, z, h, halfX * c, halfZ * c, 0);
        } else if (style < 0.50f) { // A plain slab.
            const bool along = part() < 0.5f;
            const float a = halfX * (along ? 0.92f : between(0.45f, 0.65f)), b = halfZ * (along ? between(0.45f, 0.65f) : 0.92f);
            add(PartShape::Box, x, z, foot, a, b, h - foot, 0, look);
            roofThings(x, z, h, a, b, 0);
        } else if (style < 0.62f) {
            add(PartShape::Cylinder, x, z, foot, narrow * 0.85f, narrow * 0.85f, h - foot, 0, look);
            if (part() < 0.5f) { add(PartShape::Dome, x, z, h, narrow * 0.80f, narrow * 0.80f, narrow * 0.5f, 0, PartLook::Metal); top += narrow * 0.5f; } else roofThings(x, z, h, narrow * 0.6f, narrow * 0.6f, 0);
        } else if (style < 0.80f) { // Narrower towards the top.
            add(PartShape::Box, x, z, foot, halfX * 0.9f, halfZ * 0.9f, h - foot, 0, look, between(0.45f, 0.72f));
        } else if (style < 0.93f || halfX < 24) { // Turns as it rises.
            add(PartShape::Twisted, x, z, foot, narrow * 0.74f, narrow * 0.74f, h - foot, between(0, 1.5f), look == PartLook::Stone ? PartLook::BlueGlass : look, between(0.75f, 1.0f), between(0.7f, 1.9f) * (part() < 0.5f ? -1 : 1));
        } else { // Twins with a bridge between them.
            const float a = halfX * 0.36f;
            for (const float s : {-1.0f, 1.0f}) add(PartShape::Box, x + s * halfX * 0.56f, z, foot, a, halfZ * 0.6f, h - foot, 0, look);
            add(PartShape::Box, x, z, h * 0.62f, halfX * 0.25f, halfZ * 0.22f, 9, 0, PartLook::DarkGlass);
        }
        if (h > 150 && part() < 0.6f) { const float mast = between(18, 50); add(PartShape::Cylinder, x, z, top - 2, 1.1f, 1.1f, mast, 0, PartLook::Metal, 0.3f); top += mast - 2; }
        if (top > 120) beacon(x, z, top + 1.5f);
    }
    void flats(float x, float z, float halfX, float halfZ, float middle) {
        const bool old = city.kind == CityKind::Old, desert = city.kind == CityKind::Desert;
        const float h = old ? between(10, 22) : desert ? between(7, 24) : (12 + 46 * middle) * between(0.6f, 1.5f);
        const PartLook look = old ? oneOf({PartLook::Brick, PartLook::Plaster, PartLook::Stone}) : desert ? PartLook::Plaster : oneOf({PartLook::Concrete, PartLook::Brick, PartLook::Plaster, PartLook::Stone, PartLook::Concrete, PartLook::BlueGlass});
        add(PartShape::Box, x, z, 0, halfX, halfZ, h, 0, look);
        if (old) {
            const bool along = halfZ > halfX;
            add(PartShape::Gable, x, z, h, (along ? halfX : halfZ) + 0.6f, (along ? halfZ : halfX) + 0.6f, std::min(halfX, halfZ) * 0.8f, along ? 0 : PI / 2, PartLook::Tiles);
        } else if (desert && part() < 0.14f) add(PartShape::Dome, x, z, h, std::min(halfX, halfZ) * 0.7f, std::min(halfX, halfZ) * 0.7f, std::min(halfX, halfZ) * 0.6f, 0, part() < 0.3f ? PartLook::Gold : PartLook::Plaster);
        else if (part() < 0.2f) add(PartShape::Box, x, z, h, halfX * 0.86f, halfZ * 0.86f, 0.8f, 0, PartLook::Green); // A garden on the roof.
        else roofThings(x, z, h, halfX, halfZ, 0);
    }
    void house(float x, float z, bool turned) {
        const float a = between(4.2f, 6.0f), b = between(5.5f, 8.5f), h = between(3.2f, 6.4f), turn = turned ? PI / 2 : 0.0f;
        const bool desert = city.kind == CityKind::Desert;
        add(PartShape::Box, x, z, 0, a, b, h, turn, desert ? PartLook::Plaster : PartLook::House);
        if (!desert) add(PartShape::Gable, x, z, h, a + 0.5f, b + 0.5f, a * between(0.55f, 0.85f), turn, PartLook::Tiles);
    }

    void fill(int i, int j) {
        const size_t k = size_t(j * N + i);
        const int kind = use[k];
        if (!kind || taken[k]) return;
        const float x0 = float(i - N / 2) * B, z0 = float(j - N / 2) * B, gap = PAVEMENT + 1.5f, middle = core[k];
        const float left = x0 + lineWidth(i) + gap, right = x0 + B - lineWidth(i + 1) - gap, low = z0 + lineWidth(j) + gap, high = z0 + B - lineWidth(j + 1) - gap;
        const float wide = right - left, deep = high - low;
        // A lamp post every 64 m on two sides, which is what is seen from above at night.
        const float white = kind == TOWERS ? 1.0f : 0.0f;
        for (int n = 0; n < 2; ++n) { city.lights.push_back({x0 + 8, z0 + 32 + 64 * float(n), 9, white}); city.lights.push_back({x0 + 32 + 64 * float(n), z0 + 8, 9, white}); }
        const auto lots = [&](int nx, int nz, float space, const auto& build) {
            for (int b = 0; b < nz; ++b) for (int a = 0; a < nx; ++a) {
                const float w = wide / float(nx), d = deep / float(nz);
                build(left + (float(a) + 0.5f) * w, low + (float(b) + 0.5f) * d, w / 2 - space, d / 2 - space);
            }
        };
        if (kind == TOWERS) {
            const float luck = part();
            const int nx = luck < 0.30f && middle > 0.6f ? 1 : 2, nz = luck < 0.55f && middle > 0.45f ? 1 : 2;
            lots(nx, nz, 3.5f, [&](float x, float z, float a, float b) { if (part() < 0.93f) tower(x, z, a, b, middle); });
            if (part() < 0.6f) city.lights.push_back({(left + right) / 2, (low + high) / 2, 30, 2});
        } else if (kind == FLATS) {
            if (part() < 0.35f && city.kind != CityKind::Old) { // Around a courtyard.
                const float t = 8;
                flats(left + t, (low + high) / 2, t, deep / 2, middle); flats(right - t, (low + high) / 2, t, deep / 2, middle);
                flats((left + right) / 2, low + t, wide / 2 - 2 * t - 2, t, middle); flats((left + right) / 2, high - t, wide / 2 - 2 * t - 2, t, middle);
            } else lots(2 + int(part() * 2), 2 + int(part() * 2), between(1.5f, 4), [&](float x, float z, float a, float b) { if (part() < 0.92f) flats(x, z, a, b, middle); });
        } else if (kind == HOUSES) {
            const int n = 4;
            for (int a = 0; a < n; ++a) for (int b = 0; b < 2; ++b) if (part() < 0.88f)
                house(left + (float(a) + 0.5f) * wide / float(n) + between(-2, 2), b ? high - 19 + between(-2, 2) : low + 19 + between(-2, 2), part() < 0.35f);
            for (int a = 0; a < 2; ++a) if (part() < 0.6f) house(a ? right - 18 : left + 18, (low + high) / 2 + between(-3, 3), true);
        } else if (kind == INDUSTRY) {
            const float luck = part();
            if (luck < 0.55f) lots(1, 2, 5, [&](float x, float z, float a, float b) {
                const float h = between(9, 17); add(PartShape::Box, x, z, 0, a, b, h, 0, PartLook::Metal);
                for (int s = -2; s <= 2; ++s) add(PartShape::Box, x + float(s) * a * 0.36f, z, h, 1.6f, b * 0.8f, 1.4f, 0, PartLook::DarkGlass);
            });
            else if (luck < 0.82f) lots(3, 3, 3, [&](float x, float z, float a, float b) {
                const float r = std::min(a, b); if (part() < 0.85f) { const float h = between(10, 20); add(PartShape::Cylinder, x, z, 0, r, r, h, 0, PartLook::Metal); add(PartShape::Dome, x, z, h, r, r, r * 0.25f, 0, PartLook::Metal); }
            });
            else {
                add(PartShape::Box, (left + right) / 2, (low + high) / 2, 0, wide * 0.42f, deep * 0.28f, 26, 0, PartLook::Brick);
                for (const float s : {-0.25f, 0.0f, 0.25f}) { const float h = between(70, 105); add(PartShape::Cylinder, left + wide * (0.5f + s), high - 10, 0, 3.6f, 3.6f, h, 0, PartLook::Concrete, 0.6f); beacon(left + wide * (0.5f + s), high - 10, h + 1); }
            }
        } else if (kind == SQUARE && part() < 0.4f) {
            const float x = (left + right) / 2, z = (low + high) / 2;
            if (heightAt(x, z) > 1) { add(PartShape::Box, x, z, 0, 5, 5, 3, 0, PartLook::Stone); add(PartShape::Box, x, z, 3, 1.6f, 1.6f, between(16, 30), 0, PartLook::Stone, 0.45f); }
        }
    }

    // Avenues cross the water.
    void bridges() {
        const float y = 0.4f;
        for (const bool alongZ : {false, true}) for (int line = 4; line < N; line += 4) {
            const float at = float(line - N / 2) * B;
            const auto point = [&](int k) { const float t = (float(k) - 128 + 0.5f) * 32; return alongZ ? Vector2{at, t} : Vector2{t, at}; };
            const auto isWater = [&](int k) { const Vector2 p = point(k); return heightAt(p.x, p.y) < float(city.level) - 1.5f; };
            const auto isTown = [&](int k) { const Vector2 p = point(k); for (const float s : {-40.0f, 40.0f}) if (useAt(int(std::floor((p.x + (alongZ ? s : 0)) / B)) + N / 2, int(std::floor((p.y + (alongZ ? 0 : s)) / B)) + N / 2)) return true; return false; };
            for (int k = 1; k < 255; ++k) {
                if (!isWater(k) || isWater(k - 1) || !isTown(k - 2 < 0 ? 0 : k - 2)) continue;
                int end = k; while (end < 255 && isWater(end)) ++end;
                const int count = end - k;
                if (count * 32 < 1150 && end < 253 && isTown(end + 2)) {
                    for (int n = k - 3; n <= end + 2; ++n) {
                        const Vector2 p = point(n);
                        add(PartShape::Box, p.x, p.y, y - 2.2f, alongZ ? 14.5f : 16.1f, alongZ ? 16.1f : 14.5f, 2.2f, 0, PartLook::Deck);
                        for (const float s : {-14.0f, 14.0f}) add(PartShape::Box, p.x + (alongZ ? s : 0), p.y + (alongZ ? 0 : s), y, alongZ ? 0.3f : 16, alongZ ? 16 : 0.3f, 1.2f, 0, PartLook::Metal);
                        if (n % 3 == 0) add(PartShape::Box, p.x, p.y, -float(city.level) - 32, alongZ ? 9.0f : 3.0f, alongZ ? 3.0f : 9.0f, float(city.level) + 30, 0, PartLook::Concrete);
                        city.lights.push_back({p.x, p.y, 9, 1});
                    }
                    if (count > 6) for (const int n : {k + count / 4, end - count / 4}) { // Gates that would hold the cables.
                        const Vector2 p = point(n); const float h = std::min(40 + float(count) * 1.6f, 90.0f);
                        for (const float s : {-15.5f, 15.5f}) add(PartShape::Box, p.x + (alongZ ? s : 0), p.y + (alongZ ? 0 : s), -float(city.level) - 32, 2, 2, h + float(city.level) + 32, 0, PartLook::Deck);
                        for (const float s : {0.55f, 0.95f}) add(PartShape::Box, p.x, p.y, h * s, alongZ ? 14.0f : 1.4f, alongZ ? 1.4f : 14.0f, 3, 0, PartLook::Deck);
                        beacon(p.x, p.y, h + 1);
                    }
                }
                k = end;
            }
        }
    }

    void traffic() {
        for (const bool alongZ : {false, true}) for (int line = 1; line < N; ++line) {
            const float at = float(line - N / 2) * B;
            const auto there = [&](int k) { return alongZ ? useAt(line, k) || useAt(line - 1, k) : useAt(k, line) || useAt(k, line - 1); };
            for (int k = 0; k < N;) {
                if (!there(k)) { ++k; continue; }
                int end = k; float busy = 0;
                while (end < N && there(end)) { busy += 0.15f + (alongZ ? core[size_t(end * N + line)] : core[size_t(line * N + end)]); ++end; }
                const float length = float(end - k) * B;
                const bool wide = line % 4 == 0;
                for (int n = 0, cars = int(busy * (wide ? 13 : 4)); n < cars; ++n) {
                    const float way = part() < 0.5f ? -1.0f : 1.0f, lane = wide ? 2.2f + 3.9f * float(int(part() * 3)) : 2.6f;
                    city.cars.push_back({at, float(k - N / 2) * B, length, alongZ ? 1.0f : 0.0f, way * (wide ? between(14, 24) : between(7, 13)), part(), lane * way * (alongZ ? -1 : 1), part()});
                }
                k = end;
            }
        }
    }
};
} // namespace

Vec3d City::place(double ax, double az, double above) const {
    const double r = round();
    return normalize(x * ax + z * az + up * std::sqrt(std::max(r * r - ax * ax - az * az, 0.0))) * (r + above);
}

double City::roofAt(Vec3d where) const {
    const Vector2 p = local(where);
    const int i = int(std::floor(p.x / B)) + N / 2, j = int(std::floor(p.y / B)) + N / 2;
    double most = 0;
    for (int b = j - 1; b <= j + 1; ++b) for (int a = i - 1; a <= i + 1; ++a) if (a >= 0 && b >= 0 && a < N && b < N && roofs[size_t(b * N + a)]) most = std::max(most, level + roofs[size_t(b * N + a)]);
    return most;
}

void Cities::choose(uint32_t seed, const std::function<double(Vec3d)>& height, const std::function<Site(Vec3d)>& site) {
    std::mt19937 random(seed + 31337);
    std::uniform_real_distribution<double> part(0, 1);
    list.clear();
    // First the great cities, then towns, then villages.
    for (int tries = 0; tries < 90000 && int(list.size()) < MOST; ++tries) {
        const int size = list.size() < 18 ? 0 : list.size() < 52 ? 1 : 2;
        const double y = part(random) * 1.8 - 0.9, a = part(random) * 2 * PI, ring = std::sqrt(1 - y * y);
        const Vec3d up{ring * std::sin(a), y, ring * std::cos(a)};
        const Site here = site(up);
        const double level = height(up), radius = size == 0 ? 2500 + 1100 * part(random) : size == 1 ? 1400 + 800 * part(random) : 520 + 380 * part(random);
        if (!here.fine || level < 3 || level > 260) continue;
        const LocalFrame f = LocalFrame::at(up, northAt(up));
        double low = level, high = level, sum = level; int land = 1, all = 1;
        for (int k = 0; k < 24; ++k) {
            const double angle = k * 2.39996, far = radius * std::sqrt((k + 0.5) / 24) / PLANET_RADIUS, h = height(up + f.x * (std::cos(angle) * far) + f.z * (std::sin(angle) * far));
            ++all;
            if (h > 0) { ++land; sum += h; low = std::min(low, h); high = std::max(high, h); }
        }
        const double dry = double(land) / all;
        if (dry < 0.60 || high - low > (tries < 45000 ? 110 : 200) || (dry > 0.97 && part(random) < 0.80)) continue; // Most are beside water.
        bool free = true;
        for (const City& c : list) free = free && length(c.up - up) * PLANET_RADIUS > (size == 0 ? 42000 : 21000) + radius;
        if (!free) continue;
        City c;
        c.up = up; c.radius = radius; c.seed = random();
        c.level = std::clamp(sum / land * 0.8, 6.0, 120.0);
        const double turn = part(random) * 2 * PI;
        c.x = f.x * std::cos(turn) + f.z * std::sin(turn); c.z = cross(c.x, up);
        c.kind = here.heat > 0.58f && here.wet < 0.40f ? CityKind::Desert : size == 2 ? CityKind::Old : part(random) < (size == 0 ? 0.30 : 0.15) ? CityKind::Future : size == 1 && part(random) < 0.5 ? CityKind::Old : CityKind::Modern;
        std::mt19937 letters(c.seed);
        c.name = makeName(letters);
        list.push_back(std::move(c));
    }
}

void Cities::build(City& city, const std::vector<float>& heights) {
    Builder(city, heights).run();
    std::stable_sort(city.parts.begin(), city.parts.end(), [](const CityPart& a, const CityPart& b) { return a.shape != b.shape ? a.shape < b.shape : a.height > b.height; }); // Tall ones first.
    for (int s = 0; s <= PART_SHAPES; ++s) city.first[s] = int(std::lower_bound(city.parts.begin(), city.parts.end(), float(s), [](const CityPart& p, float shape) { return p.shape < shape; }) - city.parts.begin());
    city.roofs.assign(size_t(N) * N, 0);
    for (const CityPart& p : city.parts) {
        const float top = p.bottom + p.height;
        city.highest = std::max(city.highest, top);
        const int i = std::clamp(int(std::floor(p.x / B)) + N / 2, 0, N - 1), j = std::clamp(int(std::floor(p.z / B)) + N / 2, 0, N - 1);
        city.roofs[size_t(j * N + i)] = std::max(city.roofs[size_t(j * N + i)], uint16_t(std::max(top, 1.0f)));
    }
}

const City* Cities::near(Vec3d place, double margin) const {
    const Vec3d up = normalize(place);
    const City* best = nullptr;
    double least = margin;
    for (const City& c : list) if (const double away = length(c.up - up) * PLANET_RADIUS - c.radius; away < least) { least = away; best = &c; }
    return best;
}

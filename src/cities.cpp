#include "cities.h"

#include <algorithm>
#include <array>
#include <random>

namespace {
constexpr int N = City::BLOCKS;
constexpr float B = float(City::BLOCK);
constexpr float STREET = 8, AVENUE = 16, PAVEMENT = 4; // Half widths, as in CITY_GLSL_LAYOUT.
enum Use { NOTHING, PARK, SQUARE, TOWERS, FLATS, HOUSES, INDUSTRY, SHOPS, CARPARK, SITE }; // The shaders know them by number.
enum BlockBits { TURNED = 32, VILLAS = 16 }; // In the third byte of a block, below its variation.
constexpr float FLOOR = 3.1f, SHOP = 4.6f, HOUSE = 6.9f, BAY = 3.9f; // Heights of a storey, a shop and a house, and the width of a house.

// Most sound like towns in Britain. Places by the water may be called after it.
std::string makeName(std::mt19937& random, bool coast) {
    static const char* const FIRST[] = {"Ash", "Alder", "Barn", "Black", "Bex", "Birk", "Brack", "Brad", "Bram", "Bright", "Brom", "Buck", "Cam", "Carl", "Chelms", "Clif", "Col", "Cran", "Dor", "Dun", "East", "Elm", "Ever", "Farn",
        "Glou", "Graves", "Guild", "Hart", "Hather", "Hales", "Hunting", "Ips", "Kings", "Knares", "Lang", "Leather", "Lough", "Mal", "Marl", "Middles", "New", "North", "Nor", "Oak", "Old", "Ox", "Peter", "Ply", "Ponte", "Ring", "Rother",
        "Salis", "Scar", "Shef", "Shrews", "South", "Staf", "Stam", "Stock", "Stour", "Strat", "Sud", "Sunder", "Tam", "Thet", "Thorn", "Tun", "Wake", "Wal", "War", "Wey", "West", "Whit", "Wim", "Win", "Wood", "Wor", "Yar"};
    static const char* const LAST[] = {"borough", "bourne", "bridge", "brook", "bury", "by", "chester", "combe", "dale", "den", "field", "ford", "gate", "ham", "hampton", "hurst", "leigh", "ley", "mere", "minster", "mouth", "stead", "stoke", "thorpe", "ton", "well", "wich", "wick", "wood", "worth"};
    static const char* const CELTIC[] = {"Aber", "Caer", "Inver", "Kil", "Kirk", "Lland", "Pen", "Pol", "Strath", "Tre", "Dun", "Glen"};
    static const char* const CELTIC_LAST[] = {"aeron", "allen", "avon", "clyde", "craig", "dee", "eden", "garth", "gwyn", "keld", "lochy", "marnock", "ness", "noweth", "rhos", "ryn", "taff", "zance", "wen", "more"};
    static const char* const RIVER[] = {"Arrow", "Avon", "Dart", "Derwent", "Exe", "Nene", "Ouse", "Severn", "Stour", "Tamar", "Tees", "Thames", "Trent", "Tyne", "Wye", "Wharfe"};
    static const char* const FAR[] = {"Al", "Cal", "Kel", "Lor", "Mar", "Quin", "Sol", "Tar", "Ver", "Zan"};
    static const char* const FAR_LAST[] = {"adora", "egrad", "ipolis", "amar", "istad", "oria", "ovale", "ador"};
    const auto pick = [&](const auto& from) { return std::string(from[random() % std::size(from)]); };
    const unsigned luck = random() % 100;
    if (luck < 8) return pick(FAR) + pick(FAR_LAST);
    if (luck < 22) return pick(CELTIC) + pick(CELTIC_LAST);
    std::string first = pick(FIRST), last = pick(LAST);
    while (first.back() == last.front() || (first.size() > 5 && last.size() > 5)) last = pick(LAST);
    const std::string name = first + last;
    const unsigned extra = random() % 100;
    if (coast && extra < 14) return name + "-on-Sea";
    if (coast && extra < 20) return name + " Bay";
    if (extra < 27) return name + "-upon-" + pick(RIVER);
    if (extra < 31) return "Great " + name;
    if (extra < 34) return "Royal " + name;
    if (extra < 38) return "St " + pick(std::array{"Albans", "Andrews", "Austell", "Davids", "Helens", "Ives", "Neots", "Mawes"});
    if (extra < 42) return "King's " + pick(std::array{"Lynn", "Norton", "Langley", "Cross", "Worthy", "Heath"});
    return name;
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
    std::array<uint8_t, N * N> bits{};
    int favourite = 0, roads = 0; // The houses that this city has most of, and what its streets and pavements are made of.

    float part() { return float(random() >> 8) / 16777216.0f; }
    float between(float a, float b) { return a + (b - a) * part(); }
    PartLook oneOf(std::initializer_list<PartLook> looks) { return looks.begin()[random() % looks.size()]; }
    int useAt(int i, int j) const { return i < 0 || j < 0 || i >= N || j >= N ? NOTHING : use[size_t(j * N + i)]; }
    float heightAt(float x, float z) const {
        const int i = std::clamp(int(std::floor(x / 32 + 128)), 0, 255), j = std::clamp(int(std::floor(z / 32 + 128)), 0, 255);
        return heights[size_t(j * 256 + i)];
    }
    static float lineWidth(int line) { return line % 4 == 0 ? AVENUE : STREET; }
    static PartLook skin(int kind, int variation) { return PartLook(int(PartLook::Skin) + kind + variation); }
    int any() { return int(random() >> 7) % 4; }
    CityPart& add(PartShape shape, float x, float z, float bottom, float halfX, float halfZ, float height, float turn, PartLook look, float taper = 1, float twist = 0) {
        city.parts.push_back({x, z, bottom, turn, halfX, halfZ, height, part(), taper, twist, float(shape), float(look)});
        return city.parts.back();
    }
    void beacon(float x, float z, float height) { city.lights.push_back({x, z, height, 3}); }

    void useBlocks() {
        const float radius = float(city.radius);
        const bool village = radius < 1100, old = city.kind == CityKind::Old;
        const Vector2 second{radius * between(-0.55f, 0.55f), radius * between(-0.55f, 0.55f)};
        const float works = part() * 2 * PI;
        favourite = village ? (part() < 0.5f ? 1 : any()) : int(random() >> 9) % 3;
        roads = (old && part() < 0.6f ? 3 : int(random() >> 9) % 3) * 4 + (old ? (part() < 0.7f ? 0 : 3) : any());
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
            const float change = part(), where = part();
            if (kind == FLATS && change < (village || old ? 0.45f : 0.24f)) kind = SHOPS;
            else if (kind >= TOWERS && kind != HOUSES && !village && change > 0.95f) kind = CARPARK;
            else if (kind >= TOWERS && !village && !old && change > 0.91f && (kind != HOUSES || where < 0.4f)) kind = SITE;
            use[size_t(j * N + i)] = kind; core[size_t(j * N + i)] = middle;
            bool coast = false;
            for (int b = -2; b <= 2 && !coast; ++b) for (int a = -2; a <= 2; ++a) coast = coast || heightAt(x + float(a) * 96, z + float(b) * 96) < -0.5f;
            int variation = any();
            if (kind == HOUSES) variation = coast && where < 0.65f ? 3 : where < 0.80f ? favourite : int(random() >> 9) % 3;
            else if (kind == SQUARE && where < 0.3f) variation = int(city.seed >> 5) % 4;
            bits[size_t(j * N + i)] = uint8_t(variation * 64 + (part() < 0.5f ? TURNED : 0) + (part() < (village ? 0.6f : 0.18f) + 0.4f * away * away ? VILLAS : 0) + int(random() >> 9) % 16);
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
            city.blocks[k * 4 + 2] = bits[k]; city.blocks[k * 4 + 3] = uint8_t(roads * 16 + 8 + (city.kind == CityKind::Desert || city.kind == CityKind::Future ? 1 : 0));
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
        const PartLook blue = skin(SKIN_TOWERS, 0), deco = skin(SKIN_TOWERS, 1), teal = skin(SKIN_TOWERS, 2), dark = skin(SKIN_TOWERS, 3);
        const PartLook look = future ? oneOf({PartLook::Neon, blue, teal, PartLook::Neon}) : desert ? oneOf({teal, PartLook::Plaster, skin(SKIN_FLATS, 1), blue})
                                     : oneOf({blue, blue, deco, deco, teal, teal, dark, dark, skin(SKIN_FLATS, 1), skin(SKIN_FLATS, 2), PartLook::BlueGlass});
        const float foot = SHOP;
        add(PartShape::Box, x, z, 0, halfX, halfZ, foot, 0, look == deco && part() < 0.5f ? skin(SKIN_SHOPS, 3) : skin(SKIN_SHOPS, 1));
        float style = part();
        if (look == deco) style *= 0.5f; // Those step back like the towers of the thirties, or are plain.
        if (future) style = style * 0.6f + 0.4f;
        float top = h;
        if (style < 0.30f) { // Steps back twice on the way up.
            const float a = between(0.80f, 0.95f), b = a * between(0.62f, 0.80f), c = b * between(0.55f, 0.75f), p = between(0.42f, 0.60f), q = between(0.76f, 0.88f);
            add(PartShape::Box, x, z, foot, halfX * a, halfZ * a, h * p - foot, 0, look);
            add(PartShape::Box, x, z, h * p, halfX * b, halfZ * b, h * (q - p), 0, look);
            add(PartShape::Box, x, z, h * q, halfX * c, halfZ * c, h * (1 - q), 0, look);
            if (look == deco) { add(PartShape::Box, x, z, h, halfX * c * 0.75f, halfZ * c * 0.75f, h * 0.14f, 0, PartLook::Metal, 0.05f); top = h * 1.14f; }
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
            add(PartShape::Twisted, x, z, foot, narrow * 0.74f, narrow * 0.74f, h - foot, between(0, 1.5f), look, between(0.75f, 1.0f), between(0.7f, 1.9f) * (part() < 0.5f ? -1 : 1));
        } else { // Twins with a bridge between them.
            const float a = halfX * 0.36f;
            for (const float s : {-1.0f, 1.0f}) add(PartShape::Box, x + s * halfX * 0.56f, z, foot, a, halfZ * 0.6f, h - foot, 0, look);
            add(PartShape::Box, x, z, h * 0.62f, halfX * 0.25f, halfZ * 0.22f, 9, 0, look);
        }
        if (h > 150 && part() < 0.6f) { const float mast = between(18, 50); add(PartShape::Cylinder, x, z, top - 2, 1.1f, 1.1f, mast, 0, PartLook::Metal, 0.3f); top += mast - 2; }
        if (top > 120) beacon(x, z, top + 1.5f);
    }
    // The last box gets a gable instead of its flat top.
    void openTop() { city.parts.back().taper = 0.9995f; }
    void flats(float x, float z, float halfX, float halfZ, float middle) {
        const bool old = city.kind == CityKind::Old, desert = city.kind == CityKind::Desert;
        const float rough = old ? between(8, 18) : desert ? between(7, 24) : (12 + 46 * middle) * between(0.6f, 1.5f);
        const PartLook look = old ? skin(SKIN_FLATS, part() < 0.6f ? 0 : 3) : desert ? (part() < 0.8f ? PartLook::Plaster : skin(SKIN_FLATS, 2)) : city.kind == CityKind::Future ? skin(SKIN_FLATS, part() < 0.8f ? 1 : 2) : skin(SKIN_FLATS, any());
        const bool shops = !desert && std::min(halfX, halfZ) > 5 && part() < 0.15f + 0.6f * middle;
        const float foot = shops ? SHOP : 0.0f, h = foot + std::max(2.0f, std::round((rough - foot) / FLOOR)) * FLOOR;
        if (shops) add(PartShape::Box, x, z, 0, halfX, halfZ, SHOP, 0, skin(SKIN_SHOPS, old ? (part() < 0.5f ? 0 : 2) : any()));
        add(PartShape::Box, x, z, foot, halfX, halfZ, h - foot, 0, look);
        if (old || (!desert && h < 24 && std::min(halfX, halfZ) < 12 && part() < 0.5f)) {
            const bool along = halfZ > halfX;
            openTop();
            add(PartShape::Gable, x, z, h, (along ? halfX : halfZ) + 0.6f, (along ? halfZ : halfX) + 0.6f, std::min(halfX, halfZ) * 0.7f, along ? 0 : PI / 2, PartLook::Tiles).luck = look == skin(SKIN_FLATS, 0) ? 0.1f : 0.9f;
        } else if (desert && part() < 0.14f) add(PartShape::Dome, x, z, h, std::min(halfX, halfZ) * 0.7f, std::min(halfX, halfZ) * 0.7f, std::min(halfX, halfZ) * 0.6f, 0, part() < 0.3f ? PartLook::Gold : PartLook::Plaster);
        else if (part() < 0.2f) add(PartShape::Box, x, z, h, halfX * 0.86f, halfZ * 0.86f, 0.8f, 0, PartLook::Green); // A garden on the roof.
        else roofThings(x, z, h, halfX, halfZ, 0);
    }
    void house(float x, float z, bool turned) {
        const float a = between(4.2f, 6.0f), b = between(5.5f, 8.5f), h = between(3.2f, 6.4f), turn = turned ? PI / 2 : 0.0f;
        const bool desert = city.kind == CityKind::Desert;
        add(PartShape::Box, x, z, 0, a, b, desert ? h : 2 * FLOOR, turn, desert ? PartLook::Plaster : skin(SKIN_FLATS, 1));
    }
    // Houses wall to wall under one roof, with a chimney for every second one. One with two bays is a villa.
    void terrace(float x, float z, bool alongZ, int bays, int style) {
        const float half_ = float(bays) * BAY / 2, turn = alongZ ? PI / 2 : 0.0f, rise = between(2.8f, 3.8f);
        add(PartShape::Box, x, z, 0, half_, 4.5f, HOUSE, turn, skin(SKIN_HOUSES, style));
        openTop();
        add(PartShape::Gable, x, z, HOUSE, 4.9f, half_ + 0.25f, rise, alongZ ? 0 : PI / 2, PartLook::Tiles).luck = (float(style) + 0.1f + 0.8f * part()) / 4;
        for (int k = bays > 2 ? 1 : 2; k <= bays; k += 2) {
            const float u = -half_ + float(k) * BAY - (k == bays ? 0.6f : 0.0f);
            add(PartShape::Box, alongZ ? x : x + u, alongZ ? z + u : z, HOUSE + rise - 1.1f, 0.42f, 0.85f, 2.3f, turn, style == 1 ? PartLook::Stone : style == 2 ? PartLook::Plaster : PartLook::Brick);
        }
    }
    // Four rows of houses, two along the streets and two along a lane in the middle, with gardens in between. The ground shader paints the same.
    void houses(float left, float low, float wide, float deep, int bit) {
        const bool alongZ = bit & TURNED, villas = bit & VILLAS;
        const float L = alongZ ? deep : wide, D = alongZ ? wide : deep;
        for (const float w : {9.5f, D / 2 - 11.5f, D / 2 + 11.5f, D - 9.5f}) {
            const auto put = [&](float u, int bays) { terrace(alongZ ? left + w : left + u, alongZ ? low + u : low + w, alongZ, bays, bit / 64); };
            if (villas) { for (int k = 0; k < 5; ++k) if (part() < 0.88f) put(L * (float(k) + 0.5f) / 5 + between(-2, 2), part() < 0.7f ? 2 : 3); continue; }
            const int all = int((L - 3) / BAY), gap = part() < 0.75f ? int(between(0.30f, 0.70f) * float(all)) : 0; // Where a path leads through to the gardens.
            const float from = (L - float(all) * BAY) / 2;
            if (gap) put(from + float(gap) * BAY / 2, gap);
            put(from + float(gap + 1 + all) * BAY / 2, all - gap - 1);
        }
    }
    // Shops with flats above them along all four streets, around a yard.
    void highStreet(float left, float low, float wide, float deep) {
        const bool old = city.kind == CityKind::Old || city.radius < 1100;
        for (int side = 0; side < 4; ++side) {
            const bool alongZ = side > 1;
            const float depth = 6, L = alongZ ? deep - 4 * depth - 8 : wide;
            for (float at = 0; at < L - 11;) {
                const float w = std::min(6.0f * float(2 + int(part() * 3)), L - at), mid = at + w / 2, away = side % 2 ? (alongZ ? wide : deep) - depth : depth;
                const float x = alongZ ? left + away : left + mid, z = alongZ ? low + 2 * depth + 4 + mid : low + away, turn = alongZ ? PI / 2 : 0.0f;
                const int floors = old ? 1 + int(part() * 2.4f) : 2 + int(part() * 3), flat = old ? (part() < 0.6f ? 0 : 3) : any();
                const float top = SHOP + float(floors) * FLOOR;
                add(PartShape::Box, x, z, 0, w / 2, depth, SHOP, turn, skin(SKIN_SHOPS, old ? (part() < 0.5f ? 0 : 2) : any()));
                add(PartShape::Box, x, z, SHOP, w / 2, depth, top - SHOP, turn, skin(SKIN_FLATS, flat));
                if (old || part() < 0.45f) {
                    openTop();
                    add(PartShape::Gable, x, z, top, depth + 0.4f, w / 2, depth * between(0.55f, 0.75f), alongZ ? 0 : PI / 2, PartLook::Tiles).luck = flat == 0 ? 0.1f : 0.9f;
                }
                else roofThings(x, z, top, w / 2, depth, turn);
                at += w;
            }
        }
    }
    void park(float x, float z, bool alongZ) { // A car that stays.
        city.cars.push_back({x, z, 1, alongZ ? 1.0f : 0.0f, part() < 0.5f ? 1e-6f : -1e-6f, 0.5f, 0, part() * 0.87f}); // Those above are lorries.
    }
    void carPark(float left, float low, float wide, float deep, float middle, int variation) {
        if (middle > 0.40f && city.kind != CityKind::Old) { // With many storeys.
            const float x = left + wide / 2, z = low + deep / 2, a = wide * 0.42f, b = deep * 0.36f;
            const int levels = 4 + int(part() * 4);
            add(PartShape::Box, x, z, 0, a * 0.80f, b * 0.80f, float(levels) * 3, 0, PartLook::Dark);
            for (int k = 1; k <= levels; ++k) add(PartShape::Box, x, z, float(k) * 3 - 0.5f, a, b, 1.3f, 0, skin(SKIN_CARPARKS, 1));
            for (const float s : {-1.0f, 1.0f}) add(PartShape::Box, x + s * (a - 3), z - s * (b - 3), 0, 3.2f, 3.2f, float(levels) * 3 + 4, 0, skin(SKIN_FLATS, 2));
            return;
        }
        const int nx = std::max(int(std::lround(wide / 30)), 1), nz = std::max(int(std::lround(deep / 32)), 1) * 2; // As in the ground shader.
        for (int b = 0; b < nz; ++b) for (int a = 0; a < nx * 12; ++a) for (const float y : {2.5f, 13.5f}) if (part() < 0.25f + 0.5f * middle + 0.1f * float(variation))
            park(left + (float(a) + 0.5f) * wide / float(nx * 12), low + (float(b) + y / 16) * deep / float(nz), true);
        add(PartShape::Box, left + 3, low + 3, 0, 1.6f, 1.6f, 2.6f, 0, PartLook::Metal);
    }
    // A building that is not finished yet, with its crane.
    void site(float left, float low, float wide, float deep, float middle) {
        const float x = left + wide * between(0.40f, 0.60f), z = low + deep * between(0.40f, 0.60f), a = between(11, 17), b = between(11, 17);
        const PartLook board = skin(SKIN_SITES, 3);
        for (const float s : {-1.0f, 1.0f}) { // The fence has a gate on one side.
            add(PartShape::Box, left + wide / 2 + s * (wide / 2 - 0.3f), low + deep / 2, 0, 0.08f, deep / 2 - 0.4f, 2.4f, 0, board);
            if (s < 0) add(PartShape::Box, left + wide / 2, low + 0.3f, 0, wide / 2 - 0.4f, 0.08f, 2.4f, 0, board);
            else for (const float t : {-1.0f, 1.0f}) add(PartShape::Box, left + wide / 2 + t * (wide / 4 + 2), low + deep - 0.3f, 0, wide / 4 - 2.4f, 0.08f, 2.4f, 0, board);
        }
        const int floors = 3 + int((2 + 22 * middle) * between(0.5f, 1.2f)), clad = int(float(floors) * between(0.2f, 0.7f));
        const float top = float(floors) * 3.6f;
        if (clad > 0) add(PartShape::Box, x, z, 0, a + 0.8f, b + 0.8f, float(clad) * 3.6f, 0, skin(SKIN_SITES, 2));
        for (int k = clad; k <= floors; ++k) add(PartShape::Box, x, z, float(k) * 3.6f, a, b, 0.35f, 0, PartLook::Concrete).luck = 0.3f;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) if (i % 3 == 0 || j % 3 == 0) add(PartShape::Box, x + (float(i) / 1.5f - 1) * (a - 0.6f), z + (float(j) / 1.5f - 1) * (b - 0.6f), 0, 0.35f, 0.35f, top + (part() < 0.5f ? 1.6f : 0), 0, PartLook::Concrete);
        add(PartShape::Box, x, z, 0, a * 0.28f, b * 0.28f, top + 5, 0, PartLook::Concrete);
        const float cx = x + a + 5, cz = z + between(-0.5f, 0.5f) * b, high = top + between(16, 28), way = between(0, 2 * PI), c = std::cos(way), s = std::sin(way);
        add(PartShape::Box, cx, cz, 0, 3, 3, 1, 0, PartLook::Concrete);
        add(PartShape::Box, cx, cz, 1, 1.0f, 1.0f, high, 0, PartLook::Truss);
        add(PartShape::Box, cx + c * 24, cz + s * 24, high, 25, 0.8f, 1.6f, way, PartLook::Truss);
        add(PartShape::Box, cx - c * 8.5f, cz - s * 8.5f, high, 7.5f, 0.8f, 1.2f, way, PartLook::Truss);
        add(PartShape::Box, cx - c * 13.5f, cz - s * 13.5f, high - 2.6f, 1.6f, 1.2f, 3.4f, way, PartLook::Concrete);
        add(PartShape::Box, cx, cz, high + 1.4f, 0.8f, 0.8f, 7, way, PartLook::Truss, 0.3f);
        add(PartShape::Box, cx + c * 2 - s * 1.7f, cz + s * 2 + c * 1.7f, high - 1.9f, 1.2f, 0.9f, 2.4f, way, PartLook::DarkGlass);
        const float hook = between(12, 40);
        add(PartShape::Box, cx + c * hook, cz + s * hook, high - 14, 0.06f, 0.06f, 14, way, PartLook::Dark);
        add(PartShape::Box, cx + c * hook, cz + s * hook, high - 15, 2.2f, 0.6f, 1, way, PartLook::Metal);
        beacon(cx, cz, high + 9); beacon(cx + c * 48, cz + s * 48, high + 2.5f);
        for (int k = 0; k < 4; ++k) { // Cabins for the builders, and what they build with.
            add(PartShape::Box, left + 8 + float(k % 2) * 8, low + 5, float(k / 2) * 2.7f, 3.6f, 1.4f, 2.6f, 0, PartLook::Metal);
            add(PartShape::Box, left + wide * between(0.1f, 0.9f), low + deep * between(0.86f, 0.94f), 0, between(1, 3), between(0.8f, 1.6f), between(0.6f, 1.8f), between(0, PI), oneOf({PartLook::Brick, PartLook::Concrete, PartLook::Metal}));
        }
    }
    // Hedges and round bushes stand where the picture of the garden has them.
    void garden(float left, float low, float wide, float deep, int variation) {
        const auto bush = [&](float u, float v, float r) { add(PartShape::Dome, left + u * wide, low + v * deep, 0, r, r, r * 1.5f, 0, PartLook::Green); };
        if (variation == 0) {
            for (const float u : {0.0f, 1.0f}) for (const float v : {0.0f, 1.0f}) {
                const auto at = [](float side, float t) { return side > 0 ? 1 - t : t; };
                const auto hedge = [&](float u0, float u1, float v0, float v1) { add(PartShape::Box, left + at(u, (u0 + u1) / 2) * wide, low + at(v, (v0 + v1) / 2) * deep, 0, (u1 - u0) / 2 * wide, (v1 - v0) / 2 * deep, 1.7f, 0, PartLook::Green); };
                hedge(0.015f, 0.052f, 0.06f, 0.43f); hedge(0.43f, 0.462f, 0.03f, 0.43f); hedge(0.12f, 0.43f, 0.015f, 0.046f); hedge(0.02f, 0.46f, 0.403f, 0.432f);
                bush(at(u, 0.433f), at(v, 0.222f), 2.9f); bush(at(u, 0.228f), at(v, 0.413f), 2.9f); bush(at(u, 0.05f), at(v, 0.368f), 2.9f); bush(at(u, 0.40f), at(v, 0.035f), 2.9f);
            }
            bush(0.5f, 0.518f, 4.6f);
        } else if (variation == 2) {
            for (const Vector2 p : {Vector2{0.5f, 0.085f}, Vector2{0.5f, 0.915f}, Vector2{0.072f, 0.5f}, Vector2{0.925f, 0.5f}}) bush(p.x, p.y, 2.8f);
        }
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
        const int bit = bits[k], variation = bit / 64;
        if (kind == HOUSES || kind == SHOPS || kind == FLATS) for (int side = 0; side < 4; ++side) { // Cars along the kerb.
            const int line = side < 2 ? i + side : j + side - 2;
            if (line % 4 == 0) continue;
            const float kerb = (side < 2 ? x0 : z0) + (side % 2 ? B - STREET + 1.25f : STREET - 1.25f);
            for (float t = 22; t < B - 22; t += 6.2f) if (part() < 0.22f) park(side < 2 ? kerb : x0 + t, side < 2 ? z0 + t : kerb, side < 2);
        }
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
            if (part() < (city.kind == CityKind::Old ? 1.0f : 0.35f)) { // Around a courtyard.
                const float t = 8;
                flats(left + t, (low + high) / 2, t, deep / 2, middle); flats(right - t, (low + high) / 2, t, deep / 2, middle);
                flats((left + right) / 2, low + t, wide / 2 - 2 * t - 2, t, middle); flats((left + right) / 2, high - t, wide / 2 - 2 * t - 2, t, middle);
            } else lots(2 + int(part() * 2), 2 + int(part() * 2), between(1.5f, 4), [&](float x, float z, float a, float b) { if (part() < 0.92f) flats(x, z, a, b, middle); });
        } else if (kind == HOUSES && city.kind != CityKind::Desert && city.kind != CityKind::Future) houses(left, low, wide, deep, bit);
        else if (kind == SHOPS && city.kind != CityKind::Desert) highStreet(left, low, wide, deep);
        else if (kind == SHOPS) lots(4, 3, 2, [&](float x, float z, float a, float b) { flats(x, z, a, b, middle); });
        else if (kind == CARPARK) carPark(left, low, wide, deep, middle, variation);
        else if (kind == SITE) site(left, low, wide, deep, middle);
        else if (kind == PARK) garden(left, low, wide, deep, variation);
        else if (kind == HOUSES) {
            const int n = 4;
            for (int a = 0; a < n; ++a) for (int b = 0; b < 2; ++b) if (part() < 0.88f)
                house(left + (float(a) + 0.5f) * wide / float(n) + between(-2, 2), b ? high - 19 + between(-2, 2) : low + 19 + between(-2, 2), part() < 0.35f);
            for (int a = 0; a < 2; ++a) if (part() < 0.6f) house(a ? right - 18 : left + 18, (low + high) / 2 + between(-3, 3), true);
        } else if (kind == INDUSTRY) {
            const float luck = part();
            if (luck < 0.55f) lots(1, 2, 5, [&](float x, float z, float a, float b) {
                const float h = between(10, 14); add(PartShape::Box, x, z, 0, a, b, h, 0, skin(SKIN_INDUSTRY, variation % 2 * 2));
                for (int s = -2; s <= 2; ++s) add(PartShape::Box, x + float(s) * a * 0.36f, z, h, 1.6f, b * 0.8f, 1.4f, 0, PartLook::DarkGlass);
            });
            else if (luck < 0.82f) lots(3, 3, 3, [&](float x, float z, float a, float b) {
                const float r = std::min(a, b); if (part() < 0.85f) { const float h = between(10, 20); add(PartShape::Cylinder, x, z, 0, r, r, h, 0, PartLook::Metal); add(PartShape::Dome, x, z, h, r, r, r * 0.25f, 0, PartLook::Metal); }
            });
            else if (variation > 1) { // Where concrete is mixed.
                add(PartShape::Box, left + wide * 0.32f, (low + high) / 2, 0, wide * 0.26f, deep * 0.32f, 24, 0, skin(SKIN_INDUSTRY, 3));
                for (int n = 0; n < 4; ++n) { const float z = low + deep * (0.2f + 0.2f * float(n)); add(PartShape::Cylinder, left + wide * 0.76f, z, 0, 8, 8, 30, 0, PartLook::Concrete); add(PartShape::Cylinder, left + wide * 0.76f, z, 30, 8, 8, 4, 0, PartLook::Metal, 0.3f); }
                add(PartShape::Box, left + wide * 0.66f, (low + high) / 2, 34, 1.6f, deep * 0.36f, 3, 0, PartLook::Metal);
            } else {
                add(PartShape::Box, (left + right) / 2, (low + high) / 2, 0, wide * 0.42f, deep * 0.28f, 24, 0, skin(SKIN_INDUSTRY, 1));
                for (int n = 0; n < 5; ++n) add(PartShape::Gable, left + wide * (0.5f + 0.168f * float(n - 2)), (low + high) / 2, 24, wide * 0.084f, deep * 0.28f, 5, 0, PartLook::Tiles).luck = 0.1f;
                for (const float s : {-0.25f, 0.0f, 0.25f}) { const float h = between(70, 105); add(PartShape::Cylinder, left + wide * (0.5f + s), high - 10, 0, 3.6f, 3.6f, h, 0, PartLook::Brick, 0.6f); beacon(left + wide * (0.5f + s), high - 10, h + 1); }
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
        do c.name = makeName(letters, dry < 0.97); while (std::any_of(list.begin(), list.end(), [&](const City& other) { return other.name == c.name; }));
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

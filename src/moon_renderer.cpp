#include "moon_renderer.h"
#include "moon_shaders.h"
#include "parallel.h"
#include "props.h"

#include <stdexcept>
#include <utility>

namespace {
constexpr int SHADOW_SIZE = 4096;
constexpr double COLONY_SIGHT = 24000;
constexpr int MOST_LAMPS = 16;
enum MoonSlot { SLOT_SHADING = SLOT_HEIGHT, SLOT_PARENT_SHADING, SLOT_COLONY_MAP = SLOT_CITY_SHADOW };

// From the middle of the colony, along its own axes, to the shadow map.
void shadowAxes(const Colony& c, Vector3& side, Vector3& up, Vector3& sun) {
    sun = c.frame.toLocal(SUN_DIRECTION);
    side = Vector3Normalize(Vector3CrossProduct(std::fabs(sun.y) < 0.99f ? Vector3{0, 1, 0} : Vector3{1, 0, 0}, sun));
    up = Vector3CrossProduct(sun, side);
}
Matrix rows(Vector3 x, Vector3 y, Vector3 z, Vector3 move) { return {x.x, x.y, x.z, move.x, y.x, y.y, y.z, move.y, z.x, z.y, z.z, move.z, 0, 0, 0, 1}; }
Placing inView(const Colony& c, const SceneView& view) { return {view.frame.toLocal(c.frame.x), view.frame.toLocal(c.frame.y), view.frame.toLocal(c.frame.z), view.relative(c.place)}; }
} // namespace

Moon::Moon(uint32_t seed) : shape(seed) {
    for (int i = 0; i < int(shape.sites().size()); ++i) colonies.emplace_back(shape, i, seed);
    constexpr int W = 768, H = W / 2;
    std::vector<Color> pixels(size_t(W) * H);
    parallelFor(H, [&](int j) {
        for (int i = 0; i < W; ++i) {
            const double lon = ((i + 0.5) / W - 0.5) * 2 * PI, lat = (0.5 - (j + 0.5) / H) * PI;
            const Vec3d d{std::sin(lon) * std::cos(lat), std::sin(lat), std::cos(lon) * std::cos(lat)}, north = northAt(d), east = cross(north, d);
            constexpr double E = 260 / MOON_RADIUS;
            const double slope = (shape.roughAt(normalize(d - east * E + north * E)) - shape.roughAt(normalize(d + east * E - north * E))) / 735; // As if lit from the top left.
            const float light = std::clamp(90 + 130 * shape.brightness(d) - 260 * float(slope) * -1, 20.0f, 255.0f);
            pixels[size_t(j) * W + size_t(i)] = {static_cast<unsigned char>(light), static_cast<unsigned char>(light * 0.97f), static_cast<unsigned char>(light * 0.92f), 255};
        }
    });
    map = LoadTextureFromImage({pixels.data(), W, H, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    SetTextureFilter(map, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(map, TEXTURE_WRAP_REPEAT);
}
const Colony* Moon::nearest(Vec3d place) const {
    if (!nearMoon(place)) return nullptr;
    const Colony* best = nullptr;
    for (const Colony& c : colonies) if (!best || length(c.place - place) < length(best->place - place)) best = &c;
    return best;
}

MoonRenderer::MoonRenderer()
    : groundShader(MOON_VERTEX_SHADER, MOON_FRAGMENT_SHADER, "the moon"), rockShader(MOON_ROCK_VERTEX_SHADER, MOON_ROCK_FRAGMENT_SHADER, "rocks on the moon"),
      colonyShader(MACHINE_VERTEX_SHADER, COLONY_FRAGMENT_SHADER, "the colonies"), halo(HALO_VERTEX_SHADER, HALO_FRAGMENT_SHADER, "lamps on the moon"),
      shadowShader(CASTER_VERTEX_SHADER, SHIP_SHADOW_FRAGMENT_SHADER, "shadows on the moon") {
    const std::string path = std::string(GetApplicationDirectory()) + "assets/hull.png";
    plates = LoadTexture(path.c_str());
    if (plates.id == 0) throw std::runtime_error("Could not load " + path);
    GenTextureMipmaps(&plates);
    SetTextureFilter(plates, TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(plates, TEXTURE_FILTER_ANISOTROPIC_8X);
    SetTextureWrap(plates, TEXTURE_WRAP_REPEAT);

    std::vector<LunarBuilder> builders(LunarBuilder::PARTS);
    parallelFor(LunarBuilder::PARTS, [&](int i) { builders[size_t(i)].build(LunarBuilder::Part(i)); });
    for (size_t i = 0; i < builders.size(); ++i) {
        parts[i] = builders[i].upload();
        reach[i] = builders[i].reach();
        lights[i] = std::move(builders[i].lights);
        shapes[i] = std::move(builders[i].solids);
    }
    SolidBuilder flat;
    flat.quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, WHITE);
    card = flat.upload();
    rock = Props::rock(1);

    glGenTextures(1, &shadowMap);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    for (const unsigned filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const unsigned wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &shadowBuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMap, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) throw std::runtime_error("This graphics card or driver could not make the shadows on the moon");
}
MoonRenderer::~MoonRenderer() {
    terrain.reset();
    glDeleteFramebuffers(1, &shadowBuffer);
    glDeleteTextures(1, &shadowMap);
    for (Mesh& part : parts) UnloadMesh(part);
    UnloadMesh(card);
    UnloadMesh(rock);
    UnloadTexture(plates);
}

void MoonRenderer::show(const Moon* next) {
    moon = next;
    colony = shadowed = nullptr;
    terrain.reset();
    if (moon) terrain = std::make_unique<MoonTerrain>(moon->shape, rock.vboId[0], rock.vboId[2]);
}
void MoonRenderer::prepare(Vec3d eye) { if (terrain) terrain->prepare(eye - MOON_PLACE); }

std::vector<LunarBuilder::Solid> MoonRenderer::solids(const Colony& c) const {
    std::vector<LunarBuilder::Solid> all;
    for (const Colony::Module& m : c.modules) for (LunarBuilder::Solid s : shapes[m.part]) {
        s.at = m.where(s.at);
        if (m.turn % 2) std::swap(s.half.x, s.half.z);
        all.push_back(s);
    }
    return all;
}

void MoonRenderer::update(const SceneView& view, Vec3d velocity, Vec3d ship, double time) {
    if (!moon) return;
    terrain->update(view.eye - MOON_PLACE, velocity);
    colony = moon->nearest(view.eye);
    if (colony && length(colony->place - view.eye) > COLONY_SIGHT) colony = nullptr;
    lamps.clear();
    if (!colony) return;
    pieces = colony->pieces(time);
    const Vec3d up = colony->frame.y;
    sunlight = moon->shape.sunlightAt(up, length(colony->place - MOON_PLACE) - MOON_RADIUS + 8);
    float close = 0;
    for (const Vector3& pad : colony->pads()) close = std::max(close, std::clamp(float(1.6 - length(colony->at(pad) - ship) / 500), 0.0f, 1.0f));
    landing += (close - landing) * 0.06f;

    // Of all the lamps, those near the camera light their surroundings.
    const Placing whole = inView(*colony, view);
    std::vector<std::pair<float, Vector4>> found;
    for (const Colony::Module& p : pieces) for (const LunarBuilder::Light& l : lights[p.part]) {
        if (l.blink != 0 || l.size < 4 || l.color.y < 0.5f || l.color.z > 0.8f) continue; // Only the warm ones.
        const Vector3 at = whole(p.where(l.at));
        found.push_back({Vector3Length(at), {at.x, at.y, at.z, l.size * 0.32f * (p.part == LunarBuilder::PLATFORM ? 1 + landing : 1)}});
    }
    const size_t most = std::min<size_t>(found.size(), MOST_LAMPS);
    std::partial_sort(found.begin(), found.begin() + std::ptrdiff_t(most), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < most; ++i) {
        Vector4 lamp = found[i].second;
        if (i + 4 >= most && most == MOST_LAMPS && found.size() > most) lamp.w *= std::clamp((found[most].first - found[i].first) / (0.25f * found[most].first), 0.0f, 1.0f); // Fades before another takes its place.
        lamps.push_back(lamp);
    }
    if (length(colony->place - view.eye) < 9000) castShadow(view);
}

// The colony and the sun stand still, so the map is only made again for the parts that move.
void MoonRenderer::castShadow(const SceneView& view) {
    if (sunlight <= 0) { shadowed = colony; return; }
    if (shadowed == colony && view.time >= shadowTime && view.time - shadowTime < 0.05) return;
    shadowed = colony;
    shadowTime = view.time;
    Vector3 side, up, sun;
    shadowAxes(*colony, side, up, sun);
    const float wide = colony->road + 12;
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_FRAMEBUFFER, shadowBuffer);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    shadowShader.set("shadow", rows(side * (1 / wide), up * (1 / wide), sun * (-1 / wide), {0, 0, 0}));
    for (const Colony::Module& p : pieces) {
        shadowShader.set("axes", p.where.x, p.where.y, p.where.z);
        shadowShader.set("offset", p.where.move);
        drawVertices(parts[p.part]);
    }
    glEnable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void MoonRenderer::light(const GpuShader& shader, const SceneView& view, const AtmosphereRenderer& air) const {
    air.apply(shader, view);
    shader.set("moonUp", view.frame.toLocal(normalize(view.eye - MOON_PLACE)));
    shader.set("home", view.frame.toLocal(normalize(MOON_PLACE) * -1));
    shader.set("homeLight", float(0.5 - 0.5 * dot(normalize(MOON_PLACE) * -1, SUN_DIRECTION)));
    shader.set("lampCount", int(lamps.size()));
    if (!lamps.empty()) shader.set("lamps", lamps.data(), int(lamps.size()));
    shader.texture("colonyMap", SLOT_COLONY_MAP, shadowMap);
    shader.set("colonyShadowOn", colony && shadowed == colony && sunlight > 0 ? 1.0f : 0.0f);
    if (colony) {
        Vector3 side, up, sun;
        shadowAxes(*colony, side, up, sun);
        const float wide = colony->road + 12;
        const Placing whole = inView(*colony, view);
        const auto row = [&](Vector3 axis) { return whole.turned(axis) * (1 / wide); };
        const Vector3 x = row(side), y = row(up), z = row(sun * -1);
        shader.set("colonyShadow", rows(x, y, z, {-Vector3DotProduct(x, whole.move), -Vector3DotProduct(y, whole.move), -Vector3DotProduct(z, whole.move)}));
    }
    shader.texture("shipShadowMap", SLOT_SHIP_SHADOW, view.shipShadowMap);
    shader.set("shipShadow", view.shipShadow);
    shader.set("shipShadowOn", view.shipShadowMap ? 1.0f : 0.0f);
}

void MoonRenderer::draw(const SceneView& view, const AtmosphereRenderer& air) const {
    if (!moon || !view.sees(view.relative(MOON_PLACE), float(MOON_RADIUS * 1.1))) return;
    light(groundShader, view, air);
    const GpuShader& g = groundShader;
    const float now = float(GetTime());
    if (colony) {
        g.set("siteAt", view.relative(colony->place));
        g.set("siteX", view.frame.toLocal(colony->frame.x));
        g.set("siteZ", view.frame.toLocal(colony->frame.z));
        g.set("site", Vector2{colony->reach, colony->road});
    } else g.set("site", Vector2{0, 0});
    std::vector<const MoonTerrain::Tile*> rocky;
    const auto axes = [&](const MoonTerrain::Data& d, const char* name) { g.set(name, view.frame.toLocal(d.axes.x), view.frame.toLocal(d.axes.y), view.frame.toLocal(d.axes.z)); };
    glDisable(GL_CULL_FACE);
    for (const MoonTerrain::Shown& s : terrain->shown()) {
        const MoonTerrain::Data& d = *s.tile->data;
        const Vector3 offset = view.relative(MOON_PLACE + d.middle), centre = Vector3Scale(Vector3Add(d.low, d.high), 0.5f);
        if (!view.sees(offset + view.frame.toLocal(d.axes.toPlanet(centre)), Vector3Distance(d.low, d.high) / 2 + float(d.key.size() * 0.03) + 3)) continue;
        g.set("offset", offset);
        g.set("tileUp", toFloat(normalize(d.middle)));
        const auto whole = [](double v) { return v - std::floor(v / 4096) * 4096; };
        g.set("anchor", toFloat(Vec3d{whole(d.middle.x), whole(d.middle.y), whole(d.middle.z)}));
        g.set("tileReach", s.parent ? float(MoonTerrain::REACH * d.key.size() * 2) : 0.0f);
        g.set("born", std::clamp((now - float(s.tile->born)) / 0.5f, 0.0f, 1.0f));
        g.texture("shadingMap", SLOT_SHADING, s.tile->shading);
        axes(d, "tileAxes");
        g.texture("parentMap", SLOT_PARENT_SHADING, s.parent ? s.parent->shading : s.tile->shading);
        axes(s.parent ? *s.parent->data : d, "parentAxes");
        const Vector4 part = s.parent ? Vector4{float(d.key.x & 1) * 0.5f, float(d.key.y & 1) * 0.5f, 0.5f, 0.5f} : Vector4{0, 0, 1, 1};
        g.set("inParent", &part, 1);
        glBindVertexArray(s.tile->shape);
        glDrawElements(GL_TRIANGLES, MoonTerrain::indexCount(), GL_UNSIGNED_SHORT, nullptr);
        if (!d.rocks.empty()) rocky.push_back(s.tile);
    }
    if (!rocky.empty()) {
        light(rockShader, view, air);
        for (const MoonTerrain::Tile* t : rocky) {
            const MoonTerrain::Data& d = *t->data;
            rockShader.set("offset", view.relative(MOON_PLACE + d.middle));
            rockShader.set("ground", float(d.shading[(size_t(MoonTerrain::FINE / 2) * (MoonTerrain::FINE + 1) + MoonTerrain::FINE / 2) * 4 + 3]) / 65535.0f);
            glBindVertexArray(t->rockShape);
            glDrawArraysInstanced(GL_TRIANGLES, 0, rock.vertexCount, int(d.rocks.size()));
        }
    }
    glBindVertexArray(0);

    if (colony) {
        light(colonyShader, view, air);
        const GpuShader& c = colonyShader;
        c.texture("plates", 0, plates.id);
        c.set("size", 1.0f);
        c.set("sunlight", sunlight);
        c.set("landing", landing);
        const Placing whole = inView(*colony, view);
        c.set("siteAt", whole.move);
        for (const Colony::Module& p : pieces) {
            const Placing w = whole.then(p.where);
            const float away = Vector3Length(w.move);
            if (!view.sees(w.move, reach[p.part]) || away > reach[p.part] * 600) continue;
            c.set("axes", w.x, w.y, w.z);
            c.set("offset", w.move);
            drawVertices(parts[p.part]);
        }
    }
    glEnable(GL_CULL_FACE);
}

void MoonRenderer::drawGlow(const SceneView& view, const AtmosphereRenderer& air) const {
    if (!colony) return;
    air.apply(halo, view);
    halo.set("jet", 0);
    const Placing whole = inView(*colony, view);
    for (const Colony::Module& p : pieces) {
        if (lights[p.part].empty()) continue;
        const Placing w = whole.then(p.where);
        if (!view.sees(w.move, reach[p.part] + 10)) continue;
        for (const LunarBuilder::Light& l : lights[p.part]) {
            const Vector3 at = w(l.at);
            const float size = std::max(l.size * 0.8f, Vector3Length(at) * 0.0022f);
            float on = l.blink > 0 ? (std::fmod(view.time * l.blink, 1.0f) > 0.5f ? 1.0f : 0.08f) : 1.0f;
            Vector3 color = l.color;
            if (l.blink < 0) { // In step with the shader.
                const float turn = -l.blink * 2 - view.time * Lerp(0.35f, 1.1f, landing), part = turn - std::floor(turn);
                on = 0.06f + 0.9f * std::pow(part, 6.0f) * (1 + landing);
                color = Vector3Lerp(color, {0.25f, 1.0f, 0.45f}, landing);
            }
            halo.set("color", color * on);
            halo.set("offset", at - Vector3Normalize(at) * std::min(size * 0.3f, 1.2f));
            halo.set("sideways", view.right * size);
            halo.set("upwards", view.up * size);
            drawVertices(card);
        }
    }
}

// Builds the tree and grass shapes. Leaves are flat cards cut out by the foliage texture.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

class PlantBuilder {
    std::vector<Vector3> positions, normals;
    std::vector<Vector2> uvs;
    std::vector<Color> colors;
    std::vector<unsigned short> indices;
    uint32_t state;

    float random(float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * float(state >> 8) / 16777215.0f;
    }
    static unsigned char byte(float v) { return static_cast<unsigned char>(255 * std::clamp(v, 0.0f, 1.0f)); }
    unsigned short vertex(Vector3 p, Vector3 n, Vector2 uv, float shade, float sway, bool leaf) {
        positions.push_back(p); normals.push_back(Vector3Normalize(n)); uvs.push_back(uv);
        colors.push_back({byte(shade), byte(sway), 0, static_cast<unsigned char>(leaf ? 255 : 0)});
        return static_cast<unsigned short>(positions.size() - 1);
    }
    void quad(unsigned short a, unsigned short b, unsigned short c, unsigned short d) {
        for (unsigned short i : {a, b, c, b, d, c}) indices.push_back(i);
    }
    // A card from corner `o` along u and v, showing one of the four foliage pictures, shaded as part of a round crown.
    void card(Vector3 o, Vector3 u, Vector3 v, int picture, Vector3 crown, float shadeInner, float shadeOuter, float sway) {
        unsigned short k[4];
        for (int i = 0; i < 4; ++i) {
            const float s = float(i % 2), t = float(i / 2);
            const Vector3 p = Vector3Add(o, Vector3Add(Vector3Scale(u, s), Vector3Scale(v, t)));
            const Vector2 uv{(float(picture % 2) + 0.01f + 0.98f * s) / 2, (float(picture / 2) + 0.01f + 0.98f * t) / 2};
            k[i] = vertex(p, Vector3Subtract(p, crown), uv, Lerp(shadeInner, shadeOuter, s), sway * (0.4f + 0.6f * s), true);
        }
        quad(k[0], k[1], k[2], k[3]);
    }
    void trunk(Vector3 from, Vector3 to, float r0, float r1, int sides) {
        const unsigned short first = static_cast<unsigned short>(positions.size());
        for (int i = 0; i <= sides; ++i) {
            const float a = 2 * PI * float(i) / float(sides);
            const Vector3 n{std::cos(a), 0, std::sin(a)};
            vertex(Vector3Add(from, Vector3Scale(n, r0)), n, {0, 0}, 0.55f, 0, false);
            vertex(Vector3Add(to, Vector3Scale(n, r1)), n, {0, 0}, 0.85f, 0, false);
        }
        for (int i = 0; i < sides; ++i) {
            const auto k = static_cast<unsigned short>(first + i * 2);
            quad(k, static_cast<unsigned short>(k + 2), static_cast<unsigned short>(k + 1), static_cast<unsigned short>(k + 3));
        }
    }
    // A fleshy green stem with a rounded end. Its picture coordinates point at a solid part of the bush picture.
    void tube(Vector3 from, Vector3 to, float r) {
        const Vector3 axis = Vector3Normalize(Vector3Subtract(to, from));
        const Vector3 side = Vector3Normalize(Vector3CrossProduct(axis, std::fabs(axis.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})), other = Vector3CrossProduct(axis, side);
        const int sides = 8;
        const unsigned short first = static_cast<unsigned short>(positions.size());
        for (int ring = 0; ring < 4; ++ring) for (int i = 0; i <= sides; ++i) {
            const float a = 2 * PI * float(i) / float(sides), wide = ring < 2 ? 1.0f : ring == 2 ? 0.75f : 0.05f, up = ring < 2 ? 0.0f : ring == 2 ? 0.6f : 1.0f;
            const Vector3 n = Vector3Add(Vector3Scale(side, std::cos(a)), Vector3Scale(other, std::sin(a)));
            const Vector3 centre = Vector3Add(ring ? to : from, Vector3Scale(axis, up * r));
            vertex(Vector3Add(centre, Vector3Scale(n, r * wide)), Vector3Add(n, Vector3Scale(axis, up * 1.5f)), {0.75f, 0.75f}, i % 2 ? 0.95f : 0.65f, 0, true);
        }
        for (int ring = 0; ring < 3; ++ring) for (int i = 0; i < sides; ++i) {
            const auto k = static_cast<unsigned short>(first + ring * (sides + 1) + i);
            const auto up = static_cast<unsigned short>(k + sides + 1);
            quad(k, static_cast<unsigned short>(k + 1), up, static_cast<unsigned short>(up + 1));
        }
    }
    // Leaf clusters spread over an egg-shaped crown.
    void crown(Vector3 centre, Vector3 radius, int count, float size, int picture) {
        for (int i = 0; i < count; ++i) {
            const float y = 1 - 1.75f * (float(i) + 0.5f) / float(count), ring = std::sqrt(std::max(1 - y * y, 0.0f));
            const float a = float(i) * 2.39996f + random(-0.3f, 0.3f), depth = random(0.62f, 0.95f);
            const Vector3 dir{ring * std::cos(a), y, ring * std::sin(a)};
            const Vector3 p = Vector3Add(centre, Vector3Multiply(Vector3Scale(dir, depth), radius));
            // Cards lie roughly along the crown surface, tilted at random.
            const Vector3 tilt = Vector3Normalize(Vector3Add(dir, {random(-0.7f, 0.7f), random(-0.4f, 0.7f), random(-0.7f, 0.7f)}));
            const Vector3 side = Vector3Normalize(Vector3CrossProduct(tilt, {random(-1, 1), random(-0.3f, 0.3f), random(-1, 1)}));
            const float s = size * random(0.8f, 1.2f), shade = 0.50f + 0.28f * (y + 1) / 2 + 0.22f * depth;
            const Vector3 u = Vector3Scale(side, s), v = Vector3Scale(Vector3CrossProduct(tilt, side), s);
            card(Vector3Subtract(p, Vector3Scale(Vector3Add(u, v), 0.5f)), u, v, picture, Vector3Subtract(centre, {0, radius.y * 0.4f, 0}), shade, shade, 0.5f);
        }
    }
    // A closed shape of stacked rings for distant trees: {radius, height} from bottom to top.
    void stack(const std::vector<Vector2>& rings, int sides, Vector3 centre) {
        const unsigned short first = static_cast<unsigned short>(positions.size());
        for (size_t r = 0; r < rings.size(); ++r) for (int i = 0; i <= sides; ++i) {
            const float a = 2 * PI * (float(i % sides) + 0.5f * float(r % 2)) / float(sides), wobble = (i % sides) % 2 ? 0.86f : 1.08f;
            const Vector3 p{std::cos(a) * rings[r].x * wobble, rings[r].y, std::sin(a) * rings[r].x * wobble};
            vertex(p, Vector3Subtract(p, centre), {float(i) / float(sides) * 0.25f, rings[r].y * 0.02f}, 0.55f + 0.45f * float(r) / float(rings.size() - 1), 0.2f, true);
        }
        for (size_t r = 0; r + 1 < rings.size(); ++r) for (int i = 0; i < sides; ++i) {
            const auto k = static_cast<unsigned short>(first + r * size_t(sides + 1) + size_t(i));
            const auto up = static_cast<unsigned short>(k + sides + 1);
            quad(k, static_cast<unsigned short>(k + 1), up, static_cast<unsigned short>(up + 1));
        }
    }
    // A thin tapering branch. Unlike a trunk it takes the colour of the plant.
    void limb(Vector3 from, Vector3 to, float r0, float r1, int sides, float shade0, float shade1) {
        const Vector3 axis = Vector3Normalize(Vector3Subtract(to, from)), side = Vector3Normalize(Vector3CrossProduct(axis, std::fabs(axis.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})), other = Vector3CrossProduct(axis, side);
        const unsigned short first = static_cast<unsigned short>(positions.size());
        for (int i = 0; i <= sides; ++i) {
            const float a = 2 * PI * float(i) / float(sides);
            const Vector3 n = Vector3Add(Vector3Scale(side, std::cos(a)), Vector3Scale(other, std::sin(a)));
            vertex(Vector3Add(from, Vector3Scale(n, r0)), n, {float(i) * 0.1f, from.y * 0.1f}, shade0, 0, true);
            vertex(Vector3Add(to, Vector3Scale(n, r1)), n, {float(i) * 0.1f, to.y * 0.1f}, shade1, 0, true);
        }
        for (int i = 0; i < sides; ++i) {
            const auto k = static_cast<unsigned short>(first + i * 2);
            quad(k, static_cast<unsigned short>(k + 2), static_cast<unsigned short>(k + 1), static_cast<unsigned short>(k + 3));
        }
    }
    void fork(Vector3 from, Vector3 way, float length, float r, int splits, float spread, bool flat) {
        const Vector3 to = Vector3Add(from, Vector3Scale(way, length));
        const float tip = 1 - 0.14f * float(splits);
        limb(from, to, r, r * 0.74f, splits > 1 ? 5 : 4, tip - 0.14f, tip);
        if (!splits) return;
        for (int i = 0; i < (flat ? 2 : 3); ++i) {
            Vector3 next = Vector3Add(way, flat ? Vector3{(i ? spread : -spread) + random(-0.15f, 0.15f), random(-0.1f, 0.3f), random(-0.08f, 0.08f)} : Vector3{random(-spread, spread), random(0.05f, 0.5f), random(-spread, spread)});
            fork(to, Vector3Normalize(next), length * random(0.70f, 0.95f), r * 0.72f, splits - 1, spread, flat);
        }
    }
    void move(size_t first, Vector3 by, float scale) { for (size_t i = first; i < positions.size(); ++i) positions[i] = Vector3Add(Vector3Scale(positions[i], scale), by); }
    // What grows in the sea: 7 kelp, 8 branching coral, 9 table coral, 10 brain coral, 11 sea fan, 12 tube sponge, 13 vent chimney.
    void seaPlant(int kind, bool distant) {
        if (kind == 7) {
            for (int s = 0; s < (distant ? 3 : 5); ++s) {
                const float a = float(s) * 2.4f, tall = random(17, 22), lean = random(0.8f, 2.0f);
                const auto at = [&](float up) { return Vector3{std::cos(a) * (0.5f + lean * up) + 0.35f * std::sin(up * 7 + a), up * tall - 0.5f, std::sin(a) * (0.5f + lean * up) + 0.35f * std::cos(up * 6 + a)}; };
                const int steps = distant ? 6 : 8;
                const float wide = distant ? 0.75f : 0.07f;
                int last = -1;
                for (int i = 0; i <= steps; ++i) { // The stalk is a ribbon.
                    const float up = float(i) / float(steps), w = distant ? wide * (i % 2 ? 1.2f : 0.6f) : wide; const Vector3 p = at(up);
                    const int k = vertex(Vector3Subtract(p, {w * std::sin(a), 0, -w * std::cos(a)}), {std::cos(a), 0.4f, std::sin(a)}, {0.1f, up}, 0.45f + 0.5f * up, up * up, true);
                    vertex(Vector3Add(p, {w * std::sin(a), 0, -w * std::cos(a)}), {std::cos(a), 0.4f, std::sin(a)}, {0.2f, up}, 0.45f + 0.5f * up, up * up, true);
                    if (last >= 0) quad(static_cast<unsigned short>(last), static_cast<unsigned short>(last + 1), static_cast<unsigned short>(k), static_cast<unsigned short>(k + 1));
                    last = k;
                }
                if (!distant) for (int i = 0; i < 24; ++i) { // Long leaves, which hang down a little.
                    const float up = 0.08f + 0.92f * float(i) / 23, b = float(i) * 2.2f + a, reach = random(1.5f, 2.6f) * (up > 0.9f ? 1.4f : 1.0f);
                    const Vector3 p = at(up), out{std::cos(b) * reach, random(-0.9f, 0.3f), std::sin(b) * reach}, side{-std::sin(b) * 0.20f, 0.12f, std::cos(b) * 0.20f}, n{std::cos(b) * 0.4f, 1, std::sin(b) * 0.4f};
                    const float shade = 0.5f + 0.5f * up, sway = up * up;
                    const auto middle = Vector3Add(p, Vector3Add(Vector3Scale(out, 0.5f), {0, 0.18f, 0}));
                    const unsigned short k0 = vertex(p, n, {0.3f, up}, shade * 0.8f, sway, true), k1 = vertex(Vector3Subtract(middle, side), n, {0.4f, up}, shade, std::min(sway + 0.04f, 1.0f), true),
                                         k2 = vertex(Vector3Add(middle, side), n, {0.5f, up}, shade, std::min(sway + 0.04f, 1.0f), true), k3 = vertex(Vector3Add(p, out), n, {0.6f, up}, shade, std::min(sway + 0.08f, 1.0f), true);
                    quad(k0, k1, k2, k3);
                }
            }
        } else if (kind == 8) {
            for (int i = 0; i < (distant ? 4 : 7); ++i) {
                const float a = float(i) * 2.4f, out = i ? 0.75f : 0.1f;
                fork({std::cos(a) * out, -0.4f, std::sin(a) * out}, Vector3Normalize({std::cos(a) * 0.65f * out, 1, std::sin(a) * 0.65f * out}), 1.7f, distant ? 0.34f : 0.22f, distant ? 1 : 2, 0.75f, false);
            }
        } else if (kind == 9) {
            const float plates[4][4] = {{0, 0, 0, 1}, {2.3f, 0.7f, 1.1f, 0.62f}, {-1.7f, 1.5f, 1.4f, 0.55f}, {-0.9f, -0.5f, -2.2f, 0.7f}};
            for (int i = 0; i < (distant ? 2 : 4); ++i) {
                const size_t first = positions.size();
                stack({{0.9f, -0.6f}, {0.5f, 1.0f}, {2.6f, 2.0f}, {4.1f, 2.45f}, {4.2f, 2.62f}, {2.6f, 2.50f}, {0.05f, 2.42f}}, distant ? 8 : 18, {0, 1.2f, 0});
                move(first, {plates[i][0], plates[i][1], plates[i][2]}, plates[i][3]);
            }
        } else if (kind == 10) {
            const float heads[4][4] = {{0, 0, 0, 1}, {2.7f, -0.2f, 0.9f, 0.55f}, {-1.5f, -0.3f, 2.3f, 0.65f}, {-1.9f, -0.2f, -1.9f, 0.45f}};
            for (int i = 0; i < (distant ? 2 : 4); ++i) {
                const size_t first = positions.size();
                stack({{1.9f, -0.5f}, {2.45f, 0.4f}, {2.5f, 1.1f}, {2.15f, 1.9f}, {1.35f, 2.45f}, {0.5f, 2.65f}, {0.02f, 2.68f}}, distant ? 8 : 20, {0, 0.5f, 0});
                move(first, {heads[i][0], heads[i][1], heads[i][2]}, heads[i][3]);
            }
        } else if (kind == 11) {
            for (int i = 0; i < (distant ? 1 : 2); ++i) {
                const size_t first = positions.size();
                fork({0, -0.3f, 0}, {0, 1, 0}, 1.35f, 0.16f, distant ? 3 : 5, 0.55f, true);
                if (i) for (size_t k = first; k < positions.size(); ++k) { std::swap(positions[k].x, positions[k].z); std::swap(normals[k].x, normals[k].z); positions[k].x += 1.3f; positions[k].y *= 0.8f; }
            }
        } else if (kind == 12) {
            for (int i = 0; i < (distant ? 3 : 7); ++i) {
                const size_t first = positions.size();
                stack({{0.35f, -0.4f}, {0.48f, 1.2f}, {0.62f, 2.7f}, {0.58f, 3.3f}, {0.40f, 3.3f}, {0.36f, 1.8f}}, distant ? 5 : 10, {0, 1, 0});
                const float a = float(i) * 2.4f;
                move(first, {std::cos(a) * 0.36f * float(i) * 0.6f, 0, std::sin(a) * 0.36f * float(i) * 0.6f}, random(0.55f, 1.25f));
            }
        } else {
            const float stacks[3][4] = {{0, 0, 0, 1}, {2.4f, 0, 0.8f, 0.62f}, {-1.2f, 0, 2.0f, 0.45f}};
            for (const auto& s : stacks) {
                const size_t first = positions.size();
                stack({{2.3f, -0.8f}, {1.7f, 1.4f}, {1.25f, 4.2f}, {1.35f, 5.6f}, {0.9f, 8.2f}, {1.0f, 9.2f}, {0.62f, 11.2f}, {0.36f, 11.2f}, {0.30f, 9.5f}}, distant ? 7 : 14, {0, 3, 0});
                for (size_t k = first; k < positions.size(); ++k) uvs[k].y = positions[k].y / 11.2f;
                move(first, {s[0], s[1], s[2]}, s[3] * 1.25f);
            }
        }
    }
    Mesh upload() const {
        Mesh mesh{};
        mesh.vertexCount = int(positions.size());
        mesh.triangleCount = int(indices.size() / 3);
        const auto copy = [](const auto& from) {
            const size_t bytes = from.size() * sizeof(from[0]);
            void* to = MemAlloc(static_cast<unsigned>(bytes));
            std::memcpy(to, from.data(), bytes);
            return to;
        };
        mesh.vertices = static_cast<float*>(copy(positions));
        mesh.normals = static_cast<float*>(copy(normals));
        mesh.texcoords = static_cast<float*>(copy(uvs));
        mesh.colors = static_cast<unsigned char*>(copy(colors));
        mesh.indices = static_cast<unsigned short*>(copy(indices));
        UploadMesh(&mesh, false);
        return mesh;
    }
    explicit PlantBuilder(uint32_t seed) : state(seed) {}

public:
    // Kinds are numbered as in the plant map: 1 conifer, 2 broadleaf, 3 palm, 4 bush, 5 acacia, 6 cactus, and from 7 on
    // what grows in the sea.
    static Mesh tree(int kind) {
        PlantBuilder b(uint32_t(kind) * 7919u);
        if (kind >= 7) { b.seaPlant(kind, false); return b.upload(); }
        if (kind == 1) {
            b.trunk({0, -1, 0}, {0, 13.5f, 0}, 0.28f, 0.03f, 5);
            const int tiers = 17;
            for (int t = 0; t < tiers; ++t) {
                const float f = float(t) / float(tiers - 1), y = 1.9f + 12.0f * f, reach = 3.7f * std::pow(1 - f, 0.75f) + 0.75f;
                const int count = t < 10 ? 6 : 5;
                for (int i = 0; i < count; ++i) {
                    const float a = 2 * PI * (float(i) + 0.5f * float(t % 2) + b.random(-0.15f, 0.15f)) / float(count);
                    const Vector3 out{std::cos(a), Lerp(-0.45f, 0.1f, f) + b.random(-0.15f, 0.1f), std::sin(a)}, side{-std::sin(a), (i % 2 ? 0.7f : -0.7f) + b.random(-0.3f, 0.3f), std::cos(a)};
                    const Vector3 u = Vector3Scale(out, reach * b.random(0.85f, 1.1f)), v = Vector3Scale(side, reach * 1.05f);
                    b.card(Vector3Subtract({0, y, 0}, Vector3Scale(v, 0.5f)), u, v, 1, {0, y - 2.2f, 0}, 0.38f, 0.75f + 0.25f * f, 0.25f);
                }
            }
        } else if (kind == 2) {
            b.trunk({0, -1, 0}, {0, 6, 0}, 0.42f, 0.22f, 6);
            b.trunk({0, 3.5f, 0}, {1.8f, 7, 0.8f}, 0.2f, 0.08f, 4);
            b.trunk({0, 4, 0}, {-1.5f, 7.5f, -1.1f}, 0.2f, 0.08f, 4);
            b.crown({0, 8.6f, 0}, {3.4f, 3.1f, 3.3f}, 34, 2.8f, 0); // Several lobes make an uneven crown.
            b.crown({2.2f, 6.7f, 1.0f}, {2.7f, 2.2f, 2.6f}, 20, 2.5f, 0);
            b.crown({-2.0f, 7.1f, -1.4f}, {2.6f, 2.4f, 2.7f}, 20, 2.5f, 0);
            b.crown({-0.6f, 6.4f, 2.1f}, {2.2f, 1.9f, 2.2f}, 14, 2.3f, 0);
        } else if (kind == 3) {
            Vector3 p{0, -1, 0};
            for (int i = 1; i <= 4; ++i) { // A slightly curved trunk.
                const float f = float(i) / 4;
                const Vector3 q{1.6f * f * f, 10.5f * f, 0};
                b.trunk(p, q, 0.30f - 0.04f * float(i), 0.26f - 0.04f * float(i), 5);
                p = q;
            }
            for (int i = 0; i < 13; ++i) {
                const float a = float(i) * 2.39996f, lift = 1.0f - float(i) / 12.0f;
                const Vector3 dir{std::cos(a), 0, std::sin(a)}, side{-dir.z * 1.5f, 0.35f * (i % 2 ? 1.0f : -1.0f), dir.x * 1.5f};
                Vector3 from = p; float angle = Lerp(-0.25f, 1.0f, lift);
                for (int s = 0; s < 3; ++s) { // Each frond bends down in three steps.
                    const Vector3 step = Vector3Scale({dir.x * std::cos(angle), std::sin(angle), dir.z * std::cos(angle)}, 1.45f);
                    unsigned short k[4];
                    for (int c = 0; c < 4; ++c) {
                        const float along = (float(s) + float(c % 2)) / 3;
                        const Vector3 at = Vector3Add(Vector3Add(from, Vector3Scale(step, float(c % 2))), Vector3Scale(side, float(c / 2) - 0.5f));
                        k[c] = b.vertex(at, {dir.x * 0.5f, 1, dir.z * 0.5f}, {(0.01f + 0.98f * along) / 2, (1.01f + 0.98f * float(c / 2)) / 2}, 0.6f + 0.4f * along, 0.8f * along, true);
                    }
                    b.quad(k[0], k[1], k[2], k[3]);
                    from = Vector3Add(from, step); angle -= 0.62f;
                }
            }
        } else if (kind == 5) { // A flat, wide crown on spreading branches.
            b.trunk({0, -1, 0}, {0.3f, 3.4f, 0}, 0.34f, 0.24f, 6);
            for (int i = 0; i < 5; ++i) {
                const float a = 2 * PI * float(i) / 5 + 0.4f;
                b.trunk({0.3f, 3.2f, 0}, {std::cos(a) * 3.1f, 6.6f, std::sin(a) * 3.1f}, 0.17f, 0.05f, 4);
            }
            b.crown({0, 7.1f, 0}, {5.0f, 0.85f, 4.8f}, 40, 2.6f, 0);
            b.crown({1.6f, 7.9f, 0.8f}, {2.9f, 0.6f, 2.8f}, 14, 2.3f, 0);
        } else if (kind == 6) { // A tall stem with two raised arms.
            const auto stem = [&b](Vector3 from, Vector3 to, float r) { b.tube(from, to, r); };
            stem({0, -1, 0}, {0, 6.2f, 0}, 0.42f);
            stem({0, 2.6f, 0}, {1.5f, 3.1f, 0}, 0.28f); stem({1.5f, 2.9f, 0}, {1.6f, 5.2f, 0}, 0.28f);
            stem({0, 3.3f, 0}, {-1.2f, 3.7f, 0.3f}, 0.25f); stem({-1.2f, 3.5f, 0.3f}, {-1.3f, 5.0f, 0.3f}, 0.25f);
        } else {
            b.crown({0, 0.9f, 0}, {1.7f, 1.2f, 1.7f}, 18, 1.7f, 3);
        }
        return b.upload();
    }
    static Mesh distantTree(int kind) {
        if (kind == 3 || kind == 6) return tree(kind); // Simple enough already.
        PlantBuilder b(1);
        if (kind >= 7) { b.seaPlant(kind, true); return b.upload(); }
        if (kind == 1) b.stack({{0.4f, 0.6f}, {3.6f, 1.3f}, {1.9f, 5.2f}, {2.8f, 5.6f}, {1.2f, 9.2f}, {1.9f, 9.6f}, {0.05f, 14.6f}}, 6, {0, 3, 0});
        else if (kind == 2) b.stack({{1.6f, 3.6f}, {4.3f, 6.2f}, {3.9f, 9.3f}, {0.2f, 11.6f}}, 6, {0, 5.5f, 0});
        else if (kind == 5) { b.trunk({0, -1, 0}, {0, 6.5f, 0}, 0.3f, 0.3f, 3); b.stack({{1.2f, 5.6f}, {5.4f, 6.8f}, {4.6f, 7.8f}, {0.3f, 8.5f}}, 7, {0, 5, 0}); }
        else b.stack({{1.5f, 0}, {1.6f, 0.9f}, {0.1f, 1.9f}}, 5, {0, 0, 0});
        return b.upload();
    }
    static Mesh grassTuft() { // Six tapering blades. The shader bends and scales them.
        PlantBuilder b(99);
        for (int i = 0; i < 6; ++i) {
            const float a = b.random(0, 2 * PI), r = b.random(0, 0.22f), turn = b.random(0, 2 * PI), width = b.random(0.018f, 0.032f);
            const Vector3 at{std::cos(a) * r, 0, std::sin(a) * r}, side{std::cos(turn) * width, 0, std::sin(turn) * width};
            const Vector2 luck{b.random(0, 1), b.random(0, 1)};
            unsigned short k[5];
            for (int j = 0; j < 5; ++j) {
                const float up = j < 2 ? 0.0f : j < 4 ? 0.55f : 1.0f, sign = j == 4 ? 0.0f : j % 2 ? 0.8f : -1.0f;
                Vector3 p = Vector3Add(at, Vector3Scale(side, sign));
                p = Vector3Add(Vector3Scale(p, 1 + up * 0.8f), {0, up, 0});
                k[j] = b.vertex(p, {0, 1, 0}, luck, 1, 1, true);
            }
            b.quad(k[0], k[1], k[2], k[3]);
            for (int j : {2, 3, 4}) b.indices.push_back(k[j]);
        }
        return b.upload();
    }
};

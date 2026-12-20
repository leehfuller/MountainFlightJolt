// Where the moving parts of a machine are.
#pragma once
#include "raylib.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

// A turn and a move in the space of a model.
struct Placing {
    Vector3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, move{0, 0, 0};
    Vector3 turned(Vector3 v) const { return x * v.x + y * v.y + z * v.z; }
    Vector3 operator()(Vector3 p) const { return turned(p) + move; }
    Placing then(const Placing& inner) const { return {turned(inner.x), turned(inner.y), turned(inner.z), (*this)(inner.move)}; } // First `inner`, then this.
};

inline Placing moved(Vector3 by) { Placing p; p.move = by; return p; }
inline Placing turnX(float a) { const float c = std::cos(a), s = std::sin(a); return {{1, 0, 0}, {0, c, s}, {0, -s, c}, {0, 0, 0}}; }
inline Placing turnY(float a) { const float c = std::cos(a), s = std::sin(a); return {{c, 0, -s}, {0, 1, 0}, {s, 0, c}, {0, 0, 0}}; }
inline Placing turnZ(float a) { const float c = std::cos(a), s = std::sin(a); return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {0, 0, 0}}; }
// Moves from one rest to the next, so that machines look as if they work: -1 to 1.
inline float steps(double time, double seconds, int salt) {
    const double t = time / seconds, n = std::floor(t);
    const auto rest = [&](double k) { const double v = std::sin(k * 12.9898 + salt * 78.233) * 43758.5453; return (v - std::floor(v)) * 2 - 1; };
    const double part = std::clamp((t - n) * 1.6, 0.0, 1.0);
    return float(rest(n) + (rest(n + 1) - rest(n)) * part * part * (3 - 2 * part));
}

// Scalar helpers that keep the original's floating point behaviour.
// The simulation uses double everywhere and must be built with
// -ffp-contract=off, so that the Wii (which has fused multiply-add) and a PC
// produce the same bits.
#pragma once
#include <cmath>
#include <cstdint>

namespace n {

constexpr double kPi = 3.141592653589793;

struct Vec2 {
    double x = 0, y = 0;
    double LenSq() const { return x * x + y * y; }
    double Len() const { return std::sqrt(x * x + y * y); }
};

// ActionScript's Math.min / Math.max return NaN if either argument is NaN.
inline double Min(double a, double b) {
    if (a != a || b != b) return NAN;
    return a < b ? a : b;
}
inline double Max(double a, double b) {
    if (a != a || b != b) return NAN;
    return a > b ? a : b;
}
inline int IMin(int a, int b) { return a < b ? a : b; }
inline int IMax(int a, int b) { return a > b ? a : b; }

// int(Math.floor(v)) for the small magnitudes used here.
inline int FloorInt(double v) {
    int i = static_cast<int>(v);
    return i - (v < i);
}

inline double WrapAngleShortest(double a) {
    if (!std::isfinite(a)) return 0;
    while (kPi < std::fabs(a)) a += a < 0 ? 2 * kPi : -2 * kPi;
    return a;
}
inline double WrapAnglePos(double a) {
    if (!std::isfinite(a)) return 0;
    while (a < 0 || a > 2 * kPi) a += a < 0 ? 2 * kPi : -2 * kPi;
    return a;
}

// The original's "minimal standard" generator, used by the ragdoll.
struct SimRandom {
    uint32_t seed = 1;
    double Next() {
        seed = static_cast<uint32_t>(uint64_t(seed) * 16807u % 2147483647u);
        return seed / 2147483647.0;
    }
};

// Tick rate. N v2.0 runs its simulation at 60 ticks per second
// (App_MultiPurpose.initialize), one tick per Wii video field.
constexpr double kSimRate = 60;
constexpr double kStep = 40 / kSimRate;      // impulse/velocity scale
constexpr double kTime = kSimRate / 40;      // duration scale

}  // namespace n

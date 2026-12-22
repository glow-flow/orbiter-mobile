#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace orbiter_touch {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py, float pad = 0.0f) const {
        return px >= (x - pad) && px <= (x + w + pad) &&
               py >= (y - pad) && py <= (y + h + pad);
    }
    float maxX() const { return x + w; }
    float maxY() const { return y + h; }
};

inline bool RectsOverlap(const Rect &a, const Rect &b) {
    return (a.x < b.maxX()) && (a.maxX() > b.x) && (a.y < b.maxY()) && (a.maxY() > b.y);
}

// Exponential stick shaping with deadzone:
//  - NaN/Inf -> 0.0f
//  - |raw| <= dz -> 0.0f
//  - odd symmetry: f(-x) == -f(x)
//  - strictly monotonic on [dz, 1.0], bounded in [-1.0, 1.0]
inline float ShapeResponse(float raw, float deadzone) {
    if (!std::isfinite(raw) || !std::isfinite(deadzone)) return 0.0f;
    float dz = std::clamp(deadzone, 0.0f, 0.95f);
    float mag = std::fabs(raw);
    if (mag <= dz) return 0.0f;
    float norm = std::clamp((mag - dz) / (1.0f - dz), 0.0f, 1.0f);
    float shaped = std::pow(norm, 2.2f);
    return (raw < 0.0f) ? -shaped : shaped;
}

// Log-nearest time-warp stepping on {0.1, 1, 10, 100, 1000, 10000}
inline double StepTimeWarp(double cur, bool faster) {
    static constexpr double kSteps[] = { 0.1, 1.0, 10.0, 100.0, 1000.0, 10000.0 };
    static constexpr int kN = 6;
    if (!std::isfinite(cur) || cur <= 0.0) cur = 1.0;
    int idx = 1;
    double bestDist = 1e30;
    double logCur = std::log10(cur);
    for (int i = 0; i < kN; ++i) {
        double d = std::fabs(logCur - std::log10(kSteps[i]));
        if (d < bestDist) { bestDist = d; idx = i; }
    }
    idx = std::clamp(idx + (faster ? 1 : -1), 0, kN - 1);
    return kSteps[idx];
}

// Roll command arbitration from simultaneous RollLeft / RollRight finger state
inline int ComputeRollCmd(bool rollLeftHeld, bool rollRightHeld) {
    return (rollRightHeld ? 1 : 0) - (rollLeftHeld ? 1 : 0);
}

// Trim clamping [-1.0, +1.0]
inline double StepTrim(double curTrim, double delta) {
    if (!std::isfinite(curTrim)) curTrim = 0.0;
    if (!std::isfinite(delta)) delta = 0.0;
    return std::clamp(curTrim + delta, -1.0, 1.0);
}

// MAIN vs RETRO mutual exclusion state helper
struct ThrottleLevels {
    double main = 0.0;
    double hover = 0.0;
    double retro = 0.0;
};

inline void ApplyThrottleLevel(ThrottleLevels &lvl, int mode, double t) {
    double v = std::isfinite(t) ? std::clamp(t, 0.0, 1.0) : 0.0;
    if (mode == 0) { // MAIN
        lvl.main = v;
        if (v > 0.0) lvl.retro = 0.0;
    } else if (mode == 1) { // HOVER
        lvl.hover = v;
    } else if (mode == 2) { // RETRO
        lvl.retro = v;
        if (v > 0.0) lvl.main = 0.0;
    }
}

inline void CutAllThrottles(ThrottleLevels &lvl) {
    lvl.main = 0.0;
    lvl.hover = 0.0;
    lvl.retro = 0.0;
}

} // namespace orbiter_touch

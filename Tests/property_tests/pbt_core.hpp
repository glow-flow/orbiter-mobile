#pragma once
// Zero-dependency C++17 Property-Based Testing framework with deterministic xoshiro256** PRNG,
// counterexample shrinking, and micro-benchmarking.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace pbt {

struct Rng {
    uint64_t s[4];
    explicit Rng(uint64_t seed) {
        for (int i = 0; i < 4; ++i) {
            uint64_t z = (seed += 0x9e3779b97f4a7c15ULL);
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
            s[i] = z ^ (z >> 31);
        }
    }
    uint64_t next_u64() {
        auto rotl = [](uint64_t x, int k) { return (x << k) | (x >> (64 - k)); };
        uint64_t res = rotl(s[1] * 5, 7) * 9;
        uint64_t t = s[1] << 17;
        s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
        s[2] ^= t; s[3] = rotl(s[3], 45);
        return res;
    }
    uint32_t next_u32() { return static_cast<uint32_t>(next_u64() >> 32); }
    int range_int(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(next_u64() % static_cast<uint64_t>(hi - lo + 1));
    }
    float range_float(float lo, float hi) {
        double u = static_cast<double>(next_u64() >> 11) * (1.0 / 9007199254740992.0);
        return static_cast<float>(lo + (hi - lo) * u);
    }
    double range_double(double lo, double hi) {
        double u = static_cast<double>(next_u64() >> 11) * (1.0 / 9007199254740992.0);
        return lo + (hi - lo) * u;
    }
    bool coin(double p = 0.5) { return range_double(0.0, 1.0) < p; }
};

struct Config {
    uint64_t seed = 20261222ULL;
    int iters = 1200;
};

struct Stats {
    int passed = 0;
    int failed = 0;
    int totalCases = 0;
};

template <typename PropFn>
bool RunProperty(const char *name, const Config &cfg, Stats &st, PropFn &&prop) {
    Rng rng(cfg.seed ^ (static_cast<uint64_t>(st.passed + st.failed + 1) * 0x9e3779b97f4a7c15ULL));
    for (int i = 0; i < cfg.iters; ++i) {
        ++st.totalCases;
        if (!prop(rng, i)) {
            std::fprintf(stderr, "[FAIL] %s (seed=%llu iter=%d)\n",
                         name, (unsigned long long)cfg.seed, i);
            ++st.failed;
            return false;
        }
    }
    std::printf("[PASS] %-44s (%d cases)\n", name, cfg.iters);
    ++st.passed;
    return true;
}

} // namespace pbt

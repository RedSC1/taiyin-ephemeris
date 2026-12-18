#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <cstdint>
#include <vector>

struct RandomSample { double tt; size_t body; };
inline std::vector<RandomSample> random_samples(size_t n) {
    uint64_t state = 0x9e3779b97f4a7c15ULL;
    const auto next = [&]() {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return state;
    };
    std::vector<RandomSample> samples;
    samples.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const double tt = 2415020.5 + 36525.0 * static_cast<double>(next() >> 11) / 9007199254740992.0;
        samples.push_back({tt, static_cast<size_t>((next() >> 32) % 10)});
    }
    return samples;
}

static constexpr int N = 4096;
static constexpr double START = 2451545.0;
static constexpr double END = START + 30.0 * 365.25;
static constexpr int SOLAR_COUNT = 68, LUNAR_COUNT = 69;
static constexpr double ADVANCE = 1.0 / 86400.0;

static double epoch(int i, bool spread) {
    return START + (spread ? (i * 7919 % N) * (END - START) / N : i / 96.0);
}
static void require(bool ok, const char* what) {
    if (!ok) { std::cerr << "failed: " << what << '\n'; std::exit(1); }
}
template <class F>
static void bench(const char* name, int n, F f) {
    volatile double sink = f(); // one full warm round
    double rounds[7];
    for (auto& t : rounds) {
        auto a = std::chrono::steady_clock::now();
        sink = f();
        t = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - a).count() / n;
    }
    std::sort(rounds, rounds + 7);
    require(std::isfinite(sink), "nonfinite checksum");
    std::cout << "timing|" << name << '|' << n << '|' << std::fixed
              << std::setprecision(6) << rounds[3] << '|' << sink << '\n';
}

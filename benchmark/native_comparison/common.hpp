#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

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

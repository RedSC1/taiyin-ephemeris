// Build with: cmake --build build --target lunar_eclipse_nine_point_oracle
// Run with the DE442 OPM2 directory as the sole argument. The Rust comparison
// can use this executable via LUNA_LUNAR_TRACK_CPP.
#include "runtime/eclipse/lunar_eclipse_trial.h"
#include "taiyin/runtime/native_context.h"
#include "taiyin/runtime/runtime.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace taiyin;
using namespace taiyin::runtime;

namespace {
void require(bool ok, const char* message) {
    if (ok) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(2);
}

using Results = std::vector<LunarEclipseResult>;
constexpr uint64_t kContacts = TAIYIN_ECLIPSE_INCLUDE_CONTACTS;

size_t run(const NativeCalcContext& context, SplitJulianDate start, SplitJulianDate end,
    bool track, uint64_t flags, Results& out) {
    size_t count = 0;
    const Status status = search_lunar_eclipses_trial_tt(&context, start, end, 0, flags,
        out.data(), out.size(), &count, nullptr, track);
    if (status != TAIYIN_STATUS_OK) {
        std::fprintf(stderr, "lunar search status %d\n", status);
        std::exit(2);
    }
    return count;
}

double median(std::vector<double>& timings) {
    std::sort(timings.begin(), timings.end());
    return (timings[3] + timings[4]) * 0.5;
}

void compare(const Results& baseline, const Results& trial) {
    require(baseline.size() == trial.size(), "equal lunar event counts");
    double peak_ms = 0.0, contact_ms = 0.0;
    for (size_t i = 0; i < baseline.size(); ++i) {
        const auto& a = baseline[i];
        const auto& b = trial[i];
        require(a.kind == b.kind, "same lunar eclipse kind");
        peak_ms = std::max(peak_ms, std::fabs(b.maximum_jd_tt - a.maximum_jd_tt) * 86400000.0);
        for (size_t c = 0; c < TAIYIN_LUNAR_ECLIPSE_CONTACT_COUNT; ++c) {
            const auto ta = a.contact_jd_tt[c];
            const auto tb = b.contact_jd_tt[c];
            const bool valid = split_julian_date_is_finite(ta);
            require(valid == split_julian_date_is_finite(tb), "same lunar contact presence");
            if (valid) contact_ms = std::max(contact_ms, std::fabs(tb - ta) * 86400000.0);
        }
    }
    std::fprintf(stderr, "C++ %zu events maximum changes peak %.6f ms contacts %.6f ms\n",
        baseline.size(), peak_ms, contact_ms);
    require(peak_ms < 0.5 && contact_ms < 3.0, "lunar interpolation regression");
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const char* path = argv[1];
    EphemerisRuntimeConfig cfg;
    cfg.source_paths = &path;
    cfg.source_path_count = 1;
    cfg.load_packaged_data = false;
    cfg.load_builtin_eop = false;
    cfg.segment_cache_max_entries = 4096;
    require(initialize_global_ephemeris_runtime(cfg), "runtime");
    NativeCalcContext context;
    require(native_context_set_route_rule(&context, TAIYIN_EPHEMERIS_ROUTE_OPM2) == TAIYIN_STATUS_OK,
        "OPM2 route");
    const SplitJulianDate near(2460747, 0.5), near_end(2460750, 0.5);
    Results near_result(2);
    const auto n = run(context, near, near_end, false, 0, near_result);
    require(n == 1, "peak-only test event");
    const auto ordinary = near_result.front();
    require(run(context, near, near_end, true, 0, near_result) == 1,
        "peak-only trial event");
    require(ordinary.maximum_jd_tt == near_result.front().maximum_jd_tt
        && ordinary.umbral_magnitude == near_result.front().umbral_magnitude
        && ordinary.penumbral_magnitude == near_result.front().penumbral_magnitude,
        "peak-only geometry unchanged");
    size_t automatic_count = 0;
    require(search_lunar_eclipses_tt(&context, near, near_end, 0, 0,
        near_result.data(), near_result.size(), &automatic_count, nullptr) == TAIYIN_STATUS_OK
        && automatic_count == 1 && ordinary.maximum_jd_tt == near_result.front().maximum_jd_tt
        && ordinary.umbral_magnitude == near_result.front().umbral_magnitude,
        "public peak-only geometry unchanged");

    const SplitJulianDate start(2287184, 0.5), end(2688495, 0.5);
    std::array<Results, 2> rows{Results(3000), Results(3000)};
    std::array<std::vector<double>, 2> wide_ms, near_us;
    std::array<size_t, 2> counts{};
    for (size_t round = 0; round < 9; ++round) {
        for (size_t offset = 0; offset < 2; ++offset) {
            const size_t mode = (round + offset) % 2;
            auto begin = std::chrono::steady_clock::now();
            for (size_t i = 0; i < 300; ++i) {
                require(run(context, near, near_end, mode != 0, kContacts, near_result) == 1,
                    "one lunar eclipse with contacts");
            }
            if (round > 0) near_us[mode].push_back(
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / 300.0);
            begin = std::chrono::steady_clock::now();
            counts[mode] = run(context, start, end, mode != 0, kContacts, rows[mode]);
            if (round > 0) wide_ms[mode].push_back(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
        }
    }
    for (size_t mode = 0; mode < 2; ++mode) rows[mode].resize(counts[mode]);
    compare(rows[0], rows[1]);
    Results automatic(3000);
    require(search_lunar_eclipses_tt(&context, start, end, 0, kContacts,
        automatic.data(), automatic.size(), &automatic_count, nullptr) == TAIYIN_STATUS_OK
        && automatic_count == rows[1].size(), "automatic global lunar contacts");
    for (size_t i = 0; i < automatic_count; ++i) {
        require(automatic[i].maximum_jd_tt == rows[1][i].maximum_jd_tt
            && automatic[i].kind == rows[1][i].kind, "automatic lunar maximum and type");
        for (size_t c = 0; c < TAIYIN_LUNAR_ECLIPSE_CONTACT_COUNT; ++c) {
            const auto a = automatic[i].contact_jd_tt[c];
            const auto b = rows[1][i].contact_jd_tt[c];
            require(a == b || (!split_julian_date_is_finite(a) && !split_julian_date_is_finite(b)),
                "automatic lunar contact time");
        }
    }
    require(rows[0].size() == 2648, "full OPM2 lunar sweep corpus");
    std::fprintf(stderr, "C++ exact/nine-point single us %.3f %.3f; sweep ms %.3f %.3f\n",
        median(near_us[0]), median(near_us[1]), median(wide_ms[0]), median(wide_ms[1]));
    for (size_t mode = 0; mode < 2; ++mode) {
        for (const auto& e : rows[mode]) {
            std::printf("%zu %u", mode, e.kind);
            const auto write = [](SplitJulianDate t) {
                std::printf(" %lld %.17g", static_cast<long long>(t.day_number), t.day_fraction);
            };
            write(e.maximum_jd_tt);
            for (size_t c = 0; c < TAIYIN_LUNAR_ECLIPSE_CONTACT_COUNT; ++c) {
                if (c != TAIYIN_LUNAR_ECLIPSE_CONTACT_GREATEST) write(e.contact_jd_tt[c]);
            }
            std::puts("");
        }
    }
}

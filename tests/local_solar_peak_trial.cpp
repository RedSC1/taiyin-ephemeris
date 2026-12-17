// Build with: cmake --build build --target local_solar_peak_trial
// Run with the DE442 OPM2 directory as the sole argument. The corresponding
// Rust test is local_solar_station_peak_trial_on_opm2.
#include "runtime/eclipse/local_solar_peak_trial.h"
#include "runtime/eclipse/eclipse_time.h"
#include "taiyin/runtime/native_context.h"
#include "taiyin/runtime/runtime.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace taiyin;
using namespace taiyin::runtime;

namespace {
void require(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    std::exit(2);
}

double delta_ms(SplitJulianDate a, SplitJulianDate b) {
    const bool finite = split_julian_date_is_finite(a);
    require(finite == split_julian_date_is_finite(b), "same contact presence");
    return finite ? std::fabs(a - b) * 86400000.0 : 0.0;
}

double inner_residual_ms(const NativeCalcContext& context, SplitJulianDate tt) {
    const auto scalar = [&](SplitJulianDate at) {
        LocalSolarEclipseCircumstances r;
        require(compute_local_solar_circumstances_tt(&context, at, &r, nullptr) == TAIYIN_STATUS_OK,
            "grazing contact geometry");
        return r.center_separation_deg - std::fabs(r.moon_angular_radius_deg - r.sun_angular_radius_deg);
    };
    const double half_second = 0.5 / 86400.0;
    return 1000.0 * std::fabs(scalar(tt) / (scalar(tt + half_second) - scalar(tt - half_second)));
}
}  // namespace

int main(int argc, char** argv) {
    require(argc == 2, "expected OPM2 directory");
    const char* path = argv[1];
    EphemerisRuntimeConfig cfg;
    cfg.source_paths = &path;
    cfg.source_path_count = 1;
    cfg.load_packaged_data = false;
    cfg.load_builtin_eop = false;
    cfg.segment_cache_max_entries = 4096;
    require(initialize_global_ephemeris_runtime(cfg), "runtime");

    struct Case { const char* name; double lon, lat, height; int start; double seed_fraction; bool precise; };
    const Case cases[] = {
        {"Dallas", -96.797, 32.7767, 131.0, 2460405, 0.27, false},
        {"Albuquerque", -106.65, 35.08, 1619.0, 2460225, 0.20, false},
        {"Sisimiut-fast", -53.67, 66.94, 20.0, 2457090, 0.90, false},
        {"Sisimiut-precise", -53.67, 66.94, 20.0, 2457090, 0.90, true},
        {"London", -0.1276, 51.5072, 0.0, 2460405, 0.96, false},
    };
    for (const auto& c : cases) {
        NativeCalcContext context;
        require(native_context_set_route_rule(&context, TAIYIN_EPHEMERIS_ROUTE_OPM2)
            == TAIYIN_STATUS_OK, "OPM2 route");
        require(native_context_set_observer_location(&context,
            native_observer_location_degrees(c.lon, c.lat, c.height)) == TAIYIN_STATUS_OK, "site");
        if (std::strcmp(c.name, "Dallas") == 0) {
            // Nothing crosses this synthetic track's boundaries. The caller
            // can still use its ordinary Besselian path with the same result.
            LocalSolarPeakTrack no_bracket{};
            no_bracket.center = SplitJulianDate(c.start, 0.0);
            no_bracket.coefficients[0][0] = 384400.0;
            no_bracket.coefficients[3][0] = 149597870.7;
            no_bracket.ready = true;
            LocalSolarEclipseResult trial{};
            trial.kind = TAIYIN_ECLIPSE_PARTIAL;
            trial.maximum_jd_tt = no_bracket.center;
            trial.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C1] = trial.maximum_jd_tt;
            require(!try_local_solar_station_track_contacts(
                &context, c.lon, c.lat, c.height, 0, no_bracket, &trial)
                && trial.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C1] == trial.maximum_jd_tt,
                "missing contact bracket leaves the Besselian path available");
        }
        const uint64_t flags = TAIYIN_ECLIPSE_INCLUDE_CONTACTS
            | (c.precise ? TAIYIN_ECLIPSE_LOCAL_PRECISE_VISIBILITY : 0);
        constexpr std::size_t reps = 80, rounds = 8;
        constexpr std::array<LocalSolarTrackMode, 3> modes{{
            LocalSolarTrackMode::Exact, LocalSolarTrackMode::Peak, LocalSolarTrackMode::PeakAndContacts}};
        std::array<std::array<double, rounds>, 3> timings{};
        std::array<LocalSolarEclipseSearchResult, 3> result;
        for (std::size_t round = 0; round <= rounds; ++round) {
            for (std::size_t offset = 0; offset < modes.size(); ++offset) {
                const std::size_t mode = (round + offset) % modes.size();
                const auto before = std::chrono::steady_clock::now();
                for (std::size_t i = 0; i < reps; ++i) {
                    require(search_next_local_solar_eclipse_peak_trial_tt(
                        &context, SplitJulianDate(c.start, 0.0), 0, flags,
                        LocalEclipseVisibility::VisibleOnly, &result[mode], nullptr, modes[mode])
                        == TAIYIN_STATUS_OK, c.name);
                }
                if (round) timings[mode][round - 1] = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - before).count() / reps;
            }
        }
        const auto& a = result[0];
        const auto& p = result[1];
        const auto& b = result[2];
        LocalSolarEclipseSearchResult automatic;
        require(search_next_local_solar_eclipse_tt_with_visibility(
            &context, SplitJulianDate(c.start, 0.0), 0, flags,
            LocalEclipseVisibility::VisibleOnly, &automatic, nullptr) == TAIYIN_STATUS_OK
            && automatic.geometric.kind == b.geometric.kind
            && automatic.geometric.maximum_jd_tt == b.geometric.maximum_jd_tt
            && automatic.visible_maximum_jd_tt == b.visible_maximum_jd_tt, "automatic station track");
        require(a.geometric.kind == b.geometric.kind && a.visibility.kind == b.visibility.kind
            && p.geometric.kind == b.geometric.kind && p.visibility.kind == b.visibility.kind, c.name);
        require(p.geometric.maximum_jd_tt == b.geometric.maximum_jd_tt,
            "contact experiment must not move geometric peak");
        const double peak = delta_ms(a.geometric.maximum_jd_tt, b.geometric.maximum_jd_tt);
        const double visible = delta_ms(a.visible_maximum_jd_tt, b.visible_maximum_jd_tt);
        double contacts = 0.0, incremental = 0.0;
        for (std::size_t k : {TAIYIN_LOCAL_SOLAR_CONTACT_C1, TAIYIN_LOCAL_SOLAR_CONTACT_C2,
                TAIYIN_LOCAL_SOLAR_CONTACT_C3, TAIYIN_LOCAL_SOLAR_CONTACT_C4}) {
            require(delta_ms(automatic.geometric.contact_jd_tt[k], b.geometric.contact_jd_tt[k]) == 0.0
                && delta_ms(automatic.visibility.contact_jd_tt[k], b.visibility.contact_jd_tt[k]) == 0.0,
                "automatic station contacts");
            contacts = std::max(contacts, delta_ms(a.geometric.contact_jd_tt[k], b.geometric.contact_jd_tt[k]));
            contacts = std::max(contacts, delta_ms(a.visibility.contact_jd_tt[k], b.visibility.contact_jd_tt[k]));
            incremental = std::max(incremental, delta_ms(p.geometric.contact_jd_tt[k], b.geometric.contact_jd_tt[k]));
            incremental = std::max(incremental, delta_ms(p.visibility.contact_jd_tt[k], b.visibility.contact_jd_tt[k]));
        }
        require(peak < 1.0 && contacts < 1.0 && incremental < 1.0 && visible < 1.0, "search output precision");
        const auto& tt = b.geometric.maximum_jd_tt;
        const auto median = [](std::array<double, rounds>& a) {
            std::sort(a.begin(), a.end());
            return (a[rounds / 2 - 1] + a[rounds / 2]) * 0.5;
        };
        std::printf("%s C++ exact/peak/contacts %.6f %.6f %.6f ms; Δ ms peak=%.8f contacts=%.8f "
            "incremental=%.8f visible=%.8f; trial TT=%lld %.17g\n",
            c.name, median(timings[0]), median(timings[1]), median(timings[2]), peak, contacts,
            incremental, visible, static_cast<long long>(tt.day_number), tt.day_fraction);

        // Give both fixed-event solvers a rough epoch near the eclipse, not
        // the computed station peak. Compare the usual horizon-clipped output.
        const SplitJulianDate near(tt.day_number, c.seed_fraction);
        LocalSolarEclipseResult fixed_exact, fixed;
        std::array<std::array<double, rounds>, 2> fixed_times{};
        const auto fixed_solve = [&](bool use_track, LocalSolarEclipseResult* out) {
            return use_track
                ? solve_local_solar_eclipse_at_tt(&context, near, flags, out, nullptr)
                : solve_local_solar_eclipse_at_tt_using_track(&context, near, flags, out, nullptr,
                    LocalSolarTrackMode::Exact);
        };
        for (std::size_t round = 0; round <= rounds; ++round) {
            for (std::size_t offset = 0; offset < 2; ++offset) {
                const auto mode = (round + offset) % 2;
                const auto before = std::chrono::steady_clock::now();
                for (std::size_t i = 0; i < reps; ++i) {
                    require(fixed_solve(mode != 0, mode == 0 ? &fixed_exact : &fixed)
                        == TAIYIN_STATUS_OK, c.name);
                }
                if (round) fixed_times[mode][round - 1] = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - before).count() / reps;
            }
        }
        require(fixed_exact.kind == fixed.kind, "fixed eclipse type and visibility");
        double fixed_contacts_ms = 0.0;
        for (std::size_t k = 0; k < TAIYIN_LOCAL_SOLAR_CONTACT_COUNT; ++k) {
            fixed_contacts_ms = std::max(fixed_contacts_ms,
                delta_ms(fixed_exact.contact_jd_tt[k], fixed.contact_jd_tt[k]));
        }
        const double fixed_peak_ms = delta_ms(fixed_exact.maximum_jd_tt, fixed.maximum_jd_tt);
        require(fixed_peak_ms < 1.0 && fixed_contacts_ms < 1.0, "fixed eclipse timing");
        require(std::fabs(fixed_exact.magnitude - fixed.magnitude) < 1e-8
            && std::fabs(fixed_exact.obscuration - fixed.obscuration) < 1e-8,
            "fixed eclipse magnitude and obscuration");
        std::printf("FIXED %s %.6f %.6f ms; peak/contact Δ %.8f %.8f ms",
            c.name, median(fixed_times[0]), median(fixed_times[1]), fixed_peak_ms, fixed_contacts_ms);
        const auto print_jd = [](SplitJulianDate jd) {
            std::printf(" %lld %.17g", static_cast<long long>(jd.day_number), jd.day_fraction);
        };
        print_jd(fixed.maximum_jd_tt);
        for (auto k : {TAIYIN_LOCAL_SOLAR_CONTACT_C1, TAIYIN_LOCAL_SOLAR_CONTACT_C2,
                       TAIYIN_LOCAL_SOLAR_CONTACT_C3, TAIYIN_LOCAL_SOLAR_CONTACT_C4}) {
            print_jd(fixed.contact_jd_tt[k]);
        }
        std::puts("");

        SplitJulianDate near_ut, fixed_peak_ut;
        LocalSolarEclipseResultUt ut;
        require(eclipse_tt_to_ut(context, near, &near_ut, nullptr, nullptr) == TAIYIN_STATUS_OK
            && eclipse_tt_to_ut(context, fixed.maximum_jd_tt, &fixed_peak_ut, nullptr, nullptr) == TAIYIN_STATUS_OK
            && solve_local_solar_eclipse_at_ut(&context, near_ut, flags, &ut, nullptr) == TAIYIN_STATUS_OK
            && ut.kind == fixed.kind && delta_ms(ut.maximum_jd_ut, fixed_peak_ut) < 1.0,
            "fixed UT1 uses the same station solve");
        if (std::strcmp(c.name, "Dallas") == 0) {
            LocalSolarEclipseResult peak_only, legacy_flags;
            require(solve_local_solar_eclipse_at_tt(&context, near,
                TAIYIN_ECLIPSE_LOCAL_PRECISE_VISIBILITY, &peak_only, nullptr) == TAIYIN_STATUS_OK
                && !split_julian_date_is_finite(peak_only.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C1])
                && solve_local_solar_eclipse_at_tt(&context, near, 0, &legacy_flags, nullptr) == TAIYIN_STATUS_OK
                && legacy_flags.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C1]
                    == fixed.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C1],
                "fixed contact flags unchanged");
        }
    }

    for (double lat : {33.43811, 33.43832}) {
        NativeCalcContext context;
        require(native_context_set_route_rule(&context, TAIYIN_EPHEMERIS_ROUTE_OPM2)
            == TAIYIN_STATUS_OK, "OPM2 route");
        require(native_context_set_observer_location(&context,
            native_observer_location_degrees(-96.797, lat, 131.0)) == TAIYIN_STATUS_OK,
            "grazing site");
        const SplitJulianDate start(2460405, 0.0);
        const uint64_t flags = TAIYIN_ECLIPSE_INCLUDE_CONTACTS;
        LocalSolarEclipseSearchResult before, automatic;
        require(search_next_local_solar_eclipse_peak_trial_tt(
            &context, start, 0, flags, LocalEclipseVisibility::VisibleOnly,
            &before, nullptr, LocalSolarTrackMode::Exact) == TAIYIN_STATUS_OK
            && search_next_local_solar_eclipse_tt_with_visibility(&context, start, 0, flags,
                LocalEclipseVisibility::VisibleOnly, &automatic, nullptr) == TAIYIN_STATUS_OK,
            "grazing searches");
        const uint32_t kind = lat < 33.4382 ? TAIYIN_ECLIPSE_TOTAL : TAIYIN_ECLIPSE_PARTIAL;
        require((before.geometric.kind & kind) != 0
            && before.geometric.kind == automatic.geometric.kind, "grazing eclipse type");
        require(delta_ms(before.geometric.maximum_jd_tt, automatic.geometric.maximum_jd_tt) < 1.0,
            "grazing eclipse maximum");
        for (auto k : {TAIYIN_LOCAL_SOLAR_CONTACT_C2, TAIYIN_LOCAL_SOLAR_CONTACT_C3}) {
            const auto a = before.geometric.contact_jd_tt[k];
            const auto b = automatic.geometric.contact_jd_tt[k];
            const double difference = delta_ms(a, b);
            if (kind == TAIYIN_ECLIPSE_TOTAL) {
                const double a_error = inner_residual_ms(context, a);
                const double b_error = inner_residual_ms(context, b);
                std::printf("grazing %.5f contact %zu delta %.6f ms, old/new residual %.6f/%.6f ms\n",
                    lat, static_cast<size_t>(k), difference, a_error, b_error);
                require(b_error < 1.0, "grazing contact agrees with direct ephemeris");
            } else {
                require(!split_julian_date_is_finite(b), "partial must not have inner contacts");
            }
        }
        LocalSolarEclipseResult fixed;
        require(solve_local_solar_eclipse_at_tt(&context, SplitJulianDate(2460409, 0.28),
            flags, &fixed, nullptr) == TAIYIN_STATUS_OK && fixed.kind == automatic.visibility.kind,
            "fixed grazing eclipse type");
        if (kind == TAIYIN_ECLIPSE_TOTAL) {
            for (auto k : {TAIYIN_LOCAL_SOLAR_CONTACT_C2, TAIYIN_LOCAL_SOLAR_CONTACT_C3}) {
                require(inner_residual_ms(context, fixed.contact_jd_tt[k]) < 1.0,
                    "fixed grazing root agrees with direct ephemeris");
            }
        }
    }
}

#include "runtime/eclipse/solar_eclipse_direct_solver.h"
#include "runtime/eclipse/solar_eclipse_besselian_solver.h"

#include "taiyin/apparent_position.h"
#include "taiyin/body_id.h"
#include "taiyin/corrections.h"
#include "taiyin/dispatch.h"
#include "taiyin/runtime/native_context.h"
#include "taiyin/runtime/runtime.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

std::string data_root() {
    const char* root = std::getenv("TAIYIN_REPO_ROOT");
    if (root && root[0] != '\0') {
        return std::string(root) + "/data/ephemerides/opm2/major-bodies/600y";
    }
    return "../data/ephemerides/opm2/major-bodies/600y";
}

taiyin::runtime::NativeCalcContext make_context() {
    taiyin::runtime::NativeCalcContext context;
    taiyin::runtime::native_context_set_geocentric_observer(
        &context, taiyin::TAIYIN_BODY_EARTH, taiyin::TAIYIN_BODY_EARTH);
    taiyin::runtime::native_context_use_solar_deflector(&context);
    context.apparent_options.flags =
        taiyin::TAIYIN_APPARENT_SPHERICAL
        | taiyin::TAIYIN_APPARENT_LIGHT_TIME
        | taiyin::TAIYIN_APPARENT_ABERRATION
        | taiyin::TAIYIN_APPARENT_DEFLECTION;
    context.apparent_options.output_frame_id =
        taiyin::TAIYIN_APPARENT_FRAME_TRUE_ECLIPTIC_OF_DATE;
    context.eclipse_shadow_model_id = static_cast<uint8_t>(
        taiyin::dispatch::ECLIPSE_SHADOW_CHAUVENET);
    return context;
}

double seconds_between(
    const taiyin::SplitJulianDate& a,
    const taiyin::SplitJulianDate& b
) {
    return std::fabs(a - b) * 86400.0;
}

}  // namespace

int main() {
    const std::string root = data_root();
    const std::string sun = root + "/sun.opm2";
    const std::string emb = root + "/emb.opm2";
    const std::string moon = root + "/moon.opm2";
    const char* paths[] = {sun.c_str(), emb.c_str(), moon.c_str()};
    taiyin::runtime::EphemerisRuntimeConfig config;
    config.source_paths = paths;
    config.source_path_count = 3;
    config.load_packaged_data = false;
    config.segment_cache_max_entries = 4096;
    if (!taiyin::runtime::initialize_global_ephemeris_runtime(config)) {
        std::printf("FAIL: initialize runtime from %s\n", root.c_str());
        return 1;
    }

    const taiyin::runtime::NativeCalcContext context = make_context();
    const uint64_t flags = taiyin::runtime::TAIYIN_ECLIPSE_INCLUDE_CONTACTS;
    // 2024-04-08 Dallas: an exaggerated precomputed site offset must not
    // leak into the pair, and the Earth-centered light-time formula moves
    // C4 by about 40 ms even though both routes classify this as total.
    {
        using namespace taiyin;
        using namespace taiyin::runtime;
        NativeCalcContext solar = context;
        solar.model_context.precession_model_id = dispatch::PRECESSION_VONDRAK2011;
        solar.model_context.nutation_model_id = dispatch::NUTATION_IAU2000B;
        solar.model_context.tdb_model_id = dispatch::TDB_FAST_PERIODIC;
        solar.apparent_options.deflection_model_id = TAIYIN_DEFLECTION_MODEL_ERFA;
        CartesianState old_offset{};
        old_offset.position_au.x = 0.01;
        if (native_context_set_route_rule(&solar, TAIYIN_EPHEMERIS_ROUTE_OPM2) != TAIYIN_STATUS_OK
            || native_context_set_delta_t_model(&solar, dispatch::DELTA_T_ESTIMATED_DEFAULT,
                dispatch::EPHEMERIS_FAMILY_DE441) != TAIYIN_STATUS_OK
            || native_context_set_observer_location(&solar,
                native_observer_location_degrees(-96.797, 32.7767, 131.0)) != TAIYIN_STATUS_OK
            || native_context_set_topocentric_observer_offset(&solar, old_offset) != TAIYIN_STATUS_OK) {
            return 1;
        }
        const SplitJulianDate seed(2460409, 0.28);
        LocalSolarEclipseResult local;
        const Status status = solve_local_solar_eclipse_at_tt(&solar, seed, flags, &local, nullptr);
        if (status != TAIYIN_STATUS_OK || (local.kind & TAIYIN_ECLIPSE_TOTAL) == 0
            || !split_julian_date_is_finite(local.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C4])
            || std::fabs((local.contact_jd_tt[TAIYIN_LOCAL_SOLAR_CONTACT_C4] - seed) * 86400.0
                         - 4836.803267456) > 0.001) {
            std::printf("FAIL: local solar barycentric light time / site offset (status=%d)\n", status);
            return 1;
        }
    }
    // 2013-11-03: with the default solar radii, the annular phase at the
    // start of the center line is shorter than the old 10-second sample.
    {
        using namespace taiyin;
        using namespace taiyin::runtime;
        NativeCalcContext solar = context;
        if (native_context_set_route_rule(&solar, TAIYIN_EPHEMERIS_ROUTE_OPM2) != TAIYIN_STATUS_OK) {
            return 1;
        }
        SolarEclipseResult current;
        const auto status = solve_solar_eclipse_direct_for_meeus_k(
            &solar, 171, flags, 0, true, true, &current, nullptr);
        if (status != TAIYIN_STATUS_OK
            || current.kind != (TAIYIN_ECLIPSE_HYBRID | TAIYIN_ECLIPSE_CENTRAL)
            || !split_julian_date_is_finite(current.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C1])
            || !split_julian_date_is_finite(current.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C4])) {
            std::printf("FAIL: 2013-11-03 default solar model status=%d kind=%u\n", status, current.kind);
            return 1;
        }
        SolarEclipseResult filtered;
        if (search_next_solar_eclipse_tt(
                &solar, SplitJulianDate(2456600, 0.0), TAIYIN_ECLIPSE_HYBRID,
                0, &filtered, nullptr) != TAIYIN_STATUS_OK
            || filtered.kind != current.kind
            || filtered.maximum_jd_tt != current.maximum_jd_tt) {
            std::printf("FAIL: 2013-11-03 hybrid classification without requested contacts\n");
            return 1;
        }
        const SplitJulianDate peak = current.maximum_jd_tt;
        const double one_ms = 0.001 / 86400.0;
        for (uint64_t direction : {uint64_t(0), uint64_t(TAIYIN_ECLIPSE_BACKWARD)}) {
            const SplitJulianDate before_peak = peak + (direction ? one_ms : -one_ms);
            SolarEclipseResult found;
            if (search_next_solar_eclipse_tt(&solar, before_peak, 0, flags | direction, &found, nullptr)
                    != TAIYIN_STATUS_OK
                || found.kind != current.kind || found.maximum_jd_tt != peak
                || found.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C1]
                    != current.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C1]
                || search_next_solar_eclipse_tt(&solar, peak, 0, flags | direction, &found, nullptr)
                    != TAIYIN_STATUS_OK
                || (direction ? found.maximum_jd_tt >= peak : found.maximum_jd_tt <= peak)) {
                std::printf("FAIL: exact solar search boundary (backward=%d)\n", direction != 0);
                return 1;
            }
        }
        for (bool start_at_peak : {false, true}) {
            SolarEclipseResult found;
            size_t count = 0;
            const SplitJulianDate start = start_at_peak ? peak : peak - one_ms;
            const SplitJulianDate end = start_at_peak ? peak + one_ms : peak;
            if (search_solar_eclipses_tt(&solar, start, end, 0, flags, &found, 1, &count, nullptr)
                    != TAIYIN_STATUS_OK
                || count != 1 || found.kind != current.kind || found.maximum_jd_tt != peak
                || found.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C1] >= start
                || found.contact_jd_tt[TAIYIN_SOLAR_ECLIPSE_CONTACT_C4] <= end) {
                std::printf("FAIL: inclusive solar range (start_at_peak=%d)\n", start_at_peak);
                return 1;
            }
        }
        native_context_set_eclipse_moon_radius_model(&solar, dispatch::ECLIPSE_MOON_ALMANAC);
        SolarEclipseResult almanac;
        const auto legacy_status = solve_solar_eclipse_direct_for_meeus_k(
            &solar, 171, flags, 0, true, true, &almanac, nullptr);
        if (legacy_status != TAIYIN_STATUS_OK
            || almanac.kind != (TAIYIN_ECLIPSE_TOTAL | TAIYIN_ECLIPSE_CENTRAL)) {
            std::printf("FAIL: 2013-11-03 explicit almanac radius status=%d kind=%u\n",
                legacy_status, almanac.kind);
            return 1;
        }
    }
    int failures = 0;
    int event_count = 0;
    double max_greatest_seconds = 0.0;
    double max_contact_seconds = 0.0;

    // Roughly 1895-2105. The archived solver remains a differential oracle
    // while global search migrates from a Besselian polynomial to direct
    // instantaneous shadow geometry.
    for (int k = -1300; k <= 1300; ++k) {
        taiyin::runtime::SolarEclipseResult direct;
        taiyin::runtime::SolarEclipseResult legacy;
        taiyin::runtime::EphemerisEvalDiagnostic diagnostic{};
        const taiyin::Status direct_status =
            taiyin::runtime::solve_solar_eclipse_direct_for_meeus_k(
                &context, k, flags, 0, true, true, &direct, &diagnostic);
        const taiyin::Status legacy_status =
            taiyin::runtime::solve_solar_eclipse_besselian_for_meeus_k(
                &context, k, flags, true, true, &legacy, &diagnostic);
        if (direct_status != legacy_status) {
            std::printf(
                "FAIL: k=%d status direct=%d legacy=%d\n",
                k, direct_status, legacy_status);
            ++failures;
            continue;
        }
        if (direct_status != taiyin::TAIYIN_STATUS_OK) continue;
        if (direct.kind != legacy.kind) {
            // The 1935-01-05 eclipse is the smallest partial eclipse in the
            // NASA 1901-2000 catalog. The legacy scaled-radius test misses it,
            // while the exact cone/ellipsoid discriminant correctly retains
            // this grazing event.
            if (k == -804
                && direct.kind
                    == (taiyin::runtime::TAIYIN_ECLIPSE_PARTIAL
                        | taiyin::runtime::TAIYIN_ECLIPSE_NONCENTRAL)
                && legacy.kind == taiyin::runtime::TAIYIN_ECLIPSE_NONE
                && std::fabs(
                    taiyin::split_julian_date_to_double(direct.maximum_jd_tt)
                        - 2427807.733171296)
                    < 60.0 / 86400.0) {
                if (!(direct.penumbral_margin_km <= 0.0)) {
                    std::printf(
                        "FAIL: k=%d grazing eclipse has positive penumbral margin %.6f km\n",
                        k,
                        direct.penumbral_margin_km);
                    ++failures;
                }
                ++event_count;
                continue;
            }
            std::printf(
                "FAIL: k=%d kind direct=%u legacy=%u jd=%.9f pen_margin_km=%.6f axis_km=%.6f\n",
                k,
                direct.kind,
                legacy.kind,
                taiyin::split_julian_date_to_double(direct.maximum_jd_tt),
                direct.penumbral_margin_km,
                direct.axis_distance_km);
            ++failures;
            continue;
        }
        if (direct.kind == taiyin::runtime::TAIYIN_ECLIPSE_NONE) continue;
        ++event_count;
        const double greatest_seconds = seconds_between(
            direct.maximum_jd_tt, legacy.maximum_jd_tt);
        max_greatest_seconds = std::max(max_greatest_seconds, greatest_seconds);
        if (greatest_seconds > 0.1) {
            std::printf(
                "FAIL: k=%d greatest difference=%.6f seconds\n",
                k, greatest_seconds);
            ++failures;
        }
        for (size_t index = 0;
             index < taiyin::runtime::TAIYIN_SOLAR_ECLIPSE_CONTACT_COUNT;
             ++index) {
            const bool direct_finite = taiyin::split_julian_date_is_finite(
                direct.contact_jd_tt[index]);
            const bool legacy_finite = taiyin::split_julian_date_is_finite(
                legacy.contact_jd_tt[index]);
            if (direct_finite != legacy_finite) {
                std::printf(
                    "FAIL: k=%d contact=%zu finite direct=%d legacy=%d\n",
                    k, index, direct_finite ? 1 : 0, legacy_finite ? 1 : 0);
                ++failures;
                continue;
            }
            if (!direct_finite) continue;
            const double contact_seconds = seconds_between(
                direct.contact_jd_tt[index], legacy.contact_jd_tt[index]);
            max_contact_seconds = std::max(max_contact_seconds, contact_seconds);
            if (contact_seconds > 1.0) {
                std::printf(
                    "FAIL: k=%d contact=%zu difference=%.6f seconds\n",
                    k, index, contact_seconds);
                ++failures;
            }
        }
    }

    std::printf(
        "solar_direct_solver events=%d max_greatest_seconds=%.6f max_contact_seconds=%.6f\n",
        event_count, max_greatest_seconds, max_contact_seconds);
    return failures == 0 ? 0 : 1;
}

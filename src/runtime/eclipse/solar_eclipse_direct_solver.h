#ifndef TAIYIN_RUNTIME_SOLAR_ECLIPSE_DIRECT_SOLVER_H
#define TAIYIN_RUNTIME_SOLAR_ECLIPSE_DIRECT_SOLVER_H

#include <cstdint>

#include "taiyin/runtime/eclipse_search.h"

namespace taiyin {
namespace runtime {

// A non-finite bound leaves that side open. Next/previous searches exclude
// their starting epoch; range searches include both endpoints.
struct DirectSolarSearchWindow {
    SplitJulianDate start_tt;
    SplitJulianDate end_tt;
    bool include_start;
    bool include_end;

    bool contains(SplitJulianDate tt) const noexcept {
        if (split_julian_date_is_finite(start_tt)
            && (tt < start_tt || (!include_start && tt == start_tt))) return false;
        if (split_julian_date_is_finite(end_tt)
            && (tt > end_tt || (!include_end && tt == end_tt))) return false;
        return true;
    }
};

// Internal evaluation selection: null keeps the old correction window, and
// use_track=false is a fully evaluated reference. The guarded trial remains
// available for comparison with the ordinary nine-point production path.
struct DirectSolarTrackStats {
    size_t built = 0;
    size_t rejected_fit = 0;
    size_t grazing_retry = 0;
    size_t hybrid_retry = 0;
    size_t contact_retry = 0;
    size_t direct_pairs = 0;
    size_t interpolated_pairs = 0;
};

struct DirectSolarEvaluationPolicy {
    // Fit evaluated apparent positions regardless of how the source
    // partitions its data into coefficient segments or files.
    bool use_track = false;
    DirectSolarTrackStats* stats = nullptr;
    bool guarded = true;
};

const DirectSolarEvaluationPolicy& default_solar_evaluation_policy() noexcept;

// Global event solver based on instantaneous Sun/Moon vectors and direct
// shadow-cone/ellipsoid geometry. It does not construct a Besselian polynomial;
// those remain a route and bulk-local sampling acceleration layer.
Status solve_solar_eclipse_direct_for_meeus_k(
    const NativeCalcContext* context,
    int k,
    uint64_t flags,
    uint32_t kind_filter,
    bool fill_location,
    bool refine_central_kind,
    SolarEclipseResult* out,
    EphemerisEvalDiagnostic* diagnostic,
    const DirectSolarSearchWindow* window = nullptr,
    const DirectSolarEvaluationPolicy* policy = nullptr
) noexcept;

Status search_next_solar_eclipse_direct_tt(
    const NativeCalcContext*, SplitJulianDate, uint32_t, uint64_t,
    SolarEclipseResult*, EphemerisEvalDiagnostic*, const DirectSolarEvaluationPolicy*
) noexcept;

Status search_solar_eclipses_direct_tt(
    const NativeCalcContext*, SplitJulianDate, SplitJulianDate, uint32_t, uint64_t,
    SolarEclipseResult*, size_t, size_t*, EphemerisEvalDiagnostic*, const DirectSolarEvaluationPolicy*
) noexcept;

Status search_first_solar_eclipses_direct_tt(
    const NativeCalcContext*, SplitJulianDate, SplitJulianDate, uint32_t, uint64_t,
    SolarEclipseResult*, size_t, size_t*, EphemerisEvalDiagnostic*, const DirectSolarEvaluationPolicy*
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_SOLAR_ECLIPSE_DIRECT_SOLVER_H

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
    bool inclusive;

    bool contains(SplitJulianDate tt) const noexcept {
        if (split_julian_date_is_finite(start_tt)
            && (tt < start_tt || (!inclusive && tt == start_tt))) return false;
        if (split_julian_date_is_finite(end_tt)
            && (tt > end_tt || (!inclusive && tt == end_tt))) return false;
        return true;
    }
};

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
    const DirectSolarSearchWindow* window = nullptr
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_SOLAR_ECLIPSE_DIRECT_SOLVER_H

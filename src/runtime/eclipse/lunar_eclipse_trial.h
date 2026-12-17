#ifndef TAIYIN_RUNTIME_LUNAR_ECLIPSE_TRIAL_H
#define TAIYIN_RUNTIME_LUNAR_ECLIPSE_TRIAL_H

#include "taiyin/runtime/eclipse_search.h"

namespace taiyin {
namespace runtime {

// Internal evaluation selection. The nine-point fit is only eligible for
// global circular-limb queries with contact times requested.
Status search_lunar_eclipses_trial_tt(
    const NativeCalcContext*, SplitJulianDate, SplitJulianDate, uint32_t, uint64_t,
    LunarEclipseResult*, size_t, size_t*, EphemerisEvalDiagnostic*, bool use_track
) noexcept;

// Local visibility needs the existing exact global contacts.
Status search_next_lunar_eclipse_using_tt(
    const NativeCalcContext*, SplitJulianDate, uint32_t, uint64_t,
    LunarEclipseResult*, EphemerisEvalDiagnostic*, bool use_track
) noexcept;

Status search_next_lunar_eclipse_using_ut(
    const NativeCalcContext*, SplitJulianDate, uint32_t, uint64_t,
    LunarEclipseResultUt*, EphemerisEvalDiagnostic*, bool use_track
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_LUNAR_ECLIPSE_TRIAL_H

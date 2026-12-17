#ifndef TAIYIN_RUNTIME_OBSERVED_POSITION_INTERNAL_H
#define TAIYIN_RUNTIME_OBSERVED_POSITION_INTERNAL_H

#include "taiyin/runtime/native_context.h"

namespace taiyin {
namespace runtime {

// ICRF station offset for a UT1/TT pair, without requiring an EOP table.
Status compute_true_equator_model_observer_offset(
    const NativeCalcContext& context,
    const NativeObserverLocation& location,
    const SplitJulianDate& jd_ut1,
    const SplitJulianDate& jd_tt,
    bool with_acceleration,
    CartesianState* out
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif

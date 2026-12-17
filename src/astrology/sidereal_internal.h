#ifndef TAIYIN_ASTROLOGY_SIDEREAL_INTERNAL_H
#define TAIYIN_ASTROLOGY_SIDEREAL_INTERNAL_H

#include "taiyin/astrology/sidereal.h"
#include "taiyin/coordinates.h"

#include <memory>

namespace taiyin {
namespace astrology {
namespace internal {

// The optional identity/keepalive pair lets C ABI cleanup use the existing
// ownership-aware removal without recycling a detached model's data address.
Status add_owned_reference_epoch_ayanamsha_model(
    int model_id, SplitJulianDate reference_jd_tt, double mean_offset_rad,
    AyanamshaModelEntry* out_identity, std::shared_ptr<const void>* out_keepalive
) noexcept;

uint32_t ayanamsha_evaluation_flags(uint32_t native_position_flags) noexcept;

uint64_t ayanamsha_context_flags(uint64_t sidereal_flags) noexcept;

Status effective_native_context(
    const runtime::NativeCalcContext* native_context,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    runtime::NativeCalcContext* out
) noexcept;

Status calc_ayanamsha_tt_with_position_flags(
    const runtime::NativeCalcContext* native_context,
    int ayanamsha_id,
    SplitJulianDate jd_tt,
    uint64_t native_position_flags,
    uint64_t sidereal_flags,
    double* out_ayanamsha_rad
) noexcept;

Status calc_longitude_nutation_tt(
    const runtime::NativeCalcContext* native_context,
    SplitJulianDate jd_tt,
    uint64_t native_position_flags,
    double* out_dpsi_rad,
    int ayanamsha_id,
    uint64_t sidereal_flags
) noexcept;

// ICRF to the fully shifted fixed zodiac. The caller supplies the effective
// precession context, as for the ordinary sidereal position pipeline.
Status calc_fixed_sidereal_frame(
    const runtime::NativeCalcContext& effective,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd,
    Matrix3x3* out
) noexcept;

}  // namespace internal
}  // namespace astrology
}  // namespace taiyin

#endif  // TAIYIN_ASTROLOGY_SIDEREAL_INTERNAL_H

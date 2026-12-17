#ifndef TAIYIN_RUNTIME_ECLIPSE_TRACK_ELIGIBILITY_H
#define TAIYIN_RUNTIME_ECLIPSE_TRACK_ELIGIBILITY_H

#include "internal/earth_orientation.h"
#include "taiyin/body_id.h"
#include "taiyin/runtime/native_context.h"

namespace taiyin {
namespace runtime {

// A sampled fit assumes smooth, built-in geometry. Keep user-defined route
// and model evaluations on the ordinary path, without inferring smoothness.
inline bool eclipse_track_has_builtin_inputs(const NativeCalcContext& context) noexcept {
    switch (context.route_rule_id) {
    case TAIYIN_EPHEMERIS_ROUTE_AUTO:
    case TAIYIN_EPHEMERIS_ROUTE_OPM2:
    case TAIYIN_EPHEMERIS_ROUTE_SPK:
    case TAIYIN_EPHEMERIS_ROUTE_SEMI_ANALYTIC:
        break;
    default:
        return false;
    }
    const auto& models = context.model_context;
    const auto& apparent = context.apparent_options;
    const auto obliquity = models.obliquity_model_id;
    const bool supported_obliquity = obliquity == dispatch::PRECESSION_VONDRAK2011
        || obliquity == dispatch::PRECESSION_IAU1976 || obliquity == dispatch::PRECESSION_IAU2000
        || obliquity == dispatch::PRECESSION_IAU2006 || obliquity == dispatch::PRECESSION_NEWCOMB1895;
    return context.observer_id == TAIYIN_BODY_EARTH
        && (models.tdb_model_id == dispatch::TDB_FAST_PERIODIC || models.tdb_model_id == dispatch::TDB_SOFA_FULL)
        && (models.frame_route_id == dispatch::FRAME_ROUTE_EQUINOX || models.frame_route_id == dispatch::FRAME_ROUTE_CIRS)
        && supported_obliquity
        && internal::builtin_earth_orientation_models(models.precession_model_id, models.nutation_model_id, nullptr)
        && !apparent.custom_output_frame_evaluator
        && apparent.aberration_model_id == dispatch::ABERRATION_ANNUAL_RELATIVISTIC
        && apparent.light_time_method_id == 0 && apparent.shapiro_delay_model_id == 0
        && (apparent.deflector_count == 0
            || (apparent.deflector_count == 1 && apparent.deflectors
                && apparent.deflectors[0].body_id == TAIYIN_BODY_SUN));
}

}  // namespace runtime
}  // namespace taiyin

#endif

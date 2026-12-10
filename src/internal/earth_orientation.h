#ifndef TAIYIN_INTERNAL_EARTH_ORIENTATION_H
#define TAIYIN_INTERNAL_EARTH_ORIENTATION_H

#include "taiyin/dispatch.h"

namespace taiyin {
namespace dispatch {
namespace wrappers {
bool is_builtin_precession(const PrecessionModelEntry& entry) noexcept;
bool is_builtin_nutation(const NutationModelEntry& entry) noexcept;
}
}
namespace internal {

struct EarthOrientation {
    Matrix3x3 precession;
    Matrix3x3 equator;
    NutationAngles nutation;
    double eo_rad;
};

// Resolves defaults as well as explicit IDs and checks the registered
// callbacks. The generation lets a speculative caller discard stale work.
bool builtin_earth_orientation_models(int precession, int nutation,
    uint64_t* generation) noexcept;

// Shared model resolution for apparent matrices and terrestrial rotation.
bool earth_orientation(int precession, int nutation, const SplitJulianDate& tt,
    bool locate_origin, EarthOrientation* out) noexcept;
// Event searches can pin their dispatch entries for the whole solve.
bool equinox_orientation(const dispatch::PrecessionModelEntry& precession,
    const dispatch::NutationModelEntry& nutation, const SplitJulianDate& tt,
    EarthOrientation* out) noexcept;
bool celestial_intermediate_model(int precession, int nutation, const SplitJulianDate& tt,
    double dx, double dy, Matrix3x3* out) noexcept;
bool mean_eo_model(int precession, const SplitJulianDate& tt, double* eo) noexcept;

// Vondrak et al. Eq. (26)/Table 9 expressed with the IERS Eq. (5.8)
// sign convention and zero at J2000. Predictor, not the accepted integral.
double vondrak_mean_locator_predictor(const SplitJulianDate& tt) noexcept;
// Independent-of-production-approximation quadrature for validation. Caller
// controls the maximum span of each eighth-order integration panel in days.
bool integrate_cio_locator(int precession, int nutation, bool mean_only,
    const SplitJulianDate& tt, double step_days, double* out) noexcept;

}
}
#endif

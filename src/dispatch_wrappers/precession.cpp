#include "taiyin/dispatch.h"
#include "taiyin/observer.h"
#include "internal/erfa_cirs_subset.h"

namespace taiyin {
namespace dispatch {
namespace wrappers {

static bool vondrak2011(const SplitJulianDate& jd_tt, const void* /*data*/, Matrix3x3* out, double* out_mean_obliquity_rad) {
    return vondrak2011_precession_matrix(jd_tt, out, out_mean_obliquity_rad);
}

static bool iau2006(const SplitJulianDate& jd_tt, const void* /*data*/, Matrix3x3* out, double* out_mean_obliquity_rad) {
    return iau2006_precession_matrix(jd_tt, out, out_mean_obliquity_rad);
}

static bool iau1976(const SplitJulianDate& jd_tt, const void* /*data*/, Matrix3x3* out, double* out_mean_obliquity_rad) {
    return iau1976_precession_matrix(jd_tt, out, out_mean_obliquity_rad);
}

static bool newcomb1895(const SplitJulianDate& jd_tt, const void* /*data*/, Matrix3x3* out, double* out_mean_obliquity_rad) {
    return newcomb1895_precession_matrix(jd_tt, out, out_mean_obliquity_rad);
}

static bool iau2000(const SplitJulianDate& tt, const void*, Matrix3x3* out, double* eps) {
    if (!out || !split_julian_date_is_finite(tt)) return false;
    double obliquity = 0.0;
    internal::erfa_bp00(tt, out->m, &obliquity);
    if (eps) *eps = obliquity;
    return true;
}

bool is_builtin_precession(const PrecessionModelEntry& entry) noexcept {
    switch (entry.model_id) {
    case PRECESSION_VONDRAK2011: return entry.eval == vondrak2011;
    case PRECESSION_IAU2006: return entry.eval == iau2006;
    case PRECESSION_IAU1976: return entry.eval == iau1976;
    case PRECESSION_NEWCOMB1895: return entry.eval == newcomb1895;
    case PRECESSION_IAU2000: return entry.eval == iau2000;
    default: return false;
    }
}

void register_builtin_precession_wrappers() {
    static bool registered = (
        register_precession_model(PRECESSION_VONDRAK2011, vondrak2011),
        register_precession_model(PRECESSION_IAU2006, iau2006),
        register_precession_model(PRECESSION_IAU1976, iau1976),
        register_precession_model(PRECESSION_NEWCOMB1895, newcomb1895),
        register_precession_model(PRECESSION_IAU2000, iau2000),
        true);
    static bool prioritized = []() -> bool {
        // The default runtime supports epochs far outside the intended
        // polynomial span of IAU 2006.  Prefer the coherent long-term
        // equator/ecliptic model; callers that require the IAU standard can
        // continue to select PRECESSION_IAU2006 explicitly.
        const int order[] = { PRECESSION_VONDRAK2011, PRECESSION_IAU2006 };
        return set_precession_priority_order(order, sizeof(order) / sizeof(order[0]));
    }();
    (void)registered;
    (void)prioritized;
}

}  // namespace wrappers
}  // namespace dispatch
}  // namespace taiyin

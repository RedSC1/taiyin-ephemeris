#include "taiyin/dispatch.h"
#include "taiyin/observer.h"
#include "internal/erfa_cirs_subset.h"

namespace taiyin {
namespace dispatch {
namespace wrappers {

static bool iau2000b(const SplitJulianDate& jd_tt, const void* /*data*/, NutationAngles* out) {
    if (!split_julian_date_is_finite(jd_tt) || !iau2000b_nutation(jd_tt, out)) return false;
    out->mean_obliquity_rad = internal::erfa_obl00(jd_tt);
    out->true_obliquity_rad = out->mean_obliquity_rad + out->deps_rad;
    return true;
}

static bool iau2000a(const SplitJulianDate& jd_tt, const void* /*data*/, NutationAngles* out) {
    if (!out || !split_julian_date_is_finite(jd_tt)) return false;
    internal::erfa_nut00a(jd_tt, &out->dpsi_rad, &out->deps_rad);
    out->mean_obliquity_rad = internal::erfa_obl00(jd_tt);
    out->true_obliquity_rad = out->mean_obliquity_rad + out->deps_rad;
    return true;
}

static bool iau1980(const SplitJulianDate& tt, const void*, NutationAngles* out) {
    if (!out || !split_julian_date_is_finite(tt)) return false;
    internal::erfa_nut80(tt, &out->dpsi_rad, &out->deps_rad);
    out->mean_obliquity_rad = internal::erfa_obl80(tt);
    out->true_obliquity_rad = out->mean_obliquity_rad + out->deps_rad;
    return true;
}

bool is_builtin_nutation(const NutationModelEntry& entry) noexcept {
    switch (entry.model_id) {
    case NUTATION_IAU2000A: return entry.eval == iau2000a;
    case NUTATION_IAU2000B: return entry.eval == iau2000b;
    case NUTATION_IAU1980: return entry.eval == iau1980;
    default: return false;
    }
}

void register_builtin_nutation_wrappers() {
    static bool registered = (
        register_nutation_model(NUTATION_IAU2000B, iau2000b),
        register_nutation_model(NUTATION_IAU2000A, iau2000a),
        register_nutation_model(NUTATION_IAU1980, iau1980),
        true);
    static bool prioritized = []() -> bool {
        const int order[] = { NUTATION_IAU2000B, NUTATION_IAU2000A };
        return set_nutation_priority_order(order, sizeof(order) / sizeof(order[0]));
    }();
    (void)registered;
    (void)prioritized;
}

}  // namespace wrappers
}  // namespace dispatch
}  // namespace taiyin

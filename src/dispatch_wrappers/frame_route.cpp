#include "taiyin/dispatch.h"
#include "taiyin/observer.h"
#include "internal/earth_orientation.h"

namespace taiyin {
namespace dispatch {
namespace wrappers {

static bool equinox(const SplitJulianDate& /*jd_ut1*/, const SplitJulianDate& jd_tt, const void* data, Matrix3x3* out) {
    const FrameRouteDispatchData* d = static_cast<const FrameRouteDispatchData*>(data);
    internal::EarthOrientation o;
    if (!d || !out || !internal::earth_orientation(d->precession_model, d->nutation_model, jd_tt, false, &o)) return false;
    *out = o.equator;
    return true;
}

static bool cirs(const SplitJulianDate& /*jd_ut1*/, const SplitJulianDate& jd_tt, const void* data, Matrix3x3* out) {
    const FrameRouteDispatchData* d = static_cast<const FrameRouteDispatchData*>(data);
    return d && internal::celestial_intermediate_model(d->precession_model, d->nutation_model,
        jd_tt, d->dx_rad, d->dy_rad, out);
}

void register_builtin_frame_route_wrappers() {
    static bool registered = (
        register_frame_route(FRAME_ROUTE_EQUINOX, equinox),
        register_frame_route(FRAME_ROUTE_CIRS, cirs),
        true);
    (void)registered;
}

}  // namespace wrappers
}  // namespace dispatch
}  // namespace taiyin

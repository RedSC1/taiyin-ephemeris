#ifndef TAIYIN_RUNTIME_ECLIPSE_RADIUS_MODEL_H
#define TAIYIN_RUNTIME_ECLIPSE_RADIUS_MODEL_H

#include "taiyin/dispatch.h"
#include "taiyin/geodetic_constants.h"

namespace taiyin {
namespace runtime {

inline double eclipse_moon_radius_km(int model) noexcept {
    dispatch::EclipseMoonRadiusModelEntry entry;
    if (dispatch::find_eclipse_moon_radius_model(model, &entry)) {
        return entry.radius_km;
    }
    return (model == dispatch::ECLIPSE_MOON_MEAN)
        ? 1737.4 : 0.2725076 * TAIYIN_WGS84_A_KM;
}

}  // namespace runtime
}  // namespace taiyin

#endif

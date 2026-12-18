#ifndef TAIYIN_RUNTIME_ECLIPSE_RADIUS_MODEL_H
#define TAIYIN_RUNTIME_ECLIPSE_RADIUS_MODEL_H

#include "taiyin/dispatch.h"
#include <limits>

namespace taiyin {
namespace runtime {

inline double eclipse_moon_radius_km(int model) noexcept {
    dispatch::EclipseMoonRadiusModelEntry entry;
    if (dispatch::find_eclipse_moon_radius_model(model, &entry)) {
        return entry.radius_km;
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace runtime
}  // namespace taiyin

#endif

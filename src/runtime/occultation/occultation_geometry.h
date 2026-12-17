#ifndef TAIYIN_RUNTIME_OCCULTATION_GEOMETRY_H
#define TAIYIN_RUNTIME_OCCULTATION_GEOMETRY_H

#include "taiyin/vector3.h"
#include <cmath>

namespace taiyin {
namespace runtime {
namespace occultation_geometry {

// acos(dot) loses the small angle when cos(angle) rounds to ±1.
inline double separation_rad(const Vector3& a, const Vector3& b) noexcept {
    return std::atan2(vector3_norm(vector3_cross(a, b)), vector3_dot(a, b));
}

struct GeodeticPoint {
    bool valid;
    double longitude_rad;
    double latitude_rad;

    GeodeticPoint() noexcept;
};

struct AxisState {
    Vector3 moon_llr;
    Vector3 target_llr;
    double gast_rad;

    AxisState() noexcept;
};

struct AxisProjection {
    GeodeticPoint center_intersection;
    GeodeticPoint nearest_observer;
    int center_line_hits_earth;

    AxisProjection() noexcept;
};

void initialize_axis(
    const Vector3& moon_llr,
    const Vector3& target_llr,
    double gast_rad,
    AxisState* out
) noexcept;

GeodeticPoint intersect_axis_with_earth(
    const Vector3& moon_llr,
    const Vector3& target_llr,
    double gast_rad
) noexcept;

GeodeticPoint intersect_axis_with_earth(const AxisState& state) noexcept;

// Signed squared distance to the limb in the scaled sphere: positive for a
// secant, zero for tangency, negative for a miss, NaN for a degenerate axis.
double axis_earth_clearance_km2(
    const Vector3& moon_llr,
    const Vector3& target_llr
) noexcept;

// Use only at a limb epoch found with axis_earth_clearance_km2. Evaluate the
// closest point, not either of the two ill-conditioned roots at tangency.
GeodeticPoint axis_earth_tangent_point(const AxisState& state) noexcept;

GeodeticPoint find_nearest_observer(const AxisState& state) noexcept;

AxisProjection project_axis_to_earth(const AxisState& state) noexcept;

double surface_distance_km(
    double longitude_a_rad,
    double latitude_a_rad,
    double longitude_b_rad,
    double latitude_b_rad
) noexcept;

}  // namespace occultation_geometry
}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_OCCULTATION_GEOMETRY_H

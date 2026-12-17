#include "taiyin/astrology/houses.h"

#include "runtime/core/native_context_checks.h"
#include "houses_internal.h"
#include "sidereal_internal.h"
#include "internal/earth_orientation.h"

#include "taiyin/angle.h"
#include "taiyin/dispatch.h"
#include "taiyin/earth_rotation.h"
#include "taiyin/time.h"
#include "taiyin/vector3.h"

#include <cmath>

namespace taiyin {
namespace astrology {
namespace {

constexpr double kHouseSpeedStepDays = 1.0 / 86400.0;
constexpr double kHouseSpeedDiscontinuityRad = 1.0e-12;

struct HouseGeometry {
    double armc_rad;
    double observer_latitude_rad;
    double true_obliquity_rad;
};

Status calc_house_geometry(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    SplitJulianDate jd_tt,
    HouseGeometry& out,
    Matrix3x3* out_true_equator = nullptr
) noexcept {
    if (!context
        || !split_julian_date_is_finite(jd_ut)
        || !split_julian_date_is_finite(jd_tt)
        || !runtime::native_context_has_observer_location(*context)) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    if (context->model_context.obliquity_model_id != 0) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }

    ::taiyin::internal::EarthOrientation o;
    if (!::taiyin::internal::earth_orientation(
            context->model_context.precession_model_id,
            context->model_context.nutation_model_id,
            jd_tt, true, &o)) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    const double gast = earth_rotation_angle_rad(jd_ut) - o.eo_rad;
    out.armc_rad = normalize_radians(gast + context->observer_location.longitude_rad);
    out.observer_latitude_rad = context->observer_location.latitude_rad;
    out.true_obliquity_rad = o.nutation.true_obliquity_rad;
    if (out_true_equator) *out_true_equator = o.equator;
    return TAIYIN_STATUS_OK;
}

Vector3 matrix_row(const Matrix3x3& m, int i) noexcept {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

double longitude_in_frame(const Vector3& v, const Matrix3x3& m) noexcept {
    return std::atan2(vector3_dot(v, matrix_row(m, 1)), vector3_dot(v, matrix_row(m, 0)));
}

Status project_house_geometry(
    const Matrix3x3& true_equator, const Matrix3x3& zodiac,
    HouseGeometry* geometry, double* shift
) noexcept {
    const Vector3 equator_pole = matrix_row(true_equator, 2);
    const Vector3 zodiac_pole = matrix_row(zodiac, 2);
    // The oriented intersection is the auxiliary x-axis. In particular there
    // is no sign flip based on which side of the reference epoch we are on.
    const Vector3 node = vector3_cross(equator_pole, zodiac_pole);
    const double sine = vector3_norm(node);
    if (!std::isfinite(sine) || sine < 1.0e-14) return TAIYIN_ERROR_INVALID_ARGUMENT;
    geometry->true_obliquity_rad = std::atan2(sine, vector3_dot(equator_pole, zodiac_pole));
    geometry->armc_rad = normalize_radians(
        geometry->armc_rad - longitude_in_frame(node, true_equator));
    *shift = longitude_in_frame(node, zodiac);
    return TAIYIN_STATUS_OK;
}

Status calc_house_positions_impl(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    SplitJulianDate jd_tt,
    int house_system_id,
    HouseResult* out
) noexcept {
    if (!out) return TAIYIN_ERROR_INVALID_ARGUMENT;
    *out = HouseResult();
    HouseGeometry geometry;
    const Status status = calc_house_geometry(context, jd_ut, jd_tt, geometry);
    if (status != TAIYIN_STATUS_OK) return status;
    return calc_houses_from_armc(
        geometry.armc_rad, geometry.observer_latitude_rad,
        geometry.true_obliquity_rad, house_system_id, out);
}

Status calc_house_position_geometric_impl(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    SplitJulianDate jd_tt,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags
) noexcept {
    HouseGeometry geometry;
    const Status status = calc_house_geometry(context, jd_ut, jd_tt, geometry);
    if (status != TAIYIN_STATUS_OK) return status;
    return calc_house_position_from_ecliptic(
        geometry.armc_rad, geometry.observer_latitude_rad,
        geometry.true_obliquity_rad, house_system_id,
        ecliptic_longitude_rad, ecliptic_latitude_rad, options, out, out_result_flags);
}

double angular_rate(double before, double after, double step_days) noexcept {
    return normalize_signed_radians(after - before) / (2.0 * step_days);
}

void fill_house_speeds(
    const HouseResult& before,
    const HouseResult& after,
    double step_days,
    HouseResult* out,
    bool whole_sign_has_moving_zero
) noexcept {
    if (!out || before.resolved_system_id != out->resolved_system_id
        || after.resolved_system_id != out->resolved_system_id) {
        if (out) out->flags |= TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE;
        return;
    }
    if (out->resolved_system_id == TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN) {
        // In a fixed-plane projection a snapped cusp also has a smoothly
        // moving auxiliary origin. Only a sign-sized jump is a discontinuity.
        const double limit = whole_sign_has_moving_zero
            ? 15.0 * TAIYIN_DEG_TO_RAD : kHouseSpeedDiscontinuityRad;
        for (int i = 0; i < 12; ++i) {
            if (std::fabs(normalize_signed_radians(
                    after.cusp_longitude_rad[i]
                    - before.cusp_longitude_rad[i])) > limit) {
                out->flags |= TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE;
                return;
            }
        }
    }
    out->armc_rate_rad_per_day = angular_rate(before.armc_rad, after.armc_rad, step_days);
    out->ascendant_rate_rad_per_day =
        angular_rate(before.ascendant_rad, after.ascendant_rad, step_days);
    out->midheaven_rate_rad_per_day =
        angular_rate(before.midheaven_rad, after.midheaven_rad, step_days);
    out->vertex_rate_rad_per_day =
        angular_rate(before.vertex_rad, after.vertex_rad, step_days);
    out->east_point_rate_rad_per_day =
        angular_rate(before.east_point_rad, after.east_point_rad, step_days);
    for (int i = 0; i < 12; ++i) {
        out->cusp_longitude_rate_rad_per_day[i] = angular_rate(
            before.cusp_longitude_rad[i],
            after.cusp_longitude_rad[i],
            step_days);
    }
}

Status ut_from_tt(
    const runtime::NativeCalcContext& context,
    SplitJulianDate jd_tt,
    SplitJulianDate* out_jd_ut
) noexcept {
    if (!out_jd_ut || !split_julian_date_is_finite(jd_tt)) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    SplitJulianDate jd_ut;
    double delta_t = runtime::native_context_delta_t_seconds(context, jd_tt);
    if (!tt_to_ut1_split_jd(jd_tt, delta_t, &jd_ut)) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    for (int iteration = 0; iteration < 3; ++iteration) {
        delta_t = runtime::native_context_delta_t_seconds(context, jd_ut);
        if (!tt_to_ut1_split_jd(jd_tt, delta_t, &jd_ut)) {
            return TAIYIN_ERROR_UNSUPPORTED;
        }
    }
    if (!split_julian_date_is_finite(jd_ut)) return TAIYIN_ERROR_UNSUPPORTED;
    *out_jd_ut = jd_ut;
    return TAIYIN_STATUS_OK;
}

bool tt_from_ut(
    const runtime::NativeCalcContext& context,
    SplitJulianDate jd_ut,
    SplitJulianDate* out_jd_tt
) noexcept {
    const double delta_t = runtime::native_context_delta_t_seconds(context, jd_ut);
    return ut1_to_tt_split_jd(jd_ut, delta_t, out_jd_tt);
}

template <typename Sample>
Status calc_houses_at_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    HouseResult* out,
    const Sample& sample,
    bool whole_sign_has_moving_zero = false
) noexcept {
    if (!context || !out || !split_julian_date_is_finite(jd_ut)) {
        if (out) *out = HouseResult();
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    SplitJulianDate jd_tt;
    if (!tt_from_ut(*context, jd_ut, &jd_tt)) {
        *out = HouseResult();
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    const Status status = sample(jd_ut, jd_tt, out);
    if (status != TAIYIN_STATUS_OK) return status;

    HouseResult before;
    HouseResult after;
    const SplitJulianDate before_ut = jd_ut - kHouseSpeedStepDays;
    const SplitJulianDate after_ut = jd_ut + kHouseSpeedStepDays;
    SplitJulianDate before_tt;
    SplitJulianDate after_tt;
    const bool before_time_ok = tt_from_ut(*context, before_ut, &before_tt);
    const bool after_time_ok = tt_from_ut(*context, after_ut, &after_tt);
    const Status before_status = before_time_ok
        ? sample(before_ut, before_tt, &before) : TAIYIN_ERROR_UNSUPPORTED;
    const Status after_status = after_time_ok
        ? sample(after_ut, after_tt, &after) : TAIYIN_ERROR_UNSUPPORTED;
    if (before_status != TAIYIN_STATUS_OK || after_status != TAIYIN_STATUS_OK) {
        out->flags |= TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE;
        return TAIYIN_STATUS_OK;
    }
    fill_house_speeds(before, after, kHouseSpeedStepDays, out, whole_sign_has_moving_zero);
    return TAIYIN_STATUS_OK;
}

template <typename Sample>
Status calc_houses_at_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    HouseResult* out,
    const Sample& sample,
    bool whole_sign_has_moving_zero = false
) noexcept {
    if (!context || !out || !split_julian_date_is_finite(jd_tt)) {
        if (out) *out = HouseResult();
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    SplitJulianDate jd_ut(0, NAN);
    const Status status = ut_from_tt(*context, jd_tt, &jd_ut);
    if (status != TAIYIN_STATUS_OK) {
        if (out) *out = HouseResult();
        return status;
    }
    const Status result_status = sample(jd_ut, jd_tt, out);
    if (result_status != TAIYIN_STATUS_OK) return result_status;

    HouseResult before;
    HouseResult after;
    const SplitJulianDate before_tt = jd_tt - kHouseSpeedStepDays;
    const SplitJulianDate after_tt = jd_tt + kHouseSpeedStepDays;
    SplitJulianDate before_ut(0, NAN);
    SplitJulianDate after_ut(0, NAN);
    const Status before_time_status = ut_from_tt(*context, before_tt, &before_ut);
    const Status after_time_status = ut_from_tt(*context, after_tt, &after_ut);
    if (before_time_status != TAIYIN_STATUS_OK || after_time_status != TAIYIN_STATUS_OK
        || sample(before_ut, before_tt, &before) != TAIYIN_STATUS_OK
        || sample(after_ut, after_tt, &after) != TAIYIN_STATUS_OK) {
        out->flags |= TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE;
        return TAIYIN_STATUS_OK;
    }
    fill_house_speeds(before, after, kHouseSpeedStepDays, out, whole_sign_has_moving_zero);
    return TAIYIN_STATUS_OK;
}

Status calc_sidereal_houses_at(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd,
    bool allow_projection,
    bool input_is_tt,
    HouseResult* out
) noexcept {
    if (out) *out = HouseResult();
    const uint64_t allowed_flags = allow_projection
        ? (TAIYIN_SIDEREAL_KNOWN_FLAGS & ~TAIYIN_SIDEREAL_POSITION_FLAGS_MASK)
        : TAIYIN_SIDEREAL_PRECESSION_POLICY_FLAGS;
    const bool fixed = (sidereal_flags & TAIYIN_SIDEREAL_FIXED_REFERENCE_PLANE_FLAGS) != 0u;
    if (!context || !out || !split_julian_date_is_finite(jd)
        || (sidereal_flags & ~allowed_flags) != 0u
        || (!fixed && (split_julian_date_is_finite(reference_epoch_jd)
            || (sidereal_flags & TAIYIN_SIDEREAL_REFERENCE_EPOCH_UT1) != 0u))) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    runtime::NativeCalcContext effective;
    const Status status = internal::effective_native_context(
        context, ayanamsha_id, sidereal_flags, &effective);
    if (status != TAIYIN_STATUS_OK) return status;
    Matrix3x3 zodiac;
    if (fixed) {
        const Status frame_status = internal::calc_fixed_sidereal_frame(
            effective, ayanamsha_id, sidereal_flags, reference_epoch_jd, &zodiac);
        if (frame_status != TAIYIN_STATUS_OK) return frame_status;
    }

    const auto sample = [&](SplitJulianDate ut, SplitJulianDate tt, HouseResult* result)
        -> Status {
        HouseGeometry geometry;
        Matrix3x3 equator;
        Status sample_status = calc_house_geometry(&effective, ut, tt, geometry,
            fixed ? &equator : nullptr);
        if (sample_status != TAIYIN_STATUS_OK) return sample_status;

        double shift_rad = 0.0;
        if (fixed) {
            sample_status = project_house_geometry(equator, zodiac, &geometry, &shift_rad);
            if (sample_status != TAIYIN_STATUS_OK) return sample_status;
        }
        HouseResult chart;
        sample_status = internal::calc_houses_from_armc_with_policy(
            geometry.armc_rad, geometry.observer_latitude_rad,
            geometry.true_obliquity_rad, house_system_id, !allow_projection, &chart);
        if (sample_status != TAIYIN_STATUS_OK) return sample_status;

        if (!fixed) {
            // True-of-date geometry needs the offset including longitude nutation.
            double offset;
            sample_status = calc_ayanamsha_tt(&effective, ayanamsha_id, tt, sidereal_flags, &offset);
            if (sample_status != TAIYIN_STATUS_OK) return sample_status;
            shift_rad = -offset;
        }
        const auto shift = [shift_rad](double longitude) {
            return normalize_radians(longitude + shift_rad);
        };
        chart.ascendant_rad = shift(chart.ascendant_rad);
        chart.midheaven_rad = shift(chart.midheaven_rad);
        chart.vertex_rad = shift(chart.vertex_rad);
        chart.east_point_rad = shift(chart.east_point_rad);
        if (!fixed && chart.resolved_system_id == TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN) {
            const double sign = std::floor(rad_to_deg(chart.ascendant_rad) / 30.0);
            for (int i = 0; i < 12; ++i) {
                chart.cusp_longitude_rad[i] = deg_to_rad(30.0 * std::fmod(sign + i, 12.0));
            }
        } else {
            // Whole Sign in a fixed plane is snapped in the auxiliary geometry
            // before the shift, as in Swiss Ephemeris and RustEph.
            for (double& cusp : chart.cusp_longitude_rad) cusp = shift(cusp);
        }
        // ARMC is an equatorial angle and does not use the zodiac zero point.
        *result = chart;
        return TAIYIN_STATUS_OK;
    };
    return input_is_tt ? calc_houses_at_tt(context, jd, out, sample, fixed)
                       : calc_houses_at_ut(context, jd, out, sample, fixed);
}

}  // namespace

Status calc_houses_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    HouseResult* out
) noexcept {
    return calc_houses_at_ut(context, jd_ut, out,
        [=](SplitJulianDate ut, SplitJulianDate tt, HouseResult* result) {
            return calc_house_positions_impl(context, ut, tt, house_system_id, result);
        });
}

Status calc_houses_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    HouseResult* out
) noexcept {
    return calc_houses_at_tt(context, jd_tt, out,
        [=](SplitJulianDate ut, SplitJulianDate tt, HouseResult* result) {
            return calc_house_positions_impl(context, ut, tt, house_system_id, result);
        });
}

Status calc_sidereal_houses_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    HouseResult* out
) noexcept {
    return calc_sidereal_houses_at(context, jd_ut, house_system_id, ayanamsha_id,
        sidereal_flags, SplitJulianDate(0, NAN), false, false, out);
}

Status calc_sidereal_houses_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    HouseResult* out
) noexcept {
    return calc_sidereal_houses_at(context, jd_tt, house_system_id, ayanamsha_id,
        sidereal_flags, SplitJulianDate(0, NAN), false, true, out);
}

Status calc_sidereal_houses_ut_ex(
    const runtime::NativeCalcContext* context, SplitJulianDate jd_ut,
    int house_system_id, int ayanamsha_id, uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd, HouseResult* out
) noexcept {
    return calc_sidereal_houses_at(context, jd_ut, house_system_id, ayanamsha_id,
        sidereal_flags, reference_epoch_jd, true, false, out);
}

Status calc_sidereal_houses_tt_ex(
    const runtime::NativeCalcContext* context, SplitJulianDate jd_tt,
    int house_system_id, int ayanamsha_id, uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd, HouseResult* out
) noexcept {
    return calc_sidereal_houses_at(context, jd_tt, house_system_id, ayanamsha_id,
        sidereal_flags, reference_epoch_jd, true, true, out);
}

Status calc_house_position_geometric_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags
) noexcept {
    if (out) *out = HousePositionResult();
    if (out_result_flags) *out_result_flags = 0;
    if (!context || !out || !split_julian_date_is_finite(jd_ut)
        || (options & ~TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX) != 0u) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    SplitJulianDate jd_tt;
    if (!tt_from_ut(*context, jd_ut, &jd_tt)) return TAIYIN_ERROR_UNSUPPORTED;
    return calc_house_position_geometric_impl(
        context, jd_ut, jd_tt, house_system_id,
        ecliptic_longitude_rad, ecliptic_latitude_rad, options, out, out_result_flags);
}

Status calc_house_position_geometric_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags
) noexcept {
    if (out) *out = HousePositionResult();
    if (out_result_flags) *out_result_flags = 0;
    if (!context || !out || !split_julian_date_is_finite(jd_tt)
        || (options & ~TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX) != 0u) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    SplitJulianDate jd_ut;
    const Status status = ut_from_tt(*context, jd_tt, &jd_ut);
    if (status != TAIYIN_STATUS_OK) return status;
    return calc_house_position_geometric_impl(
        context, jd_ut, jd_tt, house_system_id,
        ecliptic_longitude_rad, ecliptic_latitude_rad, options, out, out_result_flags);
}

}  // namespace astrology
}  // namespace taiyin

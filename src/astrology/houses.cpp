#include "taiyin/astrology/houses.h"

#include "runtime/core/native_context_checks.h"
#include "sidereal_internal.h"

#include "taiyin/angle.h"
#include "taiyin/dispatch.h"
#include "taiyin/earth_rotation.h"
#include "taiyin/time.h"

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
    HouseGeometry& out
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

    Matrix3x3 precession;
    double mean_obliquity = 0.0;
    NutationAngles nutation;
    if (!dispatch::eval_precession(
            context->model_context.precession_model_id,
            jd_tt,
            nullptr,
            &precession,
            &mean_obliquity)
        || !dispatch::eval_nutation(
            context->model_context.nutation_model_id,
            jd_tt,
            nullptr,
            &nutation)) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    const double true_obliquity = mean_obliquity + nutation.deps_rad;
    double gast = 0.0;
    if (!std::isfinite(true_obliquity)
        || !gast_model_rad(
            context->model_context.precession_model_id,
            context->model_context.nutation_model_id,
            jd_ut,
            jd_tt,
            &gast)) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    out.armc_rad = normalize_radians(gast + context->observer_location.longitude_rad);
    out.observer_latitude_rad = context->observer_location.latitude_rad;
    out.true_obliquity_rad = true_obliquity;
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
    HouseResult* out
) noexcept {
    if (!out || before.resolved_system_id != out->resolved_system_id
        || after.resolved_system_id != out->resolved_system_id) {
        if (out) out->flags |= TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE;
        return;
    }
    if (out->resolved_system_id == TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN) {
        for (int i = 0; i < 12; ++i) {
            if (std::fabs(normalize_signed_radians(
                    after.cusp_longitude_rad[i]
                    - before.cusp_longitude_rad[i])) > kHouseSpeedDiscontinuityRad) {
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
    double delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
            context.delta_t_model_id,
            context.ephemeris_family_id,
            jd_tt,
            nullptr,
            nullptr);
    if (!tt_to_ut1_split_jd(jd_tt, delta_t, &jd_ut)) {
        return TAIYIN_ERROR_UNSUPPORTED;
    }
    for (int iteration = 0; iteration < 3; ++iteration) {
        delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
            context.delta_t_model_id,
            context.ephemeris_family_id,
            jd_ut,
            nullptr,
            nullptr);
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
    const double delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
        context.delta_t_model_id, context.ephemeris_family_id, jd_ut, nullptr, nullptr);
    return ut1_to_tt_split_jd(jd_ut, delta_t, out_jd_tt);
}

template <typename Sample>
Status calc_houses_at_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    HouseResult* out,
    const Sample& sample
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
    fill_house_speeds(before, after, kHouseSpeedStepDays, out);
    return TAIYIN_STATUS_OK;
}

template <typename Sample>
Status calc_houses_at_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    HouseResult* out,
    const Sample& sample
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
    fill_house_speeds(before, after, kHouseSpeedStepDays, out);
    return TAIYIN_STATUS_OK;
}

Status calc_sidereal_houses_at(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    bool input_is_tt,
    HouseResult* out
) noexcept {
    if (out) *out = HouseResult();
    if (!context || !out || !split_julian_date_is_finite(jd)
        || (sidereal_flags & ~TAIYIN_SIDEREAL_PRECESSION_POLICY_FLAGS) != 0u) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    runtime::NativeCalcContext effective;
    const Status status = internal::effective_native_context(
        context, ayanamsha_id, sidereal_flags, &effective);
    if (status != TAIYIN_STATUS_OK) return status;

    const auto sample = [&](SplitJulianDate ut, SplitJulianDate tt, HouseResult* result)
        -> Status {
        HouseResult tropical;
        Status sample_status = calc_house_positions_impl(
            &effective, ut, tt, house_system_id, &tropical);
        if (sample_status != TAIYIN_STATUS_OK) return sample_status;

        // The geometry is true-of-date, so subtract the ayanamsha including
        // longitude nutation, not just the mean offset.
        double offset;
        sample_status = calc_ayanamsha_tt(&effective, ayanamsha_id, tt, sidereal_flags, &offset);
        if (sample_status != TAIYIN_STATUS_OK) return sample_status;
        const auto shift = [offset](double longitude) {
            return normalize_radians(longitude - offset);
        };
        tropical.ascendant_rad = shift(tropical.ascendant_rad);
        tropical.midheaven_rad = shift(tropical.midheaven_rad);
        tropical.vertex_rad = shift(tropical.vertex_rad);
        tropical.east_point_rad = shift(tropical.east_point_rad);
        if (tropical.resolved_system_id == TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN) {
            const double sign = std::floor(rad_to_deg(tropical.ascendant_rad) / 30.0);
            for (int i = 0; i < 12; ++i) {
                tropical.cusp_longitude_rad[i] = deg_to_rad(30.0 * std::fmod(sign + i, 12.0));
            }
        } else {
            for (double& cusp : tropical.cusp_longitude_rad) cusp = shift(cusp);
        }
        // ARMC is an equatorial angle and does not use the zodiac zero point.
        *result = tropical;
        return TAIYIN_STATUS_OK;
    };
    return input_is_tt ? calc_houses_at_tt(context, jd, out, sample)
                       : calc_houses_at_ut(context, jd, out, sample);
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
        sidereal_flags, false, out);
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
        sidereal_flags, true, out);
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

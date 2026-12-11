#include "runtime/visibility/visibility_search_internal.h"

#include "internal/earth_orientation.h"
#include "runtime/visibility/visibility_math_internal.h"
#include "runtime/visibility/visibility_sampling_internal.h"

#include "taiyin/angle.h"
#include "taiyin/dispatch.h"
#include "taiyin/runtime/observed_position.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace taiyin {
namespace runtime {
namespace {

constexpr double kDefaultCoarseStepDays = 2.0 / 24.0;
constexpr double kExtremumToleranceDays = 0.0005 / 86400.0;
constexpr double kDefaultRootToleranceDays = 1.0e-10;
constexpr double kDefaultResidualToleranceRad = 1.0e-6;

double nan_value() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

SplitJulianDate invalid_jd() noexcept {
    return SplitJulianDate(0, nan_value());
}

void clear_result(VisibilityAltitudeSearchResult* out) noexcept {
    if (!out) return;
    *out = VisibilityAltitudeSearchResult();
}

int crossing_direction_from_residuals(double y0, double y1) noexcept {
    if (y1 > y0) return TAIYIN_VISIBILITY_CROSSING_RISING;
    if (y1 < y0) return TAIYIN_VISIBILITY_CROSSING_SETTING;
    return TAIYIN_VISIBILITY_CROSSING_ANY;
}

bool crossing_direction_matches(int actual, int requested) noexcept {
    return requested == TAIYIN_VISIBILITY_CROSSING_ANY
        || actual == TAIYIN_VISIBILITY_CROSSING_ANY
        || actual == requested;
}

bool valid_search_spec(const VisibilityAltitudeSearchSpec& spec) noexcept {
    const bool has_custom_sampler = spec.residual_sampler != 0;
    return (has_custom_sampler
            || (spec.body_id >= 0
        && (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_CENTER_ALTITUDE
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_UPPER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_UPPER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_LOWER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB)
        && (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_CENTER_ALTITUDE
            || spec.physical_radius_km >= 0.0)))
        && (spec.crossing_direction == TAIYIN_VISIBILITY_CROSSING_ANY
            || spec.crossing_direction == TAIYIN_VISIBILITY_CROSSING_RISING
            || spec.crossing_direction == TAIYIN_VISIBILITY_CROSSING_SETTING)
        && split_julian_date_is_finite(spec.start_jd_ut)
        && split_julian_date_is_finite(spec.end_jd_ut)
        && spec.end_jd_ut > spec.start_jd_ut
        && std::isfinite(spec.target_altitude_rad);
}

double radius_distance_au(const VisibilityAltitudeSearchSpec& spec, double sampled_distance_au) noexcept {
    return spec.angular_radius_distance_au > 0.0 ? spec.angular_radius_distance_au : sampled_distance_au;
}

void update_range(
    VisibilityAltitudeSearchResult* out,
    const SplitJulianDate& jd_ut,
    double residual_rad
) noexcept {
    if (!out || !std::isfinite(residual_rad)) return;
    if (out->sample_count + out->refine_count == 1 || residual_rad < out->min_residual_rad) {
        out->min_residual_rad = residual_rad;
        out->min_residual_jd_ut = jd_ut;
    }
    if (out->sample_count + out->refine_count == 1 || residual_rad > out->max_residual_rad) {
        out->max_residual_rad = residual_rad;
        out->max_residual_jd_ut = jd_ut;
    }
}

Status sample_residual(
    const NativeCalcContext* context,
    const VisibilityAltitudeSearchSpec& spec,
    const SplitJulianDate& jd_ut,
    double* out_residual_rad,
    VisibilityAltitudeSearchResult* result,
    bool refine_sample,
    EphemerisEvalDiagnostic* diagnostic
) noexcept {
    if (!out_residual_rad) return TAIYIN_ERROR_INVALID_ARGUMENT;
    *out_residual_rad = nan_value();

    if (spec.residual_sampler) {
        const Status st = spec.residual_sampler(
            spec.residual_sampler_data,
            jd_ut,
            out_residual_rad,
            diagnostic);
        if (st != TAIYIN_STATUS_OK) return st;
        if (!std::isfinite(*out_residual_rad)) return TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED;
        if (result) {
            if (refine_sample) ++result->refine_count;
            else ++result->sample_count;
            update_range(result, jd_ut, *out_residual_rad);
        }
        return TAIYIN_STATUS_OK;
    }

    // Non-null only for paired searches with built-in, fixed inputs and no
    // diagnostic or route-tracking side effects to replay.
    auto* cache = spec.sample_cache;
    if (cache && cache->model_generation != dispatch::model_registry_generation()) {
        cache = nullptr;
    }
    if (cache) {
        for (size_t i = 0; i < cache->count; ++i) {
            const auto& entry = cache->entries[i];
            if (entry.epoch != jd_ut) continue;
            *out_residual_rad = entry.residual;
            if (result) {
                if (refine_sample) ++result->refine_count;
                else ++result->sample_count;
                update_range(result, jd_ut, entry.residual);
            }
            return TAIYIN_STATUS_OK;
        }
    }

    uint64_t flags = spec.observed_flags;
    if (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_UPPER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_UPPER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_LOWER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB) {
        flags &= ~TAIYIN_OBSERVED_REFRACTION;
    }

    double altitude = 0.0;
    double azimuth = 0.0;
    double hour_angle = 0.0;
    double distance = 0.0;
    const Status st = visibility_sample_body_center_horizontal_ut(
        context,
        spec.body_id,
        jd_ut,
        flags,
        &altitude,
        &azimuth,
        &hour_angle,
        &distance,
        0,
        0,
        diagnostic);
    if (st != TAIYIN_STATUS_OK) return st;

    double event_altitude = altitude;
    if (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_UPPER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_UPPER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_LOWER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB) {
        const double radius = visibility_angular_radius_rad(
            spec.physical_radius_km,
            radius_distance_au(spec, distance));
        if (!std::isfinite(radius)) return TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED;
        const bool lower_limb = spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_LOWER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB;
        event_altitude = lower_limb ? altitude - radius : altitude + radius;
        if (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_UPPER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB) {
            Status refr_st = visibility_apply_refraction_from_context(
                context, event_altitude, spec.observed_flags, &event_altitude);
            if (refr_st != TAIYIN_STATUS_OK) return refr_st;
        }
    }

    const double residual = event_altitude - spec.target_altitude_rad;
    if (!std::isfinite(residual)) return TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED;
    *out_residual_rad = residual;
    if (cache && cache->count < cache->entries.size()) {
        cache->entries[cache->count++] = {jd_ut, residual};
    }
    if (result) {
        if (refine_sample) ++result->refine_count;
        else ++result->sample_count;
        update_range(result, jd_ut, residual);
    }
    return TAIYIN_STATUS_OK;
}

bool bracket_crosses(
    double y0,
    double y1,
    double tolerance,
    int requested_direction,
    int* out_direction
) noexcept {
    if (!visibility_has_crossing(y0, y1, tolerance)) return false;
    const int direction = crossing_direction_from_residuals(y0, y1);
    if (!crossing_direction_matches(direction, requested_direction)) return false;
    if (out_direction) *out_direction = direction;
    return true;
}


Status refine_bisection(
    const NativeCalcContext* context,
    const VisibilityAltitudeSearchSpec& spec,
    const SplitJulianDate& t0,
    double y0,
    const SplitJulianDate& t1,
    double y1,
    double tolerance_days,
    VisibilityAltitudeSearchResult* out,
    EphemerisEvalDiagnostic* diagnostic
) noexcept {
    if (!out) return TAIYIN_ERROR_INVALID_ARGUMENT;
    SplitJulianDate a = t0;
    SplitJulianDate b = t1;
    double fa = y0;
    double fb = y1;

    if (std::fabs(fa) <= spec.residual_tolerance_rad) {
        out->jd_ut = a;
        out->residual_rad = fa;
        return TAIYIN_STATUS_OK;
    }
    if (std::fabs(fb) <= spec.residual_tolerance_rad) {
        out->jd_ut = b;
        out->residual_rad = fb;
        return TAIYIN_STATUS_OK;
    }

    for (int i = 0; i < 80; ++i) {
        const SplitJulianDate mid = a + 0.5 * (b - a);
        double fm = 0.0;
        const Status st = sample_residual(context, spec, mid, &fm, out, true, diagnostic);
        if (st != TAIYIN_STATUS_OK) return st;
        if (std::fabs(fm) <= spec.residual_tolerance_rad || std::fabs(b - a) <= tolerance_days) {
            out->jd_ut = mid;
            out->residual_rad = fm;
            return TAIYIN_STATUS_OK;
        }
        if (visibility_has_crossing(fa, fm, 0.0)) {
            b = mid;
            fb = fm;
        } else {
            a = mid;
            fa = fm;
        }
    }

    const SplitJulianDate mid = a + 0.5 * (b - a);
    double fm = 0.0;
    const Status st = sample_residual(context, spec, mid, &fm, out, true, diagnostic);
    if (st != TAIYIN_STATUS_OK) return st;
    out->jd_ut = mid;
    out->residual_rad = fm;
    (void)fb;
    return TAIYIN_STATUS_OK;
}

// Bracket prediction only. The nine-point daily basis models the slowly
// changing coefficients of the diurnal sine and cosine (solar-fast).
constexpr int kDailyFitSize = 9;
constexpr int kDailyFitScan = 144;
const double kDailyGuard = 0.2 * TAIYIN_DEG_TO_RAD;
constexpr double kWindowEdgeDays = 120.0 / 86400.0;

void daily_basis(double x, double* a) noexcept {
    const double w = 2.0 * TAIYIN_PI * 1.00273790935;
    const double c = std::cos(w * x), s = std::sin(w * x), x2 = x * x;
    a[0] = 1.0; a[1] = x; a[2] = x2;
    a[3] = c; a[4] = s; a[5] = x*c;
    a[6] = x*s; a[7] = x2*c; a[8] = x2*s;
}

bool fit_daily_curve(double (&a)[kDailyFitSize][kDailyFitSize + 1]) noexcept {
    for (int i = 0; i < kDailyFitSize; ++i) {
        int p = i;
        for (int j = i + 1; j < kDailyFitSize; ++j) {
            if (std::fabs(a[j][i]) > std::fabs(a[p][i])) p = j;
        }
        if (!(std::fabs(a[p][i]) > 1.0e-13)) return false;
        std::swap(a[i], a[p]);
        const double divisor = a[i][i];
        for (int j = i; j <= kDailyFitSize; ++j) a[i][j] /= divisor;
        for (int r = 0; r < kDailyFitSize; ++r) {
            if (r == i) continue;
            const double factor = a[r][i];
            for (int j = i; j <= kDailyFitSize; ++j) a[r][j] -= factor * a[i][j];
        }
    }
    return true;
}

bool can_predict_daily_moon_bracket(
    const NativeCalcContext& context, const VisibilityAltitudeSearchSpec& spec,
    double span, bool refract, uint64_t* model_generation
) noexcept {
    switch (context.route_rule_id) {
    case TAIYIN_EPHEMERIS_ROUTE_AUTO:
    case TAIYIN_EPHEMERIS_ROUTE_OPM2:
    case TAIYIN_EPHEMERIS_ROUTE_SPK:
        break;
    default:
        return false;
    }

    // The proxy assumes a smooth diurnal curve over a near-daily window.
    if (span < 0.95 || span > 1.05
        || std::fabs(context.observer_location.latitude_rad) > 65.0 * TAIYIN_DEG_TO_RAD
        || std::fabs(spec.target_altitude_rad) > 2.0 * TAIYIN_DEG_TO_RAD
        || context.topocentric_observer_model == TAIYIN_NATIVE_TOPOCENTRIC_OBSERVER_EXPLICIT_OFFSET) return false;

    // Only the standard model has the near-horizon inversion used below.
    if (refract && context.refraction_model_id != dispatch::REFRACTION_BENNETT) return false;

    return internal::builtin_earth_orientation_models(context.model_context.precession_model_id,
        context.model_context.nutation_model_id, model_generation);
}

bool try_daily_moon_bracket(
    const NativeCalcContext& context, const VisibilityAltitudeSearchSpec& spec,
    double step, double tolerance, VisibilityAltitudeSearchResult* out,
    SplitJulianDate* lo, double* flo, SplitJulianDate* hi, double* fhi
) noexcept {
    const double span = spec.end_jd_ut - spec.start_jd_ut;
    const bool refract = (spec.observed_flags & TAIYIN_OBSERVED_REFRACTION) != 0u
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_UPPER_LIMB
        || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB;
    uint64_t model_generation = 0;
    if (!can_predict_daily_moon_bracket(context, spec, span, refract, &model_generation)) return false;

    const int limb = spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_CENTER_ALTITUDE ? 0
        : (spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_TRUE_LOWER_LIMB
            || spec.residual_mode == TAIYIN_VISIBILITY_RESIDUAL_APPARENT_LOWER_LIMB) ? -1 : 1;
    double target = spec.target_altitude_rad;
    if (refract) {
        // The proxy must stay smooth; invert the standard model only where
        // its continuous near-horizon branch encloses the threshold.
        double a = -0.9 * TAIYIN_DEG_TO_RAD, b = 3.0 * TAIYIN_DEG_TO_RAD;
        double ya, yb;
        if (visibility_apply_refraction_from_context(&context, a, spec.observed_flags, &ya) != TAIYIN_STATUS_OK
            || visibility_apply_refraction_from_context(&context, b, spec.observed_flags, &yb) != TAIYIN_STATUS_OK
            || !(ya < target && target < yb)) return false;
        for (int i = 0; i < 27; ++i) {
            const double m = (a + b) * 0.5;
            double y;
            if (visibility_apply_refraction_from_context(&context, m, spec.observed_flags, &y) != TAIYIN_STATUS_OK)
                return false;
            if (y < target) a = m;
            else b = m;
        }
        target = (a + b) * 0.5;
    }

    uint32_t probe_flags = 0;
    SourceSwitchTracker probe_tracker(&probe_flags);
    NativeCalcContext probe_context = context;
    probe_context.source_tracker = &probe_tracker;
    VisibilityAltitudeSearchResult probe;
    const auto sample_fit = [&](const SplitJulianDate& t, double* proxy) noexcept {
        double altitude, az, ha, distance;
        if (visibility_sample_body_center_horizontal_ut(&probe_context, spec.body_id, t,
                spec.observed_flags & ~TAIYIN_OBSERVED_REFRACTION,
                &altitude, &az, &ha, &distance, nullptr, nullptr, nullptr) != TAIYIN_STATUS_OK) return false;
        const double offset = limb == 0 ? 0.0 : limb * visibility_angular_radius_rad(
            spec.physical_radius_km, radius_distance_au(spec, distance));
        *proxy = std::sin(altitude) - std::sin(target - offset);
        double event = altitude + offset;
        if (refract && visibility_apply_refraction_from_context(&probe_context, event, spec.observed_flags, &event)
                != TAIYIN_STATUS_OK) return false;
        ++probe.sample_count;
        update_range(&probe, t, event - spec.target_altitude_rad);
        return std::isfinite(*proxy);
    };

    double left, right;
    if (!sample_fit(spec.start_jd_ut, &left) || !sample_fit(spec.end_jd_ut, &right)
        || std::fabs(left) < kDailyGuard || std::fabs(right) < kDailyGuard) return false;
    double curve[kDailyFitSize][kDailyFitSize + 1];
    for (int i = 0; i < kDailyFitSize; ++i) {
        const double t = span * (i + 0.5) / kDailyFitSize;
        daily_basis(t - span * 0.5, curve[i]);
        if (!sample_fit(spec.start_jd_ut + t, &curve[i][kDailyFitSize])) return false;
    }
    if (!fit_daily_curve(curve)) return false;
    const auto fit = [&](double t) noexcept {
        double a[kDailyFitSize];
        daily_basis(t - span * 0.5, a);
        double y = 0.0;
        for (int i = 0; i < kDailyFitSize; ++i) y += a[i] * curve[i][kDailyFitSize];
        return y;
    };
    if (std::fabs(fit(0.0)) < kDailyGuard || std::fabs(fit(span)) < kDailyGuard
        || std::fabs(left - fit(0.0)) > 2.0 * kDailyGuard
        || std::fabs(right - fit(span)) > 2.0 * kDailyGuard) return false;

    double predicted = -1.0, prev = fit(0.0), previous_slope = 0.0;
    const double dx = span / kDailyFitScan;
    for (int i = 1; i <= kDailyFitScan; ++i) {
        const double t = i * dx, y = fit(t), slope = (y - prev) / dx;
        if (i > 1 && slope * previous_slope <= 0.0 && std::fabs(prev) < kDailyGuard) return false;
        if ((y < 0.0) != (prev < 0.0)) {
            if (std::fabs(slope) < 0.5) return false;
            double a = t - dx, b = t;
            for (int k = 0; k < 18; ++k) {
                const double m = (a + b) * 0.5;
                if ((fit(m) < 0.0) == (prev < 0.0)) a = m;
                else b = m;
            }
            if (a < kWindowEdgeDays || b > span - kWindowEdgeDays) return false;
            if (predicted < 0.0 && crossing_direction_matches(
                    crossing_direction_from_residuals(prev, y), spec.crossing_direction))
                predicted = (a + b) * 0.5;
        }
        prev = y;
        previous_slope = slope;
    }
    if (predicted < 0.0) return false;

    // Recreate the old grid by repeated addition, not by recombining a full
    // JD or multiplying the step. Identical inputs give identical bisection.
    *lo = spec.start_jd_ut;
    while (*lo < spec.end_jd_ut) {
        const SplitJulianDate next = *lo + step;
        *hi = next > spec.end_jd_ut ? spec.end_jd_ut : next;
        if (!(*hi > *lo)) return false;
        if (*hi - spec.start_jd_ut >= predicted) break;
        *lo = *hi;
    }
    int direction;
    if (sample_residual(&probe_context, spec, *lo, flo, &probe, false, nullptr) != TAIYIN_STATUS_OK
        || sample_residual(&probe_context, spec, *hi, fhi, &probe, false, nullptr) != TAIYIN_STATUS_OK
        || model_generation != dispatch::model_registry_generation()
        || (probe_flags & kResultFlagFallbackOccurred) != 0u
        || std::fabs(*flo) <= tolerance || std::fabs(*fhi) <= tolerance
        || !bracket_crosses(*flo, *fhi, tolerance, spec.crossing_direction, &direction)) return false;
    probe.altitude_state = TAIYIN_VISIBILITY_ALTITUDE_STATE_CROSSES;
    probe.crossing_direction = direction;
    *out = probe;
    return true;
}

struct AltitudeSample {
    SplitJulianDate t;
    double y;
};

template <typename Sampler>
Status find_cell_turn(const AltitudeSample& previous, const AltitudeSample& a,
    const AltitudeSample& b, double tolerance, Sampler sample, AltitudeSample* out) noexcept {
    const double span = b.t - a.t;
    const int sign_a = visibility_sign(a.y, tolerance);
    const int sign_b = visibility_sign(b.y, tolerance);
    // A same-sign cell only needs the turn toward zero, not the one away
    // from it. If an endpoint is near zero, inspect both kinds of turn.
    const int toward_zero = sign_a == sign_b ? -sign_a : 0;
    const auto try_sample = [&](const SplitJulianDate& t, double* value) noexcept {
        const Status st = sample(t, value);
        if (st == TAIYIN_STATUS_OK && toward_zero * *value > tolerance) *out = {t, *value};
        return st;
    };
    const auto brackets_zero = [&]() noexcept {
        return split_julian_date_is_finite(out->t);
    };

    // Reuse the last three coarse samples to propose a turn in this cell.
    // An interpolated value is never used as a bracket or to reject a cell.
    if (toward_zero != 0 && split_julian_date_is_finite(previous.t)) {
        const double before = previous.t - a.t;
        const double left_secant = (a.y - previous.y) / -before;
        const double right_secant = (b.y - a.y) / span;
        if (toward_zero * (left_secant - right_secant) > 0.0) {
            const double x = visibility_quadratic_vertex_time(before, previous.y, 0.0, a.y, span, b.y);
            const SplitJulianDate t = a.t + x;
            if (t > a.t && t < b.t) {
                double value;
                const Status st = try_sample(t, &value);
                if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
            }
        }
    }

    // Luna's one-sided slopes stay inside even a clipped first/last cell.
    const double h = std::min(0.2 * span, 1.0 / 86400.0);
    const bool left_first = toward_zero * (b.y - a.y) <= 0.0;
    double left = 0.0, right = 0.0;
    for (bool probe_left : {left_first, !left_first}) {
        const AltitudeSample& edge = probe_left ? a : b;
        const double dt = probe_left ? h : -h;
        const SplitJulianDate near = edge.t + dt, far = edge.t + 2.0 * dt;
        if (!(near > a.t && near < b.t && far > a.t && far < b.t && near != far))
            return TAIYIN_STATUS_OK;
        double y_near, y_far;
        Status st = try_sample(near, &y_near);
        if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
        st = try_sample(far, &y_far);
        if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
        const double inward = (4.0 * (y_near - edge.y) - (y_far - edge.y)) / (2.0 * h);
        // The same single-turn assumption as the extremum search: the
        // desired turn must start toward zero when viewed from either end.
        if (toward_zero != 0 && inward * toward_zero <= 0.0) return TAIYIN_STATUS_OK;
        if (probe_left) left = inward;
        else right = -inward;
    }
    if (!((left > 0.0 && right < 0.0) || (left < 0.0 && right > 0.0))) {
        return TAIYIN_STATUS_OK;
    }

    // The endpoint slopes also give a quadratic vertex in the first or
    // clipped last cell. If it brackets zero, no extremum refinement is needed.
    if (toward_zero != 0) {
        const SplitJulianDate t = a.t + span * (left / (left - right));
        if (t > a.t && t < b.t) {
            double value;
            const Status st = try_sample(t, &value);
            if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
        }
    }

    const bool maximize = left > 0.0;
    constexpr double ratio = 0.6180339887498949;
    double lo = 0.0, hi = span;
    double x = (1.0 - ratio) * span, y = ratio * span;
    AltitudeSample px{a.t + x, 0.0}, py{a.t + y, 0.0};
    Status st = try_sample(px.t, &px.y);
    if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
    st = try_sample(py.t, &py.y);
    if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
    for (int i = 0; i < 80 && hi - lo > kExtremumToleranceDays; ++i) {
        if ((px.y < py.y) == maximize) {
            lo = x;
            x = y;
            px = py;
            y = lo + ratio * (hi - lo);
            py.t = a.t + y;
            st = try_sample(py.t, &py.y);
        } else {
            hi = y;
            y = x;
            py = px;
            x = lo + (1.0 - ratio) * (hi - lo);
            px.t = a.t + x;
            st = try_sample(px.t, &px.y);
        }
        if (st != TAIYIN_STATUS_OK || brackets_zero()) return st;
    }
    *out = (px.y < py.y) == maximize ? py : px;
    return TAIYIN_STATUS_OK;
}

}  // namespace

VisibilityAltitudeSearchSpec::VisibilityAltitudeSearchSpec() noexcept
    : body_id(-1),
      residual_mode(TAIYIN_VISIBILITY_RESIDUAL_CENTER_ALTITUDE),
      crossing_direction(TAIYIN_VISIBILITY_CROSSING_ANY),
      start_jd_ut(invalid_jd()),
      end_jd_ut(invalid_jd()),
      target_altitude_rad(0.0),
      physical_radius_km(0.0),
      angular_radius_distance_au(nan_value()),
      coarse_step_days(kDefaultCoarseStepDays),
      root_tolerance_days(kDefaultRootToleranceDays),
      residual_tolerance_rad(kDefaultResidualToleranceRad),
      observed_flags(0u),
      residual_sampler(0),
      residual_sampler_data(0),
      sample_cache(nullptr),
      predict_daily_moon_bracket(false) {}

VisibilityAltitudeSearchResult::VisibilityAltitudeSearchResult() noexcept
    : altitude_state(TAIYIN_VISIBILITY_ALTITUDE_STATE_NOT_FOUND),
      crossing_direction(TAIYIN_VISIBILITY_CROSSING_ANY),
      jd_ut(invalid_jd()),
      residual_rad(nan_value()),
      min_residual_rad(nan_value()),
      max_residual_rad(nan_value()),
      min_residual_jd_ut(invalid_jd()),
      max_residual_jd_ut(invalid_jd()),
      sample_count(0),
      refine_count(0) {}

Status visibility_search_altitude_interval_ut(
    const NativeCalcContext* context,
    const VisibilityAltitudeSearchSpec& spec,
    VisibilityAltitudeSearchResult* out,
    EphemerisEvalDiagnostic* diagnostic
) noexcept {
    clear_result(out);
    if (!out || !valid_search_spec(spec) || (!context && !spec.residual_sampler)) {
        return TAIYIN_ERROR_INVALID_ARGUMENT;
    }
    const double step_days = spec.coarse_step_days > 0.0 ? spec.coarse_step_days : kDefaultCoarseStepDays;
    const double tolerance_days = spec.root_tolerance_days > 0.0 ? spec.root_tolerance_days : kDefaultRootToleranceDays;
    const double residual_tolerance = spec.residual_tolerance_rad >= 0.0
        ? spec.residual_tolerance_rad
        : kDefaultResidualToleranceRad;

    if (context && spec.predict_daily_moon_bracket) {
        SplitJulianDate lo, hi;
        double flo, fhi;
        if (try_daily_moon_bracket(*context, spec, step_days, residual_tolerance, out, &lo, &flo, &hi, &fhi)) {
            return refine_bisection(context, spec, lo, flo, hi, fhi, tolerance_days, out, diagnostic);
        }
    }

    SplitJulianDate prev_t = spec.start_jd_ut;
    double prev_y = 0.0;
    Status st = sample_residual(context, spec, prev_t, &prev_y, out, false, diagnostic);
    if (st != TAIYIN_STATUS_OK) return st;

    AltitudeSample previous{invalid_jd(), nan_value()};
    AltitudeSample graze{invalid_jd(), nan_value()};
    double last_nonzero_before_cell = 0.0;
    auto sample_for_refinement = [&](const SplitJulianDate& t, double* value) noexcept {
        return sample_residual(context, spec, t, value, out, true, diagnostic);
    };

    while (prev_t < spec.end_jd_ut) {
        const SplitJulianDate cur_t = std::min(prev_t + step_days, spec.end_jd_ut);
        if (!(cur_t > prev_t)) break;
        double cur_y = 0.0;
        st = sample_residual(context, spec, cur_t, &cur_y, out, false, diagnostic);
        if (st != TAIYIN_STATUS_OK) return st;
        const AltitudeSample a{prev_t, prev_y}, b{cur_t, cur_y};
        AltitudeSample middle{invalid_jd(), nan_value()};
        if (a.y * b.y >= 0.0) {
            st = find_cell_turn(previous, a, b, residual_tolerance, sample_for_refinement, &middle);
            if (st != TAIYIN_STATUS_OK) return st;
        }

        const bool has_middle = split_julian_date_is_finite(middle.t);
        if (has_middle && std::fabs(middle.y) <= residual_tolerance) {
            if (!split_julian_date_is_finite(graze.t)) {
                // Retain the exact quadratic tangent estimate when it is
                // better than the golden-section sample.
                const double dt = visibility_quadratic_vertex_time(
                    0.0, a.y, middle.t - a.t, middle.y, b.t - a.t, b.y);
                if (dt > 0.0 && dt < b.t - a.t) {
                    double value = 0.0;
                    const SplitJulianDate t = a.t + dt;
                    st = sample_for_refinement(t, &value);
                    if (st != TAIYIN_STATUS_OK) return st;
                    if (std::fabs(value) < std::fabs(middle.y)) middle = {t, value};
                }
                graze = middle;
            }
        } else {
            const AltitudeSample cell[] = {a, has_middle ? middle : b, b};
            const int segment_count = has_middle ? 2 : 1;
            for (int i = 0; i < segment_count; ++i) {
                const AltitudeSample& l = cell[i];
                const AltitudeSample& r = cell[i + 1];
                if (i == 0 && a.t != spec.start_jd_ut
                    && std::fabs(a.y) <= residual_tolerance
                    && ((last_nonzero_before_cell > residual_tolerance && r.y > residual_tolerance)
                        || (last_nonzero_before_cell < -residual_tolerance && r.y < -residual_tolerance))) {
                    // A near-zero grid node was deferred in the previous
                    // cell. Same signs on both sides make it a tangent,
                    // not a crossing starting at the node.
                    if (!split_julian_date_is_finite(graze.t)) graze = a;
                    continue;
                }
                int direction = TAIYIN_VISIBILITY_CROSSING_ANY;
                const bool defer = r.t == cur_t && r.t < spec.end_jd_ut
                    && std::fabs(r.y) <= residual_tolerance;
                if (!defer && bracket_crosses(l.y, r.y, residual_tolerance,
                        spec.crossing_direction, &direction)) {
                    st = refine_bisection(
                        context, spec, l.t, l.y, r.t, r.y, tolerance_days, out, diagnostic);
                    if (st != TAIYIN_STATUS_OK) return st;
                    out->altitude_state = TAIYIN_VISIBILITY_ALTITUDE_STATE_CROSSES;
                    out->crossing_direction = direction;
                    return TAIYIN_STATUS_OK;
                }
            }
        }

        if (std::fabs(a.y) > residual_tolerance) last_nonzero_before_cell = a.y;
        previous = a;
        prev_t = cur_t;
        prev_y = cur_y;
    }

    out->altitude_state = visibility_classify_altitude_range(
        out->min_residual_rad, out->max_residual_rad, residual_tolerance);
    if (out->altitude_state == TAIYIN_VISIBILITY_ALTITUDE_STATE_CROSSES) {
        // The sampled range spans zero, but no root in the requested
        // direction was found. CROSSES always carries a finite epoch.
        out->altitude_state = TAIYIN_VISIBILITY_ALTITUDE_STATE_NOT_FOUND;
    } else if (out->altitude_state == TAIYIN_VISIBILITY_ALTITUDE_STATE_TANGENT) {
        if (!split_julian_date_is_finite(graze.t)) {
            graze = std::fabs(out->min_residual_rad) <= std::fabs(out->max_residual_rad)
                ? AltitudeSample{out->min_residual_jd_ut, out->min_residual_rad}
                : AltitudeSample{out->max_residual_jd_ut, out->max_residual_rad};
        }
        out->jd_ut = graze.t;
        out->residual_rad = graze.y;
    }
    return TAIYIN_STATUS_OK;
}

}  // namespace runtime
}  // namespace taiyin

#ifndef TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_H
#define TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_H

#include "taiyin/runtime/eclipse_search.h"

#include <algorithm>
#include <cmath>

// Numerical search for the directional TLL1 limb, separate from the circular
// Besselian contact solver. Keep in sync with Rust solar_eclipse/local/profiled.rs.
namespace taiyin {
namespace runtime {
namespace local_solar_profile {

constexpr double kDay = 86400.0;
constexpr double kCoarse = 4.0;
constexpr double kFine = 0.1;
constexpr double kTolerance = 0.001;
constexpr double kPeakTolerance = 0.00001;
constexpr double kGolden = 0.6180339887498949;
constexpr double kVerifyPeakHalfWidth = 0.006;
constexpr double kVerifyPeakSpacing = 0.00025;
constexpr double kPhaseGuard = 1e-6;

struct Sample {
    SplitJulianDate time;
    double value[3];  // Exterior overlap, total clearance, annular clearance.
    double upper;     // Exterior clearance at the largest representable radius.
    double pa;
    double pa_step;
};

struct Result {
    uint32_t kind = TAIYIN_ECLIPSE_NONE;
    SplitJulianDate maximum;
    SplitJulianDate contacts[TAIYIN_LOCAL_SOLAR_CONTACT_COUNT];
};

struct PeakPair {
    Sample first, second;
    bool have_first = false, have_second = false;

    void record(const Sample& candidate, int k) noexcept {
        const auto same_peak = [&](const Sample& p) {
            return std::fabs(candidate.time - p.time) * kDay <= kVerifyPeakHalfWidth;
        };
        if (!have_first) {
            first = candidate;
            have_first = true;
        } else if (same_peak(first)) {
            if (candidate.value[k] > first.value[k]) first = candidate;
        } else if (candidate.value[k] > first.value[k]) {
            second = first;
            have_second = true;
            first = candidate;
        } else if (!have_second || candidate.value[k] > second.value[k]) {
            second = candidate;
            have_second = true;
        }
    }

    bool ambiguous(const Sample& winner, int k) const noexcept {
        const double guard = k == 0 ? 2e-7 : 1e-7;
        return have_second && std::fabs(second.time - winner.time) * kDay > kVerifyPeakHalfWidth
            && winner.value[k] - second.value[k] < guard;
    }
};

struct ScoutPeaks {
    Sample best[3];
    PeakPair competition[3];
};

inline SplitJulianDate grid_time(SplitJulianDate a, SplitJulianDate b, int i, int count) noexcept {
    return i == count ? b : a + (b - a) * i / count;
}

template<class Eval>
Status window_edge(Sample center, double dir, Eval& at, Sample* out) noexcept {
    Sample inside = center;
    for (double seconds : {600., 1200., 2400., 4800., 9600., 19200., 21600.}) {
        Sample outside;
        Status st = at(center.time + dir * seconds / kDay, &outside);
        if (st != TAIYIN_STATUS_OK) return st;
        if (outside.upper > 0.0) {
            inside = outside;
            continue;
        }
        while (inside.upper > 0.0 && std::fabs(outside.time - inside.time) * kDay > kCoarse) {
            Sample m;
            st = at(inside.time + 0.5 * (outside.time - inside.time), &m);
            if (st != TAIYIN_STATUS_OK) return st;
            if (m.upper > 0.0) inside = m; else outside = m;
        }
        *out = outside;
        return TAIYIN_STATUS_OK;
    }
    return TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED;
}

inline void keep(Sample* best, const Sample& candidate, int k) noexcept {
    if (candidate.value[k] > best->value[k]) *best = candidate;
}

inline bool is_peak(const Sample& a, const Sample& m, const Sample& b, int k) noexcept {
    return m.value[k] >= a.value[k] && m.value[k] >= b.value[k]
        && (m.value[k] > a.value[k] || m.value[k] > b.value[k]);
}

template<class Eval>
Status peak_in(SplitJulianDate a, SplitJulianDate b, Sample* best, int k, Eval& at,
    PeakPair* competition = nullptr) noexcept {
    Sample x, y;
    Status st = at(b - kGolden * (b - a), &x);
    if (st != TAIYIN_STATUS_OK) return st;
    st = at(a + kGolden * (b - a), &y);
    if (st != TAIYIN_STATUS_OK) return st;
    Sample candidate = x;
    keep(&candidate, y, k);
    while ((b - a) * kDay > kPeakTolerance) {
        if (x.value[k] >= y.value[k]) {
            b = y.time;
            y = x;
            st = at(b - kGolden * (b - a), &x);
            if (st != TAIYIN_STATUS_OK) return st;
            keep(&candidate, x, k);
        } else {
            a = x.time;
            x = y;
            st = at(a + kGolden * (b - a), &y);
            if (st != TAIYIN_STATUS_OK) return st;
            keep(&candidate, y, k);
        }
    }
    keep(best, candidate, k);
    if (competition) competition->record(candidate, k);
    return TAIYIN_STATUS_OK;
}

template<class Eval, class Visit>
Status visit_angle_cells(const Sample& a, const Sample& b, Eval& at, Visit& visit) noexcept {
    const double angle = std::fabs(std::remainder(b.pa - a.pa, 360.0));
    if (angle > 0.5 * a.pa_step && (b.time - a.time) * kDay > 0.00002) {
        Sample mid;
        Status st = at(grid_time(a.time, b.time, 1, 2), &mid);
        if (st != TAIYIN_STATUS_OK) return st;
        st = visit_angle_cells(a, mid, at, visit);
        if (st != TAIYIN_STATUS_OK) return st;
        return visit_angle_cells(mid, b, at, visit);
    }
    return visit(b);
}

template<class Eval>
Status refine_candidates(Sample a, Sample b, double spacing, Sample* best, int k, Eval& at,
    PeakPair* competition = nullptr) noexcept {
    const int n = static_cast<int>(std::max(2.0, std::ceil((b.time - a.time) * kDay / spacing)));
    Sample left = a, mid;
    Status st = at(grid_time(a.time, b.time, 1, n), &mid);
    if (st != TAIYIN_STATUS_OK) return st;
    keep(best, mid, k);
    for (int i = 2; i <= n; ++i) {
        Sample right = b;
        if (i != n) {
            st = at(grid_time(a.time, b.time, i, n), &right);
            if (st != TAIYIN_STATUS_OK) return st;
        }
        keep(best, right, k);
        if (is_peak(left, mid, right, k)) {
            st = peak_in(left.time, right.time, best, k, at, competition);
            if (st != TAIYIN_STATUS_OK) return st;
        }
        left = mid;
        mid = right;
    }
    return TAIYIN_STATUS_OK;
}

template<class Eval, class Correct>
Status contact_root(Sample inside, Sample outside, int k, Eval& at, Correct& correct,
    SplitJulianDate* out) noexcept {
    while (std::fabs(outside.time - inside.time) * kDay > kTolerance / 10) {
        Sample m;
        const Status st = at(inside.time + 0.5 * (outside.time - inside.time), &m);
        if (st != TAIYIN_STATUS_OK) return st;
        if (m.value[k] > 0.0) inside = m; else outside = m;
    }
    const auto middle = inside.time + 0.5 * (outside.time - inside.time);
    const auto lo = std::min(inside.time, outside.time);
    const auto hi = std::max(inside.time, outside.time);
    SplitJulianDate refined;
    const Status st = correct(middle, k, &refined);
    if (st != TAIYIN_STATUS_OK && st != TAIYIN_ERROR_UNSUPPORTED) return st;
    *out = st == TAIYIN_STATUS_OK && refined >= lo && refined <= hi ? refined : middle;
    return TAIYIN_STATUS_OK;
}

template<class Eval, class Correct>
Status contact(Sample peak, Sample limit, int k, Eval& at, Correct& correct, SplitJulianDate* out) noexcept {
    // Reach the first exterior contact from outside; for a central phase,
    // walk out from its chosen maximum to get that contiguous interval.
    const double spacing = k == 0 ? kCoarse : 0.125;
    const int n = static_cast<int>(std::ceil(std::fabs(limit.time - peak.time) * kDay / spacing));
    const Sample start = k == 0 ? limit : peak;
    const Sample end = k == 0 ? peak : limit;
    Sample previous = start;
    for (int i = 1; i <= n; ++i) {
        Sample current = end;
        if (i != n) {
            const Status st = at(grid_time(start.time, end.time, i, n), &current);
            if (st != TAIYIN_STATUS_OK) return st;
        }
        if ((previous.value[k] > 0.0) == (current.value[k] > 0.0)) {
            previous = current;
            continue;
        }
        Sample inside = previous.value[k] > 0.0 ? previous : current;
        Sample outside = previous.value[k] > 0.0 ? current : previous;
        return contact_root(inside, outside, k, at, correct, out);
    }
    return TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED;
}

template<class Eval, class Correct>
Status solve(SplitJulianDate time, Eval& at, Correct& correct, Result* out,
    ScoutPeaks* scout = nullptr) noexcept {
    Sample center, a, b;
    Status st = at(time, &center);
    if (st != TAIYIN_STATUS_OK || center.upper < -0.03) return st;
    st = window_edge(center, -1.0, at, &a);
    if (st != TAIYIN_STATUS_OK) return st;
    st = window_edge(center, 1.0, at, &b);
    if (st != TAIYIN_STATUS_OK) return st;

    const int n = static_cast<int>(std::max(2.0, std::ceil((b.time - a.time) * kDay / kCoarse)));
    Sample best[3] = {center, center, center};
    Sample prior = a, left = a, mid = a;
    for (int i = 1; i <= n; ++i) {
        Sample next = b;
        if (i != n) {
            st = at(grid_time(a.time, b.time, i, n), &next);
            if (st != TAIYIN_STATUS_OK) return st;
        }
        // Refine the time grid when the rays sweep across TLL1 angle cells.
        auto visit = [&](const Sample& right) -> Status {
            for (int k = 0; k < 3; ++k) {
                keep(&best[k], right, k);
                if (is_peak(left, mid, right, k)) {
                    st = (right.time - left.time) * kDay > 2.0 * kFine
                        ? refine_candidates(left, right, kFine, &best[k], k, at,
                            scout ? &scout->competition[k] : nullptr)
                        : peak_in(left.time, right.time, &best[k], k, at,
                            scout ? &scout->competition[k] : nullptr);
                    if (st != TAIYIN_STATUS_OK) return st;
                }
            }
            left = mid;
            mid = right;
            return TAIYIN_STATUS_OK;
        };
        st = visit_angle_cells(prior, next, at, visit);
        if (st != TAIYIN_STATUS_OK) return st;
        prior = next;
    }
    // The position angle can sweep fast at a near-axis alignment.
    Sample lo, hi;
    st = at(time - 0.25 / kDay, &lo);
    if (st != TAIYIN_STATUS_OK) return st;
    st = at(time + 0.25 / kDay, &hi);
    if (st != TAIYIN_STATUS_OK) return st;
    for (int k = 0; k < 3; ++k) {
        st = refine_candidates(lo, hi, 0.005, &best[k], k, at,
            scout ? &scout->competition[k] : nullptr);
        if (st != TAIYIN_STATUS_OK) return st;
    }
    if (best[0].value[0] <= 0.0) return TAIYIN_STATUS_OK;
    // Near exact alignment, the last few milliseconds can contain multiple
    // sharp peaks. Verify the selected maximum on a finer local time grid.
    st = at(best[0].time - 0.002 / kDay, &lo);
    if (st != TAIYIN_STATUS_OK) return st;
    st = at(best[0].time + 0.002 / kDay, &hi);
    if (st != TAIYIN_STATUS_OK) return st;
    st = refine_candidates(lo, hi, 0.00005, &best[0], 0, at);
    if (st != TAIYIN_STATUS_OK) return st;
    if (scout) std::copy_n(best, 3, scout->best);

    const bool total = best[1].value[1] > 0.0;
    const bool annular = best[2].value[2] > 0.0;
    out->kind = total ? (annular ? TAIYIN_ECLIPSE_HYBRID : TAIYIN_ECLIPSE_TOTAL)
        : (annular ? TAIYIN_ECLIPSE_ANNULAR : TAIYIN_ECLIPSE_PARTIAL);
    out->maximum = best[0].time;
    out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_GREATEST] = best[0].time;
    st = contact(best[0], a, 0, at, correct, &out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_C1]);
    if (st != TAIYIN_STATUS_OK) return st;
    st = contact(best[0], b, 0, at, correct, &out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_C4]);
    if (st != TAIYIN_STATUS_OK || (!total && !annular)) return st;
    // Return one contiguous central interval, not a pair spanning multiple
    // intervals of rapid disappearances/reappearances at the lunar limb.
    const int k = total && (!annular || best[1].value[1] >= best[2].value[2]) ? 1 : 2;
    st = contact(best[k], a, k, at, correct, &out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_C2]);
    if (st != TAIYIN_STATUS_OK) return st;
    return contact(best[k], b, k, at, correct, &out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_C3]);
}

template<class Eval, class Correct>
bool verify_contacts(int lane, Eval& at, Correct& correct, Result* out) noexcept {
    const auto finish = [&](int index, int k, bool entering) {
        const auto guess = out->contacts[index];
        for (double h : {0.00025, 0.001, 0.004, 0.016, 0.064}) {
            Sample a, b;
            if (at(guess - h / kDay, &a) != TAIYIN_STATUS_OK
                || at(guess + h / kDay, &b) != TAIYIN_STATUS_OK) return false;
            const auto& inside = entering ? b : a;
            const auto& outside = entering ? a : b;
            if (inside.value[k] > 0.0 && outside.value[k] <= 0.0) {
                return contact_root(inside, outside, k, at, correct, &out->contacts[index])
                    == TAIYIN_STATUS_OK;
            }
        }
        return false;
    };
    if (!finish(TAIYIN_LOCAL_SOLAR_CONTACT_C1, 0, true)
        || !finish(TAIYIN_LOCAL_SOLAR_CONTACT_C4, 0, false)
        || (lane != 0 && (!finish(TAIYIN_LOCAL_SOLAR_CONTACT_C2, lane, true)
            || !finish(TAIYIN_LOCAL_SOLAR_CONTACT_C3, lane, false)))) return false;
    const auto& c = out->contacts;
    return c[TAIYIN_LOCAL_SOLAR_CONTACT_C1] < out->maximum
        && out->maximum < c[TAIYIN_LOCAL_SOLAR_CONTACT_C4]
        && (lane == 0 || (c[TAIYIN_LOCAL_SOLAR_CONTACT_C1] < c[TAIYIN_LOCAL_SOLAR_CONTACT_C2]
            && c[TAIYIN_LOCAL_SOLAR_CONTACT_C2] < c[TAIYIN_LOCAL_SOLAR_CONTACT_C3]
            && c[TAIYIN_LOCAL_SOLAR_CONTACT_C3] < c[TAIYIN_LOCAL_SOLAR_CONTACT_C4]));
}

// An interpolated peak is only a proposal. Independently check the peak
// and phase signs, then bracket every contact against exact samples.
template<class Eval, class Correct>
bool verify(const ScoutPeaks& scout, Eval& at, Correct& correct, Result* out) noexcept {
    const auto& best = scout.best;
    for (int k = 0; k < 3; ++k) {
        if ((k == 0 || best[k].value[k] > 0.0) && scout.competition[k].ambiguous(best[k], k)) {
            return false;
        }
    }

    Sample peak, lo, hi;
    const auto seed = best[0].time;
    const auto half_days = kVerifyPeakHalfWidth / kDay;
    if (at(seed, &peak) != TAIYIN_STATUS_OK
        || at(seed - half_days, &lo) != TAIYIN_STATUS_OK
        || at(seed + half_days, &hi) != TAIYIN_STATUS_OK
        || refine_candidates(lo, hi, kVerifyPeakSpacing, &peak, 0, at) != TAIYIN_STATUS_OK
        || !(peak.value[0] > kPhaseGuard)
        || peak.value[0] <= std::max(lo.value[0], hi.value[0])) return false;

    double central[2];
    for (int k = 1; k <= 2; ++k) {
        Sample check;
        if (at(best[k].time, &check) != TAIYIN_STATUS_OK
            || std::fabs(check.value[k]) < kPhaseGuard
            || (check.value[k] > 0.0) != (best[k].value[k] > 0.0)) return false;
        central[k-1] = check.value[k];
    }
    const bool total = central[0] > 0.0;
    const bool annular = central[1] > 0.0;
    if (total && annular && (central[0] >= central[1]) != (best[1].value[1] >= best[2].value[2])) {
        return false;
    }
    const int lane = total && (!annular || central[0] >= central[1]) ? 1 : annular ? 2 : 0;
    out->maximum = peak.time;
    out->contacts[TAIYIN_LOCAL_SOLAR_CONTACT_GREATEST] = peak.time;
    return verify_contacts(lane, at, correct, out);
}

}  // namespace local_solar_profile
}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_H

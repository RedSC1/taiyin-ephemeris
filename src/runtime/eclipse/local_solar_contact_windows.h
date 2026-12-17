#ifndef TAIYIN_RUNTIME_LOCAL_SOLAR_CONTACT_WINDOWS_H
#define TAIYIN_RUNTIME_LOCAL_SOLAR_CONTACT_WINDOWS_H

#include "local_solar_profile_scout.h"

namespace taiyin {
namespace runtime {
namespace local_solar_profile {

struct ShellMargins {
    double lower[3], upper[3];
};

struct PhaseSpan {
    SplitJulianDate start, end;
    bool active = false;

    void include(SplitJulianDate a, SplitJulianDate b) noexcept {
        start = active ? std::min(start, a) : a;
        end = active ? std::max(end, b) : b;
        active = true;
    }
};

template<class Enclose>
bool bound_phase(SplitJulianDate a, SplitJulianDate b, bool total, bool annular,
    Enclose& enclose, PhaseSpan spans[3]) noexcept {
    if (b <= a || (!total && !annular)) return true;
    const double seconds = (b - a) * kDay;
    const auto mid = a + 0.5 * (b - a);
    ShellMargins margins;
    if (!enclose(mid, 0.5 * seconds, &margins)) return false;
    total = total && margins.upper[1] >= 0.0;
    annular = annular && margins.upper[2] >= 0.0;
    if (!total && !annular) return true;
    if (seconds <= kCoarse) {
        if (total) spans[1].include(a, b);
        if (annular) spans[2].include(a, b);
        return true;
    }
    return bound_phase(a, mid, total, annular, enclose, spans)
        && bound_phase(mid, b, total, annular, enclose, spans);
}

template<class Eval>
bool phase_peak(const PhaseSpan& span, int lane, Eval& at, Sample* best) noexcept {
    Sample a, b;
    if (at(span.start, &a) != TAIYIN_STATUS_OK || at(span.end, &b) != TAIYIN_STATUS_OK) return false;
    *best = a;
    Sample left = a, mid = a, prior = a;
    const int n = static_cast<int>(std::max(2.0, std::ceil((b.time - a.time) * kDay / kCoarse)));
    auto visit = [&](const Sample& right) -> Status {
        keep(best, right, lane);
        if (is_peak(left, mid, right, lane)) {
            const Status st = (right.time - left.time) * kDay > 2.0 * kFine
                ? refine_candidates(left, right, kFine, best, lane, at)
                : peak_in(left.time, right.time, best, lane, at);
            if (st != TAIYIN_STATUS_OK) return st;
        }
        left = mid;
        mid = right;
        return TAIYIN_STATUS_OK;
    };
    for (int i = 1; i <= n; ++i) {
        Sample next = b;
        if (i < n && at(grid_time(a.time, b.time, i, n), &next) != TAIYIN_STATUS_OK) return false;
        if (visit_angle_cells(prior, next, at, visit) != TAIYIN_STATUS_OK) return false;
        prior = next;
    }
    return true;
}

template<class Enclose, class Eval, class Correct>
bool shell_contact(SplitJulianDate limit, SplitJulianDate center, int lane, bool before,
    Enclose& enclose, Eval& at, Correct& correct, SplitJulianDate* out) noexcept {
    ShellMargins trial;
    if (!enclose(limit, 0.0, &trial) || trial.upper[lane] > 0.0) return false;
    auto outside = limit;
    auto inside = center;
    // Bracket the two spherical shells before evaluating any directional radii.
    while (std::fabs(outside - inside) * kDay > 0.125) {
        const auto t = grid_time(outside, inside, 1, 2);
        if (!enclose(t, 0.0, &trial)) return false;
        if (trial.upper[lane] <= 0.0) outside = t; else inside = t;
    }
    auto open = outside;
    auto closed = center;
    while (std::fabs(open - closed) * kDay > 0.125) {
        const auto t = grid_time(open, closed, 1, 2);
        if (!enclose(t, 0.0, &trial)) return false;
        if (trial.lower[lane] > 0.0) closed = t; else open = t;
    }
    const double seconds = std::fabs(outside - closed) * kDay;
    if (!(seconds > 0.0 && seconds <= 180.0)) return false;
    Sample outside_sample, inside_sample;
    if (at(outside, &outside_sample) != TAIYIN_STATUS_OK
        || at(closed, &inside_sample) != TAIYIN_STATUS_OK
        || outside_sample.value[lane] > 0.0 || inside_sample.value[lane] <= 0.0) return false;
    const auto& a = before ? outside_sample : inside_sample;
    const auto& b = before ? inside_sample : outside_sample;
    const bool pick_last = lane == 0 ? !before : before;
    const int n = static_cast<int>(std::ceil(seconds / (lane == 0 ? kCoarse : 0.125)));
    Sample previous = a, prior = a, root_inside, root_outside;
    bool found = false;
    auto visit = [&](const Sample& s) -> Status {
        if (!found || pick_last) {
            const auto& positive = before ? s : previous;
            const auto& negative = before ? previous : s;
            if (positive.value[lane] > 0.0 && negative.value[lane] <= 0.0) {
                root_inside = positive;
                root_outside = negative;
                found = true;
            }
        }
        previous = s;
        return TAIYIN_STATUS_OK;
    };
    for (int i = 1; i <= n && (!found || pick_last); ++i) {
        Sample next = b;
        if (i < n && at(grid_time(a.time, b.time, i, n), &next) != TAIYIN_STATUS_OK) return false;
        if (visit_angle_cells(prior, next, at, visit) != TAIYIN_STATUS_OK) return false;
        prior = next;
    }
    return found && contact_root(root_inside, root_outside, lane, at, correct, out) == TAIYIN_STATUS_OK;
}

// The envelopes only propose a central phase and short contact windows.
// The caller verifies every proposed contact without interpolation.
template<class Enclose, class Eval, class Correct>
bool propose_contact_windows(SplitJulianDate time, Enclose& enclose, Eval& at,
    Correct& correct, Result* out, int* phase_lane) noexcept {
    Sample center, a, b;
    ShellMargins margins;
    if (at(time, &center) != TAIYIN_STATUS_OK || !enclose(time, 0.0, &margins)
        || !(margins.lower[0] > 0.0)) return false;
    if (window_edge(center, -1.0, at, &a) != TAIYIN_STATUS_OK
        || window_edge(center, 1.0, at, &b) != TAIYIN_STATUS_OK) return false;
    const int guaranteed = margins.lower[1] > 0.0 ? 1 : margins.lower[2] > 0.0 ? 2 : 0;
    int lane = guaranteed;
    PhaseSpan spans[3];
    // Each speed enclosure applies within a single cubic cell.
    const int first = static_cast<int>(std::floor((a.time - time) * kDay / kShellStepSeconds));
    const int last = static_cast<int>(std::floor((b.time - time) * kDay / kShellStepSeconds));
    for (int i = first; i <= last; ++i) {
        const auto lo = std::max(a.time, time + i * kShellStepSeconds / kDay);
        const auto hi = std::min(b.time, time + (i + 1) * kShellStepSeconds / kDay);
        if (!bound_phase(lo, hi, guaranteed != 1, guaranteed != 2, enclose, spans)) return false;
    }
    Sample central;
    for (int k = 1; k <= 2; ++k) {
        if (!spans[k].active) continue;
        Sample p;
        if (!phase_peak(spans[k], k, at, &p) || std::fabs(p.value[k]) <= kPhaseGuard) return false;
        if (p.value[k] > 0.0) {
            if (lane != 0) return false; // The full solve chooses between hybrid phases.
            lane = k;
            central = p;
        }
    }
    auto& c = out->contacts;
    if (!shell_contact(a.time, time, 0, true, enclose, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C1])
        || !shell_contact(b.time, time, 0, false, enclose, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C4])) return false;
    if (guaranteed != 0) {
        if (!shell_contact(a.time, time, lane, true, enclose, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C2])
            || !shell_contact(b.time, time, lane, false, enclose, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C3])) return false;
    } else if (lane != 0) {
        if (contact(central, a, lane, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C2]) != TAIYIN_STATUS_OK
            || contact(central, b, lane, at, correct, &c[TAIYIN_LOCAL_SOLAR_CONTACT_C3]) != TAIYIN_STATUS_OK) return false;
    }
    *phase_lane = lane;
    out->kind = lane == 1 ? TAIYIN_ECLIPSE_TOTAL : lane == 2 ? TAIYIN_ECLIPSE_ANNULAR : TAIYIN_ECLIPSE_PARTIAL;
    out->maximum = time;
    c[TAIYIN_LOCAL_SOLAR_CONTACT_GREATEST] = time;
    return true;
}

}  // namespace local_solar_profile
}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_LOCAL_SOLAR_CONTACT_WINDOWS_H

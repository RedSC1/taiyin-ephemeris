#ifndef TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_SCOUT_H
#define TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_SCOUT_H

#include "local_solar_profile.h"

namespace taiyin {
namespace runtime {
namespace local_solar_profile {

// Interpolate continuous station rays in both frames, never interpolate the
// wrapped position angle, decoded TLL1 radii or the times returned to callers.
struct ScoutRays {
    double equatorial[2][3];  // Moon and Sun
    double body[2][3];
};

constexpr int kShellStepSeconds = 480;

template<int Radius, int Step>
class RayGrid {
public:
    explicit RayGrid(SplitJulianDate anchor, double relative_error = 5e-11) noexcept
        : anchor_(anchor), relative_error_(relative_error) {}

    template<class Load>
    Status at(SplitJulianDate tt, Load& load, ScoutRays* out) noexcept {
        const double x = (tt - anchor_) * kDay / Step;
        if (!(x >= 1 - Radius && x < Radius - 1)) return TAIYIN_ERROR_UNSUPPORTED;
        const int i = static_cast<int>(std::floor(x));
        const double f = x - i;
        for (int j = i - 1; j <= i + 2; ++j) {
            auto& node = nodes_[j + Radius];
            if (!loaded_[j + Radius]) {
                const auto st = load(anchor_ + j * Step / kDay, &node);
                if (st != TAIYIN_STATUS_OK) return st;
                loaded_[j + Radius] = true;
            }
        }
        const auto* stencil = &nodes_[i - 1 + Radius];
        if (!checked_[i + Radius]) {
            ScoutRays exact, predicted;
            const auto st = load(anchor_ + (i + 0.5) * Step / kDay, &exact);
            if (st != TAIYIN_STATUS_OK) return st;
            interpolate(stencil, 0.5, &predicted);
            if (!close(exact.equatorial, predicted.equatorial) || !close(exact.body, predicted.body)) {
                return TAIYIN_ERROR_UNSUPPORTED;
            }
            checked_[i + Radius] = true;
        }
        interpolate(stencil, f, out);
        return TAIYIN_STATUS_OK;
    }

    // The norm of a cubic ray's derivative is bounded by the norms of its
    // three quadratic Bézier control vectors. This bounds the cubic only.
    template<class Load>
    Status equatorial_speed_bound(SplitJulianDate tt, Load& load,
        ScoutRays* rays, double speed[2]) noexcept {
        const auto st = at(tt, load, rays);
        if (st != TAIYIN_STATUS_OK) return st;
        const int i = static_cast<int>(std::floor((tt - anchor_) * kDay / Step));
        const auto* n = &nodes_[i - 1 + Radius];
        for (int body = 0; body < 2; ++body) {
            double lo2 = 0.0, mid2 = 0.0, hi2 = 0.0;
            for (int j = 0; j < 3; ++j) {
                const double pl = n[1].equatorial[body][j] - n[0].equatorial[body][j];
                const double pr = n[2].equatorial[body][j] - n[1].equatorial[body][j];
                const double pn = n[3].equatorial[body][j] - n[2].equatorial[body][j];
                const double lo = pl / 3.0 + 5.0 * pr / 6.0 - pn / 6.0;
                const double hi = -pl / 6.0 + 5.0 * pr / 6.0 + pn / 3.0;
                const double mid = 3.0 * pr - lo - hi;
                lo2 += lo * lo;
                mid2 += mid * mid;
                hi2 += hi * hi;
            }
            speed[body] = std::sqrt(std::max(lo2, std::max(mid2, hi2))) / Step * 1.000001;
        }
        return TAIYIN_STATUS_OK;
    }

private:
    bool close(const double exact[2][3], const double predicted[2][3]) const noexcept {
        // Reject discontinuities or a poor interpolant early. This sampled
        // check is not a bound on every epoch; peak/contact verification still runs.
        for (int j = 0; j < 2; ++j) {
            double error2 = 0.0, norm2 = 0.0;
            for (int k = 0; k < 3; ++k) {
                const double dx = exact[j][k] - predicted[j][k];
                error2 += dx * dx;
                norm2 += exact[j][k] * exact[j][k];
            }
            if (!(error2 <= relative_error_ * relative_error_ * norm2)) return false;
        }
        return true;
    }

    static void interpolate(const ScoutRays* nodes, double f, ScoutRays* out) noexcept {
        const double weights[] = {
            -f * (f - 1.0) * (f - 2.0) / 6.0,
            (f + 1.0) * (f - 1.0) * (f - 2.0) / 2.0,
            -(f + 1.0) * f * (f - 2.0) / 2.0,
            (f + 1.0) * f * (f - 1.0) / 6.0,
        };
        *out = {};
        for (int n = 0; n < 4; ++n) {
            for (int j = 0; j < 2; ++j) {
                for (int k = 0; k < 3; ++k) {
                    out->equatorial[j][k] += weights[n] * nodes[n].equatorial[j][k];
                    out->body[j][k] += weights[n] * nodes[n].body[j][k];
                }
            }
        }
    }

    SplitJulianDate anchor_;
    double relative_error_;
    ScoutRays nodes_[2 * Radius + 1];
    bool loaded_[2 * Radius + 1] = {};
    bool checked_[2 * Radius + 1] = {};
};

// +/-6 hours, plus cubic stencil padding.
using ScoutGrid = RayGrid<183, 120>;
using ShellGrid = RayGrid<48, kShellStepSeconds>;

}  // namespace local_solar_profile
}  // namespace runtime
}  // namespace taiyin

#endif  // TAIYIN_RUNTIME_LOCAL_SOLAR_PROFILE_SCOUT_H

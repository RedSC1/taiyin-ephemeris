// Link the same benchmark against the baseline and candidate static cores.
// ERFA is independently built and used only as an oracle in this program.
#include "taiyin/angle.h"
#include "taiyin/dispatch.h"
#include "taiyin/earth_rotation.h"
#include "taiyin/time.h"
#include "erfa.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef TAIYIN_BENCH_LOCATOR_REFERENCE
#include "internal/earth_orientation.h"
#endif

namespace {

using namespace taiyin;
using namespace taiyin::dispatch;
using Clock = std::chrono::steady_clock;
const double kArcsec = TAIYIN_RAD_TO_DEG * 3600.0;
volatile double sink = 0.0;

double gast(int p, int n, const SplitJulianDate& tt) {
    double result = 0.0;
    if (!gast_model_rad(p, n, tt - 69.1 / 86400.0, tt, &result)) std::abort();
    return result;
}

double timed(int p, int n, bool varying) {
    const auto epoch = SPLIT_JD_J2000 + 8766.123;
    constexpr int samples = 25000;
    for (int i = 0; i < 100; ++i) sink = gast(p, n, epoch);
    double times[5] = {};
    for (auto& time : times) {
        double total = 0.0;
        const auto start = Clock::now();
        for (int i = 0; i < samples; ++i) total += gast(p, n, varying ? epoch + (i % 512) * 0.01 : epoch);
        time = std::chrono::duration<double, std::micro>(Clock::now() - start).count() / samples;
        sink = total;
    }
    std::sort(times, times + 5);
    return times[2];
}

}  // namespace

int main() {
    double err = 0.0, modern_err = 0.0;
    // Cold far epoch: run before warming up any orientation cache.
    const auto start = Clock::now();
    sink = gast(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, SPLIT_JD_J2000 - 365.25 * 200000.0);
    const double cold = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    for (const double year : {0.0, 0.19, 24.3, -499.73, 500.91, -4999.3, 8024.51}) {
        const auto tt = SPLIT_JD_J2000 + year * 365.25;
        const auto ut = tt - 69.1 / 86400.0;
        const double oracle = eraGst06a(static_cast<double>(ut.day_number), ut.day_fraction,
            static_cast<double>(tt.day_number), tt.day_fraction);
        const double residual = std::fabs(normalize_signed_radians(gast(PRECESSION_IAU2006, NUTATION_IAU2000A, tt) - oracle))*kArcsec;
        err = std::max(err, residual);
        if (std::fabs(year) <= 25.0) modern_err = std::max(modern_err, residual);
    }
    std::printf("gst06a max modern and all (arcsec): %.10g %.10g\n", modern_err, err);
    const double same_vondrak = timed(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, false);
    const double varying_vondrak = timed(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, true);
    const double same_iau = timed(PRECESSION_IAU2006, NUTATION_IAU2000A, false);
    const double varying_iau = timed(PRECESSION_IAU2006, NUTATION_IAU2000A, true);
    std::printf("GAST us/call, same and varying TT: Vondrak/00B %.4f %.4f; IAU06/00A %.4f %.4f\n",
        same_vondrak, varying_vondrak, same_iau, varying_iau);
    std::printf("cold Vondrak/00B at J2000 minus 200,000 y: %.2f us\n", cold);
#ifdef TAIYIN_BENCH_LOCATOR_REFERENCE
    const double gst94 = timed(PRECESSION_IAU1976, NUTATION_IAU1980, true);
    const double gst00a = timed(PRECESSION_IAU2000, NUTATION_IAU2000A, true);
    const double gst00b = timed(PRECESSION_IAU2000, NUTATION_IAU2000B, true);
    std::printf("other standard pairs, varying TT (us/call): gst94 %.4f; gst00a %.4f; gst00b %.4f\n",
        gst94, gst00a, gst00b);
#endif
    for (const double year : {-2000.27, -24.27, 24.27, 2000.27}) {
        const auto tt = SPLIT_JD_J2000 + year * 365.25;
        std::printf("sample %.2f %.17g", year, gast(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, tt));
#ifdef TAIYIN_BENCH_LOCATOR_REFERENCE
        internal::EarthOrientation frame;
        double s = 0.0;
        if (!internal::earth_orientation(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, tt, false, &frame)
            || !internal::integrate_cio_locator(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, false, tt, 2.0, &s)) return 1;
        const auto cio = celestial_intermediate_matrix(frame.equator.m[2][0], frame.equator.m[2][1], s);
        const auto eq_to_cio = matrix3x3_multiply(cio, matrix3x3_transpose(frame.equator));
        const double reference = normalize_radians(earth_rotation_angle_rad(tt - 69.1/86400.0)
            + std::atan2(eq_to_cio.m[0][1], eq_to_cio.m[0][0]));
        std::printf(" %.17g", reference);
#endif
        std::puts("");
    }
}

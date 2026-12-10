#include "internal/earth_orientation.h"
#include "taiyin/earth_rotation.h"
#include "taiyin/angle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef TAIYIN_TEST_EXTERNAL_ERFA
#include "erfa.h"
#endif

using namespace taiyin;
using namespace taiyin::dispatch;

namespace {

const double kAs = TAIYIN_RAD_TO_DEG * 3600.0;
const double kYear = 365.25;

bool check(bool pass, const char* label, double actual = 0.0) {
    if (!pass) std::fprintf(stderr, "%s: %.16g\n", label, actual);
    return pass;
}

double distance(const Matrix3x3& a, const Matrix3x3& b) {
    double e = 0.0;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        e = std::max(e, std::fabs(a.m[i][j] - b.m[i][j]));
    }
    return e;
}

double wrap(double x) { return taiyin::normalize_signed_radians(x); }

SplitJulianDate epoch(double years) { return SPLIT_JD_J2000 + years * kYear; }

// An exactly solvable registered pole: trace a circle parallel to the
// equator with a fixed tilt. Equation (5.8) gives s' = -(1-z) omega.
const double kXy = 0.13;
const double kOmega = 0.002;
bool circle(const SplitJulianDate& tt, const void*, Matrix3x3* m, double* eps) {
    const double angle = kOmega * (tt - SPLIT_JD_J2000);
    *m = celestial_intermediate_matrix(kXy * std::cos(angle), kXy * std::sin(angle), 0.0);
    if (eps) *eps = 0.41;
    return true;
}

bool zero_nutation(const SplitJulianDate&, const void*, NutationAngles* n) {
    n->dpsi_rad = n->deps_rad = 0.0;
    return true;
}

bool custom_locator() {
    constexpr int p = 1101, n = 1102;
    if (!add_precession_model({p, circle}) || !add_nutation_model({n, zero_nutation})) return false;
    internal::EarthOrientation o;
    if (!internal::earth_orientation(p, n, SPLIT_JD_J2000, true, &o)) return false;
    const double s0 = o.eo_rad;
    bool ok = true;
    for (const double years : {2.0, -40.0, 100.0, 1.0, -150.0}) {
        const auto tt = epoch(years);
        const double expected = s0 - (1.0 - std::sqrt(1.0 - kXy*kXy)) * kOmega * years * kYear;
        double reference = 0.0, gast = 0.0, gmst = 0.0, rate = 0.0;
        if (!internal::integrate_cio_locator(p, n, false, tt, 2.0, &reference)
            || !gast_model_rad(p, n, tt, tt, &gast)
            || !gmst_model_rad(p, tt, tt, &gmst)
            || !gast_rate_model_rad_per_day(p, n, tt, 0.0, 0.0, 0.01, &rate)) return false;
        ok &= check(std::fabs(wrap(reference-expected)) < 2e-10, "integrated circle EO", wrap(reference-expected));
        ok &= check(std::fabs(wrap(gast-earth_rotation_angle_rad(tt)+expected)) < 2e-10, "cached circle GAST", wrap(gast-earth_rotation_angle_rad(tt)+expected));
        ok &= check(std::fabs(wrap(gmst-gast)) < 2e-10, "zero nutation: custom GMST and GAST coincide", wrap(gmst-gast));
        const double expected_rate = TAIYIN_TWO_PI * 1.00273781191135448 + (1.0 - std::sqrt(1.0 - kXy*kXy))*kOmega;
        ok &= check(std::fabs(rate-expected_rate) < 4e-11, "circle GAST rate", rate-expected_rate);
    }
    for (const int standard : {PRECESSION_IAU1976, PRECESSION_IAU2000, PRECESSION_IAU2006}) {
        const auto tt = SPLIT_JD_J2000;
        double ee = 0.0;
        if (!equation_of_equinoxes_model_rad(standard, n, tt, &ee)) return false;
        ok &= check(std::fabs(ee) < 1e-14, "zero nutation does not shift the standard anchor", ee);
    }
    return ok;
}

bool fixture_comparison() {
    // SOFA/ERFA t_erfa_c reference inputs: MJD 53736, same numeric date on
    // both scales for these particular fixtures (not a real TT−UT1 model).
    const SplitJulianDate d(2453736, 0.5);
    struct Row { int p, n; double reference; };
    const Row rows[] = {
        {PRECESSION_IAU1976, NUTATION_IAU1980, 1.754166136020645203},
        {PRECESSION_IAU2000, NUTATION_IAU2000A, 1.754166138018281369},
        {PRECESSION_IAU2000, NUTATION_IAU2000B, 1.754166136510680589},
        {PRECESSION_IAU2006, NUTATION_IAU2000A, 1.754166137675019159},
    };
    bool ok = true;
    for (const auto& row : rows) {
        double value = 0.0;
        if (!gast_model_rad(row.p, row.n, d, d, &value)) return false;
        ok &= check(std::fabs(wrap(value - row.reference)) < 1e-12, "published ERFA GAST", wrap(value - row.reference));
    }
    return ok;
}

bool closure_and_long_term(bool deep) {
    bool ok = true;
    double max_closure = 0.0, predictor_err = 0.0, corrected_err = 0.0;
    for (const double y : {0.0, 24.3, -500.0, 500.0, -5000.0, 8000.0,
            -200000.0, -199997.6, 199997.6, 200000.0}) {
        const auto tt = epoch(y);
        const auto ut = tt - 69.1 / 86400.0;
        for (const int p : {PRECESSION_VONDRAK2011, PRECESSION_IAU1976, PRECESSION_IAU2006, PRECESSION_IAU2000, PRECESSION_NEWCOMB1895}) {
            // Only Vondrak has a stated mean-pole precession range extending
            // this far; the short-term polynomials are not exercised there.
            if (std::fabs(y) > 10000.0 && p != PRECESSION_VONDRAK2011) continue;
            for (const int n : {NUTATION_IAU1980, NUTATION_IAU2000A, NUTATION_IAU2000B}) {
                internal::EarthOrientation o;
                Matrix3x3 cio;
                double gast = 0.0, gmst = 0.0, ee = 0.0;
                if (!internal::earth_orientation(p, n, tt, false, &o)
                    || !internal::celestial_intermediate_model(p, n, tt, 0, 0, &cio)
                    || !gast_model_rad(p, n, ut, tt, &gast) || !gmst_model_rad(p, ut, tt, &gmst)
                    || !equation_of_equinoxes_model_rad(p, n, tt, &ee)) return false;
                max_closure = std::max(max_closure, distance(
                    matrix3x3_multiply(rotation_z_matrix(gast), o.equator),
                    matrix3x3_multiply(rotation_z_matrix(earth_rotation_angle_rad(ut)), cio)));
                ok &= check(std::fabs(wrap(gast - gmst - ee)) < 3e-13, "GAST=GMST+EE", gast-gmst-ee);
            }
        }
        double s = 0.0, mean_eo = 0.0, s0 = 0.0;
        Matrix3x3 mean;
        if (!internal::integrate_cio_locator(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, true, tt, 6*kYear, &s)
            || !internal::integrate_cio_locator(PRECESSION_VONDRAK2011, NUTATION_IAU2000B, true, SPLIT_JD_J2000, kYear, &s0)
            || !internal::mean_eo_model(PRECESSION_VONDRAK2011, tt, &mean_eo)
            || !vondrak2011_precession_matrix(tt, &mean)) return false;
        predictor_err = std::max(predictor_err, std::fabs(wrap(s - s0 - internal::vondrak_mean_locator_predictor(tt)))*kAs);
        const Matrix3x3 exact = celestial_intermediate_matrix(mean.m[2][0], mean.m[2][1], s);
        const Matrix3x3 fast = matrix3x3_multiply(rotation_z_matrix(-mean_eo), mean);
        corrected_err = std::max(corrected_err, distance(fast, exact)*kAs);
    }
    std::printf("matrix closure %.3g rad; Vondrak Table 9 max %.6g arcsec, corrected mean locator %.6g arcsec\n",
        max_closure, predictor_err, corrected_err);
    ok &= check(max_closure < 3e-13, "rotation closure", max_closure);
    ok &= check(corrected_err < 1e-5, "corrected Vondrak locator", corrected_err);
    for (const int n : {NUTATION_IAU2000A, NUTATION_IAU2000B, NUTATION_IAU1980}) {
        double max_error = 0.0, coarse_reference = 0.0;
        // Nonzero fractional epochs also exercise the interpolation inside
        // a cached tile. The expensive long integrations are opt-in.
        const double years = deep ? (n == NUTATION_IAU2000A ? 250.27 : 2000.27) : 24.27;
        for (const double y : {-years, years}) {
            const auto tt = epoch(y);
            double s = 0.0, coarse = 0.0;
            Matrix3x3 fast;
            internal::EarthOrientation o;
            if (!internal::integrate_cio_locator(PRECESSION_VONDRAK2011, n, false, tt, 2.0, &s)
                || !internal::integrate_cio_locator(PRECESSION_VONDRAK2011, n, false, tt, 4.0, &coarse)
                || !internal::earth_orientation(PRECESSION_VONDRAK2011, n, tt, false, &o)
                || !internal::celestial_intermediate_model(PRECESSION_VONDRAK2011, n, tt, 0, 0, &fast)) return false;
            const Matrix3x3 exact = celestial_intermediate_matrix(o.equator.m[2][0], o.equator.m[2][1], s);
            max_error = std::max(max_error, distance(fast, exact)*kAs);
            coarse_reference = std::max(coarse_reference, std::fabs(wrap(s-coarse))*kAs);
        }
        std::printf("Vondrak+nutation %d at ±%.2f y: locator max %.6g arcsec, integral refinement %.6g arcsec\n", n, years, max_error, coarse_reference);
        ok &= check(max_error < (deep ? 0.002 : 0.0001), "mixed locator vs numerical reference", max_error);
    }
    for (const int p : {PRECESSION_IAU1976, PRECESSION_NEWCOMB1895, PRECESSION_IAU2006}) {
        double max_error = 0.0;
        const double years = deep ? 2000.27 : 500.27;
        for (const double y : {-years, years}) {
            const auto tt = epoch(y);
            double s = 0.0;
            Matrix3x3 fast;
            internal::EarthOrientation o;
            if (!internal::integrate_cio_locator(p, NUTATION_IAU2000B, false, tt, 2.0, &s)
                || !internal::earth_orientation(p, NUTATION_IAU2000B, tt, false, &o)
                || !internal::celestial_intermediate_model(p, NUTATION_IAU2000B, tt, 0, 0, &fast)) return false;
            const Matrix3x3 exact = celestial_intermediate_matrix(o.equator.m[2][0], o.equator.m[2][1], s);
            max_error = std::max(max_error, distance(fast, exact) * kAs);
        }
        std::printf("precession %d + nutation 00B at ±%.2f y: locator max %.6g arcsec\n", p, years, max_error);
        ok &= check(max_error < 0.002, "other mixed locator vs numerical reference", max_error);
    }
    return ok;
}

#ifdef TAIYIN_TEST_EXTERNAL_ERFA
bool external_erfa() {
    bool ok = true;
    double maxima[4] = {}, matrix_max[4] = {}, legacy_split[2] = {}, cirs_max = 0.0;
    for (const double y : {0.0, 0.19, 24.3, -499.73, 500.91, -4999.3, 8024.51}) {
        const auto tt = epoch(y);
        const auto ut = tt - 69.1/86400.0;
        const auto U = double(ut.day_number), T = double(tt.day_number);
        const auto u = ut.day_fraction, t = tt.day_fraction;
        const int precessions[] = {PRECESSION_IAU1976, PRECESSION_IAU2000, PRECESSION_IAU2000, PRECESSION_IAU2006};
        const int nutations[] = {NUTATION_IAU1980, NUTATION_IAU2000A, NUTATION_IAU2000B, NUTATION_IAU2000A};
        const double reference[] = {eraGst94(T,t), eraGst00a(U,u,T,t), eraGst00b(T,t), eraGst06a(U,u,T,t)};
        Matrix3x3 erfa_pn[4];
        double dp, de, eps, pm[3][3], nm[3][3], rb[3][3], bp[3][3];
        eraPmat76(T, t, pm);
        eraNut80(T, t, &dp, &de);
        eraNumat(eraObl80(T, t), dp, de, nm);
        eraRxr(nm, pm, erfa_pn[0].m);
        eraPnm00a(T, t, erfa_pn[1].m);
        eraNut00b(T, t, &dp, &de);
        eraPn00(T, t, dp, de, &eps, rb, pm, bp, nm, erfa_pn[2].m);
        eraPnm06a(T, t, erfa_pn[3].m);
        for (int i = 0; i < 4; ++i) {
            double v = 0.0;
            internal::EarthOrientation o;
            if (!gast_model_rad(precessions[i], nutations[i], i == 0 || i == 2 ? tt : ut, tt, &v)) return false;
            if (!internal::earth_orientation(precessions[i], nutations[i], tt, false, &o)) return false;
            maxima[i] = std::max(maxima[i], std::fabs(wrap(v-reference[i]))*kAs);
            matrix_max[i] = std::max(matrix_max[i], distance(o.equator, erfa_pn[i]));
        }
        double x, y_cip, s;
        Matrix3x3 erfa_cirs, actual_cirs;
        eraXys06a(T, t, &x, &y_cip, &s);
        eraC2ixys(x, y_cip, s, erfa_cirs.m);
        if (!internal::celestial_intermediate_model(PRECESSION_IAU2006, NUTATION_IAU2000A, tt, 0, 0, &actual_cirs)) return false;
        cirs_max = std::max(cirs_max, distance(erfa_cirs, actual_cirs));
        double v = 0.0;
        if (!gast_model_rad(PRECESSION_IAU1976, NUTATION_IAU1980, ut, tt, &v)) return false;
        legacy_split[0] = std::max(legacy_split[0], std::fabs(wrap(v-eraGmst82(U,u)-eraEqeq94(T,t)))*kAs);
        if (!gast_model_rad(PRECESSION_IAU2000, NUTATION_IAU2000B, ut, tt, &v)) return false;
        legacy_split[1] = std::max(legacy_split[1], std::fabs(wrap(v-eraGmst00(U,u,T,t)-eraEe00b(T,t)))*kAs);
    }
    std::printf("independent ERFA maxima (gst94/00a/00b/06a): %.5g %.5g %.5g %.5g arcsec; split legacy: %.5g %.5g arcsec\n",
        maxima[0], maxima[1], maxima[2], maxima[3], legacy_split[0], legacy_split[1]);
    std::printf("independent ERFA matrix maxima (94/00a/00b/06a): %.4g %.4g %.4g %.4g; 06a CIRS %.4g\n",
        matrix_max[0], matrix_max[1], matrix_max[2], matrix_max[3], cirs_max);
    for (const double m : maxima) ok &= check(m < 1e-6, "SOFA / ERFA oracle", m);
    for (const double m : matrix_max) ok &= check(m < 1e-12, "ERFA true-equator matrix", m);
    ok &= check(cirs_max < 1e-12, "ERFA CIRS matrix", cirs_max);
    return ok && check(legacy_split[0] < 0.001 && legacy_split[1] < 1e-6, "legacy split TT/UT1", std::max(legacy_split[0], legacy_split[1]));
}
#endif

}  // namespace

int main(int argc, char** argv) {
    bool ok = fixture_comparison();
    ok &= custom_locator();
    ok &= closure_and_long_term(argc > 1 && std::strcmp(argv[1], "--deep") == 0);
#ifdef TAIYIN_TEST_EXTERNAL_ERFA
    ok &= external_erfa();
#endif
    return ok ? 0 : 1;
}

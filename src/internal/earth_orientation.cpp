#include "earth_orientation.h"

#include "erfa_cirs_subset.h"
#include "coordinate_model_data.h"
#include "taiyin/angle.h"
#include "taiyin/earth_rotation.h"
#include "taiyin/physical_constants.h"

#include <algorithm>
#include <cmath>

namespace taiyin {
namespace internal {
namespace {

const double kYear = 365.25;
const double kCentury = 36525.0;
const double kMeanTileDays = 8.0 * kYear;
const double kMeanPanelDays = 96.0 * kYear;
const double kFullPanelDays = 4.0;
const double kFullCheckpointDays = 32.0;

struct Models {
    dispatch::PrecessionModelEntry p;
    dispatch::NutationModelEntry n;
    bool builtin_p;
    bool builtin_n;
    uint64_t generation;
};

bool select_models(int p, int n, Models* m) {
    // The registry may be updated while selecting two independent entries.
    // Never publish an old pair's checkpoint under the newer generation.
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto gen = dispatch::model_registry_generation();
        if (!dispatch::select_precession_model(p, &m->p)
            || !dispatch::select_nutation_model(n, &m->n) || !m->p.eval || !m->n.eval) return false;
        if (gen != dispatch::model_registry_generation()) continue;
        m->generation = gen;
        m->builtin_p = dispatch::wrappers::is_builtin_precession(m->p);
        m->builtin_n = dispatch::wrappers::is_builtin_nutation(m->n);
        return true;
    }
    return false;
}

Vector3 pole(const Matrix3x3& r) {
    return {r.m[2][0], r.m[2][1], r.m[2][2]};
}

bool valid_pole(const Vector3& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)
        && p.z > -1.0 + 1e-12 && std::fabs(vector3_dot(p, p) - 1.0) < 1e-6;
}

bool mean_frame(const Models& m, const SplitJulianDate& tt, Matrix3x3* r, double* eps) {
    if (!m.p.eval(tt, nullptr, r, eps) || !std::isfinite(*eps)) return false;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        if (!std::isfinite(r->m[i][j])) return false;
    }
    return valid_pole(pole(*r));
}

bool equinox_frame(const Models& m, const SplitJulianDate& tt, EarthOrientation* o) {
    double eps = 0.0;
    if (!mean_frame(m, tt, &o->precession, &eps) || !m.n.eval(tt, nullptr, &o->nutation)) return false;
    auto& a = o->nutation;
    if (m.builtin_p && m.builtin_n && m.p.model_id == dispatch::PRECESSION_IAU2006
        && m.n.model_id == dispatch::NUTATION_IAU2000A) {
        // Nut00a was evaluated above. Apply P03 once, only in its own frame.
        const double fj2 = -2.7774e-6 * julian_centuries_from_j2000(tt);
        a.dpsi_rad += a.dpsi_rad * (0.4697e-6 + fj2);
        a.deps_rad += a.deps_rad * fj2;
    }
    if (!std::isfinite(a.dpsi_rad) || !std::isfinite(a.deps_rad)) return false;
    a.mean_obliquity_rad = eps;
    a.true_obliquity_rad = eps + a.deps_rad;
    o->equator = matrix3x3_multiply(nutation_matrix(a), o->precession);
    return valid_pole(pole(o->equator));
}

// Signed area of the spherical triangle (north pole, a, b). Along a
// geodesic it integrates (X dY - Y dX)/(1+Z) exactly. Using actual Z (not
// sqrt(1-X^2-Y^2)) also works for a continuous path in the southern hemisphere.
double transport(const Vector3& a, const Vector3& b) {
    return -2.0 * std::atan2(a.x * b.y - a.y * b.x,
        1.0 + a.z + b.z + vector3_dot(a, b));
}

bool pole_at(const Models& m, double days, bool mean_only, Vector3* p) {
    SplitJulianDate tt;
    if (!add_days_to_split_jd(SPLIT_JD_J2000, days, &tt)) return false;
    if (mean_only) {
        Matrix3x3 r;
        double eps = 0.0;
        if (!mean_frame(m, tt, &r, &eps)) return false;
        *p = pole(r);
    } else {
        EarthOrientation o;
        if (!equinox_frame(m, tt, &o)) return false;
        *p = pole(o.equator);
    }
    return true;
}

bool integral(const Models& m, bool mean_only, double a, double b, double panel_days, double* out) {
    *out = 0.0;
    const double panels = std::ceil(std::fabs(b - a) / panel_days);
    // Keep pathological dates and unevaluable callback ranges from hanging
    // the caller or overflowing the panel index. No alternate model is used.
    if (!std::isfinite(panels) || panels > 20000000.0) return false;
    const int count = static_cast<int>(panels);
    if (!count) return true;
    const double h = (b - a) / count;
    Vector3 nodes[9];
    if (!pole_at(m, a, mean_only, &nodes[0])) return false;
    double correction = 0.0;
    for (int panel = 0; panel < count; ++panel) {
        for (int j = 1; j <= 8; ++j) {
            if (!pole_at(m, a + h * (panel + j / 8.0), mean_only, &nodes[j])) return false;
        }
        double row[4] = {};
        for (int level = 0; level <= 3; ++level) {
            const int stride = 8 >> level;
            for (int j = stride; j <= 8; j += stride) row[level] += transport(nodes[j-stride], nodes[j]);
        }
        // Geodesic polygon is second order. Richardson gives an eighth-order
        // quadrature of the actual pole path without finite-differencing X,Y.
        for (int order = 1, scale = 4; order <= 3; ++order, scale *= 4) {
            for (int k = 3; k >= order; --k) row[k] += (row[k] - row[k-1]) / (scale - 1);
        }
        const double increment = row[3] - correction;
        const double total = *out + increment;
        correction = (total - *out) - increment;
        *out = total;
        nodes[0] = nodes[8];
    }
    return std::isfinite(*out);
}

// The conventional J2000 anchor is independent of which path is integrated.
// It describes the CIO origin, not a new rotation of a callback's pole.
double reference_anchor() {
    static const double at_j2000 = [] {
        double x = 0.0, y = 0.0, s = 0.0;
        erfa_xys06a(SPLIT_JD_J2000, &x, &y, &s);
        return s;
    }();
    return at_j2000;
}

double model_eors(const Matrix3x3& equator, double s);
double standard_mean_eo(int p, const SplitJulianDate& tt);

double anchor(const Models& m) {
    if (m.builtin_p && (m.p.model_id == dispatch::PRECESSION_IAU2006
        || m.p.model_id == dispatch::PRECESSION_IAU2000 || m.p.model_id == dispatch::PRECESSION_IAU1976)) {
        // Keep the selected standard mean origin when pairing its
        // precession with a nonstandard nutation. Otherwise even a zero
        // nutation callback could add a constant offset at J2000.
        Matrix3x3 mean;
        double eps = 0.0;
        if (!mean_frame(m, SPLIT_JD_J2000, &mean, &eps)) return std::nan("");
        return standard_mean_eo(m.p.model_id, SPLIT_JD_J2000) - model_eors(mean, 0.0);
    }
    return reference_anchor();
}

struct LocatorCache {
    uint64_t generation;
    int p, n;
    bool mean;
    double checkpoint, at_checkpoint;
    double tile;
    double y0, y1, d0, d1;
};

LocatorCache& cache_for(const Models& m, bool mean_only) {
    static thread_local LocatorCache entries[16] = {};
    static thread_local unsigned cursor = 0;
    const uint64_t generation = m.generation;
    const int nutation_id = mean_only ? -1 : m.n.model_id;
    for (auto& entry : entries) {
        if (entry.generation == generation && entry.p == m.p.model_id
            && entry.n == nutation_id && entry.mean == mean_only) return entry;
    }
    auto& entry = entries[cursor++ % 16];
    entry = {generation, m.p.model_id, nutation_id, mean_only,
        0.0, anchor(m), std::nan(""), 0.0, 0.0, 0.0, 0.0};
    return entry;
}

bool goto_checkpoint(const Models& m, bool mean, double day, LocatorCache& c) {
    if (c.checkpoint == day) return true;
    // Avoid taking a long detour through a distant cached epoch.
    const bool shortcut = std::fabs(day) < std::fabs(day - c.checkpoint);
    double ds = 0.0;
    // A registered mean-pole callback need not vary as slowly as the
    // built-in precession series. Give it the same quadrature as a true pole.
    const double panel = mean && m.builtin_p ? kMeanPanelDays : kFullPanelDays;
    if (!integral(m, mean, shortcut ? 0.0 : c.checkpoint, day, panel, &ds)) return false;
    c.at_checkpoint = (shortcut ? anchor(m) : c.at_checkpoint) + ds;
    c.checkpoint = day;
    return true;
}

struct LocatorTerm { double period, cosine, sine; };
// Vondrak, Capitaine & Wallace (2011), Table 9, arcsec and Julian centuries.
const LocatorTerm kVondrakS[] = {
    {256.75, 861.759585, 17367.906013}, {402.79, -3534.781660, -206.865955},
    {708.15, -1757.969632, 937.453020}, {288.92, -379.971514, 794.788562},
    {274.20, 808.400066, 101.350197}, {537.22, 528.646661, -509.801031},
    {241.45, 566.991239, -302.310637}, {729.81, -164.251097, -538.092166},
    {483.00, 239.102099, 383.848135}, {438.22, -239.146933, -373.925805},
    {128.38, -61.768986, -344.946642}, {1552.00, -279.716974, -85.660616},
    {2022.00, -96.750819, -132.781674}, {230.44, -57.265608, 38.452480},
};

void predictor(double days, double* value, double* rate) {
    const double t = days / kCentury;
    double s = t * (-414.3015011 + t * (0.00085448 + t * 365e-9));
    double v = -414.3015011 + t * (2.0 * 0.00085448 + t * 3.0 * 365e-9);
    for (const auto& term : kVondrakS) {
        const double w = TAIYIN_TWO_PI / term.period;
        const double phi = w * t;
        const double sh = std::sin(0.5 * phi);
        const double sp = std::sin(phi);
        s += -2.0 * term.cosine * sh * sh + term.sine * sp;
        v += w * (-term.cosine * sp + term.sine * std::cos(phi));
    }
    // Normalize to zero at J2000. The table is opposite to the signed
    // integral convention used here (verified against Eq. 5.8 and X_A,Y_A).
    *value = -s * TAIYIN_ARCSEC_TO_RAD;
    *rate = -v * TAIYIN_ARCSEC_TO_RAD / kCentury;
}

bool mean_rate(const Models& m, double d, double* rate) {
    const double h = 0.5;
    Vector3 a, b, p;
    if (!pole_at(m, d - h, true, &a) || !pole_at(m, d + h, true, &b)
        || !pole_at(m, d, true, &p)) return false;
    *rate = -(p.x * (b.y - a.y) - p.y * (b.x - a.x)) / ((1.0 + p.z) * (2.0 * h));
    return true;
}

bool mean_locator(const Models& m, double days, double* s) {
    auto& cache = cache_for(m, true);
    const auto t = std::floor(days / kMeanTileDays) * kMeanTileDays;
    const bool vondrak = m.p.model_id == dispatch::PRECESSION_VONDRAK2011 && m.builtin_p;
    double sa = 0.0, unused = 0.0;
    if (vondrak) predictor(days, &sa, &unused);
    if (t != cache.tile) {
        if (!goto_checkpoint(m, true, t, cache)) return false;
        double ds = 0.0, va = 0.0, vb = 0.0;
        if (!integral(m, true, t, t + kMeanTileDays, kMeanPanelDays, &ds)
            || !mean_rate(m, t, &va) || !mean_rate(m, t + kMeanTileDays, &vb)) return false;
        double a = 0.0, ar = 0.0, b = 0.0, br = 0.0;
        if (vondrak) {
            predictor(t, &a, &ar);
            predictor(t + kMeanTileDays, &b, &br);
        }
        cache.tile = t;
        cache.y0 = cache.at_checkpoint - a;
        cache.y1 = cache.at_checkpoint + ds - b;
        cache.d0 = kMeanTileDays * (va - ar);
        cache.d1 = kMeanTileDays * (vb - br);
    }
    // Hermite interpolation of the slowly varying integral (or of the
    // correction to the Vondrak predictor). Corrected for frame bias by
    // using the actual GCRS poles at the knots, rather than the paper's XA,YA.
    const double f = (days - t) / kMeanTileDays;
    const double f2 = f * f, g = 1.0 - f;
    *s = sa + g * g * ((1.0 + 2.0 * f) * cache.y0 + f * cache.d0)
        + f2 * ((3.0 - 2.0 * f) * cache.y1 - g * cache.d1);
    return std::isfinite(*s);
}

bool integrated_locator(const Models& m, bool mean, double days, double* s) {
    auto& cache = cache_for(m, mean);
    const double node = std::trunc(days / kFullCheckpointDays) * kFullCheckpointDays;
    double ds = 0.0;
    if (!goto_checkpoint(m, mean, node, cache)
        || !integral(m, mean, node, days, kFullPanelDays, &ds)) return false;
    *s = cache.at_checkpoint + ds;
    return true;
}

const double kArguments[5] = {485868.249036, 1287104.79305, 335779.526232, 1072260.70369, 450160.398036};
const double kFrequencies[5] = {1717915923.2178, 129596581.0481, 1739527262.8478, 1602961601.2090, -6962890.5431};
const double kNutationUnit = 1e-7 * TAIYIN_ARCSEC_TO_RAD;

double harmonic_frequency(const IAU2000BNutationTerm& q) {
    return (q.l * kFrequencies[0] + q.lp * kFrequencies[1] + q.f * kFrequencies[2]
        + q.d * kFrequencies[3] + q.om * kFrequencies[4]) * TAIYIN_ARCSEC_TO_RAD;
}

struct SpinAreaCoefficients { double a, b, c; };

// Average the signed area of each elliptical pole motion. For (A sin f +
// C cos f, B cos f + D sin f), the diagonal area rate is (AB-CD) f'/2.
// The 77 main luni-solar terms approximate the secular part also for 00A
// and 1980; we still evaluate the *selected* nutation for the actual pole.
double averaged_nutation_area(double t, double eps) {
    static const SpinAreaCoefficients c = [] {
        SpinAreaCoefficients x = {};
        for (int i = 0; i < kIAU2000BNutationTermCount; ++i) {
            const auto& q = kIAU2000BNutationTerms[i];
            const double w = 0.5 * harmonic_frequency(q) * kNutationUnit * kNutationUnit;
            x.a += w * (q.ps * q.ec - q.pc * q.es);
            x.b += w * (q.ps * q.ect + q.pst * q.ec) / 2.0;
            x.c += w * q.pst * q.ect / 3.0;
        }
        return x;
    }();
    return std::sin(eps) * t * (c.a + t * (c.b + t * c.c));
}

bool mixed_periodic_area(const Models& m, double days, const EarthOrientation& o, double* out) {
    const double t = days / kCentury;
    Vector3 a, b;
    if (!pole_at(m, days - 0.5, true, &a) || !pole_at(m, days + 0.5, true, &b)) return false;
    const Vector3 velocity = vector3_scale(vector3_subtract(b, a), kCentury);
    const auto& p = o.precession.m;
    const double vx = vector3_dot(velocity, {p[0][0], p[0][1], p[0][2]});
    const double vy = vector3_dot(velocity, {p[1][0], p[1][1], p[1][2]});
    double fa[5];
    if (m.n.model_id == dispatch::NUTATION_IAU2000A) erfa_delaunay(t, fa);
    else for (int i = 0; i < 5; ++i) fa[i] = std::remainder(kArguments[i] + t * kFrequencies[i],
        TAIYIN_ARCSEC_PER_CIRCLE) * TAIYIN_ARCSEC_TO_RAD;
    const double sin_eps = std::sin(o.nutation.mean_obliquity_rad);
    double s = 0.0;
    // Endpoint of the first-order mixed integral p' × nutation: integrate
    // the principal harmonics analytically, holding their slow envelope
    // fixed during a cycle. Terms with small amplitudes are left to the
    // reference integrator, not folded into unrelated precession models.
    for (int i = 0; i < 12; ++i) {
        const auto& q = kIAU2000BNutationTerms[i];
        const double w = harmonic_frequency(q);
        const double arg = q.l * fa[0] + q.lp * fa[1] + q.f * fa[2] + q.d * fa[3] + q.om * fa[4];
        const double sa = std::sin(arg), ca = std::cos(arg);
        const double x = -(q.ps + t * q.pst) * ca + q.pc * sa;
        const double y = (q.ec + t * q.ect) * sa - q.es * ca;
        s += (vx * y - vy * sin_eps * x) * (kNutationUnit / w);
    }
    *out = s;
    return true;
}

bool full_locator(const Models& m, const SplitJulianDate& tt, const EarthOrientation& o, double* s) {
    const double days = -days_between_split_jd_and_double(tt, JD_J2000);
    if (!m.builtin_p || !m.builtin_n) return integrated_locator(m, false, days, s);
    if (!mean_locator(m, days, s)) return false;
    // Remove the endpoint transport at J2000 so that both paths start at the
    // same conventional s, even in the presence of frame bias and nutation.
    struct Initial {
        uint64_t generation;
        int p, n;
        double offset;
    };
    static thread_local Initial initial[16] = {};
    static thread_local unsigned next = 0;
    const uint64_t gen = m.generation;
    double at0 = 0.0;
    bool found = false;
    for (const auto& e : initial) if (e.generation == gen && e.p == m.p.model_id && e.n == m.n.model_id) {
        at0 = e.offset;
        found = true;
        break;
    }
    if (!found) {
        EarthOrientation base;
        if (!equinox_frame(m, SPLIT_JD_J2000, &base) || !mixed_periodic_area(m, 0.0, base, &at0)) return false;
        at0 += transport(pole(base.precession), pole(base.equator));
        initial[next++ % 16] = {gen, m.p.model_id, m.n.model_id, at0};
    }
    double periodic = 0.0;
    if (!mixed_periodic_area(m, days, o, &periodic)) return false;
    *s += transport(pole(o.precession), pole(o.equator)) + periodic - at0
        + averaged_nutation_area(days / kCentury, o.nutation.mean_obliquity_rad);
    return std::isfinite(*s);
}

double model_eors(const Matrix3x3& equator, double s) {
    Matrix3x3 copy = equator;
    return erfa_eors(copy.m, s);
}

double standard_mean_eo(int p, const SplitJulianDate& tt) {
    if (p == dispatch::PRECESSION_IAU2006) return -gmst_minus_era_rad(tt);
    const double gmst = p == dispatch::PRECESSION_IAU2000 ? erfa_gmst00(tt, tt) : erfa_gmst82(tt);
    return normalize_signed_radians(erfa_era00(tt) - gmst);
}

bool locate(const Models& m, const SplitJulianDate& tt, EarthOrientation* o) {
    if (m.builtin_p && m.builtin_n) {
        const int p = m.p.model_id, n = m.n.model_id;
        if (p == dispatch::PRECESSION_IAU2006 && n == dispatch::NUTATION_IAU2000A) {
            const Vector3 v = pole(o->equator);
            o->eo_rad = model_eors(o->equator, erfa_s06(tt, v.x, v.y));
            return std::isfinite(o->eo_rad);
        }
        if (p == dispatch::PRECESSION_IAU2000 && (n == dispatch::NUTATION_IAU2000A || n == dispatch::NUTATION_IAU2000B)) {
            o->eo_rad = standard_mean_eo(p, tt) - (o->nutation.dpsi_rad
                * std::cos(o->nutation.mean_obliquity_rad) + erfa_eect00(tt));
            return true;
        }
        if (p == dispatch::PRECESSION_IAU1976 && n == dispatch::NUTATION_IAU1980) {
            o->eo_rad = standard_mean_eo(p, tt) - erfa_ee94(tt);
            return true;
        }
    }
    double s = 0.0;
    if (!full_locator(m, tt, *o, &s)) return false;
    o->eo_rad = model_eors(o->equator, s);
    return std::isfinite(o->eo_rad);
}

}  // namespace

bool builtin_earth_orientation_models(int precession, int nutation, uint64_t* generation) noexcept {
    Models selected;
    if (!select_models(precession, nutation, &selected) || !selected.builtin_p || !selected.builtin_n) {
        return false;
    }
    if (generation) *generation = selected.generation;
    return true;
}

bool equinox_orientation(const dispatch::PrecessionModelEntry& p,
    const dispatch::NutationModelEntry& n, const SplitJulianDate& tt,
    EarthOrientation* out) noexcept {
    if (!out || !p.eval || !n.eval || !split_julian_date_is_finite(tt)) return false;
    const Models m = {p, n, dispatch::wrappers::is_builtin_precession(p),
        dispatch::wrappers::is_builtin_nutation(n), 0};
    out->eo_rad = 0.0;
    return equinox_frame(m, tt, out);
}

double vondrak_mean_locator_predictor(const SplitJulianDate& tt) noexcept {
    double value = 0.0, rate = 0.0;
    predictor(-days_between_split_jd_and_double(tt, JD_J2000), &value, &rate);
    return value;
}

bool integrate_cio_locator(int p, int n, bool mean_only, const SplitJulianDate& tt,
    double panel_days, double* out) noexcept {
    Models m;
    double ds = 0.0;
    if (!out || !(panel_days > 0.0) || !std::isfinite(panel_days)
        || !split_julian_date_is_finite(tt) || !select_models(p, n, &m)
        || !integral(m, mean_only, 0.0, -days_between_split_jd_and_double(tt, JD_J2000), panel_days, &ds)) return false;
    *out = anchor(m) + ds;
    return std::isfinite(*out);
}

bool mean_eo_model(int p, const SplitJulianDate& tt, double* eo) noexcept {
    Models m;
    if (!eo || !split_julian_date_is_finite(tt) || !select_models(p, dispatch::NUTATION_IAU2000B, &m)) return false;
    if (m.builtin_p && (m.p.model_id == dispatch::PRECESSION_IAU2006
        || m.p.model_id == dispatch::PRECESSION_IAU2000 || m.p.model_id == dispatch::PRECESSION_IAU1976)) {
        *eo = standard_mean_eo(m.p.model_id, tt);
        return std::isfinite(*eo);
    }
    Matrix3x3 mean;
    double eps = 0.0, s = 0.0;
    const double days = -days_between_split_jd_and_double(tt, JD_J2000);
    if (!mean_frame(m, tt, &mean, &eps)
        || !(m.builtin_p ? mean_locator(m, days, &s) : integrated_locator(m, true, days, &s))) return false;
    *eo = model_eors(mean, s);
    return std::isfinite(*eo);
}

bool earth_orientation(int p, int n, const SplitJulianDate& tt,
    bool locate_origin, EarthOrientation* out) noexcept {
    if (!out || !split_julian_date_is_finite(tt)) return false;
    struct FrameCache {
        uint64_t generation;
        int p, n;
        SplitJulianDate tt;
        bool located;
        EarthOrientation value;
    };
    static thread_local FrameCache cache = {};
    const uint64_t generation = dispatch::model_registry_generation();
    if (cache.generation == generation && cache.p == p && cache.n == n
        && cache.tt.day_number == tt.day_number && cache.tt.day_fraction == tt.day_fraction
        && (!locate_origin || cache.located) && cache.generation != 0) {
        *out = cache.value;
        return true;
    }
    Models m;
    out->eo_rad = 0.0;
    if (!select_models(p, n, &m) || !equinox_frame(m, tt, out)
        || (locate_origin && !locate(m, tt, out))) return false;
    // Callbacks are not assumed pure. Model generation alone cannot capture
    // changes to externally owned custom model state at a fixed epoch.
    if (m.builtin_p && m.builtin_n && m.generation == dispatch::model_registry_generation()) {
        cache = {m.generation, p, n, tt, locate_origin, *out};
    }
    return true;
}

bool celestial_intermediate_model(int p, int n, const SplitJulianDate& tt,
    double dx, double dy, Matrix3x3* out) noexcept {
    EarthOrientation o;
    if (!out || !earth_orientation(p, n, tt, true, &o)) return false;
    *out = matrix3x3_multiply(rotation_z_matrix(-o.eo_rad), o.equator);
    if (dx == 0.0 && dy == 0.0) return true;
    Models selected;
    if (!select_models(p, n, &selected)) return false;
    if (selected.builtin_p && selected.builtin_n
        && selected.p.model_id == dispatch::PRECESSION_IAU2006
        && selected.n.model_id == dispatch::NUTATION_IAU2000A) {
        // Preserve the standard IERS dX/dY convention for the standard pair.
        return cirs_matrix_iau2006a(tt, dx, dy, out);
    }
    // An observed pole offset is a snapshot, not a new integrated pole
    // model. Transport the same CIO to the observed pole along the short arc.
    const Vector3 old = pole(*out);
    const double x = old.x + dx, y = old.y + dy;
    const double zz = 1.0 - x * x - y * y;
    if (!(zz > 0.0)) return false;
    const Vector3 actual = {x, y, std::copysign(std::sqrt(zz), old.z)};
    const Vector3 v = vector3_cross(old, actual);
    const double d = 1.0 + vector3_dot(old, actual);
    if (!(d > 0.0)) return false;
    for (int i = 0; i < 2; ++i) {
        const Vector3 a = {out->m[i][0], out->m[i][1], out->m[i][2]};
        const Vector3 b = vector3_cross(v, a);
        const Vector3 r = vector3_add(vector3_add(a, b), vector3_scale(vector3_cross(v, b), 1.0 / d));
        out->m[i][0] = r.x; out->m[i][1] = r.y; out->m[i][2] = r.z;
    }
    out->m[2][0] = actual.x; out->m[2][1] = actual.y; out->m[2][2] = actual.z;
    return true;
}

}  // namespace internal
}  // namespace taiyin

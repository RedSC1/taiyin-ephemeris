#include "taiyin/angle.h"
#include "taiyin/astrology/houses.h"
#include "taiyin/astrology/sidereal.h"
#include "taiyin/dispatch.h"
#include "taiyin/runtime/native_context.h"
#include "taiyin/time.h"

#include "houses_internal.h"

#include <cmath>
#include <iostream>

namespace {

using namespace taiyin::astrology;

taiyin::SplitJulianDate split_jd(double jd) {
    taiyin::SplitJulianDate out;
    taiyin::split_julian_date_from_double(jd, &out);
    return out;
}

taiyin::Status calc_houses_ut(
    const taiyin::runtime::NativeCalcContext* context,
    double jd_ut,
    int system_id,
    HouseResult* out
) {
    return taiyin::astrology::calc_houses_ut(
        context, split_jd(jd_ut), system_id, out);
}

taiyin::Status calc_houses_tt(
    const taiyin::runtime::NativeCalcContext* context,
    double jd_tt,
    int system_id,
    HouseResult* out
) {
    return taiyin::astrology::calc_houses_tt(
        context, split_jd(jd_tt), system_id, out);
}

// Swiss and Taiyin use independently evaluated sidereal-time/model paths.
// The fixed oracle set differs by at most about 0.0054 arcseconds.
const double kSwissHouseToleranceArcseconds = 0.01;
// Swiss's public Placidus implementation terminates its fixed-point iteration
// at 0.01 arcseconds. Taiyin continues to 0.001 arcseconds, so an otherwise
// identical root can differ slightly from Swiss's last iterate.
const double kSwissPlacidusGeometryToleranceArcseconds = 0.01;
const double kSwissAdditionalHouseToleranceArcseconds = 0.01;

const int kCustomHouseSystem = TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 17;
const int kFallbackHouseSystem = TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 18;
const int kChainedFallbackHouseSystem = TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 19;
const int kPartialHouseSystem = TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 20;
const int kDirtyFallbackHouseSystem = TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 21;

bool eval_custom_house_system(
    const taiyin::astrology::HouseSystemDispatchData* data,
    double out[12]
) {
    if (!data || !out) return false;
    for (int i = 0; i < 12; ++i) {
        out[i] = taiyin::normalize_radians(
            data->ascendant_rad + (i * 30.0 + 1.0) * taiyin::TAIYIN_DEG_TO_RAD);
    }
    return true;
}

bool eval_failing_house_system(
    const taiyin::astrology::HouseSystemDispatchData*,
    double[12]
) {
    return false;
}

bool eval_partial_house_system(
    const taiyin::astrology::HouseSystemDispatchData*,
    double out[12]
) {
    if (!out) return false;
    out[0] = 1.0;
    return true;
}

bool eval_dirty_failing_house_system(
    const taiyin::astrology::HouseSystemDispatchData*,
    double out[12]
) {
    if (!out) return false;
    for (int i = 0; i < 12; ++i) {
        out[i] = (i + 1.0) * taiyin::TAIYIN_DEG_TO_RAD;
    }
    return false;
}

double angular_difference(double left, double right) {
    return std::fabs(taiyin::normalize_signed_radians(left - right));
}

void expect_status(taiyin::Status actual, taiyin::Status expected, const char* label, int* failures) {
    if (actual != expected) {
        std::cerr << "FAIL: " << label << " actual=" << actual << " expected=" << expected << "\n";
        ++*failures;
    }
}

void expect_angle_close(
    double actual,
    double expected_degrees,
    double tolerance_arcseconds,
    const char* label,
    int* failures
) {
    const double difference = angular_difference(actual, expected_degrees * taiyin::TAIYIN_DEG_TO_RAD);
    if (difference > tolerance_arcseconds * taiyin::TAIYIN_ARCSEC_TO_RAD) {
        std::cerr << "FAIL: " << label << " actual=" << actual * taiyin::TAIYIN_RAD_TO_DEG
                  << " expected=" << expected_degrees << " diff_arcsec="
                  << difference * taiyin::TAIYIN_RAD_TO_ARCSEC << "\n";
        ++*failures;
    }
}

void expect_angle_near(
    double actual,
    double expected,
    double tolerance_arcseconds,
    const char* label,
    int* failures
) {
    const double difference = angular_difference(actual, expected);
    if (difference > tolerance_arcseconds * taiyin::TAIYIN_ARCSEC_TO_RAD) {
        std::cerr << "FAIL: " << label << " diff_arcsec="
                  << difference * taiyin::TAIYIN_RAD_TO_ARCSEC << "\n";
        ++*failures;
    }
}

void expect_true(bool condition, const char* label, int* failures) {
    if (!condition) {
        std::cerr << "FAIL: " << label << "\n";
        ++*failures;
    }
}

void expect_rate_close(
    double actual_rad_per_day,
    double expected_deg_per_day,
    double tolerance_deg_per_day,
    const char* label,
    int* failures
) {
    const double actual = actual_rad_per_day * taiyin::TAIYIN_RAD_TO_DEG;
    if (!std::isfinite(actual)
        || std::fabs(actual - expected_deg_per_day) > tolerance_deg_per_day) {
        std::cerr << "FAIL: " << label << " actual_deg_per_day=" << actual
                  << " expected_deg_per_day=" << expected_deg_per_day << "\n";
        ++*failures;
    }
}

struct SwissHouseCase {
    double jd_ut;
    double latitude_deg;
    double longitude_deg;
    double asc_deg;
    double mc_deg;
    double vertex_deg;
    double east_point_deg;
    double porphyry_deg[12];
};

const SwissHouseCase kSwissCases[] = {
    {
        2460311.0, 39.9167, 116.3833,
        137.955986373727, 39.424973002554, 275.514116285182, 124.685728170895,
        {137.955986373727, 165.112315250003, 192.268644126279, 219.424973002554,
         252.268644126279, 285.112315250003, 317.955986373727, 345.112315250003,
         12.268644126279, 39.424973002554, 72.268644126279, 105.112315250003},
    },
    {
        2460482.5, 51.5074, -0.1276,
        358.934770200524, 269.592132878527, 179.639693640752, 359.515476779856,
        {358.934770200524, 29.153891093192, 59.373011985859, 89.592132878527,
         119.373011985859, 149.153891093192, 178.934770200524, 209.153891093192,
         239.373011985859, 269.592132878527, 299.373011985859, 329.153891093192},
    },
    {
        2460311.0, 70.0, 0.0,
        315.981004600627, 279.783519001062, 190.009849336885, 11.576498989699,
        {315.981004600627, 3.915176067439, 51.849347534250, 99.783519001062,
         111.849347534250, 123.915176067439, 135.981004600627, 183.915176067439,
         231.849347534250, 279.783519001062, 291.849347534250, 303.915176067439},
    },
};

struct SwissPlacidusCase {
    double jd_ut;
    double latitude_deg;
    double longitude_deg;
    double cusp_deg[12];
};

const SwissPlacidusCase kSwissPlacidusCases[] = {
    {
        2460311.0, 39.9167, 116.3833,
        {137.955986373727, 159.905715838579, 186.829377344240, 219.424973002554,
         255.095673573944, 288.734504353569, 317.955986373727, 339.905715838579,
         6.829377344240, 39.424973002554, 75.095673573944, 108.734504353569},
    },
    {
        2460482.5, 51.5074, -0.1276,
        {358.934770200524, 47.009824871508, 71.360142892116, 89.592132878527,
         107.745308151828, 131.764100163102, 178.934770200524, 227.009824871508,
         251.360142892116, 269.592132878527, 287.745308151828, 311.764100163102},
    },
    {
        2460311.0, 65.0, 0.0,
        {75.230638668662, 86.334197484680, 93.082100179923, 99.783519001062,
         108.884006602794, 128.429626802114, 255.230638668662, 266.334197484680,
         273.082100179923, 279.783519001062, 288.884006602794, 308.429626802114},
    },
};

struct SwissPlacidusGeometryCase {
    double armc_deg;
    double latitude_deg;
    double obliquity_deg;
    double cusp_deg[12];
};

const SwissPlacidusGeometryCase kSwissPlacidusGeometryCases[] = {
    {
        123.456, 39.9167, 23.436,
        {206.656040425304212, 234.691492433991698, 266.680535157863687, 301.227197185053740,
         334.384202778317672, 3.033100066811357, 26.656040425304241, 54.691492433991698,
         86.680535157863687, 121.227197185053740, 154.384202778317700, 183.033100066811357},
    },
    {
        321.0, 65.0, 23.436,
        {109.520730098139978, 115.864458747021544, 124.643846626840386, 138.568579949071420,
         165.839339629716505, 235.249647239573562, 289.520730098140007, 295.864458747021558,
         304.643846626840400, 318.568579949071420, 345.839339629716505, 55.249647239573569},
    },
};

struct SwissAdditionalHouseCase {
    int system_id;
    double armc_deg;
    double latitude_deg;
    double obliquity_deg;
    double cusp_2_deg;
    double cusp_3_deg;
    double cusp_11_deg;
    double cusp_12_deg;
};

const SwissAdditionalHouseCase kSwissAdditionalHouseCases[] = {
    {TAIYIN_HOUSE_SYSTEM_KOCH, 123.456, 39.9167, 23.436,
     234.936776485515, 264.540999813118, 149.525868341525, 178.068623489599},
    {TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS, 123.456, 39.9167, 23.436,
     232.029664046312, 263.651016632266, 155.643965346680, 182.866290863818},
    {TAIYIN_HOUSE_SYSTEM_CAMPANUS, 123.456, 39.9167, 23.436,
     238.684892427877, 271.036150663853, 149.252902070722, 177.029840838188},
    {TAIYIN_HOUSE_SYSTEM_ALCABITIUS, 123.456, 39.9167, 23.436,
     239.826121268091, 270.502069098862, 148.389454658680, 177.426355568296},
    {TAIYIN_HOUSE_SYSTEM_POLICH_PAGE, 123.456, 39.9167, 23.436,
     234.766436902177, 266.811479667173, 154.375721952386, 183.033117020216},
    {TAIYIN_HOUSE_SYSTEM_MORINUS, 123.456, 39.9167, 23.436,
     241.433663774475, 273.765879906050, 155.376538419478, 183.171505047157},

    {TAIYIN_HOUSE_SYSTEM_KOCH, 321.0, 65.0, 23.436,
     119.344913352104, 128.938230419202, 82.484343265263, 98.666577162776},
    {TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS, 321.0, 65.0, 23.436,
     121.070718502448, 128.972829527681, 341.940060281711, 71.787536792854},
    {TAIYIN_HOUSE_SYSTEM_CAMPANUS, 321.0, 65.0, 23.436,
     127.358616102587, 133.614395141578, 325.751093387276, 353.257807002318},
    {TAIYIN_HOUSE_SYSTEM_ALCABITIUS, 321.0, 65.0, 23.436,
     118.948482059822, 128.616543530730, 12.007366882351, 63.123405808513},
    {TAIYIN_HOUSE_SYSTEM_POLICH_PAGE, 321.0, 65.0, 23.436,
     113.286298988012, 123.294179633497, 345.880618843970, 51.218050193380},
    {TAIYIN_HOUSE_SYSTEM_MORINUS, 321.0, 65.0, 23.436,
     80.205832041497, 112.703370405884, 351.731740566569, 19.402117765440},

    {TAIYIN_HOUSE_SYSTEM_KOCH, 15.0, -33.9, 23.44,
     116.728649839041, 153.121739616984, 40.045043024040, 63.608319511881},
    {TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS, 15.0, -33.9, 23.44,
     120.544830423239, 161.021057649029, 42.106005676677, 64.103687531989},
    {TAIYIN_HOUSE_SYSTEM_CAMPANUS, 15.0, -33.9, 23.44,
     126.738193951344, 166.827750191371, 38.709659676534, 60.578289553659},
    {TAIYIN_HOUSE_SYSTEM_ALCABITIUS, 15.0, -33.9, 23.44,
     121.475414964379, 157.676223464243, 41.794358470855, 65.621785295747},
    {TAIYIN_HOUSE_SYSTEM_POLICH_PAGE, 15.0, -33.9, 23.44,
     123.642242736566, 162.011636746164, 43.780943172936, 66.716562561657},
    {TAIYIN_HOUSE_SYSTEM_MORINUS, 15.0, -33.9, 23.44,
     137.464329561902, 166.188453109242, 42.535670438098, 73.719556296644},

    {TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS, 123.456, 70.0, 23.436,
     213.406994237568, 243.804884452810, 161.898952038066, 181.854120629394},
    {TAIYIN_HOUSE_SYSTEM_CAMPANUS, 123.456, 70.0, 23.436,
     242.863778890725, 278.376644416272, 140.266013102768, 162.462450221479},
    {TAIYIN_HOUSE_SYSTEM_ALCABITIUS, 123.456, 70.0, 23.436,
     233.685309199358, 267.595645572712, 145.101495164851, 170.535162958975},
    {TAIYIN_HOUSE_SYSTEM_POLICH_PAGE, 123.456, 70.0, 23.436,
     218.158672922025, 252.802696319263, 159.338245344840, 182.099554704336},
    {TAIYIN_HOUSE_SYSTEM_MORINUS, 123.456, 70.0, 23.436,
     241.433663774475, 273.765879906050, 155.376538419478, 183.171505047157},
};

void test_geometric_house_positions(int* failures) {
    using namespace taiyin;
    struct Case {
        double armc, phi, eps, lon, beta;
        double position[3];
    };
    // swe_house_pos, Swiss Ephemeris 2.10.03, in P/R/C order. The reference
    // values are about 1 mas ahead on the 30-degrees-per-house scale; these
    // comparisons allow 2.16 mas without shifting Taiyin's exact boundaries.
    const Case cases[] = {
        {50, 35, 23.4, 97, 5,
         {11.282850004585498, 11.178799658274800, 11.363527467692897}},
        {320, -33.86, 23.44, 10, -7,
         {11.699731576322547, 11.688266058980323, 11.858255208142136}},
        {282, 64.5, 23.44, 340, 12,
         {11.702632395964184, 11.657501093601729, 12.331973608658467}},
        {110, -64.5, 23.44, 155, -10,
         {11.451969262970602, 11.457143469837353, 12.191965393085770}},
        {143, 3, 23.44, 16, 40,
         {5.106666373434956, 5.123641199727595, 5.124850711974387}},
        {330, 72, 23.44, 102, -20,
         {2.191334656704019, 2.121305465931238, 1.387297944346146}},
        {209, 0, 23.44, 80, 0,
         {5.670705128965846, 5.670705128965846, 5.670705128965846}},
    };
    const int systems[] = {
        TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS,
        TAIYIN_HOUSE_SYSTEM_CAMPANUS,
    };
    for (const Case& c : cases) {
        for (int i = 0; i < 3; ++i) {
            HousePositionResult out;
            expect_status(calc_house_position_from_ecliptic(
                deg_to_rad(c.armc), deg_to_rad(c.phi), deg_to_rad(c.eps), systems[i],
                deg_to_rad(c.lon), deg_to_rad(c.beta), 0, &out), TAIYIN_STATUS_OK,
                "geometric house Swiss oracle status", failures);
            expect_true(std::fabs(out.continuous_house_position - c.position[i]) < 2.0e-8
                    && out.house_number == static_cast<int>(c.position[i])
                    && out.fraction >= 0.0 && out.fraction < 1.0
                    && std::fabs(out.house_number + out.fraction
                        - out.continuous_house_position) < 2.0e-15,
                "geometric house position agrees with Swiss", failures);
        }
    }

    const double eps = deg_to_rad(23.4);
    const double armc = deg_to_rad(50.0);
    const double phi = deg_to_rad(35.0);
    const double lon = deg_to_rad(147.019089355885);
    HouseResult cusps;
    HousePositionResult out;
    expect_status(calc_houses_from_armc(armc, phi, eps, TAIYIN_HOUSE_SYSTEM_PLACIDUS, &cusps),
        TAIYIN_STATUS_OK, "calculate Placidus cusp partition", failures);
    expect_status(calc_house_position_from_longitude(&cusps, lon, &out),
        TAIYIN_STATUS_OK, "longitude-only placement near the ASC", failures);
    expect_true(out.house_number == 1, "projected longitude is under the eastern horizon", failures);
    expect_status(calc_house_position_from_ecliptic(
        armc, phi, eps, TAIYIN_HOUSE_SYSTEM_PLACIDUS, lon, deg_to_rad(5.0), 0, &out),
        TAIYIN_STATUS_OK, "latitude-aware placement near the ASC", failures);
    expect_true(out.house_number == 12 && out.fraction > 0.95,
        "nonzero ecliptic latitude places the object above the horizon", failures);

    const int axes_systems[] = {
        TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        TAIYIN_HOUSE_SYSTEM_KOCH,
        TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS,
        TAIYIN_HOUSE_SYSTEM_CAMPANUS,
        TAIYIN_HOUSE_SYSTEM_MERIDIAN,
    };
    for (int system : axes_systems) {
        // At geographic latitude zero, the equinox is exactly on the
        // upper/western/lower/eastern meridian or horizon at these ARMCs.
        const int expected[] = {10, 7, 4, 1};
        for (int i = 0; i < 4; ++i) {
            expect_status(calc_house_position_from_ecliptic(
                deg_to_rad(i * 90.0), 0.0, eps, system, 0.0, 0.0, 0, &out),
                TAIYIN_STATUS_OK, "exact geometric axis boundary status", failures);
            expect_true(out.house_number == expected[i] && out.fraction == 0.0,
                "exact geometric axis boundary starts its house", failures);
        }
        for (int direction : {-1, 1}) {
            expect_status(calc_house_position_from_ecliptic(
                deg_to_rad(270.0), 0.0, eps, system,
                direction * 1.0e-7, 0.0, 0, &out),
                TAIYIN_STATUS_OK, "nearby geometric seam status", failures);
            expect_true(out.house_number == (direction < 0 ? 12 : 1)
                    && out.fraction > 0.0 && out.fraction < 1.0,
                "nearby points stay on their own side of the 12/1 seam", failures);
        }
        expect_status(calc_house_position_from_ecliptic(
            0.0, 0.0, eps, system, TAIYIN_PI / 2.0, TAIYIN_PI / 2.0 - eps, 0, &out),
            TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED, "degenerate celestial pole projection", failures);
        expect_true(out.house_number == 0 && std::isnan(out.continuous_house_position),
            "failed geometric placement resets C++ output", failures);
    }
    expect_status(calc_house_position_from_ecliptic(
        armc, deg_to_rad(65.0), eps, TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        TAIYIN_PI / 2.0, deg_to_rad(10.0), 0, &out),
        TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED, "Placidus circumpolar target has no semi-arc", failures);
    expect_status(calc_house_position_from_ecliptic(
        armc, TAIYIN_PI / 2.0 - eps, eps, TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        TAIYIN_PI / 2.0, 0.0, 0, &out),
        TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED, "Placidus horizon tangency has a zero-length arc", failures);
    expect_status(calc_house_position_from_ecliptic(
        armc, phi, eps, TAIYIN_HOUSE_SYSTEM_SRIPATI, lon, 0.0, 0, &out),
        TAIYIN_ERROR_UNSUPPORTED, "no implicit longitude-only placement for Sripati", failures);
    expect_status(calc_house_position_from_ecliptic(
        armc, phi, eps, TAIYIN_HOUSE_SYSTEM_CAMPANUS, lon, deg_to_rad(91.0), 0, &out),
        TAIYIN_ERROR_INVALID_ARGUMENT, "reject nonphysical ecliptic latitude", failures);
}

void test_extended_house_systems(int* failures) {
    using namespace taiyin;
    // Swiss Ephemeris 2.10.03 swe_houses_armc(..., hsys, ...), D/V/S/X.
    struct Case {
        double armc, phi, eps;
        double cusps[4][4];  // Cusps 1, 2, 10, and 12, in degrees.
    };
    const Case cases[] = {
        {123.456, 39.9167, 23.436, {
            {211.227197185054, 241.227197185054, 121.227197185054, 181.227197185054},
            {191.656040425304, 221.656040425304, 101.656040425304, 161.656040425304},
            {192.417899885262, 222.417899885262, 105.465337725095, 163.941618805179},
            {215.761215908387, 245.376538419478, 121.227197185054, 183.765879906050},
        }},
        {15, -33.9, 23.44, {
            {106.280443703356, 136.280443703356, 16.280443703356, 76.280443703356},
            {73.230412855371, 103.230412855371, 343.230412855371, 43.230412855371},
            {76.238751330035, 106.238751330035, 358.272105228691, 52.255428279363},
            {103.811546890758, 132.535670438098, 16.280443703356, 76.188453109242},
        }},
        {300, 70, 23.44, {
            {27.910422654440, 57.910422654440, 297.910422654440, 357.910422654440},
            {285.825070997793, 315.825070997793, 195.825070997793, 255.825070997793},
            {300.339296273901, 330.339296273901, 268.396197378332, 299.367746826117},
            {32.181397712530, 62.089577345560, 297.910422654440, 0.0},
        }},
    };
    const int systems[] = {TAIYIN_HOUSE_SYSTEM_EQUAL_MC, TAIYIN_HOUSE_SYSTEM_VEHLOW,
        TAIYIN_HOUSE_SYSTEM_SRIPATI, TAIYIN_HOUSE_SYSTEM_MERIDIAN};
    const int indices[] = {0, 1, 9, 11};
    for (const Case& c : cases) {
        for (int s = 0; s < 4; ++s) {
            HouseResult out;
            expect_status(calc_houses_from_armc(deg_to_rad(c.armc), deg_to_rad(c.phi),
                deg_to_rad(c.eps), systems[s], &out), TAIYIN_STATUS_OK,
                "extended house system calculates its own cusps", failures);
            expect_true(out.resolved_system_id == systems[s] && out.flags == 0,
                "extended house system did not fall back", failures);
            for (int i = 0; i < 4; ++i) {
                expect_angle_close(out.cusp_longitude_rad[indices[i]], c.cusps[s][i], 1.0e-7,
                    "Swiss extended house cusp oracle", failures);
            }
            for (int i = 0; i < 12; ++i) {
                HousePositionResult position;
                expect_status(calc_house_position_from_longitude(
                    &out, out.cusp_longitude_rad[i], &position), TAIYIN_STATUS_OK,
                    "extended cusps still form a longitude partition", failures);
                expect_true(position.house_number == i + 1,
                    "exact extended cusp belongs to the house it starts", failures);
            }
        }
    }
}

void test_koch_and_meridian_geometry(int* failures) {
    using namespace taiyin;
    struct Case {
        double armc, phi, eps, lon, beta, position;
    };
    // Swiss Ephemeris 2.10.03 swe_house_pos(..., 'K', ...). At high
    // declination, either both horizons can give a candidate, or neither.
    const Case koch[] = {
        {50, 35, 23.4, 97, 5, 11.139427542579016},
        {320, -33.86, 23.44, 10, -7, 11.817307290259524},
        {330, 72, 23.44, 102, -20, 2.999390072288232},
        {50, 35, 23.4, 29.311149481017768, -55.211309044142709, 8.552394126113359},
        {50, 35, 23.4, 30.515824763439984, -55.555546389664769, 11.447605892405159},
        // Both target and MC rise/set, but the two Koch sectors leave a gap.
        {50, 35, 23.4, 58.189531818218008, 20.907810947668413, 0.0},
        // Target circumpolar.
        {50, 35, 23.4, 96.226150259254638, 36.815604784854770, 0.0},
        // Swiss supplies a nonzero result with a circumpolar warning here.
        // We reject it: the reference MC cannot define a physical semi-arc.
        {90, 76, 23.44, 185, 0, 0.0},
    };
    for (const Case& c : koch) {
        HousePositionResult out;
        expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
            deg_to_rad(c.eps), TAIYIN_HOUSE_SYSTEM_KOCH, deg_to_rad(c.lon), deg_to_rad(c.beta), 0, &out),
            c.position == 0.0 ? TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED : TAIYIN_STATUS_OK,
            "Swiss Koch semi-arc behavior", failures);
        if (c.position != 0.0) {
            expect_true(std::fabs(out.continuous_house_position - c.position) < 2.0e-8
                && out.house_number == static_cast<int>(c.position),
                "Swiss Koch continuous house matches", failures);
        } else {
            expect_true(out.house_number == 0 && std::isnan(out.continuous_house_position),
                "undefined Koch placement has no house", failures);
        }
    }

    const double armc = deg_to_rad(50);
    const double phi = deg_to_rad(35);
    const double eps = deg_to_rad(23.4);
    const int systems[] = {TAIYIN_HOUSE_SYSTEM_KOCH, TAIYIN_HOUSE_SYSTEM_MERIDIAN};
    for (int system : systems) {
        HouseResult houses;
        expect_status(calc_houses_from_armc(armc, phi, eps, system, &houses),
            TAIYIN_STATUS_OK, "Koch and Meridian cusp geometry", failures);
        for (int i = 0; i < 12; ++i) {
            HousePositionResult out;
            expect_status(calc_house_position_from_ecliptic(
                armc, phi, eps, system, houses.cusp_longitude_rad[i], 0, 0, &out),
                TAIYIN_STATUS_OK, "geometric placement of the system's own cusp", failures);
            expect_true(out.house_number == i + 1 && out.fraction == 0.0,
                "exact Koch and Meridian cusps agree with geometric placement", failures);
        }
    }
    HousePositionResult meridian;
    expect_status(calc_house_position_from_ecliptic(armc, phi, eps,
        TAIYIN_HOUSE_SYSTEM_MERIDIAN, deg_to_rad(97), deg_to_rad(5), 0, &meridian),
        TAIYIN_STATUS_OK, "Meridian placement uses the target's right ascension", failures);
    expect_true(std::fabs(meridian.continuous_house_position - 11.597288979304752) < 2.0e-8,
        "Swiss Meridian continuous house matches", failures);
}

void test_alcabitius_and_polich_page_geometry(int* failures) {
    using namespace taiyin;
    struct Case {
        double armc, phi, eps, lon, beta;
        double position[2];
    };
    // Swiss Ephemeris 2.10.03 swe_house_pos with codes B and T. Include
    // both hemispheres, nonzero latitude, the polar circle, and an equator.
    const Case cases[] = {
        {50, 35, 23.4, 97, 5, {11.452333164584662, 11.287983536720276}},
        {320, -33.86, 23.44, 10, -7, {11.963096914019449, 11.699734538793564}},
        {282, 64.5, 23.44, 340, 12, {11.103471241459911, 11.702836155891418}},
        {110, -64.5, 23.44, 155, -10, {10.836752801948714, 11.451968967914581}},
        {330, 72, 23.44, 102, -20, {12.402465178794165, 2.191898047924042}},
        {50, 35, 23.4, 134.246618312163037, 53.381288115957396,
            {1.778249462964755, 11.817584902048111}},
        {209, 0, 23.44, 80, 0, {5.670705119706586, 5.670705124735832}},
        {41, 88.5, 23.44, 223, -18, {3.529081784520799, 3.986361799761653}},
    };
    const int systems[] = {TAIYIN_HOUSE_SYSTEM_ALCABITIUS, TAIYIN_HOUSE_SYSTEM_POLICH_PAGE};
    // Swiss stops its Polich/Page solve at a residual in projected latitude,
    // which is not the same as a tolerance on the continuous house position.
    const double tolerance[] = {1.0e-10, 1.0e-7};
    for (const Case& c : cases) {
        for (int i = 0; i < 2; ++i) {
            HousePositionResult out;
            expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
                deg_to_rad(c.eps), systems[i], deg_to_rad(c.lon), deg_to_rad(c.beta), 0, &out),
                TAIYIN_STATUS_OK, "Alcabitius/Polich-Page geometry status", failures);
            expect_true(std::fabs(out.continuous_house_position - c.position[i]) < tolerance[i]
                    && out.house_number == static_cast<int>(c.position[i]),
                "Alcabitius/Polich-Page matches the Swiss oracle", failures);
        }
    }

    const double armc = deg_to_rad(50);
    const double phi = deg_to_rad(35);
    const double eps = deg_to_rad(23.4);
    for (int system : systems) {
        HouseResult house;
        expect_status(calc_houses_from_armc(armc, phi, eps, system, &house), TAIYIN_STATUS_OK,
            "calculate cusps for geometric round trip", failures);
        for (int i = 0; i < 12; ++i) {
            HousePositionResult out;
            expect_status(calc_house_position_from_ecliptic(armc, phi, eps, system,
                house.cusp_longitude_rad[i], 0, 0, &out), TAIYIN_STATUS_OK,
                "Alcabitius/Polich-Page cusp projects to its own house", failures);
            expect_true(out.house_number == i + 1 && out.fraction == 0,
                "exact axis/cusp belongs to the house it starts", failures);
        }
        HousePositionResult out;
        expect_status(calc_house_position_from_ecliptic(armc, phi, eps, system,
            TAIYIN_PI / 2.0, TAIYIN_PI / 2.0 - eps, 0, &out),
            TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED, "celestial pole has no right ascension", failures);
    }
}

void test_morinus_equatorial_fraction(int* failures) {
    using namespace taiyin;
    struct Case {
        double armc, phi, eps, lon, beta, position;
    };
    // Swiss Ephemeris 2.10.03 swe_house_pos(..., 'M', ...).
    const Case cases[] = {
        {0, 35, 23.44, 15, 0, 10.542681456778519},
        {50, 35, 23.4, 97, 5, 11.547643864049114},
        {320, -33.86, 23.44, 10, -7, 11.695961546960081},
        {330, 72, 23.44, 102, -20, 2.367836012043152},
        {209, 0, 23.44, 80, 0, 5.727017825616829},
        {41, 88.5, 23.44, 223, -18, 4.148857575861270},
        {300, -80, 23.44, 0, 12, 12.0},
        {12, 13, 25, 90, -15, 12.6},
        {250, 21, 21, 270, 6, 10.666666666666666},
    };
    const int system = TAIYIN_HOUSE_SYSTEM_MORINUS;
    for (const Case& c : cases) {
        HousePositionResult out;
        HousePositionResult other_latitude;
        expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
            deg_to_rad(c.eps), system, deg_to_rad(c.lon), deg_to_rad(c.beta), 0, &out),
            TAIYIN_STATUS_OK, "Morinus continuous position status", failures);
        expect_true(std::fabs(out.continuous_house_position - c.position) < 1.0e-11
                && out.house_number == static_cast<int>(c.position),
            "Morinus equatorial fraction matches Swiss", failures);
        expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
            deg_to_rad(c.eps), system, deg_to_rad(c.lon), deg_to_rad(85), 0, &other_latitude),
            TAIYIN_STATUS_OK, "Morinus placement with a different latitude", failures);
        expect_true(out.continuous_house_position == other_latitude.continuous_house_position,
            "Morinus measures the projected grid, not the target's actual RA", failures);
    }

    const double eps = deg_to_rad(23.44);
    for (double armc : {0.0, deg_to_rad(123.456), deg_to_rad(359.999)}) {
        HouseResult cusps;
        expect_status(calc_houses_from_armc(armc, deg_to_rad(35), eps, system, &cusps),
            TAIYIN_STATUS_OK, "calculate Morinus cusps for boundary checks", failures);
        for (int i = 0; i < 12; ++i) {
            const double cusp = cusps.cusp_longitude_rad[i];
            for (int side = -1; side <= 1; ++side) {
                HousePositionResult out;
                expect_status(calc_house_position_from_ecliptic(armc, deg_to_rad(35),
                    eps, system, cusp + side * 1.0e-7, deg_to_rad(5), 0, &out),
                    TAIYIN_STATUS_OK, "Morinus cusp boundary status", failures);
                const int expected = side < 0 ? ((i + 11) % 12) + 1 : i + 1;
                expect_true(out.house_number == expected && (side != 0 || out.fraction == 0.0),
                    "round trip Morinus cusps and keep cusp sides distinct", failures);
            }
        }
    }

    HouseResult cusps;
    HousePositionResult longitude_arc;
    expect_status(calc_houses_from_armc(0, deg_to_rad(35), eps, system, &cusps),
        TAIYIN_STATUS_OK, "calculate Morinus example cusps", failures);
    expect_status(calc_house_position_from_longitude(&cusps, deg_to_rad(15), &longitude_arc),
        TAIYIN_STATUS_OK, "legacy Morinus longitude-arc placement", failures);
    expect_true(longitude_arc.house_number == 10
            && std::fabs(longitude_arc.continuous_house_position - 10.537433638526917) < 1.0e-11,
        "old longitude-arc interpolation remains unchanged", failures);
}

void test_optional_koch_approximation(int* failures) {
    using namespace taiyin;
    struct Case {
        double armc, phi, eps, lon, beta;
        bool strict_ok;
        double with_option;
    };
    // swe_house_pos from Swiss 2.10.03. A nonzero position in a circumpolar
    // case is returned with a warning there, not a well-defined horizon arc.
    const Case cases[] = {
        {50, 35, 23.4, 97, 5, true, 11.139427542579016},
        // MC always above the horizon.
        {90, 76, 23.44, 185, 0, false, 1.209784319237579},
        // Target always above, always below, and above in the south.
        {50, 35, 23.4, 134.246618312163037, 53.381288115957396, false, 11.259553293142533},
        {50, 35, 23.4, 144.322490579527226, -87.401081336565639, false, 2.305335046346808},
        {320, -40, 23.44, -123.432057996681408, -48.370860418102787, false, 9.028517801728002},
        // Both actual arcs exist but neither Koch sector contains the target.
        {50, 35, 23.4, 58.189531818218008, 20.907810947668413, false, 0},
        // Circumpolar target still outside the selected sector after clamping.
        {50, 35, 23.4, 96.226150259254638, 36.815604784854770, false, 0},
        // MC always below the horizon: zero limiting arc, no scale.
        {270, 76, 23.44, 185, 0, false, 0},
    };
    const uint32_t allow = TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX;
    for (const Case& c : cases) {
        HousePositionResult strict;
        HousePositionResult allowed;
        uint32_t flags = 0xffffffffu;
        expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
            deg_to_rad(c.eps), TAIYIN_HOUSE_SYSTEM_KOCH, deg_to_rad(c.lon), deg_to_rad(c.beta),
            0, &strict, &flags), c.strict_ok ? TAIYIN_STATUS_OK : TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED,
            "Koch approximation is opt-in", failures);
        expect_true(flags == 0, "strict Koch never raises the approximation warning", failures);
        const bool succeeded = c.with_option != 0.0;
        expect_status(calc_house_position_from_ecliptic(deg_to_rad(c.armc), deg_to_rad(c.phi),
            deg_to_rad(c.eps), TAIYIN_HOUSE_SYSTEM_KOCH, deg_to_rad(c.lon), deg_to_rad(c.beta),
            allow, &allowed, &flags), succeeded ? TAIYIN_STATUS_OK : TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED,
            "Koch approximation agrees with Swiss status", failures);
        expect_true(flags == (succeeded && !c.strict_ok ? kResultFlagKochApprox : 0u),
            "only a successful Koch approximation emits the warning", failures);
        if (succeeded) {
            expect_true(std::fabs(allowed.continuous_house_position - c.with_option) < 2.0e-8,
                "Koch approximation agrees with the Swiss oracle", failures);
        }
        if (c.strict_ok) {
            expect_true(allowed.continuous_house_position == strict.continuous_house_position,
                "enabling Koch approximation does not change a strict solution", failures);
        } else if (!succeeded) {
            expect_true(allowed.house_number == 0 && std::isnan(allowed.continuous_house_position),
                "no forced placement when Koch approximation failed", failures);
        }
    }

    HousePositionResult out;
    uint32_t flags = kResultFlagKochApprox;
    expect_status(calc_house_position_from_ecliptic(0.0, 0.0, deg_to_rad(23.44),
        TAIYIN_HOUSE_SYSTEM_CAMPANUS, 0.0, 0.0, allow, &out, &flags),
        TAIYIN_STATUS_OK, "Koch option does not affect Campanus geometry", failures);
    expect_true(flags == 0, "unrelated systems do not emit the Koch warning", failures);
    expect_status(calc_house_position_from_ecliptic(0.0, 0.0, deg_to_rad(23.44),
        TAIYIN_HOUSE_SYSTEM_KOCH, 0.0, 0.0, 1u << 31, &out, &flags),
        TAIYIN_ERROR_INVALID_ARGUMENT, "reject unknown house placement options", failures);
    expect_true(flags == 0, "invalid options produce no warnings", failures);
}

taiyin::Status fixed_ayanamsha(const AyanamshaDispatchData* data, double* out) {
    *out = *static_cast<const double*>(data->model_data);
    return taiyin::TAIYIN_STATUS_OK;
}

void test_sidereal_house_cusps(int* failures) {
    using namespace taiyin;
    using namespace taiyin::runtime;
    // Swiss Ephemeris 2.10.03 swe_houses_ex2(..., SEFLG_SIDEREAL, ...).
    struct Case {
        double jd, lon, lat;
        int ayanamsha;
        double asc, mc, armc, whole_sign_cusp, placidus_cusp_2;
    };
    const Case cases[] = {
        {2460311, 116.4074, 39.9042, TAIYIN_SIDEREAL_AYANAMSHA_LAHIRI,
         113.779327850706, 15.258692742191, 37.051470080111, 90, 135.734081104148},
        {2451545, 151.21, -33.86, TAIYIN_SIDEREAL_AYANAMSHA_FAGAN_BRADLEY,
         127.756924551450, 48.353409154802, 71.667072438026, 120, 170.940842122365},
    };
    const double tolerance = 0.03;  // Arcseconds; time/frame implementations differ.
    for (const Case& c : cases) {
        NativeCalcContext context;
        expect_status(native_context_set_observer_location(
            &context, native_observer_location_degrees(c.lon, c.lat, 0.0)),
            TAIYIN_STATUS_OK, "set sidereal-house observer", failures);
        const SplitJulianDate ut = split_jd(c.jd);
        HouseResult whole;
        HouseResult equal;
        HouseResult placidus;
        expect_status(calc_sidereal_houses_ut(&context, ut,
            TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN, c.ayanamsha, 0, &whole),
            TAIYIN_STATUS_OK, "calculate sidereal Whole Sign cusps", failures);
        expect_status(calc_sidereal_houses_ut(&context, ut,
            TAIYIN_HOUSE_SYSTEM_EQUAL, c.ayanamsha, 0, &equal),
            TAIYIN_STATUS_OK, "calculate sidereal Equal cusps", failures);
        expect_status(calc_sidereal_houses_ut(&context, ut,
            TAIYIN_HOUSE_SYSTEM_PLACIDUS, c.ayanamsha, 0, &placidus),
            TAIYIN_STATUS_OK, "calculate sidereal Placidus cusps", failures);
        expect_angle_close(whole.ascendant_rad, c.asc, tolerance, "Swiss sidereal ASC", failures);
        expect_angle_close(whole.midheaven_rad, c.mc, tolerance, "Swiss sidereal MC", failures);
        expect_angle_close(whole.armc_rad, c.armc, tolerance, "Swiss unshifted ARMC", failures);
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(whole.cusp_longitude_rad[i], c.whole_sign_cusp + i * 30.0,
                1.0e-8, "sidereal Whole Sign starts at the sign, not a shifted cusp", failures);
            expect_angle_close(equal.cusp_longitude_rad[i], c.asc + i * 30.0,
                tolerance, "Swiss sidereal Equal cusp", failures);
            expect_true(whole.cusp_longitude_rate_rad_per_day[i] == 0.0,
                "sidereal Whole Sign cusp stays fixed inside a sign", failures);
        }
        expect_angle_close(placidus.cusp_longitude_rad[1], c.placidus_cusp_2,
            tolerance, "Swiss sidereal Placidus cusp 2", failures);
        const double delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
            context.delta_t_model_id, context.ephemeris_family_id, ut, nullptr, nullptr);
        SplitJulianDate tt;
        expect_true(ut1_to_tt_split_jd(ut, delta_t, &tt), "sidereal UT1 to TT", failures);
        HouseResult from_tt;
        expect_status(calc_sidereal_houses_tt(&context, tt,
            TAIYIN_HOUSE_SYSTEM_EQUAL, c.ayanamsha, 0, &from_tt),
            TAIYIN_STATUS_OK, "calculate sidereal Equal cusps at TT", failures);
        expect_angle_near(from_tt.ascendant_rad, equal.ascendant_rad, 1.0e-5,
            "sidereal house UT1 and TT agree", failures);

        AyanamshaModelEntry model;
        expect_true(find_ayanamsha_model(c.ayanamsha, &model)
            && model.reference_precession_model_id >= 0, "find reference precession", failures);
        NativeCalcContext reference;
        expect_status(native_context_set_observer_location(
            &reference, native_observer_location_degrees(c.lon, c.lat, 0)),
            TAIYIN_STATUS_OK, "set reference observer", failures);
        reference.model_context.precession_model_id = model.reference_precession_model_id;
        HouseResult tropical;
        expect_status(taiyin::astrology::calc_houses_ut(
            &reference, ut, TAIYIN_HOUSE_SYSTEM_EQUAL, &tropical),
            TAIYIN_STATUS_OK, "calculate reference-precession tropical houses", failures);
        HouseResult linked;
        expect_status(calc_sidereal_houses_ut(&context, ut, TAIYIN_HOUSE_SYSTEM_EQUAL,
            c.ayanamsha, TAIYIN_SIDEREAL_USE_REFERENCE_PRECESSION, &linked),
            TAIYIN_STATUS_OK, "use ayanamsha reference precession", failures);
        double offset = NAN;
        expect_status(calc_ayanamsha_tt(&context, c.ayanamsha, tt,
            TAIYIN_SIDEREAL_USE_REFERENCE_PRECESSION, &offset), TAIYIN_STATUS_OK,
            "evaluate reference-precession ayanamsha", failures);
        expect_angle_near(linked.ascendant_rad, tropical.ascendant_rad - offset,
            1.0e-7, "sidereal cusp and ayanamsha use the same precession", failures);
        expect_true(linked.armc_rad == tropical.armc_rad,
            "ayanamsha doesn't rotate reference-precession ARMC", failures);
    }

    NativeCalcContext custom_context;
    expect_status(native_context_set_observer_location(&custom_context,
        native_observer_location_degrees(116.4074, 39.9042, 0)),
        TAIYIN_STATUS_OK, "set observer for custom sidereal cusps", failures);
    const int typed_model = TAIYIN_SIDEREAL_AYANAMSHA_CUSTOM_START + 58;
    expect_status(add_reference_epoch_ayanamsha_model(typed_model, split_jd(2451545),
        deg_to_rad(23.75)), TAIYIN_STATUS_OK, "register a custom epoch for sidereal houses", failures);
    HouseResult custom_houses;
    expect_status(calc_sidereal_houses_ut(&custom_context, split_jd(2460311),
        TAIYIN_HOUSE_SYSTEM_PLACIDUS, typed_model, 0, &custom_houses),
        TAIYIN_STATUS_OK, "compute cusps with a custom ayanamsha", failures);
    expect_true(std::isfinite(custom_houses.ascendant_rad), "custom ASC is finite", failures);
    // Swiss swe_set_sid_mode(SE_SIDM_USER, 2451545, 23.75) + swe_houses_ex.
    expect_angle_close(custom_houses.ascendant_rad, 113.886420200850026, tolerance,
        "custom sidereal ASC matches Swiss", failures);
    expect_angle_close(custom_houses.cusp_longitude_rad[1], 135.841173454292800, tolerance,
        "custom sidereal cusp 2 matches Swiss", failures);
    expect_true(remove_ayanamsha_model(typed_model), "remove house test ayanamsha", failures);

    NativeCalcContext context;
    const SplitJulianDate ut = split_jd(cases[0].jd);
    expect_status(native_context_set_observer_location(
        &context, native_observer_location_degrees(cases[0].lon, cases[0].lat, 0)),
        TAIYIN_STATUS_OK, "set the Whole Sign boundary observer", failures);
    HouseResult tropical;
    expect_status(taiyin::astrology::calc_houses_ut(
        &context, ut, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN, &tropical),
        TAIYIN_STATUS_OK, "get tropical ASC for the custom boundary", failures);
    const double delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
        context.delta_t_model_id, context.ephemeris_family_id, ut, nullptr, nullptr);
    SplitJulianDate tt;
    NutationAngles nutation;
    if (!ut1_to_tt_split_jd(ut, delta_t, &tt)
        || !dispatch::eval_nutation(context.model_context.nutation_model_id,
            tt, nullptr, &nutation)) {
        expect_true(false, "compute boundary nutation", failures);
        return;
    }
    // Force the sidereal ASC to cross 0° at this instant while the tropical
    // ASC remains comfortably inside its sign.
    const double mean_offset = tropical.ascendant_rad - nutation.dpsi_rad;
    const int model_id = TAIYIN_SIDEREAL_AYANAMSHA_CUSTOM_START + 57;
    if (!add_ayanamsha_model(AyanamshaModelEntry(model_id, &fixed_ayanamsha, -1, &mean_offset))) {
        expect_true(false, "register custom ayanamsha for cusp discontinuity", failures);
        return;
    }
    HouseResult crossing;
    expect_status(calc_sidereal_houses_ut(&context, ut, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
        model_id, 0, &crossing), TAIYIN_STATUS_OK, "sidereal sign boundary status", failures);
    expect_true((crossing.flags & TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE) != 0u
        && std::isnan(crossing.cusp_longitude_rate_rad_per_day[0]),
        "sidereal sign jump is not reported as a cusp speed", failures);
    expect_true(remove_ayanamsha_model(model_id), "remove custom test ayanamsha", failures);
}

void test_projected_sidereal_houses(int* failures) {
    using namespace taiyin;
    using namespace taiyin::runtime;
    const int model = TAIYIN_SIDEREAL_AYANAMSHA_CUSTOM_START + 41;
    const SplitJulianDate anchor(2451545, 0.25);
    const SplitJulianDate historic(1807000, 0.125);
    const SplitJulianDate no_reference(0, NAN);
    const double mean_offset = deg_to_rad(23.75);
    expect_status(add_reference_epoch_ayanamsha_model(model, anchor, mean_offset),
        TAIYIN_STATUS_OK, "register projected-house epoch", failures);

    NativeCalcContext context;
    expect_status(native_context_set_observer_location(&context,
        native_observer_location_degrees(11.6, 47.4, 0.0)),
        TAIYIN_STATUS_OK, "projected-house location", failures);

    double anchor_offset = NAN;
    double offset = NAN;
    double traditional = NAN;
    expect_status(calc_ayanamsha_tt(&context, model, anchor,
        TAIYIN_SIDEREAL_REFERENCE_ECL_DATE | TAIYIN_NATIVE_POSITION_NONUT, &anchor_offset),
        TAIYIN_STATUS_OK, "ECL_DATE returns mean anchor offset", failures);
    expect_angle_near(anchor_offset, mean_offset, 1e-8, "ECL_DATE exact anchor", failures);
    expect_status(calc_ayanamsha_tt(&context, model, historic, TAIYIN_SIDEREAL_REFERENCE_ECL_DATE,
        &offset), TAIYIN_STATUS_OK, "ECL_DATE returns historical offset", failures);
    expect_status(calc_ayanamsha_tt(&context, model, historic, 0, &traditional),
        TAIYIN_STATUS_OK, "traditional historical offset", failures);
    expect_true(angular_difference(offset, traditional) > 1e-7,
        "the ECL_DATE offset is not a traditional offset with a new name", failures);

    HouseResult projected;
    HouseResult tropical;
    expect_status(calc_houses_tt(&context, historic, TAIYIN_HOUSE_SYSTEM_EQUAL, &tropical),
        TAIYIN_STATUS_OK, "historical tropical chart", failures);
    expect_status(calc_sidereal_houses_tt_ex(&context, historic, TAIYIN_HOUSE_SYSTEM_EQUAL,
        model, TAIYIN_SIDEREAL_REFERENCE_ECL_DATE, no_reference, &projected),
        TAIYIN_STATUS_OK, "historical ECL_DATE chart", failures);
    expect_angle_near(projected.ascendant_rad, tropical.ascendant_rad - offset, 1e-8,
        "ECL_DATE chart uses the public ayanamsha", failures);

    for (uint64_t flag : {TAIYIN_SIDEREAL_REFERENCE_ECL_T0, TAIYIN_SIDEREAL_REFERENCE_SSY_PLANE,
        TAIYIN_SIDEREAL_REFERENCE_J2000_ECLIPTIC}) {
        const auto reference = flag == TAIYIN_SIDEREAL_REFERENCE_J2000_ECLIPTIC
            ? no_reference : anchor;
        HouseResult before;
        HouseResult after;
        expect_status(calc_sidereal_houses_tt_ex(&context, anchor - 0.25 / 86400.0,
            TAIYIN_HOUSE_SYSTEM_PLACIDUS, model, flag, reference, &before),
            TAIYIN_STATUS_OK, "fixed ecliptic chart before anchor", failures);
        expect_status(calc_sidereal_houses_tt_ex(&context, anchor + 0.25 / 86400.0,
            TAIYIN_HOUSE_SYSTEM_PLACIDUS, model, flag, reference, &after),
            TAIYIN_STATUS_OK, "fixed ecliptic chart after anchor", failures);
        expect_true(angular_difference(after.ascendant_rad, before.ascendant_rad) < 1e-4,
            "fixed ecliptic ascendant stays continuous at anchor", failures);
        expect_angle_near(after.cusp_longitude_rad[0], after.ascendant_rad, 1e-8,
            "projected Placidus cusp 1 is the projected ascendant", failures);
        expect_true(std::isfinite(after.cusp_longitude_rate_rad_per_day[0])
                && (after.flags & TAIYIN_HOUSE_RESULT_USED_FALLBACK) == 0u,
            "fixed ecliptic chart has native house rates and no fallback", failures);
        expect_status(calc_sidereal_houses_tt_ex(&context, anchor, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
            model, flag, reference, &projected), TAIYIN_STATUS_OK, "fixed-plane Whole Sign", failures);
        expect_true(std::fabs(std::remainder(projected.cusp_longitude_rad[0], deg_to_rad(30.0))) > 1e-5
                && std::isfinite(projected.cusp_longitude_rate_rad_per_day[0]),
            "fixed-plane Whole Sign snaps before the zero shift and keeps continuous rates", failures);
    }

    expect_status(calc_sidereal_houses_tt_ex(&context, anchor, TAIYIN_HOUSE_SYSTEM_EQUAL,
        model, TAIYIN_SIDEREAL_REFERENCE_ECL_T0, no_reference, &projected),
        TAIYIN_ERROR_INVALID_ARGUMENT, "ECL_T0 requires a reference epoch", failures);
    expect_status(calc_sidereal_houses_tt_ex(&context, anchor, TAIYIN_HOUSE_SYSTEM_EQUAL,
        model, TAIYIN_SIDEREAL_REFERENCE_ECL_T0 | TAIYIN_SIDEREAL_REFERENCE_ECL_DATE, anchor, &projected),
        TAIYIN_ERROR_INVALID_ARGUMENT, "conflicting projection flags fail", failures);
    expect_status(calc_ayanamsha_tt(&context, TAIYIN_SIDEREAL_AYANAMSHA_TRUE_CHITRA, anchor,
        TAIYIN_SIDEREAL_REFERENCE_ECL_DATE, &offset), TAIYIN_ERROR_UNSUPPORTED,
        "ECL_DATE needs an epoch-anchored model", failures);

    expect_status(native_context_set_observer_location(&context,
        native_observer_location_degrees(0.0, 75.0, 0.0)),
        TAIYIN_STATUS_OK, "polar projected-house location", failures);
    expect_status(calc_sidereal_houses_tt_ex(&context, anchor, TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        model, TAIYIN_SIDEREAL_REFERENCE_ECL_T0, anchor, &projected),
        TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED, "projected polar Placidus does not fall back", failures);
    expect_status(calc_sidereal_houses_tt(&context, anchor, TAIYIN_HOUSE_SYSTEM_PLACIDUS,
        model, 0, &projected),
        TAIYIN_STATUS_OK, "legacy polar Placidus keeps its fallback", failures);
    expect_true(projected.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY,
        "legacy polar Placidus still resolves to Porphyry", failures);
    expect_true(remove_ayanamsha_model(model), "remove projected-house epoch", failures);
}

}  // namespace

int main() {
    using namespace taiyin;
    using namespace taiyin::astrology;
    using namespace taiyin::runtime;

    int failures = 0;
    test_geometric_house_positions(&failures);
    test_extended_house_systems(&failures);
    test_koch_and_meridian_geometry(&failures);
    test_alcabitius_and_polich_page_geometry(&failures);
    test_morinus_equatorial_fraction(&failures);
    test_optional_koch_approximation(&failures);
    test_sidereal_house_cusps(&failures);
    test_projected_sidereal_houses(&failures);
    HouseResult default_result;
    for (int i = 0; i < 12; ++i) {
        expect_true(
            !std::isfinite(default_result.cusp_longitude_rad[i]),
            "default house cusp is NaN",
            &failures);
    }
    NativeCalcContext context;
    for (size_t case_index = 0;
         case_index < sizeof(kSwissPlacidusGeometryCases) / sizeof(kSwissPlacidusGeometryCases[0]);
         ++case_index) {
        const SwissPlacidusGeometryCase& oracle = kSwissPlacidusGeometryCases[case_index];
        double cusps[12] = {};
        expect_true(
            taiyin::astrology::internal::calc_placidus_cusps_from_armc(
                oracle.armc_deg * TAIYIN_DEG_TO_RAD,
                oracle.latitude_deg * TAIYIN_DEG_TO_RAD,
                oracle.obliquity_deg * TAIYIN_DEG_TO_RAD,
                cusps),
            "Placidus geometry converges",
            &failures);
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(
                cusps[i], oracle.cusp_deg[i], kSwissPlacidusGeometryToleranceArcseconds,
                "Swiss Placidus ARMC geometry oracle", &failures);
        }
    }
    double polar_placidus_geometry[12] = {};
    expect_true(
        !taiyin::astrology::internal::calc_placidus_cusps_from_armc(
            123.456 * TAIYIN_DEG_TO_RAD,
            70.0 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            polar_placidus_geometry),
        "Placidus geometry rejects polar input",
        &failures);

    for (size_t case_index = 0;
         case_index < sizeof(kSwissAdditionalHouseCases) / sizeof(kSwissAdditionalHouseCases[0]);
         ++case_index) {
        const SwissAdditionalHouseCase& oracle = kSwissAdditionalHouseCases[case_index];
        HouseResult result;
        expect_status(
            calc_houses_from_armc(
                oracle.armc_deg * TAIYIN_DEG_TO_RAD,
                oracle.latitude_deg * TAIYIN_DEG_TO_RAD,
                oracle.obliquity_deg * TAIYIN_DEG_TO_RAD,
                oracle.system_id,
                &result),
            TAIYIN_STATUS_OK,
            "calculate additional house system from ARMC",
            &failures);
        expect_true(
            result.requested_system_id == oracle.system_id
                && result.resolved_system_id == oracle.system_id
                && result.flags == 0,
            "additional house system does not fallback",
            &failures);
        expect_angle_close(
            result.cusp_longitude_rad[1], oracle.cusp_2_deg,
            kSwissAdditionalHouseToleranceArcseconds,
            "Swiss additional house cusp 2 oracle", &failures);
        expect_angle_close(
            result.cusp_longitude_rad[2], oracle.cusp_3_deg,
            kSwissAdditionalHouseToleranceArcseconds,
            "Swiss additional house cusp 3 oracle", &failures);
        expect_angle_close(
            result.cusp_longitude_rad[10], oracle.cusp_11_deg,
            kSwissAdditionalHouseToleranceArcseconds,
            "Swiss additional house cusp 11 oracle", &failures);
        expect_angle_close(
            result.cusp_longitude_rad[11], oracle.cusp_12_deg,
            kSwissAdditionalHouseToleranceArcseconds,
            "Swiss additional house cusp 12 oracle", &failures);
    }

    for (int system_id = TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN;
         system_id <= TAIYIN_HOUSE_SYSTEM_MERIDIAN;
         ++system_id) {
        HouseSystemModelEntry entry;
        expect_true(has_house_system_model(system_id), "built-in house model is registered", &failures);
        expect_true(
            find_house_system_model(system_id, &entry)
                && entry.model_id == system_id
                && entry.eval != nullptr,
            "find built-in house model",
            &failures);
    }
    expect_true(
        add_house_system_model(HouseSystemModelEntry(
            kCustomHouseSystem, &eval_custom_house_system)),
        "register custom house model",
        &failures);
    expect_true(
        !add_house_system_model(HouseSystemModelEntry(
            kCustomHouseSystem, &eval_custom_house_system)),
        "reject duplicate custom house model",
        &failures);
    expect_true(
        !add_house_system_model(HouseSystemModelEntry(
            TAIYIN_HOUSE_SYSTEM_EQUAL, &eval_custom_house_system)),
        "reject replacement of built-in house model",
        &failures);
    expect_true(
        !add_house_system_model(HouseSystemModelEntry(
            TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 99,
            &eval_failing_house_system,
            TAIYIN_HOUSE_SYSTEM_CUSTOM_START + 98)),
        "reject unknown custom fallback model",
        &failures);
    expect_true(
        add_house_system_model(HouseSystemModelEntry(
            kFallbackHouseSystem,
            &eval_failing_house_system,
            TAIYIN_HOUSE_SYSTEM_EQUAL)),
        "register custom house model with fallback",
        &failures);
    expect_true(
        add_house_system_model(HouseSystemModelEntry(
            kChainedFallbackHouseSystem,
            &eval_failing_house_system,
            TAIYIN_HOUSE_SYSTEM_PLACIDUS)),
        "register custom house model with chained fallback",
        &failures);
    expect_true(
        add_house_system_model(HouseSystemModelEntry(
            kPartialHouseSystem, &eval_partial_house_system)),
        "register incomplete custom house model",
        &failures);
    expect_true(
        add_house_system_model(HouseSystemModelEntry(
            kDirtyFallbackHouseSystem,
            &eval_dirty_failing_house_system,
            kPartialHouseSystem)),
        "register dirty custom house fallback chain",
        &failures);

    HouseResult custom;
    expect_status(
        calc_houses_from_armc(
            123.456 * TAIYIN_DEG_TO_RAD,
            39.9167 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            kCustomHouseSystem,
            &custom),
        TAIYIN_STATUS_OK,
        "evaluate custom house model",
        &failures);
    for (int i = 0; i < 12; ++i) {
        expect_angle_near(
            custom.cusp_longitude_rad[i],
            normalize_radians(custom.ascendant_rad + (i * 30.0 + 1.0) * TAIYIN_DEG_TO_RAD),
            1.0e-8,
            "custom house model cusp",
            &failures);
    }
    expect_true(
        std::isnan(custom.ascendant_rate_rad_per_day)
            && std::isnan(custom.cusp_longitude_rate_rad_per_day[0]),
        "pure ARMC houses do not invent time derivatives",
        &failures);

    HouseResult custom_fallback;
    HouseResult equal_from_armc;
    expect_status(
        calc_houses_from_armc(
            123.456 * TAIYIN_DEG_TO_RAD,
            39.9167 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            kFallbackHouseSystem,
            &custom_fallback),
        TAIYIN_STATUS_OK,
        "evaluate custom house fallback",
        &failures);
    expect_status(
        calc_houses_from_armc(
            123.456 * TAIYIN_DEG_TO_RAD,
            39.9167 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            TAIYIN_HOUSE_SYSTEM_EQUAL,
            &equal_from_armc),
        TAIYIN_STATUS_OK,
        "evaluate Equal comparison from ARMC",
        &failures);
    expect_true(
        custom_fallback.requested_system_id == kFallbackHouseSystem
            && custom_fallback.resolved_system_id == TAIYIN_HOUSE_SYSTEM_EQUAL
            && (custom_fallback.flags & TAIYIN_HOUSE_RESULT_USED_FALLBACK) != 0u
            && (custom_fallback.flags & TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY) == 0u,
        "custom house fallback identity",
        &failures);
    for (int i = 0; i < 12; ++i) {
        expect_angle_near(
            custom_fallback.cusp_longitude_rad[i],
            equal_from_armc.cusp_longitude_rad[i],
            1.0e-8,
            "custom house fallback cusps",
            &failures);
    }
    HouseResult dirty_fallback;
    expect_status(
        calc_houses_from_armc(
            123.456 * TAIYIN_DEG_TO_RAD,
            39.9167 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            kDirtyFallbackHouseSystem,
            &dirty_fallback),
        TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED,
        "reject mixed custom fallback output",
        &failures);
    expect_true(
        dirty_fallback.requested_system_id == -1
            && std::isnan(dirty_fallback.cusp_longitude_rad[0]),
        "clear rejected mixed custom fallback result",
        &failures);

    for (size_t case_index = 0; case_index < sizeof(kSwissCases) / sizeof(kSwissCases[0]); ++case_index) {
        const SwissHouseCase& oracle = kSwissCases[case_index];
        expect_status(
            native_context_set_observer_location(
                &context,
                native_observer_location_degrees(oracle.longitude_deg, oracle.latitude_deg, 0.0)),
            TAIYIN_STATUS_OK,
            "set house observer",
            &failures);
        HouseResult porphyry;
        expect_status(
            calc_houses_ut(&context, oracle.jd_ut, TAIYIN_HOUSE_SYSTEM_PORPHYRY, &porphyry),
            TAIYIN_STATUS_OK,
            "calculate Porphyry houses",
            &failures);
        expect_angle_close(porphyry.ascendant_rad, oracle.asc_deg, kSwissHouseToleranceArcseconds,
                           "Swiss ASC oracle", &failures);
        expect_angle_close(porphyry.midheaven_rad, oracle.mc_deg, kSwissHouseToleranceArcseconds,
                           "Swiss MC oracle", &failures);
        expect_angle_close(porphyry.vertex_rad, oracle.vertex_deg, kSwissHouseToleranceArcseconds,
                           "Swiss vertex oracle", &failures);
        expect_angle_close(porphyry.east_point_rad, oracle.east_point_deg, kSwissHouseToleranceArcseconds,
                           "Swiss East Point oracle", &failures);
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(porphyry.cusp_longitude_rad[i], oracle.porphyry_deg[i],
                               kSwissHouseToleranceArcseconds,
                               "Swiss Porphyry cusp oracle", &failures);
        }
        expect_true(porphyry.flags == 0, "base house systems do not fallback", &failures);
        expect_true(porphyry.requested_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY
                        && porphyry.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY,
                    "Porphyry system identity", &failures);
        expect_true(
            (porphyry.flags & TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE) == 0u
                && std::isfinite(porphyry.ascendant_rate_rad_per_day)
                && std::isfinite(porphyry.cusp_longitude_rate_rad_per_day[0]),
            "time-based houses include finite speeds",
            &failures);

        HousePositionResult cusp_position;
        expect_status(
            calc_house_position_from_longitude(
                &porphyry, porphyry.cusp_longitude_rad[4], &cusp_position),
            TAIYIN_STATUS_OK,
            "locate exact house cusp",
            &failures);
        expect_true(
            cusp_position.house_number == 5
                && cusp_position.fraction == 0.0
                && cusp_position.continuous_house_position == 5.0,
            "exact cusp belongs to the following house",
            &failures);
        const double first_span = normalize_radians(
            porphyry.cusp_longitude_rad[1] - porphyry.cusp_longitude_rad[0]);
        HousePositionResult midpoint_position;
        expect_status(
            calc_house_position_from_longitude(
                &porphyry,
                porphyry.cusp_longitude_rad[0] + 0.5 * first_span,
                &midpoint_position),
            TAIYIN_STATUS_OK,
            "locate house midpoint",
            &failures);
        expect_true(
            midpoint_position.house_number == 1
                && std::fabs(midpoint_position.fraction - 0.5) < 1.0e-12
                && std::fabs(midpoint_position.continuous_house_position - 1.5) < 1.0e-12,
            "house midpoint has continuous position 1.5",
            &failures);
        HouseResult invalid_partition = porphyry;
        invalid_partition.cusp_longitude_rad[2] =
            invalid_partition.cusp_longitude_rad[1];
        expect_status(
            calc_house_position_from_longitude(
                &invalid_partition,
                invalid_partition.cusp_longitude_rad[0],
                &midpoint_position),
            TAIYIN_ERROR_INVALID_ARGUMENT,
            "reject a degenerate cusp partition",
            &failures);

        HouseResult equal;
        expect_status(
            calc_houses_ut(&context, oracle.jd_ut, TAIYIN_HOUSE_SYSTEM_EQUAL, &equal),
            TAIYIN_STATUS_OK,
            "calculate Equal houses",
            &failures);
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(
                equal.cusp_longitude_rad[i], oracle.asc_deg + i * 30.0,
                kSwissHouseToleranceArcseconds,
                "Equal cusp identity",
                &failures);
        }

        HouseResult whole_sign;
        expect_status(
            calc_houses_ut(&context, oracle.jd_ut, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN, &whole_sign),
            TAIYIN_STATUS_OK,
            "calculate Whole Sign houses",
            &failures);
        const double first_sign = std::floor(oracle.asc_deg / 30.0) * 30.0;
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(
                whole_sign.cusp_longitude_rad[i], first_sign + i * 30.0,
                kSwissHouseToleranceArcseconds,
                "Whole Sign cusp identity",
                &failures);
        }

        HouseResult tt;
        const SplitJulianDate house_jd_ut = split_jd(oracle.jd_ut);
        const double delta_t = dispatch::eval_delta_t_with_ephemeris_correction(
            context.delta_t_model_id, context.ephemeris_family_id,
            house_jd_ut, 0, 0);
        SplitJulianDate house_jd_tt;
        if (!ut1_to_tt_split_jd(house_jd_ut, delta_t, &house_jd_tt)) {
            std::cerr << "FAIL: convert house UT to split TT\n";
            ++failures;
            continue;
        }
        expect_status(
            taiyin::astrology::calc_houses_tt(
                &context, house_jd_tt, TAIYIN_HOUSE_SYSTEM_PORPHYRY, &tt),
            TAIYIN_STATUS_OK,
            "calculate TT houses",
            &failures);
        expect_angle_near(tt.ascendant_rad, porphyry.ascendant_rad, 1.0e-5,
                          "UT and TT ASC agree", &failures);

        HousePositionResult geometric_ut;
        HousePositionResult geometric_tt;
        const double target_longitude = porphyry.ascendant_rad + 0.1;
        expect_status(calc_house_position_geometric_ut(
            &context, house_jd_ut, TAIYIN_HOUSE_SYSTEM_CAMPANUS,
            target_longitude, 0.02, 0, &geometric_ut), TAIYIN_STATUS_OK,
            "geometric placement with UT1 and observer context", &failures);
        expect_status(calc_house_position_geometric_tt(
            &context, house_jd_tt, TAIYIN_HOUSE_SYSTEM_CAMPANUS,
            target_longitude, 0.02, 0, &geometric_tt), TAIYIN_STATUS_OK,
            "geometric placement with TT and observer context", &failures);
        expect_true(std::fabs(geometric_ut.continuous_house_position
                - geometric_tt.continuous_house_position) < 1.0e-9,
            "UT1 and TT geometric placement agree", &failures);
    }

    expect_status(
        native_context_set_observer_location(
            &context, native_observer_location_degrees(116.3833, 39.9167, 0.0)),
        TAIYIN_STATUS_OK,
        "set Swiss house-speed observer",
        &failures);
    HouseResult speed_oracle;
    expect_status(
        calc_houses_ut(
            &context, 2460311.0, TAIYIN_HOUSE_SYSTEM_PLACIDUS, &speed_oracle),
        TAIYIN_STATUS_OK,
        "calculate Placidus house speeds",
        &failures);
    // Centered one-second derivative of pyswisseph 2.10.03 swe_houses_ex().
    // Swiss's separately reported swe_houses_ex2() cusp speeds use additional
    // interpolation and are not exactly the derivative of its own cusps.
    const double swiss_cusp_speeds[12] = {
        283.9638389573338, 313.70404052036065, 350.4212823423586,
        368.34189699115996, 347.81521773966233, 309.98268942876166,
        283.9638389573338, 313.70404052158847, 350.4212823423586,
        368.34189699115996, 347.81521773966233, 309.982689426306,
    };
    for (int i = 0; i < 12; ++i) {
        expect_rate_close(
            speed_oracle.cusp_longitude_rate_rad_per_day[i],
            swiss_cusp_speeds[i],
            0.02,
            "Swiss Placidus cusp-speed oracle",
            &failures);
    }
    expect_rate_close(
        speed_oracle.ascendant_rate_rad_per_day,
        283.9638389573338, 0.02, "Swiss ASC-speed oracle", &failures);
    expect_rate_close(
        speed_oracle.midheaven_rate_rad_per_day,
        368.34189699115996, 0.02, "Swiss MC-speed oracle", &failures);
    expect_rate_close(
        speed_oracle.armc_rate_rad_per_day,
        360.98368459452104, 0.02, "Swiss ARMC-speed oracle", &failures);
    expect_rate_close(
        speed_oracle.vertex_rate_rad_per_day,
        354.18380292639995, 0.02, "Swiss Vertex-speed oracle", &failures);
    expect_rate_close(
        speed_oracle.east_point_rate_rad_per_day,
        351.35752404084997, 0.02, "Swiss East-Point-speed oracle", &failures);

    const double whole_sign_search_start_jd = 2460311.0;
    double whole_sign_lower_jd = whole_sign_search_start_jd;
    HouseResult whole_sign_lower;
    expect_status(
        calc_houses_ut(
            &context,
            whole_sign_lower_jd,
            TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
            &whole_sign_lower),
        TAIYIN_STATUS_OK,
        "start Whole Sign ingress search",
        &failures);
    double whole_sign_upper_jd = NAN;
    for (int sample_index = 1; sample_index <= 288; ++sample_index) {
        const double sample_jd =
            whole_sign_search_start_jd + sample_index * (5.0 / 1440.0);
        HouseResult sample;
        if (calc_houses_ut(
                &context,
                sample_jd,
                TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
                &sample) != TAIYIN_STATUS_OK) {
            continue;
        }
        if (angular_difference(
                sample.cusp_longitude_rad[0],
                whole_sign_lower.cusp_longitude_rad[0]) > 1.0 * TAIYIN_DEG_TO_RAD) {
            whole_sign_upper_jd = sample_jd;
            break;
        }
        whole_sign_lower_jd = sample_jd;
        whole_sign_lower = sample;
    }
    expect_true(
        std::isfinite(whole_sign_upper_jd),
        "find a Whole Sign cusp ingress",
        &failures);
    if (std::isfinite(whole_sign_upper_jd)) {
        for (int iteration = 0; iteration < 48; ++iteration) {
            const double mid_jd = 0.5 * (whole_sign_lower_jd + whole_sign_upper_jd);
            HouseResult mid;
            expect_status(
                calc_houses_ut(
                    &context,
                    mid_jd,
                    TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
                    &mid),
                TAIYIN_STATUS_OK,
                "refine Whole Sign cusp ingress",
                &failures);
            if (angular_difference(
                    mid.cusp_longitude_rad[0],
                    whole_sign_lower.cusp_longitude_rad[0]) < 1.0e-12) {
                whole_sign_lower_jd = mid_jd;
                whole_sign_lower = mid;
            } else {
                whole_sign_upper_jd = mid_jd;
            }
        }
        HouseResult whole_sign_ingress;
        expect_status(
            calc_houses_ut(
                &context,
                0.5 * (whole_sign_lower_jd + whole_sign_upper_jd),
                TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
                &whole_sign_ingress),
            TAIYIN_STATUS_OK,
            "calculate Whole Sign houses at cusp ingress",
            &failures);
        expect_true(
            (whole_sign_ingress.flags & TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE) != 0u
                && std::isnan(whole_sign_ingress.ascendant_rate_rad_per_day)
                && std::isnan(whole_sign_ingress.cusp_longitude_rate_rad_per_day[0]),
            "Whole Sign cusp ingress does not publish a discontinuous speed",
            &failures);
    }

    for (size_t case_index = 0;
         case_index < sizeof(kSwissPlacidusCases) / sizeof(kSwissPlacidusCases[0]);
         ++case_index) {
        const SwissPlacidusCase& oracle = kSwissPlacidusCases[case_index];
        expect_status(
            native_context_set_observer_location(
                &context,
                native_observer_location_degrees(oracle.longitude_deg, oracle.latitude_deg, 0.0)),
            TAIYIN_STATUS_OK,
            "set Placidus observer",
            &failures);
        HouseResult placidus;
        expect_status(
            calc_houses_ut(&context, oracle.jd_ut, TAIYIN_HOUSE_SYSTEM_PLACIDUS, &placidus),
            TAIYIN_STATUS_OK,
            "calculate Placidus houses",
            &failures);
        expect_true(
            placidus.requested_system_id == TAIYIN_HOUSE_SYSTEM_PLACIDUS
                && placidus.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PLACIDUS
                && placidus.flags == 0,
            "Placidus system identity",
            &failures);
        for (int i = 0; i < 12; ++i) {
            expect_angle_close(
                placidus.cusp_longitude_rad[i], oracle.cusp_deg[i], kSwissHouseToleranceArcseconds,
                "Swiss Placidus cusp oracle", &failures);
        }
    }

    expect_status(
        native_context_set_observer_location(
            &context, native_observer_location_degrees(0.0, 70.0, 0.0)),
        TAIYIN_STATUS_OK,
        "set polar Placidus observer",
        &failures);
    HouseResult polar_placidus;
    HouseResult polar_porphyry;
    expect_status(
        calc_houses_ut(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_PLACIDUS, &polar_placidus),
        TAIYIN_STATUS_OK,
        "fallback Placidus houses",
        &failures);
    expect_status(
        calc_houses_ut(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_PORPHYRY, &polar_porphyry),
        TAIYIN_STATUS_OK,
        "calculate fallback Porphyry houses",
        &failures);
    expect_true(
        polar_placidus.requested_system_id == TAIYIN_HOUSE_SYSTEM_PLACIDUS
            && polar_placidus.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY
            && (polar_placidus.flags & TAIYIN_HOUSE_RESULT_USED_FALLBACK) != 0u
            && (polar_placidus.flags & TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY) != 0u,
        "Placidus reports polar Porphyry fallback",
        &failures);
    for (int i = 0; i < 12; ++i) {
        expect_angle_near(
            polar_placidus.cusp_longitude_rad[i], polar_porphyry.cusp_longitude_rad[i], 0.001,
            "Placidus polar fallback matches Porphyry", &failures);
    }

    HouseResult polar_koch;
    expect_status(
        calc_houses_ut(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_KOCH, &polar_koch),
        TAIYIN_STATUS_OK,
        "fallback Koch houses",
        &failures);
    expect_true(
        polar_koch.requested_system_id == TAIYIN_HOUSE_SYSTEM_KOCH
            && polar_koch.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY
            && (polar_koch.flags & TAIYIN_HOUSE_RESULT_USED_FALLBACK) != 0u
            && (polar_koch.flags & TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY) != 0u,
        "Koch reports polar Porphyry fallback",
        &failures);
    for (int i = 0; i < 12; ++i) {
        expect_angle_near(
            polar_koch.cusp_longitude_rad[i], polar_porphyry.cusp_longitude_rad[i], 0.001,
            "Koch polar fallback matches Porphyry", &failures);
    }
    HouseResult chained_fallback;
    expect_status(
        calc_houses_from_armc(
            polar_porphyry.armc_rad,
            70.0 * TAIYIN_DEG_TO_RAD,
            23.436 * TAIYIN_DEG_TO_RAD,
            kChainedFallbackHouseSystem,
            &chained_fallback),
        TAIYIN_STATUS_OK,
        "evaluate chained polar house fallback",
        &failures);
    expect_true(
        chained_fallback.requested_system_id == kChainedFallbackHouseSystem
            && chained_fallback.resolved_system_id == TAIYIN_HOUSE_SYSTEM_PORPHYRY
            && (chained_fallback.flags & TAIYIN_HOUSE_RESULT_USED_FALLBACK) != 0u
            && (chained_fallback.flags & TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY) != 0u,
        "custom fallback continues through Placidus to Porphyry",
        &failures);

    HouseResult invalid;
    NativeCalcContext no_observer;
    expect_status(
        calc_houses_ut(&no_observer, 2460311.0, TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject missing observer location",
        &failures);
    expect_status(
        calc_houses_ut(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_EQUAL, nullptr),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject missing UT house output",
        &failures);
    expect_status(
        calc_houses_tt(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_EQUAL, nullptr),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject missing TT house output",
        &failures);
    expect_status(
        calc_houses_ut(&context, 2460311.0, 99, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject unknown house system",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, 91.0 * TAIYIN_DEG_TO_RAD, 23.436 * TAIYIN_DEG_TO_RAD,
            TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject invalid ARMC observer latitude",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, 90.0 * TAIYIN_DEG_TO_RAD, 23.436 * TAIYIN_DEG_TO_RAD,
            TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject north-pole ARMC observer latitude",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, -90.0 * TAIYIN_DEG_TO_RAD, 23.436 * TAIYIN_DEG_TO_RAD,
            TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject south-pole ARMC observer latitude",
        &failures);
    HouseSystemDispatchData polar_data;
    polar_data.armc_rad = 0.0;
    polar_data.observer_latitude_rad = 0.5 * TAIYIN_PI;
    polar_data.true_obliquity_rad = 23.436 * TAIYIN_DEG_TO_RAD;
    polar_data.ascendant_rad = 0.5 * TAIYIN_PI;
    polar_data.midheaven_rad = 0.0;
    double polar_cusps[12] = {};
    expect_true(
        !eval_house_system_model(
            TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS, &polar_data, polar_cusps)
            && !eval_house_system_model(
                TAIYIN_HOUSE_SYSTEM_ALCABITIUS, &polar_data, polar_cusps)
            && !eval_house_system_model(
                TAIYIN_HOUSE_SYSTEM_POLICH_PAGE, &polar_data, polar_cusps),
        "reject undefined polar house geometries",
        &failures);
    polar_data.observer_latitude_rad = 80.0 * TAIYIN_DEG_TO_RAD;
    expect_true(
        !eval_house_system_model(
            TAIYIN_HOUSE_SYSTEM_ALCABITIUS, &polar_data, polar_cusps),
        "reject undefined Alcabitius circumpolar arc",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, 0.0, 0.0, TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject invalid ARMC obliquity",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, 0.0, 23.436 * TAIYIN_DEG_TO_RAD, 99, &invalid),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject unknown ARMC house system",
        &failures);
    expect_status(
        calc_houses_from_armc(
            0.0, 0.0, 23.436 * TAIYIN_DEG_TO_RAD,
            TAIYIN_HOUSE_SYSTEM_EQUAL, nullptr),
        TAIYIN_ERROR_INVALID_ARGUMENT,
        "reject missing ARMC house output",
        &failures);
    context.model_context.obliquity_model_id = 1;
    expect_status(
        calc_houses_ut(&context, 2460311.0, TAIYIN_HOUSE_SYSTEM_EQUAL, &invalid),
        TAIYIN_ERROR_UNSUPPORTED,
        "reject unsupported obliquity model",
        &failures);

    if (failures != 0) {
        std::cerr << failures << " house astrology test(s) failed\n";
        return 1;
    }
    std::cout << "house astrology tests passed\n";
    return 0;
}

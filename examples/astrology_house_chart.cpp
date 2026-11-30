#include "taiyin/angle.h"
#include "taiyin/astrology/houses.h"
#include "taiyin/astrology/sidereal.h"
#include "taiyin/body_id.h"
#include "taiyin/runtime/native_position.h"
#include "taiyin/runtime/runtime.h"
#include "taiyin/time.h"

#include <cstdlib>
#include <iomanip>
#include <iostream>

int main(int argc, char** argv) {
    using namespace taiyin;
    using namespace taiyin::astrology;
    using namespace taiyin::runtime;

    const char* env = std::getenv("TAIYIN_DATA_ROOT");
    EphemerisRuntimeConfig config;
    config.data_root = argc > 1 ? argv[1] : (env && *env ? env : "data");
    config.load_builtin_eop = true;
    if (!initialize_global_ephemeris_runtime(config)) {
        std::cerr << "Could not initialize the ephemeris runtime.\n";
        return 1;
    }

    const CalendarDateTime utc = {2024, 1, 1, 12, 0, 0.0};
    const TimeScaleOptions time_options = default_time_scale_options();
    PreciseTimeScales time;
    if (!make_time_scales_from_utc(
            utc, global_earth_orientation_table(), &time_options, &time, nullptr)) {
        std::cerr << "UTC conversion requires leap-second and Earth-orientation data.\n";
        return 1;
    }
    NativeCalcContext context;
    if (native_context_set_observer_location(
            &context, native_observer_location_degrees(116.4074, 39.9042, 0.0))
        != TAIYIN_STATUS_OK) {
        std::cerr << "Invalid observer location.\n";
        return 1;
    }

    const auto ok = [](Status status, const char* operation) {
        if (status == TAIYIN_STATUS_OK) return true;
        std::cerr << operation << ": " << status_name(status) << "\n";
        return false;
    };
    const int placidus = TAIYIN_HOUSE_SYSTEM_PLACIDUS;
    const int whole_sign = TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN;
    const int lahiri = TAIYIN_SIDEREAL_AYANAMSHA_LAHIRI;
    HouseResult tropical;
    HouseResult sidereal;
    double moon[6];
    SiderealPosition sidereal_moon;
    HousePositionResult cusp_arc;
    HousePositionResult geometric;
    HousePositionResult sidereal_placement;
    if (!ok(calc_houses_ut(&context, time.jd_ut1, placidus, &tropical), "Placidus cusps")
        || !ok(calc_position_ut(&context, TAIYIN_BODY_MOON, time.jd_ut1,
                   TAIYIN_NATIVE_POSITION_RADIANS, moon, nullptr), "Tropical Moon")
        || !ok(calc_house_position_from_longitude(&tropical, moon[0], &cusp_arc),
               "Placidus placement by longitude")
        || !ok(calc_house_position_geometric_ut(
                   &context, time.jd_ut1, placidus, moon[0], moon[1], 0, &geometric),
               "Placidus placement by geometry")
        || !ok(calc_sidereal_houses_ut(
                   &context, time.jd_ut1, whole_sign, lahiri, 0, &sidereal),
               "Lahiri whole-sign cusps")
        || !ok(calc_sidereal_position_ut(&context, lahiri, TAIYIN_BODY_MOON,
                   time.jd_ut1, TAIYIN_NATIVE_POSITION_RADIANS, &sidereal_moon, nullptr),
               "Lahiri Moon")
        || !ok(calc_house_position_from_longitude(&sidereal,
                   sidereal_moon.sidereal_longitude_rad, &sidereal_placement),
               "Lahiri whole-sign placement")) {
        return 1;
    }

    std::cout << std::fixed << std::setprecision(4)
              << "2024-01-01 12:00 UTC, Beijing (116.4074 E, 39.9042 N)\n"
              << "Tropical Placidus: ASC " << rad_to_deg(tropical.ascendant_rad)
              << " deg, MC " << rad_to_deg(tropical.midheaven_rad) << " deg\n"
              << "  Moon: longitude " << rad_to_deg(moon[0]) << " deg, latitude "
              << rad_to_deg(moon[1]) << " deg\n"
              << "  Moon house: " << cusp_arc.continuous_house_position << " by longitude, "
              << geometric.continuous_house_position << " by geometry\n"
              << "Lahiri Whole Sign: ASC " << rad_to_deg(sidereal.ascendant_rad)
              << " deg; first cusp " << rad_to_deg(sidereal.cusp_longitude_rad[0]) << " deg\n"
              << "  Moon: longitude " << rad_to_deg(sidereal_moon.sidereal_longitude_rad)
              << " deg, house " << sidereal_placement.house_number << "\n";
    return 0;
}

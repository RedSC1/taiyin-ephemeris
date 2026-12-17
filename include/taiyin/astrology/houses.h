#ifndef TAIYIN_ASTROLOGY_HOUSES_H
#define TAIYIN_ASTROLOGY_HOUSES_H

#include "taiyin/runtime/native_context.h"
#include "taiyin/status.h"
#include "taiyin/time.h"

#include <stdint.h>

namespace taiyin {
namespace astrology {

// House systems shared by the tropical and traditional sidereal APIs.
// Time-based entry points use the observer location in NativeCalcContext.
enum HouseSystemId {
    TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN = 0,
    TAIYIN_HOUSE_SYSTEM_EQUAL = 1,
    TAIYIN_HOUSE_SYSTEM_PORPHYRY = 2,
    TAIYIN_HOUSE_SYSTEM_PLACIDUS = 3,
    TAIYIN_HOUSE_SYSTEM_KOCH = 4,
    TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS = 5,
    TAIYIN_HOUSE_SYSTEM_CAMPANUS = 6,
    TAIYIN_HOUSE_SYSTEM_ALCABITIUS = 7,
    TAIYIN_HOUSE_SYSTEM_POLICH_PAGE = 8,
    TAIYIN_HOUSE_SYSTEM_MORINUS = 9,
    TAIYIN_HOUSE_SYSTEM_EQUAL_MC = 10,
    TAIYIN_HOUSE_SYSTEM_VEHLOW = 11,
    TAIYIN_HOUSE_SYSTEM_SRIPATI = 12,
    TAIYIN_HOUSE_SYSTEM_MERIDIAN = 13,
};

constexpr int TAIYIN_HOUSE_SYSTEM_CUSTOM_START = 10000;

// Set whenever the requested model resolves through any fallback.
constexpr uint32_t TAIYIN_HOUSE_RESULT_USED_FALLBACK = 1u << 0;
// Set in addition to USED_FALLBACK when the final resolved model is Porphyry.
constexpr uint32_t TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY = 1u << 1;
// A valid position result was produced, but a stable centered speed sample
// was unavailable (for example at a model fallback boundary).
constexpr uint32_t TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE = 1u << 2;

// Allow Koch placement to use limiting arcs at a missing/grazing horizon
// crossing. Only a successful approximate placement reports kResultFlagKochApprox.
constexpr uint32_t TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX = 1u << 0;

struct HouseSystemDispatchData {
    double armc_rad;
    double observer_latitude_rad;
    double true_obliquity_rad;
    double ascendant_rad;
    double midheaven_rad;
    // Filled by eval_house_system_model from the registered model entry.
    const void* model_data;

    HouseSystemDispatchData() noexcept;
};

// Evaluators may be called concurrently. Callback code and all state reachable
// through model_data must remain loaded, valid, and safe for concurrent access
// until the model is removed. Registration and removal are setup-time changes
// and must not overlap evaluation.
typedef bool (*HouseSystemFn)(
    const HouseSystemDispatchData* data,
    double out_cusp_longitude_rad[12]
);

struct HouseSystemModelEntry {
    int model_id;
    HouseSystemFn eval;
    // Negative means that an evaluation failure is returned to the caller.
    int fallback_model_id;
    // The registry does not own this pointer. It must remain valid until this
    // model is removed and may be read concurrently.
    const void* model_data;

    HouseSystemModelEntry() noexcept;
    HouseSystemModelEntry(
        int model_id_value,
        HouseSystemFn eval_value,
        int fallback_model_id_value = -1,
        const void* model_data_value = nullptr
    ) noexcept;
};

struct HouseResult {
    int requested_system_id;
    int resolved_system_id;
    uint32_t flags;
    double armc_rad;
    double ascendant_rad;
    double midheaven_rad;
    double vertex_rad;
    double east_point_rad;
    // Time derivatives are radians per UT/TT day. They are populated by the
    // time-based entry points and remain NAN for calc_houses_from_armc().
    double armc_rate_rad_per_day;
    double ascendant_rate_rad_per_day;
    double midheaven_rate_rad_per_day;
    double vertex_rate_rad_per_day;
    double east_point_rate_rad_per_day;
    // Zero-based: cusp_longitude_rad[0] is the first-house cusp.
    double cusp_longitude_rad[12];
    double cusp_longitude_rate_rad_per_day[12];

    HouseResult() noexcept;
};

struct HousePositionResult {
    // One-based house number in [1, 12].
    int house_number;
    // Fraction from this cusp to the next, in [0, 1). The calculation
    // function determines the measure (longitude arc or house geometry).
    double fraction;
    // house_number + fraction, in [1, 13).
    double continuous_house_position;

    HousePositionResult() noexcept;
};

// Custom model IDs must be at least TAIYIN_HOUSE_SYSTEM_CUSTOM_START. Built-in
// IDs and duplicate custom IDs cannot be replaced.
bool add_house_system_model(const HouseSystemModelEntry& entry) noexcept;
// Removes one custom model. Built-in IDs cannot be removed. Registration and
// removal are setup-time changes and must not overlap evaluation.
bool remove_house_system_model(int model_id) noexcept;
// Outcome of an ownership-aware custom-house removal attempt.
enum class HouseSystemModelRemovalResult {
    removed,
    not_found_or_mismatch,
    still_referenced,
};

// Removes a custom model only when its callback identity still matches. A
// model that is still selected as another registered model's fallback is kept
// registered, so a successful registration cannot later acquire a dangling
// fallback target.
HouseSystemModelRemovalResult remove_house_system_model_if_matches(
    int model_id,
    HouseSystemFn expected_eval,
    const void* expected_model_data
) noexcept;
bool find_house_system_model(int model_id, HouseSystemModelEntry* out) noexcept;
bool has_house_system_model(int model_id) noexcept;
bool eval_house_system_model(
    int model_id,
    const HouseSystemDispatchData* data,
    double out_cusp_longitude_rad[12]
) noexcept;

// Pure house geometry for callers that already have local ARMC and true
// obliquity. Angles are radians; observer latitude is geodetic.
Status calc_houses_from_armc(
    double armc_rad,
    double observer_latitude_rad,
    double true_obliquity_rad,
    int house_system_id,
    HouseResult* out
) noexcept;

// jd_ut is UT1. The supplied context must carry a valid observer location.
Status calc_houses_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    HouseResult* out
) noexcept;

// jd_tt is TT. UT1 is obtained from the context's selected Delta-T model.
Status calc_houses_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    HouseResult* out
) noexcept;

// Traditional sidereal zodiac on the ecliptic of date. The returned zodiac
// angles and cusps are sidereal, but ARMC is still local sidereal time expressed
// as an equatorial angle. Whole Sign starts at the sign of the sidereal ASC.
// sidereal_flags is zero or one of the ayanamsha precession-policy flags from
// sidereal.h. The true-of-date house geometry and the ayanamsha must use the
// same precession model. Fixed reference planes are not supported here.
Status calc_sidereal_houses_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    HouseResult* out
) noexcept;

Status calc_sidereal_houses_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    HouseResult* out
) noexcept;

// No fallback to another house system. Takes explicit reference-plane flags from
// sidereal.h. ECL_T0 and SSY_PLANE require a finite reference epoch; pass the
// invalid split-date sentinel (0, NAN) for the other modes. Fixed planes report
// the auxiliary ARMC of the house calculation, not the unshifted local GAST.
Status calc_sidereal_houses_ut_ex(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd,
    HouseResult* out
) noexcept;

Status calc_sidereal_houses_tt_ex(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    int ayanamsha_id,
    uint64_t sidereal_flags,
    SplitJulianDate reference_epoch_jd,
    HouseResult* out
) noexcept;

// Locates an ecliptic longitude in an already computed cusp partition.
// The longitude and the cusps must be in the same zodiac. This is a
// longitude-only helper, separate from latitude-sensitive placement.
Status calc_house_position_from_longitude(
    const HouseResult* houses,
    double ecliptic_longitude_rad,
    HousePositionResult* out
) noexcept;

// Geometric placement on the true tropical ecliptic of date. Supported
// systems: Placidus, Koch, Regiomontanus, Campanus, Alcabitius, Polich/Page
// and Meridian, plus Morinus (which uses longitude only). Pass options=0 for
// strict geometry. An undefined semi-arc, Koch sector, or projection
// returns EVAL_FAILED unless a Koch approximation was allowed and succeeds.
// All input angles are in radians; observer latitude is geodetic.
Status calc_house_position_from_ecliptic(
    double armc_rad,
    double observer_latitude_rad,
    double true_obliquity_rad,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags = nullptr
) noexcept;

// Same geometry, using the observer location and Earth orientation models
// of the supplied context. The caller supplies same-epoch ecliptic coordinates.
Status calc_house_position_geometric_ut(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_ut,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags = nullptr
) noexcept;

Status calc_house_position_geometric_tt(
    const runtime::NativeCalcContext* context,
    SplitJulianDate jd_tt,
    int house_system_id,
    double ecliptic_longitude_rad,
    double ecliptic_latitude_rad,
    uint32_t options,
    HousePositionResult* out,
    uint32_t* out_result_flags = nullptr
) noexcept;

}  // namespace astrology
}  // namespace taiyin

#endif  // TAIYIN_ASTROLOGY_HOUSES_H

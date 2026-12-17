#ifndef TAIYIN_RUNTIME_LOCAL_SOLAR_PEAK_TRIAL_H
#define TAIYIN_RUNTIME_LOCAL_SOLAR_PEAK_TRIAL_H

#include "taiyin/runtime/eclipse_search.h"
#include <array>

namespace taiyin {
namespace runtime {

enum class LocalSolarTrackMode { Exact, Peak, PeakAndContacts };

// Full apparent station rays for one accepted candidate, not reusable at
// another station. The local solve can share this fit between peak and contacts.
struct LocalSolarPeakTrack {
    static constexpr std::size_t nodes = 9;
    static constexpr double half_days = 3.0 / 24.0;
    SplitJulianDate center;
    std::array<std::array<double, nodes>, 6> coefficients;
    bool ready = false;

    bool at_fraction(double x, double moon[3], double sun[3]) const noexcept;
    bool at(SplitJulianDate tt, double moon[3], double sun[3]) const noexcept {
        return at_fraction((tt - center) / half_days, moon, sun);
    }
};

bool try_local_solar_station_track_contacts(
    const NativeCalcContext*, double longitude_deg, double latitude_deg, double height_m,
    uint64_t flags, const LocalSolarPeakTrack&, LocalSolarEclipseResult*
) noexcept;

// Private experiment. Contact guesses are still refined on the true
// ephemeris; horizon projection uses its ordinary path in every mode.
Status search_next_local_solar_eclipse_peak_trial_tt(
    const NativeCalcContext*, SplitJulianDate, uint32_t, uint64_t, LocalEclipseVisibility,
    LocalSolarEclipseSearchResult*, EphemerisEvalDiagnostic*, LocalSolarTrackMode
) noexcept;

// Internal parity/benchmark entry point. The public fixed-event API chooses
// the station track automatically when it can be used.
Status solve_local_solar_eclipse_at_tt_using_track(
    const NativeCalcContext*, SplitJulianDate, uint64_t, LocalSolarEclipseResult*,
    EphemerisEvalDiagnostic*, LocalSolarTrackMode
) noexcept;

}  // namespace runtime
}  // namespace taiyin

#endif

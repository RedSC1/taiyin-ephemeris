# Changelog

## 1.6.0

- After the last forecast point in December 2027, ΔT now transitions over
  200 years to a quadratic trend with periodic terms. Future TT–UT1 conversions
  and event times can change. Historical data and tidal corrections are unchanged.
- Fixed-offset Chinese calendars switch once to UT1 at the first local
  midnight on or after a fixed UTC cutoff. Set `utc_boundary_end_jd` to
  a UTC Julian date or positive infinity to keep UTC.
  Custom ΔT no longer determines the cutoff.
- Preserve fractional-day precision in the semi-analytic Earth and Moon
  longitudes so the March 9900 new moon converges at the original tolerance.
- Handle exact local midnights and pre-1972 UT1 dates at clock transitions.
  Validate lunar dates against the actual transition month length, including
  shortened or extended months under custom ΔT.
- C ABI 11 retains the original options layout and constructor. Use
  `taiyin_chinese_calendar_context_create_with_utc_boundary_end_jd` for an explicit
  cutoff. Rebuild native C++ callers using the extended calendar options.

## 1.5.0

- Add C++ `UtcDateTime` labels with nanosecond resolution, including
  `23:59:60`. Convert to and from TAI and TT with the built-in or a
  caller-supplied leap-second table. `SplitJulianDate` is unchanged.
- Compare [Chinese calendar](docs/chinese_calendar.md) events and local
  midnight in TT to keep leap seconds on the correct civil date.
  When predicted |UT1 − UTC| exceeds one hour at midnight, fixed-offset
  calendar dates use UT1 plus the same offset. This does not change
  general time conversions or historical calendar records.
- Keep C ABI 11 and bundled ephemeris data unchanged.

## 1.4.1

- Correct polar solar eclipse map boundaries and visible core widths,
  including grazing and low-altitude events.
- Use the Skyfield-based future ΔT prediction while preserving the existing
  historical model and tidal-acceleration correction.
- Distinguish UTC civil calendar days from UT1-based astronomical days,
  including the first supported UTC epoch and date-boundary cases.
- Keep C ABI 11 and the bundled ephemeris data unchanged.

## 1.4.0

- [Earth orientation](docs/earth_orientation.md): align the standard sidereal
  time pairings with SOFA/ERFA, add IAU 2000 precession and IAU 1980 nutation,
  and keep independent model selection. Correct `finals2000A` celestial-pole
  offset parsing and add explicit lunar tidal-acceleration presets for
  historical ΔT.
- [Eclipses](docs/eclipse_search.md) and [occultations](docs/occultation_search.md):
  correct light-time and observer geometry, short hybrid classification,
  contacts at sunrise or sunset, and grazing map boundaries. Add explicit
  visibility controls and improve rise/set bracketing. Eligible native eclipse
  calls use nine-point position fits; diagnostics, source tracking, and lunar
  limb corrections keep the ordinary evaluation path.
- [Ephemeris readers and data](docs/ephemeris_data_packages.md): fix exact OPM2
  shard switches and SPK record/cache boundaries, including Type 20 and 21.
  Cached SPK evaluation reads coefficients in place, uses direct links when
  available, and skips unrequested derivatives. Update the bundled DE442 OPM2
  data, including the degree-32 Moon. Full-range DE441 OPM2 v2 remains a
  separate download.
- Reduce native position overhead by sharing same-epoch batch state,
  evaluating only position during intermediate light-time iterations,
  preparing OPM2 segment rotation parameters during decoding, and avoiding
  unnecessary route and descriptor copies. Numerical and source-selection
  behavior is unchanged in the regression tests; see the
  [native benchmarks](benchmark/native_comparison/README.md).
- Make OPM2 affine segment boundaries use the generator's two binary64
  operations even on FMA-capable builds, and preserve the input clocks
  unchanged at an exact zero-duration BaZi qi-yun. Keep long-range reference
  arithmetic consistent across compilers, restrict ELF BaZi exports to the C
  ABI, and make native test fixtures portable to Windows.
- Retain the 600-year DE441 OPM2 product as a regression fixture under
  `tests/data/de441-600y`. The default major-body data directory now
  contains only DE442 OPM2; the fixture's bytes and numerical baselines
  are unchanged, and the packaged OPC indexes no longer include it.
- [Sidereal astrology](docs/astrology_sidereal.md): add explicit reference-plane
  projections and geometric placement options. Correct the far-range DE441
  lunar apogee fit near its coverage boundary.
- Add an explicitly loaded [Hamburg/Neely TKC1 catalog](extras/hamburg-neely/README.md)
  with eight fictional orbits. This optional catalog is not loaded by default.
- Expose existing heliacal extinction, twilight, moonlight and visual-threshold
  component IDs as C enum constants for decoding result fields. Profile selection
  and result layouts are unchanged.
- Preserve full-width custom lunar-shadow and lunar-radius model IDs in native
  contexts and C ABI selection. Reject duplicate, invalid or unregistered
  models rather than silently selecting a different model. Recompile native
  C++ clients using `NativeCalcContext`; the opaque C handle and ABI 11 are unchanged.
- Keep C ABI 11 and existing public result layouts. Python and Dart releases
  select their native engine version independently.

## 1.3.0

- License Taiyin's original code and documentation under Apache-2.0 unless
  otherwise noted. Third-party terms are unchanged. The ELP/MPP02-derived
  lunar fallback tables are kept separate with their upstream attribution;
  [redistribution terms are pending confirmation](docs/ephemeris_provenance.md#elpmpp02--pending-confirmation).
- Rebuild ten bundled DE442 OPM2 vectors without changing the Moon file,
  source ID, or coverage. The new bundle is 3.59 MB. The largest sampled
  direction errors against the original DE442 are 0.258 mas heliocentric
  geometric, 0.368 mas geocentric geometric, and 0.364 mas geocentric apparent.
  See [per-body direction and velocity errors](docs/ephemeris_data_packages.md#bundled-de442-validation).
- Ship [offline tools](tools/opm2/README.md) to reproduce and validate the
  DE442 bundle. OPM2 evaluation now handles more than 128 residual coefficients
  per axis without changing the file format.
- Document [house cusp and geometric placement support](docs/astrology_houses.md)
  separately. The supported systems and C ABI 11 are unchanged.

## 1.2.0

- Add traditional sidereal house cusps, latitude-aware house placement, and
  four house systems: Equal MC, Vehlow, Sripati, and Meridian.
- Keep Koch placement strict by default. An opt-in limiting-arc approximation
  reports `KOCH_APPROX` on the successful call that used it.
- Add geometric placement for Alcabitius and Polich/Page, equatorial-grid
  placement for Morinus, and callback-free registration of TT-epoch and
  mean-offset ayanamsha definitions.
- Add a runnable UTC-to-house-chart example. Existing published house symbols
  and result structure layouts are unchanged.
- Add the optional True Revati, True Pushya, and True Mula ayanamsha presets.
  The default ayanamsha and C ABI 11 are unchanged.

## 1.1.0

- Add native C++/C ABI BaZi reverse lookup, returning maximal matching
  half-open UT1 intervals with the existing chart clocks and rat-hour rules.
- Share the chart-clock implementation with Ziwei while preserving its
  existing symbols. Refine apparent-solar inverse boundaries from either side.
- Align forward historical pillar-month selection and reverse intervals at
  assigned civil midnights, including assignments several days from the root.
- Add the opt-in experimental Wasm bridge and reproducible native/browser
  comparison tools. Existing native interfaces and data formats are retained.
- Validate Web integer/string transport and callback ownership across setup,
  reset and re-registration; include a checked astronomy bridge generator.
- Retain C ABI 11 and optional-module ABI 1. Optional-module shared-library
  file versions now follow the project release version; SONAMEs remain stable.

## 1.0.0

- First stable release, retaining C ABI 11 and the numerical implementation
  validated in 1.0.0-rc.3.
- Document the 1.x C ABI compatibility policy, modular core/BaZi/Ziwei
  deployment, and matching Python/Dart packages.
- Align English and Chinese release, ABI, and semi-analytical coverage notes.

The stable release keeps the documented observer, satellite, time-zone, and
stellar-model limits. See [current limits](docs/current_limitations.md) and
[data packages](docs/ephemeris_data_packages.md).

# Changelog

## Unreleased

- License Taiyin's original code and documentation under Apache-2.0 unless
  otherwise noted. Third-party licenses and data terms are unchanged.
- Rebuild the bundled DE442 OPM2 major-body data while keeping the Moon file,
  source ID, and coverage unchanged. The new bundle is 3.59 MB. Against the
  original DE442 kernel, the largest sampled geocentric direction errors
  were 0.368 mas (geometric) and 0.364 mas (apparent). See the
  [validation results](docs/ephemeris_data_packages.md#bundled-de442-validation).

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

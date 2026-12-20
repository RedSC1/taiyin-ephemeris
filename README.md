# Taiyin Ephemeris（太阴星历）

[中文版 README](README_CN.md) · [Documentation](docs/index.md) · [Changelog](CHANGELOG.md) · [Roadmap](ROADMAP.md)

**A high-precision astronomical ephemeris and calendar library, built in
C++11 with a stable C99 API.** Taiyin Ephemeris brings numerical and semi-analytical
ephemerides, astronomical event prediction, Western astrology and Chinese
lunisolar calendars into one calculation engine.

Language bindings: [Python](https://github.com/RedSC1/py-ephemeris) ·
[Dart](https://github.com/RedSC1/dart-ephemeris) ·
[JavaScript / WebAssembly](https://github.com/RedSC1/js-ephemeris).
Original code: [Apache-2.0](LICENSE).

## Highlights

- **Precision and portability.** The included DE442 OPM2 major-body data
  covers approximately 1550–2650 in just 4.09 MB. The largest sampled
  geocentric apparent direction reconstruction error is 0.364 mas against
  the original DE442 kernel.
- **Flexible ephemerides.** Use the bundled numerical data, the optional
  [full-range DE441 archive](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v2)
  covering about 30,370 years, raw JPL BSP/SPK kernels, or the built-in
  semi-analytical models without external ephemeris files.
- **Astronomical events.** Global and local solar/lunar eclipses, lunar
  occultations, solar-eclipse ground paths, optional lunar-limb terrain
  corrections, rise/set, twilight and heliacal visibility.
- **Astrology and calendars.** 14 house systems, nine built-in ayanamshas,
  historical Chinese calendar rules, Ganzhi and optional BaZi and Ziwei
  calculation modules.
- **Configurable models and catalogs.** Select precession, nutation,
  historical ΔT, refraction and ephemeris routes; register custom models
  and load local stellar or small-body data.

## Quick Start

The C interface evaluates a position using a configured calculation context.
For example, obtain the Moon's Cartesian position at a TT Julian date:

```c
#include <taiyin/c/taiyin.h>
#include <stdio.h>

int main(void) {
    taiyin_runtime_config config;
    taiyin_runtime_config_init(&config);
    config.data_root = "data";
    if (taiyin_runtime_initialize(&config) < 0) return 1;

    taiyin_context* ctx = NULL;
    if (taiyin_context_create(&ctx) < 0) return 1;
    taiyin_split_julian_date tt = {2460409, 0.0};
    double moon[6];
    taiyin_call_result result = taiyin_calc_position_tt(
        ctx, TAIYIN_BODY_MOON, &tt, TAIYIN_POSITION_XYZ, moon, NULL);
    if (result >= 0) printf("Moon XYZ: %.9f %.9f %.9f AU\n", moon[0], moon[1], moon[2]);
    taiyin_context_destroy(ctx);
    return result < 0 ? 1 : 0;
}
```

See the [C99 build and install guide](docs/c_api.md#build-and-install)
for linking this example into an application.

**Where was the Moon over Beijing at 12:00 UTC on January 1, 2024?**
From the repository root, build and run the
[observer example](examples/observed_utc_eop_bare_chart.cpp):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target example_observed_utc_eop_bare_chart
./build/example_observed_utc_eop_bare_chart data
```

On Windows, run the corresponding `.exe`; multi-config generators such as
Visual Studio put it under `build/Release/`.

The example prints the Sun, Moon, and planets. Here is the Moon's row:

```text
Body           RA(deg)    Dec(deg)     Az(deg)    Alt(deg)   RefrAlt(deg)    Dist(AU)
Moon         165.09890     9.39892    56.44370   -21.20311      -21.20311    0.002722
```

The Moon was about **21.2° below the horizon**. The example uses the repository's
`data/` directory and built-in leap-second and Earth-orientation data.

To call the library from your own application, start with the
[C99 build and install guide](docs/c_api.md#build-and-install) and its
[minimal C example](docs/c_api.md#minimal-example).

## What You Can Build

- **Observing tools:** apparent and topocentric positions, fixed stars,
  local solar time, rise/set, twilight, transits, and lunar phases.
  [Visibility API](docs/solar_visibility.md) · [Event searches](docs/event_search.md)
- **Eclipse and occultation tools:** global and local eclipse circumstances,
  solar-eclipse paths and map polygons, and lunar occultation searches.
  [Eclipses](docs/eclipse_search.md) · [Occultations](docs/occultation_search.md)
- **Chinese calendars:** lunisolar date conversion, solar terms, and the
  sexagenary cycle (Ganzhi), including supported historical calendar rules.
  [Calendar guide](docs/chinese_calendar.md)
- **Astrology charts:** 14 systems for tropical and traditional sidereal
  [house cusps](docs/astrology_houses.md#house-cusp-systems), with
  [geometric placement](docs/astrology_houses.md#geometric-house-placement)
  for eight. Also includes [ayanamsha](docs/astrology_sidereal.md), lunar
  nodes, and apsides.
- **Chinese astrology extensions:** optional BaZi and Ziwei modules with
  chart clocks, chart calculation, progression and reverse-search APIs.
  [BaZi](docs/bazi.md) · [Ziwei](ziwei_astrology/docs/api.md)
- **Fixed-star tools:** TSC1 and TSF1 stellar catalogs, apparent and observed
  positions, and visibility calculations. The supplied catalogs include
  a 2,057-record lite table and an optional 118,059-record Hipparcos/Gaia
  table. [Catalogs and limits](docs/tsc1_v1_known_limitations.md)

The [examples directory](examples/README.md) has runnable programs for eclipse
search, Han-era lunisolar dates, and more. For a chart, build and run
`example_astrology_house_chart` the same way as the observer example.
It compares tropical Placidus and Lahiri sidereal Whole Sign and shows why
geometric placement can differ from longitude-only placement.

## Comparison with Swiss Ephemeris

Swiss Ephemeris is an established reference for astrological calculations,
with more built-in astrological conventions and a much larger ready-made
asteroid collection. Taiyin Ephemeris is an independent engine with a different API;
it does not aim to reproduce every Swiss body identifier, flag or numerical
convention.

| Capability | Taiyin Ephemeris 1.4.1 | Swiss Ephemeris 2.x | Swiss Ephemeris 3.x |
| --- | --- | --- | --- |
| Numerical data | OPM2 (DE441/DE442), raw JPL BSP/SPK | SE1 (updated to DE441), JPL planetary binaries | SE3 (DE441), JPL planetary binaries |
| Without external ephemeris files | Built-in semi-analytical models | Moshier semi-analytical models | Built-in DE441 data, 1200–2400 |
| Houses | 14 cusp systems, 8 geometric placement systems; custom registration | Broader built-in selection, including Gauquelin sectors | Broader built-in selection, including Gauquelin sectors |
| Sidereal zodiac | 9 built-in ayanamshas, custom definitions and reference-plane projections | More named presets and custom definitions | More named presets and custom definitions |
| Lunar points and fictional orbits | Mean/true nodes, mean/osculating apogee; optional eight Hamburg/Neely orbits | More lunar-point variants and fictional orbits | More lunar-point variants and fictional orbits |
| Small bodies | Selected supplied files; load additional SPK or OPM2 data | Extensive downloadable asteroid catalog | Extensive downloadable asteroid catalog |
| Fixed stars | Local TSC1/TSF1 catalogs, including Hipparcos/Gaia data | Named fixed-star catalog and user star entries | Named fixed-star catalog and user star entries |
| Eclipse and lunar occultation search | Global/local, solar-eclipse map products, optional TLL1 lunar-limb modeling | Established global/local and geographic circumstances APIs | Established global/local and geographic circumstances APIs |
| Chinese lunisolar calendar, BaZi, Ziwei | Calendar and Ganzhi in the base library; optional chart modules | Not part of the documented library API | Not part of the documented library API |
| License | Apache-2.0 for original code; separate third-party data terms | AGPL or professional license | AGPL or professional license |

Swiss Ephemeris is a particularly good fit for applications that require its
existing API, broad catalog of astrological traditions or ready-to-use
asteroid data. Taiyin Ephemeris is a useful alternative for applications combining
astronomical calculations, direct SPK access, configurable models, geographic
event visualization and Chinese calendars. The [known limitations](docs/current_limitations.md)
describe incomplete functionality and compatibility differences in more detail.

References: [Swiss Ephemeris 2 repository](https://github.com/aloistr/swisseph),
[Swiss 2 programmer's manual](https://www.astro.com/swisseph/swephprg.htm),
[Swiss Ephemeris 3 repository](https://github.com/aloistr/swisseph3) and
[Swiss 3 technical documentation](https://github.com/aloistr/swisseph3/blob/main/doc/swisseph3.htm).

## Ephemeris Data and Accuracy

| Taiyin Ephemeris source | Approximate coverage | Availability |
| --- | --- | --- |
| DE442 OPM2 | 1550–2650 | Included; 4.09 MB major-body data |
| DE441 OPM2 (600-year) | 1800–2400 | [Test fixture](tests/data/de441-600y); not in the default data directory |
| DE441 OPM2 (full v2) | 30,370 years | [Separate download](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v2); 106.00 MiB ZIP |
| JPL BSP/SPK | Depends on the kernel | User-supplied |
| Built-in semi-analytical models | −6000 to +10000 | No external ephemeris files; lower accuracy, with narrower satellite coverage |

The default major-body data directory contains only DE442 OPM2. The
600-year DE441 fixture is retained outside the default data tree for
regression tests and explicit DE441 reproduction. An application that
requires DE441 can load a separately downloaded full-range archive or
original BSP/SPK instead. Explicit routes allow reproducible source selection.

### Numerical compression

| Product | Coverage | Unpacked ephemeris data | Reported reconstruction accuracy |
| --- | --- | ---: | --- |
| Taiyin Ephemeris DE442 OPM2 | 1550–2650 | 4.09 MB | 0.364 mas sampled maximum, geocentric apparent direction |
| Taiyin Ephemeris DE441 OPM2 v2 | Full DE441 coverage | 109.55 MiB | 0.376 mas sampled maximum, geocentric apparent direction |
| Swiss Ephemeris 2 SE1 | About 30,000 years (DE441) | 117.7 MB for planets and Moon; 124.6 MB including main asteroids | 1.71 mas largest reported geocentric apparent direction error |
| Swiss Ephemeris 3 SE3 | About 30,000 years (DE441) | About 124 MB | 1.71 mas largest reported geocentric apparent direction error |

The [Swiss 2.10.04 technical documentation](https://www.astro.com/swisseph/swisseph.htm)
reports the DE441-based SE1 data updated on 21 November 2026, with 47.5 MB of
planetary data, 70.2 MB of lunar data and 6.9 MB of main-asteroid data. The
[Swiss 3 technical documentation](https://github.com/aloistr/swisseph3/blob/main/doc/swisseph3.htm)
reports its SE3 data including selected asteroids. Both products cover
approximately 30,000 years of DE441 (13000 BCE–16997 CE); Taiyin Ephemeris's optional
OPM2 archive covers approximately 30,370 Julian years. Included bodies and
coverage endpoints differ.

#### Geocentric direction errors (mas)

Each column uses its product's original JPL kernel as reference. P99 is the
99th percentile; Max is the largest sampled error, not a guaranteed bound.
The bundled DE442 data covers 1550–2650; the Swiss columns represent the
approximately 30,000-year DE441 products.

| Body | Taiyin Ephemeris DE442 geometric P99 / Max | Taiyin Ephemeris DE442 apparent Mean / Max | Taiyin Ephemeris full DE441 v2 geometric P99 / Max | Taiyin Ephemeris full DE441 v2 apparent Mean / Max | Swiss 2 SE1 apparent Mean / Max | Swiss 3 SE3 apparent Mean / Max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sun | 0.068 / 0.102 | 0.028 / 0.100 | 0.068 / 0.112 | 0.028 / 0.111 | 0.05 / 0.32 | 0.05 / 0.32 |
| Moon | 0.055 / 0.102 | 0.022 / 0.102 | 0.086 / 0.237 | 0.029 / 0.223 | 0.20 / 1.71 | 0.20 / 1.71 |
| Mercury | 0.092 / 0.148 | 0.030 / 0.146 | 0.092 / 0.168 | 0.031 / 0.162 | 0.05 / 0.40 | 0.05 / 0.40 |
| Venus | 0.183 / 0.368 | 0.039 / 0.364 | 0.180 / 0.379 | 0.038 / 0.376 | 0.06 / 1.12 | 0.06 / 1.12 |
| Mars | 0.115 / 0.209 | 0.026 / 0.205 | 0.113 / 0.245 | 0.025 / 0.238 | 0.04 / 0.53 | 0.04 / 0.53 |
| Jupiter | 0.155 / 0.239 | 0.048 / 0.239 | 0.155 / 0.292 | 0.048 / 0.292 | 0.14 / 0.83 | 0.14 / 0.83 |
| Saturn | 0.020 / 0.032 | 0.007 / 0.032 | 0.020 / 0.047 | 0.007 / 0.047 | 0.17 / 1.12 | 0.17 / 1.12 |
| Uranus | 0.013 / 0.023 | 0.005 / 0.023 | 0.013 / 0.024 | 0.005 / 0.024 | 0.20 / 1.07 | 0.20 / 1.07 |
| Neptune | 0.012 / 0.017 | 0.005 / 0.017 | 0.012 / 0.025 | 0.005 / 0.025 | 0.19 / 0.96 | 0.19 / 0.96 |
| Pluto | 0.011 / 0.020 | 0.004 / 0.020 | 0.011 / 0.022 | 0.004 / 0.022 | 0.21 / 1.16 | 0.21 / 1.16 |

The latest SE1 and SE3 official tables report identical values; older SE1
revisions may differ. The full-range DE441 OPM2 v2 geometric and apparent
direction errors are independently measured against the original DE441 BSP.
The geometric lunar maximum includes refinement of the previously published
worst epoch; the apparent error uses only the regular cadence.

#### Heliocentric geometric direction errors (mas)

| Body | Taiyin Ephemeris DE442 P99 / Max | Taiyin Ephemeris full DE441 v2 P99 / Max |
| --- | ---: | ---: |
| Moon | 0.068 / 0.102 | 0.068 / 0.113 |
| Mercury | 0.013 / 0.024 | 0.011 / 0.026 |
| Venus | 0.028 / 0.047 | 0.028 / 0.056 |
| Earth (reconstructed) | 0.068 / 0.102 | 0.068 / 0.112 |
| Earth–Moon barycenter | 0.068 / 0.102 | 0.068 / 0.112 |
| Mars | 0.032 / 0.056 | 0.031 / 0.059 |
| Jupiter | 0.141 / 0.201 | 0.140 / 0.246 |
| Saturn | 0.017 / 0.029 | 0.018 / 0.040 |
| Uranus | 0.013 / 0.023 | 0.013 / 0.023 |
| Neptune | 0.012 / 0.016 | 0.012 / 0.022 |
| Pluto | 0.011 / 0.018 | 0.011 / 0.020 |

The direction from the Sun to itself is undefined. The heliocentric direction
of the Moon is a different measure from its geocentric direction. No
per-body heliocentric angular table was found in the cited Swiss 2/3 manuals.

#### Solar-system barycentric geometric direction errors (mas)

Swiss publishes a separate table measured from the solar-system barycenter,
not the Sun. These values cannot be used as heliocentric errors.

| Body | Swiss 2 SE1 Mean / Max | Swiss 3 SE3 Mean / Max |
| --- | ---: | ---: |
| Moon | 0.04 / 0.19 | 0.04 / 0.19 |
| Mercury | 0.07 / 0.69 | 0.07 / 0.69 |
| Venus | 0.06 / 0.30 | 0.06 / 0.30 |
| Earth | 0.04 / 0.19 | 0.04 / 0.19 |
| Mars | 0.02 / 0.15 | 0.02 / 0.15 |
| Jupiter | 0.14 / 0.71 | 0.14 / 0.71 |
| Saturn | 0.17 / 1.17 | 0.17 / 1.17 |
| Uranus | 0.20 / 1.13 | 0.20 / 1.13 |
| Neptune | 0.19 / 0.94 | 0.19 / 0.94 |
| Pluto | 0.21 / 1.20 | 0.21 / 1.20 |

Swiss reports a maximum barycentric Sun position error of 0.17 km in both
manuals; a directional angle is not meaningful near the barycenter.

**Measurement notes.** These are compression/reconstruction errors, not
absolute astrometric accuracy. Reference kernels, coverage, samples and
correction models differ between products; this is not a controlled ranking.
Taiyin Ephemeris DE442 geometric validation uses dense, independent segment samples,
while its apparent validation uses 302,367 epochs per body. For full DE441 v2,
both geometric directions use 9,661,608 independent interior epochs and
10,423,454 boundary probes, plus peak refinements. Geometric P99 uses the interior
grid; the maximum includes the boundary and refinement samples. The full DE441
apparent validation uses **8,421,933 TT epochs per body** at the same 1.3171-day
cadence as the Swiss documentation (about 8.3 million epochs per body), with
identical light-time, aberration, solar deflection, and output-frame settings
for both local routes. The cadence and error statistic are comparable; the
coverage endpoints, sampling phase and implementations of apparent corrections
are not required to be identical. The
[Taiyin Ephemeris validation report](docs/ephemeris_data_packages.md#bundled-de442-validation)
includes the full angular P99 tables, velocity errors, seam validation and
[DE441 archive results](docs/ephemeris_data_packages.md#full-range-validation-against-de441).
Swiss figures: [SE1 §2.1.1.2](https://www.astro.com/swisseph/swisseph.htm)
and [SE3 §2.1.2](https://github.com/aloistr/swisseph3/blob/main/doc/swisseph3.htm).

### Built-in semi-analytical models

These models trade numerical-kernel precision for file-free evaluation.
The following angular RMS values use DE441 as the reference, with uniform
epochs in each indicated interval. Units are arcseconds, not milliarcseconds.

| Body | Direction | 1600–2200 RMS (″) | −6000 to +10000 RMS (″) |
| --- | --- | ---: | ---: |
| Moon | Geocentric geometric | 0.129 | 1.173 |
| Mercury | Heliocentric geometric | 0.0218 | 0.0911 |
| Venus | Heliocentric geometric | 0.0193 | 0.1829 |
| Earth | Heliocentric geometric | 0.0211 | 0.1350 |
| Mars | Heliocentric geometric | 0.0364 | 0.3691 |
| Jupiter | Heliocentric geometric | 0.0209 | 0.1971 |
| Saturn | Heliocentric geometric | 0.0132 | 0.3121 |
| Uranus | Heliocentric geometric | 0.0254 | 1.0124 |
| Neptune | Heliocentric geometric | 0.0347 | 0.2596 |
| Pluto | Heliocentric geometric | 0.025 | 25.5 |

The full-range Pluto series prioritizes coverage; use a numerical ephemeris
when precision is required. The independently sampled lunar model (a
different grid of 68,484 epochs) had a geocentric angular RMS of 0.337″ over
its supported interval and 0.157″ over 1700–2300.
These are geometric state-model errors rather than apparent-position errors,
not directly comparable to the compression tables above. The Swiss 2
Moshier model is documented at an aggregate accuracy level rather than with
the same per-body measurements; Swiss 3 does not include that ephemeris mode.
See the [per-body results and theoretical sources](docs/semi_analytic_ephemeris.md).

## Native Performance

Arch Linux, Intel Core i7-4785T, GCC 16.2.1 Release and Rust 1.96.0 Release,
one CPU core. Taiyin Ephemeris and [RustEph](https://github.com/RedSC1/rust-eph)
use the same DE441 v2 OPM2 shard; Swiss Ephemeris 2.10.03 and 3.00.01 use
their own DE441 SE1 and SE3 compressed files. Numbers are medians of seven
warm rounds, run serially on the same core. The same-epoch batch
implementations share reception state; Swiss uses its ordinary per-body calls.
Initialization and data loading are excluded.

| Workload | Taiyin C++ | RustEph | Swiss 2.10.03 | Swiss 3.00.01 |
| --- | ---: | ---: | ---: | ---: |
| Sun apparent position + velocity, sequential (µs) | 19.13 | 13.27 | 12.50 | 15.09 |
| Sun apparent position + velocity, spread over 30 years (µs) | 19.94 | 25.46 | 26.76 | 31.19 |
| Random single-body apparent state, 1900–2000 (µs) | 36.07 | 36.87 | 30.94 | 35.78 |
| 10-body geometric ICRF chart, batch (µs/chart) | 22.97 | 7.88 | 7.05 | 9.11 |
| 10-body astrometric ICRF chart, batch (µs/chart) | 80.70 | 26.90 | 27.67 | 43.88 |
| 10-body apparent ICRF chart, batch (µs/chart) | 85.70 | 29.87 | 30.05 | 46.21 |
| 10-body apparent chart, individual calls (µs/chart) | 119.51 | 55.03 | 50.08 | 59.94 |
| 10-body apparent chart, batch (µs/chart) | 94.30 | 40.26 | 50.08 | 59.94 |
| 10-body apparent chart, spread over 30 years, batch (µs/chart) | 99.40 | 65.06 | 82.60 | 96.65 |
| 10-body apparent chart, random epochs, batch (µs/chart) | 121.58 | 77.79 | 96.58 | 110.23 |
| Consecutive global solar eclipses, 68 events (ms/event) | 0.626 | 0.443 | 1.462 | 1.908 |
| Consecutive global lunar eclipses, 69 events (ms/event) | 0.470 | 0.253 | 0.851 | 1.172 |
| Next local solar eclipse, Dallas, 30 queries (ms/query) | 4.692 | 2.881 | 5.676 | 9.157 |

Position tests include velocity and use the native apparent corrections in
each engine. Global eclipse searches include contacts; the local row uses
each native visibility convention. The 68 solar and 69 lunar global event
classifications matched in all four engines. Swiss was faster than C++ for the
ten-body position workload; Rust's same-epoch batch was competitive, and both
implementations were faster for these global eclipse searches. C++ retains its
general source routing, composition and fallback machinery even when a single
provider is selected. RustEph uses explicit sources with no automatic fallback;
the two APIs intentionally make different trade-offs.
These are workload-specific timings, not a general
speed ranking. See the [benchmark code, inputs and verification notes](benchmark/native_comparison/README.md),
including the differing local sunset result conventions.

## Build Structure And Optional Extensions

- The source build requires a C++11 compiler and CMake 3.16 or newer
  (3.21 or newer for [CMake presets](CMakePresets.json)). On Windows, MinGW-w64
  GCC is recommended for x64 and llvm-mingw Clang for ARM64; MSVC is
  supported on a best-effort basis.
- The base C library includes astronomy, astrology, the Chinese calendar,
  and Ganzhi. Direct C++ source-tree consumers link `taiyin_ephemeris` and
  also link `taiyin_astrology_extension` for sidereal, house, or lunar-point
  APIs. For applications and FFI, use the versioned C interface:
  [C ABI 11](docs/c_api.md#compatibility-policy) is the compatibility boundary;
  the C++ binary ABI is not stable.
- [BaZi](docs/bazi.md) and [Ziwei](ziwei_astrology/docs/api.md) are separate,
  opt-in modules and disabled by default. See the
  [module build instructions](docs/c_api.md#build-and-install).
- To run the default test suite, build without `--target`, then run
  `ctest -C Release --output-on-failure` from the build directory.

## Limits to Know

Topocentric positions, horizontal coordinates, and refraction are Earth-only;
fixed-star calculations also require an Earth observer. The compact satellite
fallbacks are not precision satellite ephemerides. Historical time-scale
conversion depends on the selected ΔT and tidal-acceleration models;
matching an ephemeris family does not guarantee identical results to other
libraries. See the
[full list of limits](docs/current_limitations.md).

The Chinese calendar and Ziwei use a fixed UTC offset or mean-solar meridian,
not a named time-zone database. Near a daylight-saving transition, a new moon
or solar term can be assigned to a different civil day than under local legal
time. This does not change the astronomical instant.

## License

Copyright 2026 RedSC1.

The original code and documentation of Taiyin Ephemeris are licensed under the [Apache License,
Version 2.0](LICENSE), unless noted otherwise. Earlier releases retain the
licenses they were distributed under. Third-party code, adapted material, and
packaged data retain their own terms; see [NOTICE](NOTICE), the adjacent
provenance files, and the [third-party overview](docs/third_party.md).

The built-in lunar fallback uses [ELP/MPP02-derived coefficient tables](docs/ephemeris_provenance.md)
kept separately from the implementation. For this fallback, the Apache-2.0
grant covers only its original implementation, not the coefficient tables,
including the tables calibrated against DE441. Upstream attribution and any
applicable copyrights are retained. The tables' redistribution terms remain
unconfirmed, and a replacement lunar series is planned. The JPL-derived OPM2
Moon file is a separate data product.

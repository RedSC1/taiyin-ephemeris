# Taiyin Ephemeris（太阴星历）

[中文版 README](README_CN.md) · [Documentation](docs/index.md) · [Changelog](CHANGELOG.md) · [Roadmap](ROADMAP.md)

Taiyin is a C++ ephemeris library with a stable C99 interface. Use it to find
where the Moon is in your sky, search for an eclipse, or build a Chinese calendar
or an astrology chart. The C++ repository includes a DE442-derived ephemeris,
so you can start without downloading any JPL kernels. You can also load your
own JPL BSP/SPK files.

Language bindings: [Python](https://github.com/RedSC1/py-ephemeris) ·
[Dart](https://github.com/RedSC1/dart-ephemeris) ·
[JavaScript / WebAssembly](https://github.com/RedSC1/js-ephemeris).
Code license: [MPL-2.0](LICENSE).

## Quick Start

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
  solar-eclipse paths, and lunar occultation searches.
  [Eclipses](docs/eclipse_search.md) · [Occultations](docs/occultation_search.md)
- **Chinese calendars:** lunisolar date conversion, solar terms, and the
  sexagenary cycle (Ganzhi), including supported historical calendar rules.
  [Calendar guide](docs/chinese_calendar.md)
- **Astrology charts:** tropical and sidereal house cusps, geometric house
  placement, ayanamsha, and lunar nodes and apsides.
  [Houses](docs/astrology_houses.md) · [Sidereal zodiac](docs/astrology_sidereal.md)

The [examples directory](examples/README.md) has runnable programs for eclipse
search, Han-era lunisolar dates, and more. For a chart, build and run
`example_astrology_house_chart` the same way as the observer example.
It compares tropical Placidus and Lahiri sidereal Whole Sign and shows why
geometric placement can differ from longitude-only placement.

## Data Sources

| Source | Coverage and use |
| --- | --- |
| DE442-derived OPM2 | Bundled in the C++ repository. Approx. **1550–2650**; preferred by AUTO where it overlaps the bundled DE441 product. |
| DE441-derived OPM2 | The repository includes coverage for **1800–2400**. The [full-range archive](docs/ephemeris_data_packages.md) is a separate download covering about **30,370 years** (85.3 MiB ZIP). |
| JPL BSP/SPK | Supply your own kernel. Targets and dates depend on the file. |
| Built-in semi-analytical model | No external files required. Major-body coverage is roughly astronomical years **−6000 to +10000**, at lower accuracy than the numerical products. Satellite models have separate, narrower coverage. |

Typical major-body OPM2 reconstruction differs from the source DE441 or DE442
ephemeris by about **0.001 arcseconds**. This measures compression error, not the
accuracy of a final observed position. See the [validation results and loading
instructions](docs/ephemeris_data_packages.md) and
[semi-analytical model notes](docs/semi_analytic_ephemeris.md).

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
fallbacks are not precision satellite ephemerides. The time-scale pipeline does
not reproduce the DE431-era tidal-acceleration convention. See the
[full list of limits](docs/current_limitations.md).

The Chinese calendar and Ziwei use a fixed UTC offset or mean-solar meridian,
not a named time-zone database. Near a daylight-saving transition, a new moon
or solar term can be assigned to a different civil day than under local legal
time. This does not change the astronomical instant.

## License

Copyright 2026 RedSC1.

Taiyin's original code and documentation are licensed under the [Mozilla Public
License 2.0](LICENSE). Third-party code and packaged data remain subject to the
licenses and terms recorded in [NOTICE](NOTICE) and the adjacent provenance
files. See the [third-party software and data overview](docs/third_party.md).

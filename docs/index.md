# Taiyin Documentation Index

Status: Current
Last reviewed: 2026-08-12

These documents describe Taiyin's current runtime capabilities, data formats, event search, and eclipse search APIs. Prefer documents marked as current when checking behavior.

## Current Runtime Docs

These documents describe the implementation on `main`.

| Topic | Document | Code entry points |
| --- | --- | --- |
| Third-party software and data | [`third_party.md`](third_party.md) | `NOTICE`, `src/third_party/`, packaged-data README and manifest files |
| Runtime architecture | [`ephemeris_runtime_architecture.md`](ephemeris_runtime_architecture.md) | `include/taiyin/runtime/runtime.h`, `include/taiyin/runtime/ephemeris_engine.h`, `src/runtime/` |
| Ephemeris data packages | [`ephemeris_data_packages.md`](ephemeris_data_packages.md) | GitHub Release assets, `data/`, `index.opc`, runtime data roots |
| OPM2 compression and format | [`opm2.md`](opm2.md) | `src/opm2.cpp`, `tools/opm2/` |
| Built-in semi-analytical ephemeris | [`semi_analytic_ephemeris.md`](semi_analytic_ephemeris.md) | `include/taiyin/internal/semi_analytic.h`, `src/semi_analytic.cpp` |
| C ABI and FFI entry points | [`c_api.md`](c_api.md) | `include/taiyin/c/taiyin.h`, `src/c_api/` |
| Catalog and segment cache | [`catalog_cache_model.md`](catalog_cache_model.md) | `include/taiyin/internal/ephemeris_catalog.h`, `include/taiyin/internal/ephemeris_segment_cache.h` |
| OPC persistent catalog | [`opc_catalog_format.md`](opc_catalog_format.md) | `include/taiyin/internal/opc_catalog_persistent.h`, `src/opc_catalog_persistent.cpp` |
| Event search | [`event_search.md`](event_search.md) | `include/taiyin/runtime/event_search.h`, `src/runtime/event_search.cpp` |
| Orbital events | [`orbital_events.md`](orbital_events.md) | `include/taiyin/runtime/orbital_events.h`, `src/runtime/events/orbital_events.cpp` |
| Equation of time and local solar time | [`solar_time.md`](solar_time.md) | `include/taiyin/runtime/solar_time.h`, `src/runtime/events/solar_time.cpp` |
| Earth orientation and sidereal time | [`earth_orientation.md`](earth_orientation.md) | `include/taiyin/earth_rotation.h`, `src/internal/earth_orientation.cpp` |
| Solar visibility | [`solar_visibility.md`](solar_visibility.md) | `include/taiyin/runtime/solar_visibility.h`, `include/taiyin/c/visibility.h`, `src/runtime/visibility/solar_visibility.cpp` |
| Chinese lunisolar calendar | [`chinese_calendar.md`](chinese_calendar.md) | `include/taiyin/chinese_calendar/calendar.h`, `include/taiyin/c/chinese_calendar.h`, `src/chinese_calendar/` |
| Optional BaZi extension | [`bazi.md`](bazi.md) | `bazi_astrology/include/taiyin/bazi/bazi.h`, `bazi_astrology/include/taiyin/c/bazi.h` |
| Sidereal zodiac and ayanamsha | [`astrology_sidereal.md`](astrology_sidereal.md) | `include/taiyin/astrology/sidereal.h`, `src/astrology/ayanamsha_models.cpp` |
| Astrology house foundations | [`astrology_houses.md`](astrology_houses.md) | `include/taiyin/astrology/houses.h`, `src/astrology/houses.cpp` |
| Lunar nodes and apsides | [`astrology_lunar_points.md`](astrology_lunar_points.md) | `include/taiyin/astrology/lunar_points.h`, `include/taiyin/astrology/targets.h`, `src/astrology/lunar_points.cpp` |
| Body phenomena | [`phenomena.md`](phenomena.md) | `include/taiyin/runtime/phenomena.h`, `src/runtime/phenomena.cpp` |
| Body magnitude models | [`phenomena_magnitude_models.md`](phenomena_magnitude_models.md) | `src/runtime/phenomena.cpp` |
| Eclipse search | [`eclipse_search.md`](eclipse_search.md) | `include/taiyin/runtime/eclipse_search.h`, `src/runtime/*eclipse*` |
| Lunar limb model | [`lunar_limb_model.md`](lunar_limb_model.md) | `include/taiyin/lunar_limb_tll1.h`, `src/runtime/lunar_limb.cpp` |
| Occultation search | [`occultation_search.md`](occultation_search.md) | `include/taiyin/runtime/occultation_search.h`, `src/runtime/occultation_search.cpp` |
| Runnable examples | [`../examples/README.md`](../examples/README.md) | `examples/` |

## Audit And Limitation Notes

These documents describe validation coverage, precision boundaries, or intentional limits for specific modules.

| Topic | Document | Notes |
| --- | --- | --- |
| TSC1 v1 limits | [`tsc1_v1_known_limitations.md`](tsc1_v1_known_limitations.md) | Intentional limits of the current star-catalog format. |
| Project limitations | [`current_limitations.md`](current_limitations.md) | Current status and rescued planning context; verify against code before treating it as authoritative. |

## Documentation Rules

- Public API changes should update the corresponding topic document.
- Runtime data, routing, or cache changes should update `ephemeris_runtime_architecture.md` or `catalog_cache_model.md`.
- Eclipse behavior changes should update `eclipse_search.md`.
- Temporary experiments, performance investigations, and internal comparison notes should stay out of user-facing documentation.

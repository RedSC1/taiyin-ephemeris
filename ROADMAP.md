# Roadmap

Last reviewed: 2026-12-18
Stable release: 1.3.0 · Next release: 1.4.0 (in development)

Taiyin Ephemeris is a general-purpose native astronomical calculation engine
with a versioned C ABI and optional Chinese metaphysics modules. The current
priority is to finish the 1.4 release and downstream integration while
keeping existing applications and data formats compatible.

## Completed milestones

| Milestone | Scope |
| --- | --- |
| 1.0 | Stable C ABI 11, modular core/BaZi/Ziwei, native Python and Dart packages |
| 1.1 | Shared chart-clock semantics, native BaZi reverse lookup, experimental Wasm bridge |
| 1.2 | Additional house systems, geometric house placement, sidereal house cusps and ayanamshas |
| 1.3 | Apache-2.0 for original code, refreshed DE442 OPM2 data and public offline generation tools |
| 1.4 development | Improved eclipse and occultation algorithms, Earth orientation, tidal acceleration, source readers, performance and expanded C ABI/Wasm coverage |

See the [changelog](CHANGELOG.md) for release-specific changes.

## 1.4.0 — Release preparation

Implementation and validation completed in the development tree include:

- Standard sidereal-time model pairings, independent precession and nutation
  selection, explicit tidal-acceleration models, and corrected EOP parsing.
- Improved eclipse and occultation geometry, grazing boundaries, local
  visibility and rise/set searches; nine-point position fitting on eligible
  eclipse paths.
- SPK and OPM2 boundary fixes, component-aware evaluation, and batched
  position calculations. The general routing architecture remains intact.
- The refreshed bundled DE442 OPM2 major-body dataset and per-body precision
  documentation. Full-range DE441 OPM2 v2 is already a
  [separate data release](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v2);
  the older 600-year DE441 bundle is retained as a test fixture only.
- Optional Hamburg/Neely fictional orbits and expanded C ABI model IDs.
- Reproducible [native performance comparisons](benchmark/native_comparison/README.md)
  against RustEph and Swiss Ephemeris 2/3, with numerical regression checks.

The remaining release work is verification and integration:

- Run the final platform matrix, including Windows optional modules, after
  the release candidate is fixed.
- Finish synchronizing the [Python](https://github.com/RedSC1/py-ephemeris),
  [Dart](https://github.com/RedSC1/dart-ephemeris), and
  [JavaScript](https://github.com/RedSC1/js-ephemeris) bindings with the final
  1.4 native/Wasm source revision. Validate package builds, API compatibility
  and installation examples before publishing downstream versions.
- Finish and publish the expanded API reference and technical documentation;
  retain version-specific signatures, units, flags, model IDs and errors.

C ABI 11 and the optional-module ABI remain the compatibility boundaries.
The development snapshot is not itself a published 1.4.0 release.

## Later work

### Platform integration

- Continue the Dart Web adapter, which already has a partial experimental
  implementation; expand its native/Web parity, callback coverage, and
  worker/isolate support. The existing JavaScript packages use the C++ Wasm
  engine; additional platform coverage must be validated rather than assumed.
- Improve mobile distribution and additional native architectures where
  supported by the corresponding language bindings.
- Verify installation, initialization, memory ownership and package size across
  native and browser environments.

### Numerical models and validation

- Continue independent JPL, SOFA/ERFA and Swiss comparisons, with separate
  reporting for geometric, apparent, event-time and model-convention
  differences. Extend regression coverage at ephemeris segment seams, grazing
  events, high latitudes and long-range epochs.
- Maintain reproducible throughput benchmarks and investigate regressions.
  Extend benchmark coverage to mobile-class hardware and Apple Silicon;
  preserve the flexibility of general source routing rather than replacing it
  solely to improve benchmark throughput.
- Develop a replacement for the ELP/MPP02-derived lunar fallback tables when
  a suitable independently validated model is available. Existing attribution
  and the separate coefficient redistribution qualification remain in
  [the provenance documentation](docs/ephemeris_provenance.md).
- Investigate additional physical-disc metadata, atmospheric/visibility models,
  and higher-resolution optional lunar-limb data when justified by practical
  use cases and validated accuracy. These are exploratory work, not 1.4 release
  requirements.

## Architecture and compatibility

```text
C ABI / typed C++ functions
        |
NativeCalcContext + model and position flags
        |
apparent / observed / event geometry
        |
EphemerisEngine
        |
source catalog + segment cache + route rules + body evaluators
```

- Preserve the C ABI's existing symbols, flags and compatible structure
  contracts. Use trailing fields guarded by `struct_size` for supported
  structure growth; the native C++ binary ABI is not guaranteed stable.
- Keep explicit source selection and general priority-based fallback
  available. Source descriptors remain authoritative; caches must not change
  source selection or lose reloadability.
- Avoid persistent shared exact-epoch numeric-result caching. Reuse decoded
  segments, intrinsic transforms and same-epoch batch state where appropriate.
- Unknown or unsupported model IDs and flags must fail explicitly. Document
  approximation and fallback behavior rather than silently changing models.
- Keep large numerical datasets external or in selected distribution packages.
  Preserve data provenance and coefficient-specific licensing terms.

## Public distribution gate

The public source tree is synchronized from the private development repository.
For each release, run the platform matrix and package-install smoke tests;
verify C ABI 11 and matching optional modules; include the relevant license,
notice and data provenance; and update changelogs, dependency pins and
supported-platform documentation.

## Non-goals

- Arbitrary system or home-directory scanning, hidden numerical pipelines, or
  mandatory application-specific chart objects in the astronomy core.
- Bundling every SPK, OPM2, catalog or terrain dataset by default.
- Reproducing another library's ABI or matching all of its conventions at the
  expense of consistent astronomy and documented behavior.
- Rewriting the C++ runtime as a different architecture merely to match the
  performance of an explicit-source engine.

See also [current capabilities and known limits](docs/current_limitations.md),
[the C API compatibility policy](docs/c_api.md#compatibility-policy), and
[ephemeris data packages](docs/ephemeris_data_packages.md).

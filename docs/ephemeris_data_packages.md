# Ephemeris Data Packages

Status: Current  
Last reviewed: 2026-12-12

Taiyin keeps large ephemeris products outside the native library and language
bindings. Small products used by ordinary contemporary calculations remain in
the repository or wrapper wheel; long-range products are independent GitHub
Release assets.

For the compression model rather than a particular release, see
[OPM2: how Taiyin compresses JPL ephemerides](opm2.md).

## Available major-body products

| Product | Delivery | Common coverage | Intended use |
| --- | --- | --- | --- |
| DE441-derived 600-year OPM2 | [Test fixture](../tests/data/de441-600y), outside the default data directory | 1800-01-01 through 2400-01-01 | Explicit DE441 compatibility and regression fixtures |
| DE442-derived OPM2 | C++ repository and Python wheel | Approximately 1550 through 2650 | Default contemporary major-body source |
| Full-range DE441-derived OPM2 | Optional GitHub Release asset | JD `-3096455.499990447` through `7996074.500009106` | Long-range calculations and historical stress tests |
| Raw NASA/JPL SPK | User-supplied | Depends on the kernel | Direct JPL reference data or targets absent from an OPM2 package |

Python bundles DE442-derived major-body data, selected asteroids, COB data,
Kepler files, and the lite star catalog; it does not bundle the DE441 600-year
product. Dart bundles the lite star catalog and native semi-analytical models,
but no OPM2 solar-system dataset. Dart users can register these external OPM2
products or raw SPK files explicitly.

## Bundled DE442 validation

The updated C++ bundle has 11 [OPM2 files](../data/ephemerides/opm2/major-bodies/de442-full/README.md)
totaling **4,093,426 bytes (4.09 MB)** (OPM2 files only).
The ten non-lunar files were rebuilt from the original JPL polynomial
coefficients with per-body degrees and quantization steps. The Moon uses a
degree-32 position fit and 3 cm direct quantization, without polish.
The source ID (`2`) and coverage grids are unchanged.
Mercury was revised to degree 28 and 1/16 of its previous quantization step.
An earlier revision reduced the steps for Saturn, Uranus, Neptune and Pluto
to 1/4 of their preceding values and raises Uranus from degree 18 to 22.
These four files add **6,524 bytes (0.17%)**.
These results apply to this C++ data revision; installed wheels may contain
an earlier bundle.

The reference for all three measurements is the original JPL DE442. The
heliocentric and geocentric geometric runs both cover JD
`2289434.5–2687684.5` (TDB), with
1,024 independent interior epochs per segment plus OPM2 and JPL boundary
probes. The samples near boundaries and peaks are selected independently
for each origin. The updated heliocentric run has 27.7 million target/epoch pairs
plus 1.8 million peak-refinement samples; the geocentric run has 32.9 million
pairs plus 1.8 million refinement samples, including the separate SSB
Earth–Moon barycenter check. The geocentric apparent run uses 302,367 TT epochs
per body at 1.3171-day spacing, with identical light-time, aberration, solar
deflection and true ecliptic-of-date settings for both routes. Mercury and
the four updated outer bodies were rerun with the same sampling protocol.
After the lunar update, all three sweeps were repeated for the entire bundle.

Direction errors are in **milliarcseconds (mas)**, shown as **P99 / sampled
maximum** except for the last column. Planetary rows use the DE442 system
barycenters; the Earth row is the geocenter reconstructed from the
Earth–Moon barycenter and the Moon. Directions from the Sun to itself and
from the Earth to itself are undefined. The Earth–Moon barycenter was not
scored as a geocentric direction; its separate SSB-relative check is below.

| Body | Heliocentric geometric | Geocentric geometric | Geocentric apparent | Geocentric apparent mean |
| --- | ---: | ---: | ---: | ---: |
| Sun | — | 0.068 / 0.102 | 0.068 / 0.100 | 0.028 |
| Moon | 0.068 / 0.102 | 0.055 / 0.102 | 0.055 / 0.102 | 0.022 |
| Mercury | 0.013 / 0.024 | 0.092 / 0.148 | 0.092 / 0.146 | 0.030 |
| Venus | 0.028 / 0.047 | 0.183 / 0.368 | 0.183 / 0.364 | 0.039 |
| Earth (reconstructed) | 0.068 / 0.102 | — | — | — |
| Earth–Moon barycenter | 0.068 / 0.102 | — | — | — |
| Mars | 0.032 / 0.056 | 0.115 / 0.209 | 0.115 / 0.205 | 0.026 |
| Jupiter | 0.141 / 0.201 | 0.155 / 0.239 | 0.156 / 0.239 | 0.048 |
| Saturn | 0.017 / 0.029 | 0.020 / 0.032 | 0.020 / 0.032 | 0.007 |
| Uranus | 0.013 / 0.022 | 0.013 / 0.023 | 0.013 / 0.023 | 0.005 |
| Neptune | 0.012 / 0.016 | 0.012 / 0.017 | 0.012 / 0.017 | 0.005 |
| Pluto | 0.011 / 0.018 | 0.011 / 0.020 | 0.011 / 0.020 | 0.004 |

The heliocentric Moon row describes the direction from the Sun, not the
accuracy of the Moon's position relative to Earth. The two angles are
measured against different baselines, even though they use the same bundle.

### Velocity-vector errors

These are the norms of the differences between the geometric velocity
vectors, in **mm/s** (**P99 / sampled maximum**), not differences in speed
or radial velocity.

| Body | Heliocentric | Geocentric |
| --- | ---: | ---: |
| Sun | — | 0.299 / 0.595 |
| Moon | 0.299 / 0.594 | 0.004 / 0.012 |
| Mercury | 0.082 / 0.180 | 0.308 / 0.609 |
| Venus | 0.093 / 0.279 | 0.310 / 0.578 |
| Earth (reconstructed) | 0.299 / 0.595 | — |
| Earth–Moon barycenter | 0.301 / 0.595 | — |
| Mars | 0.189 / 0.429 | 0.270 / 0.461 |
| Jupiter | 0.289 / 0.531 | 0.401 / 0.693 |
| Saturn | 0.184 / 0.418 | 0.256 / 0.401 |
| Uranus | 0.183 / 0.389 | 0.253 / 0.406 |
| Neptune | 0.184 / 0.396 | 0.254 / 0.397 |
| Pluto | 0.184 / 0.389 | 0.253 / 0.397 |

The single-file DE442 Moon has no cross-file seam. Across its 14,580 ordinary
segment boundaries, the maximum position and velocity jumps dropped from
0.695 m and 0.0684 mm/s to 0.239 m and 0.0170 mm/s.

The four outer-body files all have smaller native SSB-relative segment
jumps. Saturn's largest sampled heliocentric velocity error nonetheless
increased from **0.385 to 0.418 mm/s**; its heliocentric P99 and geocentric
maximum both decreased. The heliocentric result also depends on the
unchanged Sun vector.

Across the sampled ordinary Mercury segment boundaries, the maximum
excess heliocentric velocity change fell from **1.607 to 0.173 mm/s** after
subtracting the change in the original DE442 over the same intervals.

On the same geocentric samples, Venus's geometric maximum fell from **2.710 to
0.368 mas**, and its maximum velocity-vector error from **2.508 to
0.578 mm/s**. Its largest excess angular change across a segment boundary
fell from **1.176 to 0.126 mas**, after subtracting the motion in the
original DE442 over the same interval. Venus's OPM2 file already stores a
Sun-relative vector, whereas the geocentric result also uses the Sun and
Earth positions. The separate SSB-to-EMB position error is **56.290 / 72.236 m**
(P99 / sampled maximum), down from a previous maximum of **502.2 m**. Its
velocity-vector error is **0.250 / 0.398 mm/s**.

The geometric P99 values use the interior and boundary samples. The sampled
maxima also include the peak-refinement pass. A milliarcsecond (mas) is
0.001 arcseconds. These are reconstruction
errors at the tested epochs, not absolute astrometric accuracy or continuous
error bounds. The [manifest](../data/ephemerides/opm2/major-bodies/de442-full/MANIFEST.json)
records the exact test intervals, aggregate metrics, and file hashes.
The [OPM2 build and verification tools](../tools/opm2/README.md) include the
DE442 release recipe and accept other compatible BSP/template pairs.

## Full-range DE441 download

Both archive revisions use 51 approximately 600-year shards and 561 OPM2 files for
the Sun, Moon, Mercury, Venus, Earth-Moon barycenter, Mars, Jupiter, Saturn,
Uranus, Neptune, and Pluto.

| Archive | ZIP | OPM2 payload | Status |
| --- | ---: | ---: | --- |
| `taiyin-opm2-de441-full-v1.zip` | 85.3 MiB | 87.98 MiB | Published |
| `taiyin-opm2-de441-full-v2.zip` | 106.00 MiB | 109.55 MiB | Published; recommended for Taiyin 1.4.0 |

Download [v2](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v2)
for use with the corrected OPM2 boundary reader in Taiyin 1.4.0. The
[v1 archive](https://github.com/RedSC1/taiyin-ephemeris/releases/tag/opm2-de441-full-v1)
remains available. Taiyin 1.3.0 can encounter a coverage error at an exact
v2 shard boundary.
The separate `.zip.sha256` asset verifies the archive itself; the
`SHA256SUMS` file inside the archive verifies every extracted file.

## Archive layout

```text
taiyin-opm2-de441-full-v2/
├── README.md
├── README_CN.md
├── LICENSE
├── NOTICE
├── MANIFEST.json
├── VALIDATION.json
├── SHA256SUMS
└── opm2/
    ├── index.opc
    └── shards/
        ├── shard-000-jd-m3096455/
        │   ├── MANIFEST.json
        │   └── *.opm2
        └── ...
```

The v1 archive uses the same layout with `-v1` in the top-level
directory name.

Point `data_root` at the extracted `opm2` directory. Because its final path
component is `opm2`, the runtime loads `index.opc` first and falls back to a
recursive scan only if the catalog is absent or invalid.

```cpp
taiyin::runtime::EphemerisRuntimeConfig config;
config.data_root = "/data/taiyin-opm2-de441-full-v2/opm2";

if (!taiyin::runtime::initialize_global_ephemeris_runtime(config)) {
    return 1;
}
```

For a C application, assign the same path to `taiyin_runtime_config.data_root`.
Python and Dart expose the corresponding `data_root` constructor option. An
explicit configured data root is loaded before fallback packaged roots, so the
full-range package supplies overlapping DE441 routes as well as epochs outside
the smaller bundled product.

The full DE441 product uses OPM2 source id `1`, the same DE441-derived product
identity as the 600-year test fixture. DE442-derived OPM2 uses source id `2` and
normally has higher AUTO priority when both products are registered explicitly.
Use a single primary data root when exact route reproducibility matters.

## Full-range validation against DE441

### Published v2: native Cartesian states

The v2 build uses direct fitting and quantization against the original DE441 SPK.
The shard grids are unchanged from v1. The Moon uses a degree-32 position fit
and a 3 cm coefficient quantization step, with no post-fit polish.
Each shared cut is computed once by the generator and written to both
adjacent file headers; the generation and packaging checks require exact
equality, not a tolerance.
The native reader was tested at 40,613,088 interior and near-edge epochs,
700,802 ordinary segment boundaries, and 550 body-specific file boundaries.
For the Moon, the comparison baseline in `VALIDATION.json` is the staged v2
package before the lunar rebuild. For the other bodies, it is the preceding
full direct-quantization build, not the published v1 archive.

| Body | Interior position P99 (m) | Interior velocity P99 (mm/s) | Maximum velocity jump at a file boundary (mm/s) |
| --- | ---: | ---: | ---: |
| Mercury | 32.89 → 2.93 | 0.238 → 0.030 | 0.781 → 0.080 |
| Saturn | 483.41 → 143.77 | 0.095 → 0.033 | 0.357 → 0.089 |
| Uranus | 769.30 → 199.54 | 0.103 → 0.028 | 0.260 → 0.083 |
| Neptune | 1110.52 → 296.14 | 0.100 → 0.030 | 0.597 → 0.159 |
| Pluto | 1162.97 → 314.16 | 0.094 → 0.030 | 0.454 → 0.133 |

Mercury's stored vector is heliocentric; the other four are relative to
the solar-system barycenter. These are state-vector errors, not geocentric
angular errors.

A separate run sampled all 402,567 lunar polynomials at 24 independent
interior epochs per segment (9,661,608 samples). The geocentric position
error was 0.171 m at P99 and 0.416 m at the observed maximum; the maximum
velocity-vector error was 0.0217 mm/s. The maximum lunar jumps were
0.369 m and 0.0224 mm/s at ordinary segment boundaries, and 0.198 m and
0.0092 mm/s across files. The largest sampled geocentric angular error
was 0.237 mas. These are measured reconstruction errors, not bounds.

In a clean extraction, the v2 ZIP and all 619 internal SHA-256 checks
passed, and the portable index reloaded all 561 descriptors. The strict
OPM2 route passed all 1,122 checks just inside shard edges and all 550
exact shared cuts. The v1 headers had 30 sub-millisecond gaps; no gaps or
overlaps remain in the regenerated v2 headers.

### Published v2: geocentric and heliocentric directions

A separate full-range direction validation on the published v2 ZIP uses
the production C++ OPM2 position-only evaluator and the original DE441 BSP
independently evaluated with jplephem. The downloaded ZIP, its 619 internal
checksums and the original BSP checksum were verified against the release.
The native vectors are composed relative to the physical Earth or Sun in
the same inertial frame, without light-time, aberration or other apparent
corrections. No semi-analytical fallback is used.

- Coverage: JD TDB `-3096455.499990447–7996074.500009106`.
- Interior: 9,661,608 epochs, using 24 phase-shifted samples per lunar
  polynomial, shared by every target and both origins.
- Boundaries: 10,423,454 epochs at and 2 ms either side of the union of
  OPM2 segment/file boundaries and original SPK record boundaries, including
  the common coverage endpoints.
- Peak refinement: 73,764 additional epochs near sampled maxima, plus 4,097
  epochs around the previously published worst lunar epoch.
- Cross-check: the public strict OPM2 C ABI agreed with the reconstructed
  native directions within 0.00000012 mas geocentrically and 0.000000048 mas
  heliocentrically (all 550 internal file cuts and J2000).

The following geometric direction errors are in **mas** (mean / P99 / sampled
maximum). Mean and P99 use the interior grid; the maximum includes the
boundary and peak-refinement grids. The lunar maximum also incorporates
the supplemental scan around the previous worst lunar epoch.

| Body | Geocentric mean / P99 / max | Heliocentric mean / P99 / max |
| --- | ---: | ---: |
| Sun | 0.028 / 0.068 / 0.112 | — |
| Moon | 0.029 / 0.086 / 0.237 | 0.028 / 0.068 / 0.113 |
| Mercury | 0.031 / 0.092 / 0.168 | 0.003 / 0.011 / 0.026 |
| Venus | 0.038 / 0.180 / 0.379 | 0.011 / 0.028 / 0.056 |
| Earth (reconstructed) | — | 0.028 / 0.068 / 0.112 |
| Earth–Moon barycenter | — | 0.028 / 0.068 / 0.112 |
| Mars | 0.025 / 0.113 / 0.245 | 0.012 / 0.031 / 0.059 |
| Jupiter | 0.048 / 0.155 / 0.292 | 0.047 / 0.140 / 0.246 |
| Saturn | 0.007 / 0.020 / 0.047 | 0.007 / 0.018 / 0.040 |
| Uranus | 0.005 / 0.013 / 0.024 | 0.005 / 0.013 / 0.023 |
| Neptune | 0.005 / 0.012 / 0.025 | 0.005 / 0.012 / 0.022 |
| Pluto | 0.004 / 0.011 / 0.022 | 0.004 / 0.011 / 0.020 |

The largest measured geocentric error is 0.379424 mas (Venus); the
largest heliocentric error is 0.245803 mas (Jupiter). The lunar supplement
reproduced the previous 0.237155 mas result and observed 0.237475 mas after
local refinement. See the [machine-readable report](de441_v2_direction_validation.json)
for full-precision values, peak epochs, source hashes, and the supplemental
results. These are measured compression errors, not absolute astrometric
uncertainties or formal bounds.

### Published v2: geocentric apparent directions

To align the measurement cadence and error statistic with the Swiss
Ephemeris 2/3 published compression reports, a separate full-range sweep
uses a uniform 1.3171-day TT cadence. The same public Taiyin Ephemeris
C ABI (`taiyin_calc_position_tt`) computes both routes, one forced to
OPM2 and the other to the original DE441 SPK. The physical Earth is the
observer; the output is the true ecliptic of date with light-time,
aberration and solar-disk gravitational deflection enabled on both routes.
This isolates compression in the apparent-position pipeline, not its
difference from Swiss's correction models.

The sweep includes **8,421,933 TT epochs per body**, from JD
`-3096454.1299` to `7996072.5073`, leaving at least one day inside
the source coverage for light-time evaluation. All 84,219,330 paired
direction comparisons completed successfully. Mean, RMS and maximum
below are computed solely on the uniform grid, without adding geometric
boundary probes or peak refinements. Swiss uses the same cadence but its
coverage endpoints and sampling phase can differ.

| Body | Mean (mas) | RMS (mas) | Sampled maximum (mas) |
| --- | ---: | ---: | ---: |
| Sun | 0.028 | 0.032 | 0.111 |
| Moon | 0.029 | 0.034 | 0.223 |
| Mercury | 0.031 | 0.037 | 0.162 |
| Venus | 0.038 | 0.053 | 0.376 |
| Mars | 0.025 | 0.035 | 0.238 |
| Jupiter | 0.048 | 0.059 | 0.292 |
| Saturn | 0.007 | 0.009 | 0.047 |
| Uranus | 0.005 | 0.006 | 0.024 |
| Neptune | 0.005 | 0.006 | 0.025 |
| Pluto | 0.004 | 0.005 | 0.022 |

The largest apparent direction error on this grid is 0.376323 mas (Venus).
The [machine-readable apparent validation report](de441_v2_apparent_validation.json)
contains the complete values, worst epochs, source hashes and correction
configuration. It is separate from the dense geometric validation above.

### Published v1: geocentric direction

The original release validated each of the 51 shards independently. Each
fitted segment is sampled at 512 Chebyshev nodes, and the reconstructed
geocentric direction is compared with NASA/JPL DE441. The table reports the
largest per-shard p99 and the largest individual error observed anywhere in the
full set. “Worst-shard p99” is deliberately not presented as a pooled global
percentile.

| Body | Samples | Worst-shard p99 (arcsec) | Observed maximum (arcsec) |
| --- | ---: | ---: | ---: |
| Sun | 31,547,904 | 0.000538 | 0.000770 |
| Moon | 206,114,304 | 0.001266 | 0.001677 |
| Mercury | 64,542,208 | 0.000649 | 0.001370 |
| Venus | 25,273,344 | 0.001755 | 0.003545 |
| Mars | 8,267,264 | 0.001309 | 0.002787 |
| Jupiter | 1,893,376 | 0.000510 | 0.000705 |
| Saturn | 1,623,040 | 0.000523 | 0.000842 |
| Uranus | 1,420,288 | 0.000345 | 0.000430 |
| Neptune | 1,420,288 | 0.000325 | 0.000381 |
| Pluto | 1,420,288 | 0.000321 | 0.000419 |
| **Total** | **343,522,304** | **0.001755** | **0.003545** |

Earth-Moon barycenter is a reconstruction dependency rather than a geocentric
sky direction, so it is not a row in this angular table. Its generated state is
still checked by the native state validator.

The final ZIP was independently extracted and checked as a user would receive
it: all internal SHA-256 checks passed, `index.opc` reloaded all 561 descriptors,
and 1,122 runtime evaluations covering all 11 stored bodies immediately before
and after every shard boundary completed without a route or coverage failure.

These values measure OPM2 reconstruction against DE441. Final apparent,
topocentric, rise/set, eclipse, or calendar results also depend on time scales,
observer geometry, and the selected correction models.

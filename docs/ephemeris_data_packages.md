# Ephemeris Data Packages

Status: Current  
Last reviewed: 2026-12-09

Taiyin keeps large ephemeris products outside the native library and language
bindings. Small products used by ordinary contemporary calculations remain in
the repository or wrapper wheel; long-range products are independent GitHub
Release assets.

For the compression model rather than a particular release, see
[OPM2: how Taiyin compresses JPL ephemerides](opm2.md).

## Available major-body products

| Product | Delivery | Common coverage | Intended use |
| --- | --- | --- | --- |
| DE441-derived 600-year OPM2 | C++ repository | 1800-01-01 through 2400-01-01 | Contemporary compatibility |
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
totaling **3,587,309 bytes (3.59 MB)**, up from 3.28 MB (+9.5%, OPM2 files only).
The ten non-lunar files were rebuilt from the original JPL polynomial
coefficients with per-body degrees and quantization steps. The lunar file is
byte-for-byte unchanged, as are the source ID (`2`) and coverage grids.
These results apply to this C++ data revision; installed wheels may contain
an earlier bundle.

The reference is the original JPL DE442, not DE441. The geometric run used
1,024 independent interior epochs per segment plus probes around OPM2 and
JPL segment boundaries
(32.9 million body/epoch pairs across all 11 vectors). Another 3.4 million
samples refined the observed peaks. The apparent run used 302,367 TT epochs
per body, spaced 1.3171 days apart, with the same light-time, aberration,
solar deflection and true ecliptic-of-date frame on both routes.
The table uses the DE442 system barycenter for the planetary rows.

| Body | Geometric P99 (mas) | Geometric sampled max (mas) | Apparent mean (mas) | Apparent sampled max (mas) |
| --- | ---: | ---: | ---: | ---: |
| Sun | 0.068 | 0.102 | 0.028 | 0.100 |
| Moon | 0.181 | 0.252 | 0.090 | 0.239 |
| Mercury | 0.108 | 0.226 | 0.035 | 0.225 |
| Venus | 0.183 | 0.368 | 0.039 | 0.364 |
| Mars | 0.115 | 0.209 | 0.026 | 0.205 |
| Jupiter | 0.155 | 0.239 | 0.048 | 0.239 |
| Saturn | 0.062 | 0.094 | 0.023 | 0.094 |
| Uranus | 0.046 | 0.074 | 0.018 | 0.074 |
| Neptune | 0.044 | 0.056 | 0.018 | 0.056 |
| Pluto | 0.038 | 0.059 | 0.015 | 0.059 |

On the same samples, Venus's geometric maximum fell from **2.710 to
0.368 mas**, and its maximum velocity-vector error from **2.508 to
0.578 mm/s**. Its largest excess angular change across a segment boundary
fell from **1.176 to 0.126 mas**, after subtracting the motion in the
original DE442 over the same interval. The Earth–Moon barycenter is not a
geocentric sky direction: measured relative to the solar-system barycenter,
its maximum position error fell from **502.2 to 72.2 m**.

Geometric P99 excludes the peak-refinement pass; the sampled maxima include
it. A milliarcsecond (mas) is 0.001 arcseconds. These are reconstruction
errors at the tested epochs, not absolute astrometric accuracy or continuous
error bounds. The [manifest](../data/ephemerides/opm2/major-bodies/de442-full/MANIFEST.json)
records the exact test intervals, aggregate metrics, and file hashes.
The [OPM2 build and verification tools](../tools/opm2/README.md) include the
DE442 release recipe and accept other compatible BSP/template pairs.

## Full-range DE441 download

The full-range archive is named `taiyin-opm2-de441-full-v1.zip`. It is about
85.3 MiB and expands to 87.98 MiB of OPM2 payload plus manifests and the OPC
catalog. It contains 51 approximately 600-year shards and 561 OPM2 files for
the Sun, Moon, Mercury, Venus, Earth-Moon barycenter, Mars, Jupiter, Saturn,
Uranus, Neptune, and Pluto.

Download it from the project [GitHub Releases](https://github.com/RedSC1/taiyin-ephemeris/releases)
page. The separate `.zip.sha256` asset verifies the archive itself; the
`SHA256SUMS` file inside the archive verifies every extracted file.

## Archive layout

```text
taiyin-opm2-de441-full-v1/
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

Point `data_root` at the extracted `opm2` directory. Because its final path
component is `opm2`, the runtime loads `index.opc` first and falls back to a
recursive scan only if the catalog is absent or invalid.

```cpp
taiyin::runtime::EphemerisRuntimeConfig config;
config.data_root = "/data/taiyin-opm2-de441-full-v1/opm2";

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
identity as the bundled 600-year data. DE442-derived OPM2 uses source id `2` and
normally has higher AUTO priority when both products are registered explicitly.
Use a single primary data root when exact route reproducibility matters.

## Full-range validation against DE441

The release workflow validates each of the 51 shards independently. Every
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

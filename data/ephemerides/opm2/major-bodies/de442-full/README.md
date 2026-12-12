# DE442 full-coverage major-body OPM2 package

This is the packaged major-body OPM2 product rebuilt from JPL DE442. It uses
one segment-aligned file per stored vector, rather than calendar-range shards.
The files carry source id `2` (`OPM2_SOURCE_TAIYIN_DE442_REBUILT`), so the
runtime prefers them over the retained prerelease OPM2 product where coverage
overlaps.

The ten non-lunar files were rebuilt from the original JPL polynomials with
per-body coefficient degrees and quantization steps. Their phase-aligned
segment grids and reference models are unchanged. The lunar file was refitted
on its existing grid and frames at degree 32, with 3 cm direct quantization
and no polish. Mercury uses a degree-28 residual and
1/16 of its previous quantization step. The four outer-body updates use
1/4 of their preceding quantization steps, and Uranus also moves from
degree 18 to 22. These four files add 6,524 bytes. The 11 OPM2 files total
**4,093,426 bytes** (about 4.09 MB), excluding the catalog and documentation.

## Coverage

DE442's common source interval is JD 2287184.5 through 2688976.5 (about 1100
years).  Each body keeps only complete source-safe affine segments, so its
individual first and last timestamps are recorded in `MANIFEST.json` and vary
slightly by model.

## Validation

The frozen package was evaluated through the C API against original DE442.
The geometric sweeps cover JD `2289434.5–2687684.5` (TDB) and use 1,024
interior epochs per segment, plus boundary probes and peak refinement. The geocentric
apparent directions were sampled separately at 302,367 TT epochs per body
with the same corrections on the compressed and original routes. Mercury
and the four updated outer bodies were rerun with the same sampling protocol;
the lunar revision repeated all three sweeps across the entire bundle.

Direction errors are **P99 / sampled maximum**, in **mas**. The heliocentric
sampled maximum is 0.201 mas (Jupiter); the geocentric maxima are 0.368 mas
(geometric) and 0.364 mas (apparent), both for Venus.

| Body | Heliocentric geometric | Geocentric geometric | Geocentric apparent |
| --- | ---: | ---: | ---: |
| Sun | — | 0.068 / 0.102 | 0.068 / 0.100 |
| Moon | 0.068 / 0.102 | 0.055 / 0.102 | 0.055 / 0.102 |
| Mercury | 0.013 / 0.024 | 0.092 / 0.148 | 0.092 / 0.146 |
| Venus | 0.028 / 0.047 | 0.183 / 0.368 | 0.183 / 0.364 |
| Earth (reconstructed) | 0.068 / 0.102 | — | — |
| Earth–Moon barycenter | 0.068 / 0.102 | — | — |
| Mars | 0.032 / 0.056 | 0.115 / 0.209 | 0.115 / 0.205 |
| Jupiter | 0.141 / 0.201 | 0.155 / 0.239 | 0.156 / 0.239 |
| Saturn | 0.017 / 0.029 | 0.020 / 0.032 | 0.020 / 0.032 |
| Uranus | 0.013 / 0.022 | 0.013 / 0.023 | 0.013 / 0.023 |
| Neptune | 0.012 / 0.016 | 0.012 / 0.017 | 0.012 / 0.017 |
| Pluto | 0.011 / 0.018 | 0.011 / 0.020 | 0.011 / 0.020 |

The Earth row is reconstructed from the Earth–Moon barycenter and the Moon.
Across all 14,580 lunar segment boundaries the maximum position jump fell
from 0.695 m to 0.239 m; the velocity jump fell from 0.0684 to 0.0170 mm/s.
The geocentric direction of the barycenter is not tabulated; the separate
SSB-to-barycenter position error is **56.290 / 72.236 m**.
The sampling and unrounded direction and velocity metrics are in
[`MANIFEST.json`](MANIFEST.json). These numbers measure reconstruction against
DE442, not absolute astrometric accuracy or a certified continuous maximum.
For velocity and segment-boundary comparisons, see the
[English](../../../../../docs/ephemeris_data_packages.md#bundled-de442-validation)
or [Chinese](../../../../../doc_cn/ephemeris_data_packages.md#随附-de442-精度验证)
data-package guide.

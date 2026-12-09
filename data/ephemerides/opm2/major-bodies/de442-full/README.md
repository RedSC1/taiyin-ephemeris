# DE442 full-coverage major-body OPM2 package

This is the packaged major-body OPM2 product rebuilt from JPL DE442. It uses
one segment-aligned file per stored vector, rather than calendar-range shards.
The files carry source id `2` (`OPM2_SOURCE_TAIYIN_DE442_REBUILT`), so the
runtime prefers them over the retained prerelease OPM2 product where coverage
overlaps.

The ten non-lunar files were rebuilt from the original JPL polynomials with
per-body coefficient degrees and quantization steps. Their phase-aligned
segment grids and reference models are unchanged. The original polished lunar
file was retained byte for byte. The 11 OPM2 files total **3,587,309 bytes**
(about 3.59 MB), excluding the catalog and documentation.

## Coverage

DE442's common source interval is JD 2287184.5 through 2688976.5 (about 1100
years).  Each body keeps only complete source-safe affine segments, so its
individual first and last timestamps are recorded in `MANIFEST.json` and vary
slightly by model.

## Validation

The frozen package was evaluated through the C API against original DE442.
Geometric validation used 1,024 independent interior epochs per segment plus
boundary probes (32.9 million body/epoch pairs), followed by 3.4 million more
points near observed peaks. Geocentric apparent directions were tested
separately at 302,367 TT epochs per body, every 1.3171 days, with identical
corrections on the compressed and original routes. The largest sampled
direction errors were 0.368 mas (geometric) and 0.364 mas (apparent), both
for Venus.

| Body | Geocentric geometric P99 (mas) | Geometric sampled maximum (mas) | Apparent sampled maximum (mas) |
| --- | ---: | ---: | ---: |
| Sun | 0.068 | 0.102 | 0.100 |
| Moon | 0.181 | 0.252 | 0.239 |
| Mercury | 0.108 | 0.226 | 0.225 |
| Venus | 0.183 | 0.368 | 0.364 |
| Mars | 0.115 | 0.209 | 0.205 |
| Jupiter | 0.155 | 0.239 | 0.239 |
| Saturn | 0.062 | 0.094 | 0.094 |
| Uranus | 0.046 | 0.074 | 0.074 |
| Neptune | 0.044 | 0.056 | 0.056 |
| Pluto | 0.038 | 0.059 | 0.059 |

The sampling and unrounded metrics are in [`MANIFEST.json`](MANIFEST.json).
These numbers measure reconstruction against DE442, not absolute astrometric
accuracy or a certified continuous maximum.
For velocity and segment-boundary comparisons, see the
[English](../../../../../docs/ephemeris_data_packages.md#bundled-de442-validation)
or [Chinese](../../../../../doc_cn/ephemeris_data_packages.md#随附-de442-精度验证)
data-package guide.

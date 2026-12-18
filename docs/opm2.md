# OPM2: how Taiyin compresses JPL ephemerides

[中文版](../doc_cn/opm2.md) · [Data packages and accuracy](ephemeris_data_packages.md) · [Rebuild and verification tools](../tools/opm2/README.md)

OPM2 is Taiyin's binary format for packing numerical ephemerides into files
that can be read one segment at a time. An OPM2 file reconstructs a vector
from a source ephemeris such as JPL DE441 or DE442. It is not a new orbital
theory, and it does not store an observer's apparent position. The runtime
builds those results from the underlying vectors and the chosen corrections.

The original OPM note drew on [Peter Kammeyer's work on compressed
ephemerides](https://doi.org/10.1007/BF01229015): subtract a reference shape
where useful, approximate what remains with Chebyshev polynomials, then pack
the quantized coefficients.

## What the file stores

One file describes a target and center, its reference frame and time scale,
and the covered epochs. For the bundled major bodies, the Sun, Earth–Moon
barycenter, Mars and the outer planets are stored relative to the solar-system
barycenter. Mercury and Venus are stored relative to the Sun; the Moon is
stored relative to the Earth. The planetary entries describe the corresponding
DE system barycenters, not a separate center-of-body correction.

| Section | Contents |
| --- | --- |
| `EPHE` | Target and center IDs, frame and time-scale IDs, model, coverage |
| `GRID` | Segment origin, period, first index and count |
| `DOMN` | Padding around each nominal segment for polynomial evaluation |
| `MODL` | Model-specific reference shape and frame parameters, if needed |
| `QNTB` | The actual quantization step for each coefficient degree |
| `RCOF` | The packed signed residual coefficients |

The little-endian fixed header identifies the container, locates the section
table, and carries the source ID used by the router. Runtime behavior comes
from the binary sections, not optional human-readable metadata. The
[C++ reader](../src/opm2.cpp) and [format definitions](../include/taiyin/internal/opm2.h)
are the reference for exact layouts.

## How a position is reconstructed

The reader selects a segment on a regular grid. A mean-perihelion grid uses a
nominal period and phase to line up neighboring orbits well enough to share a
reference shape; the boundaries need not be the exact times of perihelion.
A polynomial may be fitted over a slightly wider interval than the one used
to select the segment. For a nominal segment starting at `t0`, with period
`P` and left/right padding `L` and `R` in days, the evaluation coordinate is:

```text
tau = 2 * ((t - t0) + L) / (P + L + R) - 1
```

The widening gives the fit room around the segment edges. It does not
extend advertised coverage or change which segment owns an epoch. The
reader multiplies each residual integer by its stored quantization step
and evaluates the resulting polynomial. The bit width is chosen per axis
and degree across the segment table, rather than storing every coefficient
as a full-width integer.

The Sun uses direct Cartesian polynomials. Mercury, Venus, and several
other bodies store residuals against a shared shape in a local orbital
frame. The Moon uses a fixed grid and a reference in coefficient space.
The reader reconstructs the native vector and can differentiate the
polynomial for velocity; it does not have to take finite differences of
neighboring positions.

## Why Mercury no longer needs Cheb8

The early OPM prototype had an optional degree-eight Chebyshev **clock
correction**. It moved the nominal segment boundaries toward the
non-uniform times of Mercury's actual perihelia. That was a packing
experiment, separate from the Chebyshev coefficients for position.

Early tests made the clock correction look more necessary than it was.
The generator computed the expanded fitting interval from the binary64
value of `0.01` (1% padding on each side), but the old header stored that
fraction in binary32. The reader got `0.009999999776482582...` back. The
**effective fitting interval** was therefore different at write and read
time: the same epoch mapped to a different `tau` even when the residual
coefficients were unchanged. The field that narrowed to float32 was the
padding fraction, not the nominal Mercury period.

The fix for that old format was to **round to float32 first**, convert the
rounded value back to double for calculation, and use it consistently for
fitting, writing, and verification. There was no need to choose a different
nominal percentage. Once the generator and reader agreed
on the domain, the plain affine grid passed the dense readback test. The
current OPM2 reader uses the stored float64 period and padding fields.
The affine boundary `origin + index * period` uses two binary64 operations,
as in the generator, rather than a fused multiply-add. Consequently a
split-date query near a segment seam has the same segment ownership on
FMA-capable and non-FMA builds.
The bundled Mercury model is `MEAN_APSIS_SHARED_SHAPE_V1` on an
`AFFINE_MEAN_PERIHELION` grid, with no clock correction. It still uses
Chebyshev position residuals.

## Rebuilding and checking accuracy

Older production runs fitted samples and then polished quantized
coefficients. In the updated DE442 bundle, the ten non-lunar residual
tables are refitted directly from the original JPL polynomials and rounded
on a per-body quantization schedule. The existing grids and reference
models are reused; the Moon file is carried over unchanged. The
[rebuild tools](../tools/opm2/README.md) take a matching BSP and template,
plus an optional recipe. They can validate the output through the C API
with the OPM2 and raw SPK routes forced separately.

The [data-package guide](ephemeris_data_packages.md#bundled-de442-validation)
holds the current size, coverage, sample counts, and per-body results. For
example, the bundled DE442 Mercury file reaches a sampled maximum of
**0.226 mas** in geocentric geometric direction relative to the original
DE442, without a clock correction. This is a reconstruction error at the
tested epochs, not an absolute astrometric accuracy or a bound between
samples. Older DE441 results and older Swiss Ephemeris comparisons describe
their own data revisions and test setups, not this bundle.

## Where this note came from

Adapted from Rz Liu (RedSC1), [*OPM: A Compact Deployable Ephemeris
Representation for Major Solar-System Bodies with 600-Year Dense
Validation*](https://zenodo.org/records/20636663), 2026, under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). This technical
note condenses the preprint, updates the format and data workflow, and
corrects the Mercury clock description. The archived preprint and its
figures are not reproduced here.

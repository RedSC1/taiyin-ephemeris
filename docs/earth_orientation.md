# Earth orientation and sidereal time

Select precession and nutation independently. The default remains Vondrák 2011
precession with IAU 2000B nutation. Existing model IDs and ABI layouts do not
change; IAU 2000 precession and IAU 1980 nutation are additional choices.

## Standard pairings

| Precession | Nutation | SOFA / ERFA convention | When to use it |
| --- | --- | --- | --- |
| IAU 1976 | IAU 1980 | `gst94` | Reproduce legacy FK5/J2000-mean-frame results. No modern frame bias is added to that convention. |
| IAU 2000 | IAU 2000A | `gst00a` | Reproduce the IAU 2000 standard, including its frame bias and complementary terms. |
| IAU 2000 | IAU 2000B | `gst00b` | Abbreviated nutation; its published milliarcsecond-level approximation to 2000A is for 1900–2100. |
| IAU 2006 | IAU 2000A | `gst06a` | Modern IAU standard. Apply the P03 adjustment exactly once; do not apply it to IAU 2000A combined with other precession models. |

`ERA` uses split UT1; the equator, equinox and celestial intermediate origin
(CIO) use TT. `GAST = ERA − EO`, where EO is the equation of the origins.
The equinox and CIO routes can thus produce the same terrestrial rotation
without making a different choice of precession or nutation. For IAU 2006/2000A,
EO is evaluated with the standard `s06` locator and the actual bias–precession–
nutation matrix. The older combinations use their specified equinox relations,
re-expressed as EO. The IAU 2000 pairings include the complementary terms; they
are not a correction to paste into every possible model.

The original `gst94` and `gst00b` take just one date; Taiyin can match them by
passing the same numerical date for UT1 and TT. With distinct dates Taiyin
keeps the celestial origin on TT so that the TT-only CIRS and equinox outputs
are consistent. For `gst94` this evaluates the slow
`GMST82(TT) − ERA(TT)` term on TT; relative to
`GMST82(UT1) + EqEq94(TT)`, this changes the sample with
TT−UT1 = 69.1 s by about 0.105 mas. For `gst00b` the split convention is
`GMST00(UT1, TT) + EE00B(TT)`. See the [IAU SOFA time-scale and Earth-attitude
guides](https://www.iausofa.org/cookbooks).

## Mixed and registered models

For Vondrák, Newcomb, and other nonstandard pairings, `s06` is **not** used
as a general locator series. The reference integrates the actual simulated
pole `(X,Y,Z)` using [IERS Conventions (2010), Eq. 5.8](https://iers-conventions.obspm.fr/chapter5.php):

```text
s(t) = s(J2000) − integral [(X dY − Y dX)/(1+Z)]
```

The mean and true paths share their J2000 integration constant. Built-in
standard precessions take it from their conventional mean origin; for the
other precessions the constant is taken from the IAU reference CIO at J2000.
The code integrates using signed spherical triangle areas and step refinement
rather than differentiating the fast nutation numerically.

- For Vondrák, [Eq. 26 and Table 9](https://doi.org/10.1051/0004-6361/201117274)
  supply a **mean-pole predictor** (normalized at J2000 and expressed with the
  sign in Eq. 5.8). The correction is integrated from the frame-biased pole,
  using the 882-century term from the [2012 corrigendum](https://doi.org/10.1051/0004-6361/201117274e).
  Table 9 is not the locator of the full precession–nutation path, and using
  it alone also departs from the direct mean-pole integral at long epochs.
- Mixed built-in models use a cached slow precession integral, the selected
  instantaneous nutation pole and a fast approximation of the nutational
  contribution to `s`: transport to the true pole, principal harmonics for
  the periodic cross contribution, and a secular correction from the main
  lunisolar terms. The harmonic approximation affects the CIO locator only;
  it does **not** replace the chosen nutation matrix. This is a Taiyin
  convention, not a separate IAU standard.
- Registered callbacks use the full numerical integral with thread-local
  checkpoints, not the built-in harmonic approximation. A first distant
  query costs more. The callback must return a smooth orthogonal frame over
  the integration interval from J2000, without crossing the CIO coordinate
  singularity at the south pole. There is no general error bound for arbitrary
  or rapidly varying callbacks. Register a new model entry when the model
  changes so cached values are invalidated. If the requested path cannot
  be evaluated, Taiyin does not substitute another precession or nutation.

## Validation and useful ranges

The standard pairings match independent ERFA at the seven comparison
epochs, within the test tolerance of 0.001 mas. The largest element-wise
difference in the corresponding true-equator matrices is below 4e−16.
Sampling several millennia on either side of J2000 verifies implementation,
not the physical validity of short-term precession or nutation polynomial
extrapolation. IAU 2006 is appropriate near the modern epoch; Newcomb
and IAU 1976 are primarily for legacy-model reproducibility.

For Vondrák 2011, the paper's ±200,000-year range describes **precession**.
Tests across that range cover the mean CIO locator and algebraic
equinox/CIO rotation closure. They do not make a 200,000-year claim for
nutation, UT1, or physical sky positions. At long historical and future
epochs, errors in those inputs can dominate.

| Vondrák mixed pair | At ±24.27 Julian years | Deeper sampled epochs | Largest locator difference there |
| --- | ---: | ---: | ---: |
| IAU 1980 | 0.011 mas | ±2,000.27 y | 0.419 mas |
| IAU 2000A | 0.015 mas | ±250.27 y | 0.045 mas |
| IAU 2000B | 0.015 mas | ±2,000.27 y | 0.630 mas |

These differences are versus the numerical integral of the **same** selected
pole, at the stated test points, not interval-wide error bounds or
observational errors. Halving the quadrature-panel duration from 4 days to
2 days changed the deep reference samples by less than 0.000002 mas.
The IAU 1976, Newcomb, and IAU 2006 mixtures with 2000B also stayed within
0.632 mas at the sampled ±2,000.27 y epochs. This is not a recommendation to
extrapolate those precessions.
A separately registered synthetic circular pole has a known closed-form
integral; it verifies both GMST and GAST, and the GAST rate, across a
nonmonotonic series of dates spanning −150 to +100 years.

## Numerical changes and reproduction

The previous GAST path projected an IAU 2006 mean origin into the selected
equator and approximated the equinox correction with
`dpsi * cos(true_obliquity)`. The previous CIO route used IAU 2006/2000A even
when a different pairing had been selected. Code that compared tightly
pinned local coordinates, rise/set times, house angles, or Greenwich hour
angles can therefore see different numbers without changing its options.
At the three ERFA comparison epochs within 25 Julian years of J2000, the
largest IAU 2006/2000A GAST error went from 2.32 mas to no difference at
the printed precision. The more distant comparisons check the formulas,
not the long-term accuracy of IAU 2006.
For the default model, the largest GAST difference from the integrated
reference at ±24.27 and ±2,000.27 y decreased from 8.36 to 0.631 mas. These
are point samples, not accuracy statements for the corresponding epochs.

On a local macOS arm64 Release build, the GAST-only microbenchmark gave:

| Pair | Changing TT before | Changing TT after | Repeating exact TT after |
| --- | ---: | ---: | ---: |
| Vondrák / 2000B | 0.6–0.7 µs | about 0.9 µs | below 0.1 µs |
| IAU 2006 / 2000A | 9–10 µs | about 10 µs | below 0.1 µs |
| IAU 1976 / 1980 | — | about 1 µs | — |
| IAU 2000 / 2000A | — | about 10 µs | — |
| IAU 2000 / 2000B | — | about 0.6 µs | — |

Those are not complete planet, house, or event timings. The repeated case
reuses the selected celestial frame but still evaluates ERA from its input
UT1. A cold Vondrák query 200,000 years before J2000 took a few milliseconds
to seed its mean-pole checkpoint; that work is not repeated for nearby dates.

The built-in CTest `earth_orientation` includes published ERFA fixtures and
the model-consistency checks. To compare with a separately built ERFA
(e.g. v2.0.1), set `ERFA_INCLUDE` and `ERFA_LIB` to that build's headers and
static library, then run from the repository root:

```sh
c++ -std=c++11 -O3 -DTAIYIN_TEST_EXTERNAL_ERFA \
  -I include -I src -I "$ERFA_INCLUDE" tests/test_earth_orientation.cpp \
  build/libtaiyin_ephemeris.a "$ERFA_LIB" -o /tmp/taiyin-orientation-test
/tmp/taiyin-orientation-test --deep
```

`benchmark/taiyin_earth_orientation_bench.cpp` can be linked against the old
and new static cores with the same ERFA library. Define
`TAIYIN_BENCH_LOCATOR_REFERENCE` (and add `-I src`) only for the new core to
also emit the independently integrated default-model reference angles.

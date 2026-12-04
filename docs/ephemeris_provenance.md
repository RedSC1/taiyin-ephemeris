# Built-in ephemeris coefficient provenance

This note identifies the inputs and generated files used by Taiyin's built-in
planetary and lunar models. Full upstream coefficient packages and the DE441
BSP used for fitting are not included. Prebuilt OPM2 products are separate and
carry their own source metadata. See the accompanying `NOTICE` for attribution.

## ELP/MPP02 lunar model

The frequency basis comes from the DE405-constant variant (`icor=1`) of
ELP/MPP02. The ELP theory was developed by Michelle Chapront-Touzé and Jean
Chapront; the [ELP/MPP02 revision](https://www.aanda.org/articles/aa/pdf/2003/23/aa3101.pdf)
by Jean Chapront and Gérard Francou incorporates P. Bidart's MPP01 planetary
perturbations (DOI: `10.1051/0004-6361:20030529`).

- Publisher: SYRTE, Paris Observatory. The six inputs were `ELP_MAIN.S1`,
  `ELP_MAIN.S2`, `ELP_MAIN.S3`, `ELP_PERT.S1`, `ELP_PERT.S2`, and `ELP_PERT.S3`.
  They were originally published in the directory
  `ftp://cyrano-se.obspm.fr/pub/2_lunar_solutions/2_elpmpp02/`.
- The older compact fit used a 35,901-term intermediate conversion
  (`elpmpp02_data.js`, revision `6453eaa83a28537528acdf9e2ec4e98db94784ef`,
  SHA-256 `e1fe9e6f9487d05a7dd70eb01edf74d59334147aa253a62d9ec1f2676a12248d`).
  It retained 1,175 phase terms before fitting a sparse DE441 residual. Its fit
  artifact SHA-256 is `9cf1c94126c3a3d031546cd68da3474f99ba74a33d95661875252b4c16ce10ea`,
  recorded in `src/legacy/compact_primary_coefficients.inc`.
- The current long-range model, in `src/internal/long_range_lbr_coefficients.inc`,
  uses the ELP/MPP02-derived basis with 1,241 folded terms and 763 shared phase
  arguments. It was imported from the same frozen composite payload as the
  planetary model below. The older fit's checksum does not identify this table.

## VSOP2013 and TOP2013 planetary models

- Mercury, Venus, physical Earth, and Mars use offline conversions of the
  [VSOP2013 elliptic-element solutions](https://ftp.imcce.fr/pub/ephem/planets/vsop2013/solution/)
  (`VSOP2013p1.dat` through `VSOP2013p4.dat`). The third solution describes
  the Earth–Moon barycenter; the Earth table incorporates the lunar offset
  during generation and returns the physical geocenter.
- Jupiter, Saturn, Uranus, and Neptune use selected terms from the
  [TOP2013 L/B/R tables](https://ftp.imcce.fr/pub/ephem/planets/top2013/)
  (`TOP2013LBR.dat`).
- The conversion expresses the series in a common harmonic basis, folds in
  fitted DE441 residual terms, and records the transformation from the
  source frame to the mean J2000 ecliptic frame. The generated C++ table
  contains 8,697 planetary terms in 209 groups.

| IMCCE source file | SHA-256 |
| --- | --- |
| `VSOP2013p1.dat` | `5f23200176fbf5375f0601743cc1fcc743c3dbec86364a6615b1c98a5ba66a2f` |
| `VSOP2013p2.dat` | `1c79c368f8ba68ed5bf98468bb7c4188421fee8a8555e0d42aa313daae8e22f6` |
| `VSOP2013p3.dat` | `5f620e683e620e011ea3468ecadea0332094e0c22e208c06860bc2e16ddc4a76` |
| `VSOP2013p4.dat` | `6ff5680e11a24740ae452a0c9d9dbcd047af5d3653a4f1289209c52fc4767e1e` |
| `TOP2013LBR.dat` | `1cff6f0eedbe7d1907d3f8a13c2fe0254ebe2cd72d5519fa625457c12151dea0` |

The checked-in C++ artifact records the source revision
`98cb7a07db154dd779815699af7b8ee4dca8674a` and the normalized composite
payload SHA-256 `b316fc96f64835c4002b5888c5058b8f2d5e66ee8001103fd8bdd6a6f1f9fc39`.
That digest identifies the intermediate payload, including the imported
lunar model, not the original distributions or the emitted C++ file.

## Upstream terms

The recorded ELP/MPP02 release material identifies the authors and their
publications but does not document explicit terms for redistributing the
derived coefficients. IMCCE publishes its [data-use and reproduction
conditions](https://www.imcce.fr/mentions-legales); the project has not
confirmed which terms apply to redistribution of its derived VSOP2013 and
TOP2013 coefficients. This provenance record is not a grant of rights in the
source tables or their contributions to the fitted models.

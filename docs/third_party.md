# Third-party software and data

Status: Current

Taiyin combines original project code with third-party source, published
astronomical models, generated datasets, and external reference results. This
page is a practical overview for users and integrators. See
[`NOTICE`](../NOTICE) for acknowledgments and [`LICENSE`](../LICENSE) for
Taiyin's original work. Third-party terms are retained in the source files,
[`LICENSES/`](../LICENSES/), and the documentation beside each data product.
CMake installations and CPack archives put the full software notices in
`share/doc/taiyin/LICENSES/` by default.

## Software and algorithm sources

| Component | Use in Taiyin | Location and terms |
| --- | --- | --- |
| ERFA / IAU SOFA | A focused subset of CIRS and astrometry routines | [`src/internal/erfa_cirs_subset.cpp`](../src/internal/erfa_cirs_subset.cpp) retains the ERFA/SOFA notices and BSD-3-Clause redistribution terms. |
| miniz | ZIP/deflate support used by runtime data containers | The split C sources in [`src/third_party/miniz/`](../src/third_party/miniz/) retain MIT notices; `miniz.c` also retains the complete upstream Unlicense/public-domain dedication. |
| Astronomy Engine | Compact L1.2 Galilean-moon coefficient subset | [`src/third_party/astronomy_engine/`](../src/third_party/astronomy_engine/) retains the adapted subset and Don Cross's MIT license. Taiyin supplies its own differentiated state evaluation and frame integration. |
| toml11 | Parser for Ziwei rule resources | The bundled v4.4.0 header has its [MIT license](../ziwei_astrology/third_party/toml11/LICENSE) alongside it. |
| Dart ziwei_core | Source of the bundled default Ziwei lookup tables | The [rule resources](../ziwei_astrology/rules/) credit the 0.13.0 defaults; the [original MIT notice](../LICENSES/ziwei-core.txt) is retained. |
| Shouxing Astronomical Calendar (sxwnl) | Archived eclipse implementations, Chinese-calendar behavior references, and regression oracles | Archived source is isolated under [`legacy/sxwnl/`](../legacy/sxwnl/) and is not linked into the production runtime. Full attribution and the upstream source statement are retained in [`NOTICE`](../NOTICE). |

Taiyin previously adapted selected sxwnl solar- and lunar-eclipse geometry.
Those ports and their frozen route/oracle material are now archived under
`legacy/sxwnl/` for comparison only. Production eclipse and occultation code
uses Taiyin's independently maintained three-dimensional shadow,
ellipsoid-intersection, route, and local-observer geometry. The Chinese
calendar uses independently implemented winter-solstice-year and
no-principal-term rules, with sxwnl retained as one behavioral oracle; its
historical China profile includes fixed civil-day results generated from
sxwnl/SSQ. Some calendar and eclipse regression fixtures likewise retain
sxwnl results.

## Astronomical models and fitting references

| Source | Use in Taiyin | Distribution note |
| --- | --- | --- |
| VSOP2013 | Theory source for the Mercury, Venus, physical-Earth, and Mars L/B/R tables | The runtime contains offline-converted, selected, and DE441-calibrated final coefficients, not the complete upstream distribution. |
| TOP2013 | Theory source for the Jupiter, Saturn, Uranus, and Neptune L/B/R tables | The runtime contains selected and DE441-calibrated final coefficients derived from the published L/B/R tables. |
| ELP/MPP02 lunar theory | Frequency basis for the built-in global lunar model | The runtime contains 1,241 folded terms using 763 shared arguments derived from the DE405-constant-set ELP/MPP02 tables. The complete ELP table is a regeneration input and is not bundled. |
| NASA/JPL DE441 | Fit and validation reference for the lunar and planetary semi-analytical models, event seed models, and packaged ephemerides | DE441 BSP files are not bundled. Generated Taiyin coefficients and data products are distributed instead. |

Taiyin attributes the official VSOP2013 and TOP2013 coefficient data under
[Licence Ouverte 2.0](https://www.data.gouv.fr/pages/legal/licences/etalab-2-0),
following the [SE-OP data terms](https://seop.obspm.fr/en/terms/). Taiyin
converts the source tables into a common `T^n A cos(phase + frequency*T)`
representation and adds separately fitted DE441 residuals. See the
[provenance record](ephemeris_provenance.md#vsop2013-and-top2013-planetary-models)
for the source files and dates, and the
[semi-analytical ephemeris notes](semi_analytic_ephemeris.md) for validation.

The ELP lunar theory was developed by Michelle Chapront-Touzé and Jean
Chapront. ELP/MPP02 is the revision by Jean Chapront and Gérard Francou and
incorporates the MPP01 planetary perturbations by P. Bidart. The revision is
described in *The lunar theory ELP revisited. Introduction of new planetary
perturbations*, Astronomy & Astrophysics 404 (2003), 735–742,
doi:10.1051/0004-6361:20030529.

The 35,901-term candidate pool was converted in DE405 mode from the published
`ELP_MAIN.S1`–`S3` and `ELP_PERT.S1`–`S3` files. See the
[coefficient provenance record](ephemeris_provenance.md) for the input
identities, checksums, and transformations for both the lunar and planetary
tables. The ELP/MPP02-derived lunar tables retain upstream attribution and
are isolated in separate files. Their redistribution terms have not been
confirmed, and a replacement series is planned. The complete upstream
packages are not bundled. Regeneration and validation tooling that reads
JPL BSP files uses optional Python packages
such as NumPy, jplephem, and PyERFA; none is a runtime dependency or part of
the public source snapshot.

## Packaged and optional data

| Product | Upstream source | Local provenance |
| --- | --- | --- |
| Major-body, satellite-center-of-body, and asteroid OPM2 products | NASA/JPL planetary, satellite, asteroid SPK/Horizons data, with documented self-integrated extensions for some long-range asteroid intervals | [`data/ephemerides/opm2/`](../data/ephemerides/opm2/) README and `MANIFEST.json` files |
| Kepler/TKC1 small-body packs | NASA/JPL Small-Body Database Query API | [`data/kepler/sbdb/manifest.json`](../data/kepler/sbdb/manifest.json) |
| TSC1 star catalogs | Gaia DR3, ESA Hipparcos, Yale Bright Star Catalogue/BSC5, project-maintained special directions, and the Stellarium sky-cultures Chinese/western line-star selection and names (CC BY-SA) | [`tsc1_v1_known_limitations.md`](tsc1_v1_known_limitations.md) describes the source priority and record counts; [`data/stars/catalogs/lite/required_stars.json`](../data/stars/catalogs/lite/required_stars.json) pins the Stellarium source revision. |
| TLL1 lunar-limb table | SELENE (Kaguya) LALT global topography from the SELENE Data Archive at ISAS/JAXA | [`data/lunar-limb/README.md`](../data/lunar-limb/README.md) contains the source product, requested acknowledgment, generation method, and checksum. |
| Embedded Earth-orientation data | IERS 20 C04 and published TAI−UTC history for built-in ΔT control points; IERS Rapid Service/Prediction Center at USNO for the separate compressed `finals2000A.all` snapshot | [`NOTICE`](../NOTICE) records both sources. |

OPM2, TKC1, TSC1, and TLL1 are Taiyin runtime formats. Converting source data
into one of these formats does not replace the source provider's terms. When a
data pack is redistributed, keep its adjacent README and manifest metadata
with it.

## External validation references

The test suite and technical documentation also compare selected results with
NASA eclipse/transit catalogs, JPL Horizons, Purple Mountain Observatory
tables, Swiss Ephemeris, SOFA/ERFA, and sxwnl. These are reference results and
behavioral oracles; they are not additional runtime dependencies unless a test
explicitly enables the corresponding external program or dataset.

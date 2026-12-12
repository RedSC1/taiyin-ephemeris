# OPM2 rebuild and verification tools

These are offline tools for rebuilding OPM2 residuals directly from JPL Type-2
SPK polynomials and measuring compression error through the Taiyin C API.
They are not Python bindings, a C++ build dependency, or a kernel downloader.
DE442 is a release recipe, not a restriction of the tool.

## Reproduce the bundled DE442 data

From the repository root, install the pinned dependencies in a Python
3.10–3.12 environment and supply the full original `de442.bsp` locally:

```sh
python -m pip install -r tools/opm2/requirements.txt

OPENBLAS_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 \
  python tools/opm2/rebuild.py \
    --spk /path/to/de442.bsp --recipe tools/opm2/de442.json \
    --output /path/to/new-de442 --check-byte-identical
```

The reconstruction uses the bundled OPM2 files as **templates**, not as a source
of residual coefficients. Segment grids, frames, source IDs, and the planetary
reference shapes are retained. All eleven residual tables are recomputed from
the BSP. The lunar recipe fits 32nd-degree geocentric positions on the existing
padded grid, recomputes the shared lunar reference coefficients, and directly
quantizes the residuals at 3 cm without polish. This does not build the
grid/frame models from scratch. The
[release manifest](../../data/ephemerides/opm2/major-bodies/de442-full/MANIFEST.json)
gives the expected hashes. `BUILD.json` records the result for each file.
Floating-point libraries can affect rounding at exact half-steps, so use the
hash check for exact reproduction and the verifier to assess any differences.

## Use another kernel

Supply an existing OPM2 template directory matching the kernel, and omit the
DE442 recipe. For example, re-fit the 600-year DE441 bundle:

```sh
python tools/opm2/rebuild.py \
  --spk /path/to/de441.bsp \
  --template data/ephemerides/opm2/major-bodies/600y \
  --output /path/to/new-de441
```

Without a recipe, the tool uses the existing degree and quantization schedule
and copies the Moon vector (target 301). `--body venus` rebuilds only that vector,
for local iteration. For custom settings, pass a JSON recipe. For one template
file named `venus.opm2`, this recipe fits degree 36 with a finer quantization
schedule based on the template:

```json
{
  "bodies": {
    "venus": {"residual_degree": 36, "projection_degree": 40, "step_multiplier": 0.5}
  }
}
```

If supplied, `bodies` must list the files in the template; `--body` can still
select a subset to rebuild. `projection_degree` controls the redundant
projection used before truncation to the residual degree. New coefficients use
the last template step when the residual degree increases. To refit the Moon
at its original degree, set `"copy": false` for the lunar entry. To use the
direct lunar position fit, also specify `"fit_method": "lunar_position_fit"`,
`residual_degree`, and an absolute `quantization_km` step.
`original_step_multiplier` in the DE442 recipe is historical metadata: those
steps are already encoded in the release template and are not multiplied again.

The builder supports the uncorrected affine grids and Cartesian reference
models used by the shipped planetary bundles, with SSB-relative,
Sun-relative, and Earth-to-Moon vectors. It does not infer arbitrary satellite
routes or turn an arbitrary SPK into template models. It takes one BSP containing
all required edges over the template span; multiple records or Type-2 blocks
within the file are supported. An OPM2 source ID is preserved, so use templates
with the correct source identity for the matching BSP.

## Verify a bundle

The native verification adapter builds on macOS or Linux with a C compiler.
Build the C API once from the same checkout:

```sh
cmake -S . -B build-opm-verify -DCMAKE_BUILD_TYPE=Release -DTAIYIN_BUILD_MODULAR_C_API=OFF
cmake --build build-opm-verify --target taiyin_c --parallel

python tools/opm2/validate.py \
  --spk /path/to/de442.bsp --recipe tools/opm2/de442.json \
  --bundle /path/to/new-de442 --output /path/to/new-de442-report \
  --library build-opm-verify/libtaiyin.dylib
```

On Linux use `libtaiyin.so`. The validator forces the OPM2 and SPK routes with
no built-in fallback and writes `VALIDATION.json`. It reports geocentric
geometric direction and velocity errors, probes segment boundaries, and
measures apparent directions with the same corrections on both routes. The
Earth–Moon barycenter is compared relative to the SSB, in metres.

Use `--baseline /path/to/previous-bundle` to evaluate an earlier bundle on the
same samples, including the fine sweep around peaks found in either product.
Use `--window START END --nodes 16 --no-peak-refinement` for a quick check.
`--mode heliocentric` runs the same sampling scheme with the Sun as the origin,
reporting direction and velocity-vector errors under the `heliocentric` key
in `VALIDATION.json`. The Sun has no direction from itself and is omitted.
When the Earth–Moon barycenter and Moon are present, the default sweep also
includes the reconstructed Earth (or select it with `--body earth`). To
reproduce both sets of tables, run the default geocentric validation and the
heliocentric validation separately, with different output directories.
`--mode native` can verify individual stored vectors without the rest of a
geocentric bundle. Validation copies the OPM2 inputs and refuses an output
directory that already exists. Raw BSP files are read locally; no downloads or
repository writes are performed.

See the [release accuracy report](../../docs/ephemeris_data_packages.md#bundled-de442-validation)
for the reference numbers, their interpretation, and coverage.

## License and provenance

The build and verification tools follow the repository license. The OPM2
container and frame helpers in `codec.py` and `opm2_format.py` were adapted
from RedSC1's `opm-python-demo` reference code (revision `10d216c`, plus the
local source-ID-preserving writer fix). The original Apache-2.0 terms for
that code are retained in [LICENSE-APACHE](LICENSE-APACHE). JPL kernels and
Python dependencies are separate inputs under their own terms. The old demo
paper, figures, experiments, and binaries are not part of these tools.

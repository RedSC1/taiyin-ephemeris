#!/usr/bin/env python3
"""Refit an affine OPM2 bundle from the original JPL Type-2 SPK polynomials."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil

from jplephem.spk import SPK
import numpy as np

import codec
import fit
import lunar
import opm2_format as fmt
from common import (
    BUNDLED, DE442_RECIPE, bundle_files, check_spk, digest, fresh_output, read_recipe,
)


def rebuild(source, target, kernel, recipe, rule):
    if rule.get("fit_method") == "lunar_position_fit":
        old = codec.read_opm2(source)
        degree, step = rule.get("residual_degree"), rule.get("quantization_km")
        if (old.ephe.frame_id != 1 or old.ephe.time_scale_id != 1 or old.grid.correction_kind != 0
                or type(degree) is not int or not 1 <= degree <= 128
                or type(step) not in (int, float) or not np.isfinite(step) or step <= 0):
            raise ValueError(f"{source}: invalid lunar fitting grid, degree, or quantization")
        return lunar.rebuild(source, target, kernel, old, degree, step)
    template = fit.Template(source, recipe.get("fit_grid_arithmetic", "fused"),
                            rule.get("reference_padding_degree"))
    old = template.model
    eph = old.ephe
    if eph.frame_id != 1 or eph.time_scale_id != 1 or old.grid.correction_kind != 0:
        raise ValueError(f"{source}: fitting requires the uncorrected TDB affine grid and frame ID 1")
    if (eph.body_id, eph.center_id) == (301, 399):
        keys = [(3, 301), (3, 399)]
    elif eph.center_id in (0, 10):
        keys = [(0, eph.body_id)] + ([(0, 10)] if eph.center_id == 10 else [])
    else:
        raise ValueError(f"{source}: expected an SSB-, Sun-, or Earth-to-Moon vector")
    raw = {key: fit.Source(kernel, *key) for key in keys}
    degree = rule.get("residual_degree", len(old.quant_steps) - 1)
    projection = rule.get("projection_degree", degree)
    multiplier = rule.get("step_multiplier", 1.0)
    if not isinstance(degree, int) or not isinstance(projection, int) or not 0 <= degree <= projection <= 128:
        raise ValueError(f"{source}: invalid residual/projection degree")
    if not np.isfinite(multiplier) or multiplier <= 0:
        raise ValueError(f"{source}: invalid quantization step multiplier")
    count = degree + 1
    if old.lunar_coeff_ref and count != len(old.quant_steps):
        raise ValueError(f"{source}: changing the Moon model's degree is not supported")
    steps = np.pad(old.quant_steps[:count], (0, max(0, count - len(old.quant_steps))), mode="edge")
    steps *= multiplier
    if not np.isfinite(steps).all() or (steps <= 0).any():
        raise ValueError(f"{source}: invalid quantization step table")
    q = fit.fit_coefficients(template, raw, projection, steps)
    payload = codec.build_rcof_section_from_qcoeffs(q, fit.widths_for(q))
    replacements = {fmt.SEC_RCOF: payload}
    if not np.array_equal(steps, old.quant_steps):
        replacements[fmt.SEC_QNTB] = fmt.QNTB_HEADER_V1_STRUCT.pack(
            3, count, fmt.QNTB_SHARED_AXIS_STEPS
        ) + steps.astype("<f8").tobytes()
        if fmt.SEC_META in old.sections:
            metadata = json.loads(fmt.section_bytes(source.read_bytes(), old.sections, fmt.SEC_META))
            for key in ("polish", "fit_validation_arcsec"):
                metadata.pop(key, None)
            metadata.update(residual_degree=degree, provenance="JPL coefficient-domain refit")
            replacements[fmt.SEC_META] = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode()
    codec.write_opm2_with_replaced_sections(target, old, replacements)
    reopened = codec.read_opm2(target)
    if not np.array_equal(reopened.qcoeffs, q):
        raise RuntimeError(f"{target}: packed residuals failed round-trip")
    if (reopened.header.reserved != old.header.reserved
            or (reopened.ephe, reopened.grid, reopened.domain) != (old.ephe, old.grid, old.domain)
            or not np.array_equal(reopened.quant_steps, steps)):
        raise RuntimeError(f"{target}: packing changed the source ID or model coverage")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--spk", type=Path, required=True, help="local JPL Type-2 BSP matching the template")
    parser.add_argument("--template", type=Path,
                        help="OPM2 bundle supplying the grids, references, and quantization schedules; "
                             "defaults to the bundled data for de442.json")
    parser.add_argument("--recipe", type=Path,
                        help="optional JSON rules; use de442.json to reproduce the bundled release")
    parser.add_argument("--output", type=Path, required=True, help="new, separate output directory")
    parser.add_argument("--body", action="append",
                        help="rebuild only the selected vector(s), for development")
    parser.add_argument("--check-byte-identical", action="store_true",
                        help="return a failure if any rebuilt file differs from the template")
    args = parser.parse_args()
    try:
        recipe = read_recipe(args.recipe)
        source_root = args.template
        if source_root is None:
            if args.recipe is None or args.recipe.resolve() != DE442_RECIPE:
                raise ValueError("--template is required unless using the shipped de442.json")
            source_root = BUNDLED
        spk_sha256 = check_spk(args.spk, recipe)
        files = bundle_files(source_root, recipe)
        names = list(dict.fromkeys(args.body or files))
        if not set(names) <= files.keys():
            raise ValueError("--body must match a filename stem in the template directory")
        hashes = {name: digest(files[name]) for name in names}
        out = fresh_output(args.output, source_root, args.spk)
        report = {"source": recipe.get("label", "JPL SPK"), "spk_sha256": spk_sha256,
                  "recipe_sha256": digest(args.recipe) if args.recipe else None,
                  "bodies": {}}
        with SPK.open(str(args.spk)) as kernel:
            for name in names:
                source = files[name]
                target = out / source.name
                rule = recipe.get("bodies", {}).get(name, {})
                data = source.read_bytes()
                header = fmt.parse_header(data)
                if header.reserved != recipe.get("source_id", header.reserved):
                    raise ValueError(f"{source}: mismatched source ID")
                sections = fmt.section_map(fmt.parse_section_table(data, header))
                ephe = codec.parse_ephe(fmt.section_bytes(data, sections, fmt.SEC_EPHE))
                if rule.get("copy", ephe.body_id == 301):
                    shutil.copyfile(source, target)
                else:
                    rebuild(source, target, kernel, recipe, rule)
                if digest(source) != hashes[name]:
                    raise RuntimeError(f"template changed during rebuild: {source}")
                sha = digest(target)
                report["bodies"][name] = {
                    "file": target.name, "size_bytes": target.stat().st_size, "source_id": header.reserved,
                    "sha256": sha, "template_sha256": hashes[name],
                    "byte_identical": sha == hashes[name],
                }
                print(f"{name}: {target.stat().st_size:,} bytes; "
                      f"{'identical' if sha == hashes[name] else 'differs from template'}", flush=True)
        (out / "BUILD.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, RuntimeError) as error:
        parser.exit(1, f"error: {error}\n")
    if args.check_byte_identical and not all(x["byte_identical"] for x in report["bodies"].values()):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

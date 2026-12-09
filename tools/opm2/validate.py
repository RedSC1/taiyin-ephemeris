#!/usr/bin/env python3
"""Measure OPM2 compression error with an independent SPK and the Taiyin C ABI."""
from __future__ import annotations

import argparse
from concurrent.futures import ProcessPoolExecutor, as_completed
import json
from pathlib import Path
import shutil
import subprocess

import numpy as np

import codec
from common import bundle_files, check_spk, digest, fresh_output, read_recipe
from dense import PHASE, eval_body
from fit import align_starts, angles, pstats
from probe import compile_probe, load_geometric, load_tt


def tt_epochs(lo, hi, step, anchor):
    first = int(np.ceil((lo + 1 - anchor) / step))
    last = int(np.floor((hi - 1 - anchor) / step))
    epochs = anchor + step * np.arange(first, last + 1)
    if not len(epochs):
        raise ValueError("validation interval is too short for the apparent grid")
    return epochs


def apparent_error(shared, spk, copies, epochs, targets):
    evaluate = load_tt(shared)
    ids = list(targets.values())
    truth = evaluate(spk, epochs, ids, 2, 1)  # SPK only; light-time, aberration, solar deflection.
    result = {}
    for label, directory in copies.items():
        actual = evaluate(directory, epochs, ids, 1, 1)  # OPM2 only, same corrections.
        report = result[label] = {}
        for i, name in enumerate(targets):
            error = angles(actual[:, i], truth[:, i])
            report[name] = {**pstats(error), "mean": float(np.mean(error)),
                            "max_jd_tt": float(epochs[np.argmax(error)])}
    return result


def prepare_specs(files, selected, mode, arithmetic, source_id=None):
    from types import SimpleNamespace
    models = {}
    by_target = {}
    for name, path in files.items():
        model = codec.read_opm2(path)
        if source_id is not None and model.header.reserved != source_id:
            raise ValueError(f"{path}: source ID does not match the selected recipe")
        if model.ephe.body_id in by_target:
            raise ValueError("validation requires one file per target ID")
        bounds = np.array([codec.segment_bounds(model.grid, i) for i in range(model.grid.segment_count)])
        grid = SimpleNamespace(model=model, bounds=bounds, edges=np.r_[bounds[:, 0], bounds[-1, 1]])
        align_starts(grid, arithmetic)
        models[name] = (model.ephe, grid.edges)
        by_target[model.ephe.body_id] = name
    derive_earth = mode == "heliocentric" and 399 not in by_target and {3, 301} <= by_target.keys()
    if selected is None:
        selected = [name for name, (eph, _) in models.items()
                    if mode != "heliocentric" or eph.body_id != 10]
        if derive_earth and "earth" not in models:
            selected.append("earth")
    for name in selected:
        if derive_earth and name == "earth" and name not in models:
            continue
        if name not in models:
            raise ValueError(f"no bundle file for {name!r}")
    if mode == "heliocentric" and 10 not in by_target:
        raise ValueError("heliocentric validation requires a Sun vector in the bundle")
    if mode not in ("native", "heliocentric") and ({3, 10, 301} - by_target.keys()):
        raise ValueError("geocentric validation needs Sun, Earth–Moon barycenter, and Moon; use --mode native for individual vectors")
    lo = max(e.coverage_start_jd for e, _ in models.values())
    hi = min(e.coverage_end_jd for e, _ in models.values())
    requests = []
    for name in selected:
        if mode == "heliocentric" and name == "earth" and name not in models:
            # The derived geocenter uses the EMB's grid and the Moon's
            # boundaries as first-class probes.
            deps = [models[by_target[target]][1] for target in (3, 301, 10)]
            requests.append((name, 399, 10, deps))
            continue
        eph, edges = models[name]
        deps = [edges]
        if mode == "heliocentric":
            if eph.body_id == 10:
                raise ValueError("the Sun has no heliocentric direction")
            center = 10
            if eph.center_id != 10:
                deps.append(models[by_target[10]][1])
            if eph.body_id == 301:
                if 3 not in by_target:
                    raise ValueError("heliocentric lunar validation requires an Earth–Moon barycenter vector")
                deps.append(models[by_target[3]][1])
        elif mode == "native":
            center = eph.center_id
        else:
            center = 0 if eph.body_id == 3 else 399
        if mode not in ("native", "heliocentric") and center == 399 and eph.body_id != 301:
            deps.extend(models[by_target[target]][1] for target in (3, 301))
            if eph.center_id == 10:
                deps.append(models[by_target[10]][1])
        requests.append((name, eph.body_id, center, deps))
    if not requests:
        raise ValueError("no supported targets selected")
    return models, lo, hi, requests


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bundle", required=True, type=Path, help="directory of complete or individual OPM2 files")
    parser.add_argument("--baseline", type=Path, help="optional prior bundle, compared on the same epochs")
    parser.add_argument("--spk", required=True, type=Path, help="matching original JPL Type-2 BSP")
    parser.add_argument("--recipe", type=Path)
    parser.add_argument("--library", required=True, type=Path, help="Taiyin C ABI .so or .dylib")
    parser.add_argument("--cc", default="cc", help="C compiler for the verification adapter")
    parser.add_argument("--output", required=True, type=Path, help="new, separate report directory")
    parser.add_argument("--mode", choices=["both", "geometric", "heliocentric", "apparent", "native"],
                        default="both", help="heliocentric measures geometric directions from the Sun")
    parser.add_argument("--body", action="append", help="restrict to a filename stem (repeatable)")
    parser.add_argument("--window", nargs=2, metavar=("START", "END"), type=float, help="verification JD interval")
    parser.add_argument("--nodes", type=int, default=1024, help="geometric interior nodes per segment")
    parser.add_argument("--no-peak-refinement", action="store_true", help="skip the dense follow-up near peaks")
    parser.add_argument("--workers", type=int, default=2)
    parser.add_argument("--tt-step-days", type=float, default=1.3171)
    args = parser.parse_args()
    try:
        if args.nodes < 1 or args.workers < 1 or not np.isfinite(args.tt_step_days) or args.tt_step_days <= 0:
            raise ValueError("positive nodes, workers and TT step required")
        recipe = read_recipe(args.recipe)
        spk = args.spk.resolve()
        spk_hash = check_spk(spk, recipe)
        files = bundle_files(args.bundle, recipe)
        selected = list(dict.fromkeys(args.body)) if args.body else None
        arithmetic = recipe.get("fit_grid_arithmetic", "fused")
        models, lo, hi, requests = prepare_specs(files, selected, args.mode, arithmetic, recipe.get("source_id"))
        variants = {"candidate": files}
        inputs = [args.bundle, spk]
        if args.baseline:
            baseline = bundle_files(args.baseline, recipe)
            if set(baseline) != set(files):
                raise ValueError("baseline and candidate file sets differ")
            other, l, h, _ = prepare_specs(baseline, selected, args.mode, arithmetic, recipe.get("source_id"))
            for name in models:
                e, edges = models[name]
                b, other_edges = other[name]
                if (e.body_id, e.center_id) != (b.body_id, b.center_id) or not np.array_equal(edges, other_edges):
                    raise ValueError(f"{name}: baseline and candidate must share the same targets and grid")
            lo, hi = max(lo, l), min(hi, h)
            variants = {"baseline": baseline, **variants}
            inputs.append(args.baseline)
        window = args.window or recipe.get("validation_jd_tdb", [lo + .01, hi - .01])
        if len(window) != 2 or not lo <= window[0] < window[1] <= hi:
            raise ValueError("verification interval is outside common OPM2 coverage")
        lo, hi = window
        out = fresh_output(args.output, *inputs)
        shared = compile_probe(out, args.library, args.cc)
        copies, hashes = {}, {}
        for label, paths in variants.items():
            dest = copies[label] = out / label
            dest.mkdir()
            hashes[label] = {}
            for path in paths.values():
                hashes[label][path.name] = digest(path)
                shutil.copyfile(path, dest / path.name)
        report = {"spk_sha256": spk_hash, "opm2_sha256": hashes, "jd_tdb": [lo, hi]}
        if args.mode in ("both", "geometric", "heliocentric", "native"):
            report_key = "heliocentric" if args.mode == "heliocentric" else "geometric"
            geo = report[report_key] = {"interior_nodes": args.nodes, "phase": PHASE, "bodies": {}}
            # Warm the isolated copies before parallel readers touch their catalogs.
            state = load_geometric(shared)
            _, body, center, _ = requests[0]
            for copy in copies.values():
                state(copy, np.array([(lo + hi) / 2]), [body], center)
            with ProcessPoolExecutor(max_workers=args.workers) as pool:
                futures = [pool.submit(
                    eval_body, *request, tuple(copies.values()), shared, spk, lo, hi,
                    args.nodes, tuple(copies), not args.no_peak_refinement,
                    args.mode == "heliocentric" or request[2] == 399,
                ) for request in requests]
                for future in as_completed(futures):
                    name, metrics = future.result()
                    geo["bodies"][name] = metrics
                    print(f"{name}: {metrics['main_count'] + metrics['extra_count']:,} geometric samples", flush=True)
        if args.mode in ("both", "apparent"):
            epochs = tt_epochs(lo, hi, args.tt_step_days, -3027215.5)
            targets = {name: target for name, target, center, _ in requests if center == 399}
            if not targets:
                raise ValueError("at least one sky direction is required for apparent validation")
            report["apparent"] = {"samples_per_body": len(epochs), "step_days": args.tt_step_days,
                                  "jd_tt": [float(epochs[0]), float(epochs[-1])],
                                  "angle_mas": apparent_error(shared, spk, copies, epochs, targets)}
            print(f"apparent: {len(epochs):,} TT epochs per body", flush=True)
        for label, paths in variants.items():
            if any(digest(path) != hashes[label][path.name] or
                   digest(copies[label] / path.name) != hashes[label][path.name] for path in paths.values()):
                raise RuntimeError(f"OPM2 files changed during validation: {label}")
        (out / "VALIDATION.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"error: {error}\n")


if __name__ == "__main__":
    main()

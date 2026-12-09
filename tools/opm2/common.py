"""Inputs shared by the OPM2 builder and verifier."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

from jplephem.spk import SPK


ROOT = Path(__file__).resolve().parents[2]
BUNDLED = ROOT / "data/ephemerides/opm2/major-bodies/de442-full"
DE442_RECIPE = Path(__file__).with_name("de442.json")


def digest(path):
    hasher = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            hasher.update(block)
    return hasher.hexdigest()


def read_recipe(path):
    if path is None:
        return {}
    result = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(result, dict) or not isinstance(result.get("bodies", {}), dict):
        raise ValueError("recipe must be a JSON object with an optional 'bodies' map")
    if any(not isinstance(rule, dict) for rule in result.get("bodies", {}).values()):
        raise ValueError("every body rule must be a JSON object")
    return result


def check_spk(spk, recipe):
    actual = digest(spk)
    if recipe.get("spk_sha256", actual) != actual:
        raise ValueError(f"{spk}: BSP SHA-256 {actual} does not match the selected recipe")
    with SPK.open(str(spk)) as kernel:
        if not kernel.segments:
            raise ValueError(f"{spk}: no SPK segments")
    return actual


def bundle_files(bundle, recipe):
    files = {path.stem: path for path in sorted(bundle.glob("*.opm2")) if path.is_file()}
    if not files:
        raise ValueError(f"{bundle}: no OPM2 files")
    if "bodies" in recipe and set(files) != set(recipe["bodies"]):
        raise ValueError(f"{bundle}: OPM2 filenames do not match the selected recipe")
    if "moon_sha256" in recipe and (
        "moon" not in files or digest(files["moon"]) != recipe["moon_sha256"]
    ):
        raise ValueError(f"{bundle}: unexpected SHA-256 for the preserved Moon file")
    return files


def fresh_output(path, *inputs):
    path = path.resolve()
    for source in (*inputs, BUNDLED):
        source = source.resolve()
        if path == source or source in path.parents:
            raise ValueError(f"output must not be an input or inside input {source}")
    path.mkdir(parents=True, exist_ok=False)
    return path

"""Load the optional C99 verification adapter via ctypes."""
from __future__ import annotations

import ctypes as ct
import os
from pathlib import Path
import subprocess
import sys

import numpy as np

from common import ROOT
from fit import AU_KM


def compile_probe(output, library, compiler):
    if not library.is_file():
        raise ValueError(f"not a Taiyin shared-library file: {library}")
    if sys.platform == "darwin":
        flags = ["-dynamiclib"]
        extension = ".dylib"
    elif sys.platform.startswith("linux"):
        flags = ["-shared", "-fPIC"]
        extension = ".so"
    else:
        raise ValueError("the C ABI verification adapter currently builds on macOS and Linux")
    output = output / ("opm2_probe" + extension)
    subprocess.run([
        compiler, "-std=c99", "-O2", *flags, "-I", str(ROOT / "include"),
        str(Path(__file__).with_name("probe.c")), str(library.resolve()), "-Xlinker",
        "-rpath", "-Xlinker", str(library.resolve().parent), "-o", str(output),
    ], check=True)
    return output


def load(shared, symbol, extra_args, components):
    lib = ct.CDLL(str(shared))
    function = getattr(lib, symbol)
    pdouble = ct.POINTER(ct.c_double)
    function.argtypes = [
        ct.c_char_p, pdouble, ct.c_int, ct.POINTER(ct.c_int), ct.c_int,
        *([ct.c_int] * extra_args), pdouble,
    ]
    function.restype = ct.c_int

    def evaluate(source, jd, targets, *options):
        epochs = np.ascontiguousarray(jd, dtype=np.float64)
        ids = np.ascontiguousarray(targets, dtype=np.int32)
        values = np.empty((len(epochs), len(ids), components))
        rc = function(os.fsencode(source), epochs.ctypes.data_as(pdouble), len(epochs),
                      ids.ctypes.data_as(ct.POINTER(ct.c_int)), len(ids), *options,
                      values.ctypes.data_as(pdouble))
        if rc or not np.isfinite(values).all():
            raise RuntimeError(f"{symbol}: {source}, targets {targets}, status {rc}")
        return values
    return evaluate


def load_geometric(shared):
    evaluate = load(shared, "opm2_geometric_probe", 1, 6)

    def state(source, jd, targets, center):
        return evaluate(source, jd, targets, center) * AU_KM
    return state


def load_tt(shared):
    return load(shared, "opm2_tt_probe", 2, 3)

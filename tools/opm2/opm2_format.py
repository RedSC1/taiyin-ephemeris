# Adapted from RedSC1 opm-python-demo (Apache-2.0).
"""OPM2 chunked container constants and helpers.

OPM2 is intentionally section-oriented: the fixed header only locates the
section table, and model/grid details live in typed sections.
"""
from __future__ import annotations

from dataclasses import dataclass
import struct
from typing import Iterable

MAGIC = b"OPM2"
CONTAINER_VERSION = 1

# Fixed header:
# magic, header_len, version, flags, section_table_offset, section_count, reserved
HEADER_STRUCT = struct.Struct("<4sHHIQII")
HEADER_LEN = HEADER_STRUCT.size

# Section table entry:
# kind, version, flags, offset, length, crc32, reserved
SECTION_ENTRY_STRUCT = struct.Struct("<IHHQQII")
SECTION_ENTRY_LEN = SECTION_ENTRY_STRUCT.size

# Required section payloads.
EPHE_STRUCT_V1 = struct.Struct("<IIIIIIIIdd")
GRID_AFFINE_V1_STRUCT = struct.Struct("<IIqQddQQ")
DOMN_AFFINE_V1_STRUCT = struct.Struct("<IIdd")
QNTB_HEADER_V1_STRUCT = struct.Struct("<HHI")
RCOF_HEADER_V1_STRUCT = struct.Struct("<HHIQQ")
LUNAR_COEFF_REF_MODL_HEADER_STRUCT = struct.Struct("<HHHHddd")

assert HEADER_LEN == 28
assert SECTION_ENTRY_LEN == 32
assert EPHE_STRUCT_V1.size == 48
assert GRID_AFFINE_V1_STRUCT.size == 56
assert DOMN_AFFINE_V1_STRUCT.size == 24
assert QNTB_HEADER_V1_STRUCT.size == 8
assert RCOF_HEADER_V1_STRUCT.size == 24
assert LUNAR_COEFF_REF_MODL_HEADER_STRUCT.size == 32


def fourcc(text: str) -> int:
    raw = text.encode("ascii")
    if len(raw) != 4:
        raise ValueError(f"section kind must be four ASCII bytes: {text!r}")
    return int.from_bytes(raw, "little")


def fourcc_text(kind: int) -> str:
    return int(kind).to_bytes(4, "little").decode("ascii", errors="replace")


SEC_EPHE = fourcc("EPHE")
SEC_GRID = fourcc("GRID")
SEC_DOMN = fourcc("DOMN")
SEC_MODL = fourcc("MODL")
SEC_QNTB = fourcc("QNTB")
SEC_RCOF = fourcc("RCOF")
SEC_MTAB = fourcc("MTAB")
SEC_META = fourcc("META")
SEC_VALD = fourcc("VALD")
SEC_SEGB = fourcc("SEGB")

SECTION_REQUIRED = 1 << 0
SECTION_COMPRESSED = 1 << 1
SECTION_CHECKSUMMED = 1 << 2

REQUIRED_SECTIONS = frozenset({SEC_EPHE, SEC_GRID, SEC_DOMN, SEC_MODL, SEC_QNTB, SEC_RCOF})

MODEL_RAW_XYZ_CHEB_V1 = 0x0001
MODEL_FIXED_FRAME_SHARED_SHAPE_V1 = 0x0002
MODEL_MEAN_APSIS_SHARED_SHAPE_V1 = 0x0003
MODEL_LUNAR_APSIS_SHARED_SHAPE_V1 = 0x0004
MODEL_LUNAR_FIXED_COEFF_REF_V1 = 0x0005

GRID_AFFINE_FIXED_SAFE_GLOBAL = 1
GRID_AFFINE_MEAN_PERIHELION = 2
GRID_AFFINE_MEAN_PERIGEE = 3
GRID_AFFINE_FIXED_MOON = 4

FRAME_BASIS_AFFINE_PLUS_SINCOS_PERIOD = 1

CORRECTION_NONE = 0

DOMAIN_AFFINE_EXPANSION_DAYS = 1
DOMAIN_EXPANSION_FRACTION = 2

TIME_SCALE_TDB = 1
FRAME_ECLIPTIC_J2000 = 1

QNTB_SHARED_AXIS_STEPS = 1 << 0


@dataclass(frozen=True)
class SectionEntry:
    kind: int
    version: int
    flags: int
    offset: int
    length: int
    crc32: int = 0
    reserved: int = 0

    @property
    def name(self) -> str:
        return fourcc_text(self.kind)

    def pack(self) -> bytes:
        return SECTION_ENTRY_STRUCT.pack(
            self.kind,
            self.version,
            self.flags,
            self.offset,
            self.length,
            self.crc32,
            self.reserved,
        )


@dataclass(frozen=True)
class Opm2Header:
    magic: bytes
    header_len: int
    container_version: int
    flags: int
    section_table_offset: int
    section_count: int
    reserved: int


def pack_header(
    section_table_offset: int,
    section_count: int,
    flags: int = 0,
    reserved: int = 0,
) -> bytes:
    return HEADER_STRUCT.pack(
        MAGIC,
        HEADER_LEN,
        CONTAINER_VERSION,
        flags,
        section_table_offset,
        section_count,
        reserved,
    )


def parse_header(data: bytes) -> Opm2Header:
    if len(data) < HEADER_LEN:
        raise ValueError("OPM2 file is shorter than fixed header")
    fields = HEADER_STRUCT.unpack_from(data, 0)
    h = Opm2Header(*fields)
    if h.magic != MAGIC:
        raise ValueError(f"bad OPM2 magic: {h.magic!r}")
    if h.header_len < HEADER_LEN:
        raise ValueError(f"bad OPM2 header_len={h.header_len}")
    if h.container_version != CONTAINER_VERSION:
        raise ValueError(f"unsupported OPM2 container version {h.container_version}")
    return h


def parse_section_table(data: bytes, header: Opm2Header) -> list[SectionEntry]:
    start = int(header.section_table_offset)
    end = start + int(header.section_count) * SECTION_ENTRY_LEN
    if start < header.header_len or end > len(data):
        raise ValueError("OPM2 section table points outside file")
    out: list[SectionEntry] = []
    seen: set[int] = set()
    for i in range(header.section_count):
        fields = SECTION_ENTRY_STRUCT.unpack_from(data, start + i * SECTION_ENTRY_LEN)
        entry = SectionEntry(*fields)
        if entry.offset < end or entry.offset + entry.length > len(data):
            raise ValueError(f"OPM2 section {entry.name} points outside file")
        if entry.flags & (SECTION_COMPRESSED | SECTION_CHECKSUMMED):
            raise ValueError(f"OPM2 section {entry.name}: offline codec expects unpacked, unchecked sections")
        if entry.kind in seen:
            raise ValueError(f"duplicate OPM2 section {entry.name}")
        seen.add(entry.kind)
        out.append(entry)
    ordered = sorted((entry for entry in out if entry.length), key=lambda entry: entry.offset)
    if any(a.offset + a.length > b.offset for a, b in zip(ordered, ordered[1:])):
        raise ValueError("OPM2 section payloads overlap")
    missing = REQUIRED_SECTIONS - seen
    if missing:
        names = ", ".join(sorted(fourcc_text(k) for k in missing))
        raise ValueError(f"missing required OPM2 section(s): {names}")
    return out


def section_map(entries: Iterable[SectionEntry]) -> dict[int, SectionEntry]:
    return {entry.kind: entry for entry in entries}


def section_bytes(data: bytes, entries: dict[int, SectionEntry], kind: int, *, required: bool = True) -> bytes:
    entry = entries.get(kind)
    if entry is None:
        if required:
            raise ValueError(f"missing OPM2 section {fourcc_text(kind)}")
        return b""
    return data[entry.offset : entry.offset + entry.length]

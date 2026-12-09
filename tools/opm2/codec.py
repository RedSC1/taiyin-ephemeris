"""Offline OPM2 container and frame helpers for affine major-body products.

Adapted from the RedSC1 opm-python-demo Apache-2.0 reference implementation.
Only the subset needed by the release recipe is included here.
"""
from __future__ import annotations

from dataclasses import dataclass
import math
from pathlib import Path

import numpy as np

import opm2_format as fmt

AXIS_COUNT = 3


def normalize_time(jd: np.ndarray | float, start: float, end: float) -> np.ndarray:
    return (2.0 * np.asarray(jd, dtype=np.float64) - start - end) / (end - start)


def cheb_eval(c: np.ndarray, x: np.ndarray) -> np.ndarray:
    return np.polynomial.chebyshev.chebval(x, c)


def plane_frame(plane_u: float, plane_v: float) -> np.ndarray:
    """Return an orthonormal frame from stereographic plane coordinates."""
    den_inv = 1.0 / (1.0 + plane_u * plane_u + plane_v * plane_v)
    z_axis = np.array([2.0 * plane_u * den_inv, -2.0 * plane_v * den_inv, (1.0 - plane_u * plane_u - plane_v * plane_v) * den_inv])
    x_axis = np.array([(1.0 + plane_v * plane_v - plane_u * plane_u) * den_inv, 2.0 * plane_v * plane_u * den_inv, -2.0 * plane_u * den_inv])
    y_axis = np.array([2.0 * plane_v * plane_u * den_inv, (1.0 - plane_v * plane_v + plane_u * plane_u) * den_inv, 2.0 * plane_v * den_inv])
    return np.column_stack([x_axis, y_axis, z_axis])


def normalize_normal(normal: np.ndarray) -> np.ndarray:
    n = np.asarray(normal, dtype=np.float64)
    norm = float(np.linalg.norm(n))
    if norm <= 0.0 or not math.isfinite(norm):
        raise ValueError("invalid frame normal")
    return n / norm


def frame_from_normal(normal: np.ndarray) -> np.ndarray:
    n = normalize_normal(normal)
    nx, ny, nz = float(n[0]), float(n[1]), float(n[2])
    if nz > -1.0 + 1e-12:
        inv = 1.0 / (1.0 + nz)
        x_axis = np.asarray([1.0 - nx * nx * inv, -nx * ny * inv, -nx], dtype=np.float64)
        y_axis = np.asarray([-nx * ny * inv, 1.0 - ny * ny * inv, -ny], dtype=np.float64)
    else:
        x_axis = np.asarray([1.0, 0.0, 0.0], dtype=np.float64)
        y_axis = np.asarray([0.0, -1.0, 0.0], dtype=np.float64)
    return np.column_stack([x_axis, y_axis, n])


def unalign_positions_normal(aligned: np.ndarray, normal: np.ndarray, apsis_angle: float) -> np.ndarray:
    c = math.cos(apsis_angle)
    s = math.sin(apsis_angle)
    local_x = c * aligned[:, 0] - s * aligned[:, 1]
    local_y = s * aligned[:, 0] + c * aligned[:, 1]
    local = np.column_stack([local_x, local_y, aligned[:, 2]])
    return local @ frame_from_normal(normal).T


def unalign_positions(aligned: np.ndarray, plane_u: float, plane_v: float, apsis_angle: float) -> np.ndarray:
    c = math.cos(apsis_angle)
    s = math.sin(apsis_angle)
    local_x = c * aligned[:, 0] - s * aligned[:, 1]
    local_y = s * aligned[:, 0] + c * aligned[:, 1]
    local = np.column_stack([local_x, local_y, aligned[:, 2]])
    return local @ plane_frame(plane_u, plane_v).T


class BitWriter:
    def __init__(self) -> None:
        self.data = bytearray()
        self.acc = 0
        self.nbits = 0

    def write(self, value: int, width: int) -> None:
        if width <= 0:
            return
        self.acc |= (int(value) & ((1 << width) - 1)) << self.nbits
        self.nbits += width
        while self.nbits >= 8:
            self.data.append(self.acc & 0xFF)
            self.acc >>= 8
            self.nbits -= 8

    def finish(self) -> bytes:
        if self.nbits:
            self.data.append(self.acc & 0xFF)
            self.acc = 0
            self.nbits = 0
        return bytes(self.data)


class BitReader:
    def __init__(self, data: bytes) -> None:
        self.data = data
        self.pos = 0
        self.acc = 0
        self.nbits = 0

    def read(self, width: int) -> int:
        while self.nbits < width:
            if self.pos >= len(self.data):
                raise EOFError("bitstream underflow")
            self.acc |= self.data[self.pos] << self.nbits
            self.pos += 1
            self.nbits += 8
        value = self.acc & ((1 << width) - 1)
        self.acc >>= width
        self.nbits -= width
        return value


def zigzag_encode(value: int) -> int:
    return value * 2 if value >= 0 else -value * 2 - 1


def zigzag_decode(value: int) -> int:
    return value // 2 if value % 2 == 0 else -(value // 2) - 1


def pack_degree_major(q_arrays: list[np.ndarray], widths: np.ndarray | list[int]) -> bytes:
    """Pack one axis of segment-major coefficient arrays in degree-major order."""
    width_arr = np.asarray(widths, dtype=int)
    arr = np.vstack([np.asarray(a, dtype=np.int64).ravel() for a in q_arrays])
    if arr.shape[1] != len(width_arr):
        raise ValueError("width table length does not match coefficient count")
    bw = BitWriter()
    for coeff_idx, width in enumerate(width_arr):
        for value in arr[:, coeff_idx]:
            encoded = zigzag_encode(int(value))
            if encoded >= (1 << int(width)):
                raise ValueError(f"value does not fit width {int(width)} at coeff {coeff_idx}: {value}")
            bw.write(encoded, int(width))
    return bw.finish()


def unpack_degree_major(data: bytes, segment_count: int, degree: int, widths: np.ndarray | list[int]) -> list[np.ndarray]:
    width_arr = np.asarray(widths, dtype=int)
    if len(width_arr) != degree + 1:
        raise ValueError("width table length does not match degree")
    br = BitReader(data)
    arr = np.zeros((segment_count, degree + 1), dtype=np.int64)
    for coeff_idx, width in enumerate(width_arr):
        for seg_idx in range(segment_count):
            arr[seg_idx, coeff_idx] = zigzag_decode(br.read(int(width)))
    return [arr[i].copy() for i in range(segment_count)]


@dataclass(frozen=True)
class Opm2Ephe:
    body_id: int
    center_id: int
    frame_id: int
    time_scale_id: int
    model_id: int
    storage_kind: int
    axis_count: int
    coverage_start_jd: float
    coverage_end_jd: float


@dataclass(frozen=True)
class Opm2Grid:
    grid_kind: int
    correction_kind: int
    first_segment_index: int
    segment_count: int
    origin_jd: float
    period_days: float
    correction_table_offset: int
    correction_table_size: int


@dataclass(frozen=True)
class Opm2Domain:
    domain_kind: int
    left_expansion_days: float
    right_expansion_days: float
    expansion_fraction: float | None = None


@dataclass(frozen=True)
class LunarCoeffRefModel:
    degree: int
    axis_count: int
    frame_basis_kind: int
    frame_time_origin_jd: float
    frame_time_unit_days: float
    frame_period_years: float
    u_coeff: np.ndarray
    v_coeff: np.ndarray
    angle_coeff: np.ndarray
    ref_coeff: np.ndarray


@dataclass(frozen=True)
class Opm2File:
    path: Path
    header: fmt.Opm2Header
    sections: dict[int, fmt.SectionEntry]
    ephe: Opm2Ephe
    grid: Opm2Grid
    domain: Opm2Domain
    quant_steps: np.ndarray
    widths: np.ndarray
    qcoeffs: np.ndarray
    shape_x: np.ndarray | None
    shape_y: np.ndarray | None
    frame_coeffs: np.ndarray | None
    lunar_coeff_ref: LunarCoeffRefModel | None


def parse_ephe(payload: bytes) -> Opm2Ephe:
    if len(payload) != fmt.EPHE_STRUCT_V1.size:
        raise ValueError(f"bad EPHE size {len(payload)}")
    f = fmt.EPHE_STRUCT_V1.unpack(payload)
    return Opm2Ephe(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[8], f[9])


def parse_grid(payload: bytes) -> Opm2Grid:
    if len(payload) != fmt.GRID_AFFINE_V1_STRUCT.size:
        raise ValueError(f"bad GRID size {len(payload)}")
    f = fmt.GRID_AFFINE_V1_STRUCT.unpack(payload)
    return Opm2Grid(f[0], f[1], int(f[2]), int(f[3]), float(f[4]), float(f[5]), int(f[6]), int(f[7]))


def parse_domain(payload: bytes) -> Opm2Domain:
    if len(payload) != fmt.DOMN_AFFINE_V1_STRUCT.size:
        raise ValueError(f"bad DOMN size {len(payload)}")
    domain_kind, _reserved, left, right = fmt.DOMN_AFFINE_V1_STRUCT.unpack(payload)
    if domain_kind == fmt.DOMAIN_AFFINE_EXPANSION_DAYS:
        return Opm2Domain(domain_kind, float(left), float(right), None)
    if domain_kind == fmt.DOMAIN_EXPANSION_FRACTION:
        if abs(float(left) - float(right)) > 0.0:
            raise ValueError("asymmetric expansion fractions are not supported")
        return Opm2Domain(domain_kind, 0.0, 0.0, float(left))
    raise ValueError(f"unsupported OPM2 domain kind {domain_kind}")


def parse_qntb(payload: bytes) -> np.ndarray:
    if len(payload) < fmt.QNTB_HEADER_V1_STRUCT.size:
        raise ValueError("short QNTB section")
    axis_count, coeff_count, flags = fmt.QNTB_HEADER_V1_STRUCT.unpack_from(payload, 0)
    if axis_count != AXIS_COUNT:
        raise ValueError(f"unsupported QNTB axis_count={axis_count}")
    if not (flags & fmt.QNTB_SHARED_AXIS_STEPS):
        raise ValueError("OPM2 reader currently expects shared-axis QNTB steps")
    expected = fmt.QNTB_HEADER_V1_STRUCT.size + coeff_count * 8
    if len(payload) != expected:
        raise ValueError(f"bad QNTB size got={len(payload)} expected={expected}")
    return np.frombuffer(payload, dtype="<f8", offset=fmt.QNTB_HEADER_V1_STRUCT.size, count=coeff_count).astype(np.float64)


def parse_rcof(payload: bytes, segment_count: int) -> tuple[np.ndarray, np.ndarray]:
    if len(payload) < fmt.RCOF_HEADER_V1_STRUCT.size:
        raise ValueError("short RCOF section")
    axis_count, coeff_count, width_count, width_offset, payload_offset = fmt.RCOF_HEADER_V1_STRUCT.unpack_from(payload, 0)
    if axis_count != AXIS_COUNT:
        raise ValueError(f"unsupported RCOF axis_count={axis_count}")
    if width_count != AXIS_COUNT * coeff_count:
        raise ValueError(f"bad RCOF width_count={width_count}")
    width_end = int(width_offset) + int(width_count)
    if width_end > len(payload) or payload_offset > len(payload) or width_end > payload_offset:
        raise ValueError("bad RCOF offsets")
    widths = np.frombuffer(payload[int(width_offset) : width_end], dtype=np.uint8).reshape((AXIS_COUNT, coeff_count)).copy()
    packed_payload = payload[int(payload_offset) :]
    if coeff_count == 0 or segment_count == 0 or np.any(widths == 0) or np.any(widths > 63):
        raise ValueError("bad RCOF dimensions or coefficient widths")
    axis_bytes = [(int(np.sum(row)) * segment_count + 7) // 8 for row in widths]
    if sum(axis_bytes) != len(packed_payload):
        raise ValueError("RCOF payload length does not match its dimensions")
    degree = coeff_count - 1
    qcoeffs = np.zeros((segment_count, AXIS_COUNT, coeff_count), dtype=np.int64)
    cursor = 0
    for axis, byte_count in enumerate(axis_bytes):
        stream = packed_payload[cursor : cursor + byte_count]
        cursor += byte_count
        arrays = unpack_degree_major(stream, segment_count, degree, widths[axis])
        for si, arr in enumerate(arrays):
            qcoeffs[si, axis, :] = arr
    if cursor != len(packed_payload):
        raise ValueError(f"RCOF payload split mismatch used={cursor} size={len(packed_payload)}")
    return widths, qcoeffs


def parse_lunar_coeff_ref_modl(payload: bytes) -> LunarCoeffRefModel:
    header_size = fmt.LUNAR_COEFF_REF_MODL_HEADER_STRUCT.size
    if len(payload) < header_size:
        raise ValueError("short LUNAR_FIXED_COEFF_REF_V1 MODL section")
    degree, axis_count, frame_basis_kind, _reserved, origin_jd, unit_days, period_years = fmt.LUNAR_COEFF_REF_MODL_HEADER_STRUCT.unpack_from(payload, 0)
    if axis_count != AXIS_COUNT:
        raise ValueError(f"unsupported lunar coeff-ref axis_count={axis_count}")
    if frame_basis_kind != fmt.FRAME_BASIS_AFFINE_PLUS_SINCOS_PERIOD:
        raise ValueError(f"unsupported lunar frame_basis_kind={frame_basis_kind}")
    values = np.frombuffer(payload, dtype="<f8", offset=header_size).copy()
    ref_count = int(axis_count) * (int(degree) + 1)
    expected = 12 + ref_count
    if values.size != expected:
        raise ValueError(f"bad lunar coeff-ref MODL f64 count got={values.size} expected={expected}")
    return LunarCoeffRefModel(
        int(degree),
        int(axis_count),
        int(frame_basis_kind),
        float(origin_jd),
        float(unit_days),
        float(period_years),
        values[0:4],
        values[4:8],
        values[8:12],
        values[12:].reshape((int(axis_count), int(degree) + 1)),
    )


def parse_modl(payload: bytes, ephe: Opm2Ephe, residual_degree: int) -> tuple[np.ndarray | None, np.ndarray | None, np.ndarray | None, LunarCoeffRefModel | None]:
    if ephe.model_id == fmt.MODEL_LUNAR_FIXED_COEFF_REF_V1:
        return None, None, None, parse_lunar_coeff_ref_modl(payload)
    if ephe.model_id == fmt.MODEL_RAW_XYZ_CHEB_V1:
        if payload:
            raise ValueError("RAW_XYZ_CHEB_V1 should not have MODL payload")
        return None, None, None, None
    model = np.frombuffer(payload, dtype="<f8").copy()
    for frame_rows in (4, 3):
        tail = frame_rows * 2
        if len(model) >= tail and (len(model) - tail) % 2 == 0:
            shape_count = (len(model) - tail) // 2
            if shape_count > 0:
                shape_x = model[:shape_count]
                shape_y = model[shape_count : 2 * shape_count]
                frame_coeffs = model[2 * shape_count :].reshape((frame_rows, 2))
                return shape_x, shape_y, frame_coeffs, None
    raise ValueError(f"MODL f64 count cannot be split into shape/frame arrays: {len(model)}")


def read_opm2(path: str | Path) -> Opm2File:
    p = Path(path)
    data = p.read_bytes()
    header = fmt.parse_header(data)
    entries = fmt.section_map(fmt.parse_section_table(data, header))
    ephe = parse_ephe(fmt.section_bytes(data, entries, fmt.SEC_EPHE))
    if ephe.axis_count != AXIS_COUNT:
        raise ValueError(f"{p}: unsupported axis_count={ephe.axis_count}")
    grid = parse_grid(fmt.section_bytes(data, entries, fmt.SEC_GRID))
    domain = parse_domain(fmt.section_bytes(data, entries, fmt.SEC_DOMN))
    quant_steps = parse_qntb(fmt.section_bytes(data, entries, fmt.SEC_QNTB))
    widths, qcoeffs = parse_rcof(fmt.section_bytes(data, entries, fmt.SEC_RCOF), grid.segment_count)
    if len(quant_steps) != qcoeffs.shape[2]:
        raise ValueError(f"{p}: QNTB/RCOF coeff count mismatch")
    shape_x, shape_y, frame_coeffs, lunar_coeff_ref = parse_modl(fmt.section_bytes(data, entries, fmt.SEC_MODL), ephe, qcoeffs.shape[2] - 1)
    return Opm2File(p, header, entries, ephe, grid, domain, quant_steps, widths, qcoeffs, shape_x, shape_y, frame_coeffs, lunar_coeff_ref)


def segment_bounds(grid: Opm2Grid, local_index: int) -> tuple[float, float]:
    global_index = grid.first_segment_index + int(local_index)
    a = grid.origin_jd + global_index * grid.period_days
    return float(a), float(a + grid.period_days)


def frame_params_for_segments(opm: Opm2File) -> np.ndarray | None:
    if opm.frame_coeffs is None:
        return None
    mids = np.asarray([0.5 * sum(segment_bounds(opm.grid, i)) for i in range(opm.grid.segment_count)], dtype=np.float64)
    if len(mids) == 1:
        tnorm = np.zeros(1, dtype=np.float64)
    else:
        tnorm = normalize_time(mids, mids[0], mids[-1])
    params = np.column_stack([cheb_eval(opm.frame_coeffs[i], tnorm) for i in range(opm.frame_coeffs.shape[0])])
    if params.shape[1] == 4:
        normals = params[:, :3]
        norms = np.linalg.norm(normals, axis=1)
        if np.any(norms <= 0.0):
            raise ValueError(f"{opm.path}: invalid evaluated normal frame")
        params[:, :3] = normals / norms[:, None]
    return params


def lunar_frame_params(opm):
    model = opm.lunar_coeff_ref
    mids = np.asarray([
        0.5 * sum(segment_bounds(opm.grid, i)) for i in range(opm.grid.segment_count)
    ])
    t = (mids - model.frame_time_origin_jd) / model.frame_time_unit_days
    w = 2.0 * math.pi / model.frame_period_years

    def evaluate(c):
        return c[0] + c[1] * t + c[2] * np.cos(w * t) + c[3] * np.sin(w * t)

    return np.column_stack([evaluate(model.u_coeff), evaluate(model.v_coeff),
                            evaluate(model.angle_coeff)])


def build_rcof_section_from_qcoeffs(qcoeffs: np.ndarray, widths: np.ndarray) -> bytes:
    qarr = np.asarray(qcoeffs, dtype=np.int64)
    widths_arr = np.asarray(widths, dtype=np.uint8)
    if qarr.ndim != 3 or qarr.shape[1] != AXIS_COUNT:
        raise ValueError(f"bad qcoeff shape {qarr.shape}")
    if widths_arr.shape != (AXIS_COUNT, qarr.shape[2]):
        raise ValueError(f"bad width table shape {widths_arr.shape}")
    streams = []
    for axis in range(AXIS_COUNT):
        axis_arrays = [qarr[s, axis] for s in range(qarr.shape[0])]
        streams.append(pack_degree_major(axis_arrays, widths_arr[axis]))
    width_bytes = widths_arr.tobytes()
    header_size = fmt.RCOF_HEADER_V1_STRUCT.size
    payload_offset = header_size + len(width_bytes)
    header = fmt.RCOF_HEADER_V1_STRUCT.pack(
        AXIS_COUNT,
        qarr.shape[2],
        len(width_bytes),
        header_size,
        payload_offset,
    )
    return header + width_bytes + b"".join(streams)


def write_opm2_with_replaced_sections(path: str | Path, opm, replacements: dict[int, bytes]) -> int:
    original = opm.path.read_bytes()
    ordered = sorted(opm.sections.values(), key=lambda entry: entry.offset)
    table_offset = fmt.HEADER_LEN
    payload_offset = table_offset + len(ordered) * fmt.SECTION_ENTRY_LEN
    cursor = payload_offset
    entries: list[fmt.SectionEntry] = []
    payloads: list[bytes] = []
    for entry in ordered:
        payload = replacements.get(entry.kind)
        if payload is None:
            payload = fmt.section_bytes(original, opm.sections, entry.kind)
        entries.append(fmt.SectionEntry(kind=entry.kind, version=entry.version, flags=entry.flags, offset=cursor, length=len(payload), crc32=0, reserved=entry.reserved))
        payloads.append(payload)
        cursor += len(payload)
    # Preserve the fixed-header product/source identity while replacing
    # coefficient or metadata sections during offline polishing.
    header = fmt.pack_header(
        table_offset,
        len(entries),
        flags=opm.header.flags,
        reserved=opm.header.reserved,
    )
    table = b"".join(entry.pack() for entry in entries)
    data = header + table + b"".join(payloads)
    if len(data) != cursor:
        raise RuntimeError("OPM2 replacement writer cursor mismatch")
    out = Path(path)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    return len(data)

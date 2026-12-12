"""Refit a fixed-frame lunar OPM2 model from the original SPK positions."""
from __future__ import annotations

import json

import numpy as np

import codec
import fit
import opm2_format as fmt


def fit_positions(model, moon, earth, degree):
    """Chebyshev-node position fit with the template's affine grid and frame."""
    if model.lunar_coeff_ref is None or (model.ephe.body_id, model.ephe.center_id) != (301, 399):
        raise ValueError("lunar position fitting requires a geocentric lunar coefficient-reference model")
    g = model.grid
    a = g.origin_jd + np.arange(g.first_segment_index, g.first_segment_index + g.segment_count) * g.period_days
    b = a + g.period_days
    d = model.domain
    if d.expansion_fraction is None:
        a -= d.left_expansion_days
        b += d.right_expansion_days
    else:
        pad = d.expansion_fraction * g.period_days
        a -= pad
        b += pad
    param = codec.lunar_frame_params(model)
    frame = np.array([codec.plane_frame(u, v) for u, v in param[:, :2]])
    cos_angle, sin_angle = np.cos(param[:, 2]), np.sin(param[:, 2])
    count = 3 * (degree + 1)
    nodes = np.cos(np.pi * (np.arange(count)[::-1] + .5) / count)
    out = np.empty((g.segment_count, 3, degree + 1))

    for start in range(0, len(a), 512):
        end = min(start + 512, len(a))
        start_jd, end_jd = a[start:end, None], b[start:end, None]
        jd = .5 * (start_jd + end_jd) + .5 * (end_jd - start_jd) * nodes
        tau = (2 * jd - start_jd - end_jd) / (end_jd - start_jd)
        state = moon.evaluate(jd.ravel()) - earth.evaluate(jd.ravel())
        x, y, z = (state.reshape(end-start, count, 3) @ frame[start:end]).transpose(2, 0, 1)
        c, s = cos_angle[start:end, None], sin_angle[start:end, None]
        local = np.stack((c*x + s*y, -s*x + c*y, z), axis=-1)
        # Use the mapped nodes themselves, since their actual Julian dates
        # need not round to the ideal Chebyshev nodes.
        coeff = np.stack([np.polynomial.chebyshev.chebfit(t, p, degree) for t, p in zip(tau, local)])
        out[start:end] = coeff.transpose(0, 2, 1)
    return out


def rebuild(source, target, kernel, model, degree, step):
    positions = fit_positions(model, fit.RawSeries(kernel, 3, 301), fit.RawSeries(kernel, 3, 399), degree)
    ref = .5 * (positions.min(axis=0) + positions.max(axis=0))
    rounded = np.rint((positions - ref) / step)
    if not np.isfinite(rounded).all() or np.max(np.abs(rounded)) >= 2**52:
        raise ValueError("invalid quantized lunar coefficients")
    q = rounded.astype(np.int64)
    widths = fit.widths_for(q)
    m = model.lunar_coeff_ref
    header = fmt.LUNAR_COEFF_REF_MODL_HEADER_STRUCT.pack(degree, 3, m.frame_basis_kind, 0,
            m.frame_time_origin_jd, m.frame_time_unit_days, m.frame_period_years)
    payload = np.concatenate([m.u_coeff, m.v_coeff, m.angle_coeff, ref.ravel()]).astype('<f8').tobytes()
    steps = np.full(degree + 1, step, dtype='<f8')
    replacements = {
        fmt.SEC_MODL: header + payload,
        fmt.SEC_QNTB: fmt.QNTB_HEADER_V1_STRUCT.pack(3, len(steps), fmt.QNTB_SHARED_AXIS_STEPS) + steps.tobytes(),
        fmt.SEC_RCOF: codec.build_rcof_section_from_qcoeffs(q, widths),
    }
    if fmt.SEC_META in model.sections:
        replacements[fmt.SEC_META] = json.dumps(dict(body='moon', fit='lunar_position_fit', residual_degree=degree,
                quantization_km=step, polish=False), sort_keys=True, separators=(',', ':')).encode()
    codec.write_opm2_with_replaced_sections(target, model, replacements)
    reopened = codec.read_opm2(target)
    if (reopened.header.reserved != model.header.reserved
            or (reopened.ephe, reopened.grid, reopened.domain) != (model.ephe, model.grid, model.domain)
            or reopened.lunar_coeff_ref.degree != degree or not np.array_equal(reopened.lunar_coeff_ref.ref_coeff, ref)
            or not np.array_equal(reopened.qcoeffs, q) or not np.array_equal(reopened.quant_steps, steps)):
        raise RuntimeError(f"{source}: lunar packing did not preserve the decoded model and grid")

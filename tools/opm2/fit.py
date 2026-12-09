"""Project raw JPL Chebyshev polynomials onto an OPM2 reference model."""
from __future__ import annotations

import ctypes
import ctypes.util
from functools import lru_cache

import numpy as np
from numpy.polynomial.chebyshev import chebvander
from numpy.polynomial.legendre import leggauss

import codec
import opm2_format as fmt

AU_KM = 149597870.7


@lru_cache(maxsize=None)
def gram(n):
    """Uniform average of T_i T_j on [-1, 1], not Chebyshev-weighted."""
    i, j = np.ogrid[:n, :n]

    def mean(k):
        k = np.abs(k)
        return np.where(k % 2 == 0, 1.0 / np.where(k == 1, 1, 1-k*k), 0.0)

    return .5 * (mean(i+j) + mean(i-j))


class RawSeries:
    def __init__(self, kernel, center, target):
        self.blocks = []
        edges = []
        for s in kernel.segments:
            if (s.center, s.target) != (center, target):
                continue
            if s.data_type != 2 or s.frame != 1:
                raise ValueError(f"SPK {center}->{target}: expected Type 2 in frame 1")
            init, step, coeff = s._data
            start, step = 2451545.0+init/86400, step/86400
            self.blocks.append((start, step, coeff, s))
            edges.append(start + step*np.arange(coeff.shape[2]+1))
        if not edges:
            raise ValueError(f"SPK does not contain {center}->{target}")
        self.edges = np.unique(np.concatenate(edges))
        if len(self.blocks) > 1:
            bounds = np.array([(s.start_jd, s.end_jd) for _, _, _, s in self.blocks])
            self.edges = np.union1d(self.edges, bounds.ravel())

    def evaluate(self, jd, derivative=False):
        out = np.full((len(jd), 3), np.nan)
        for _, _, _, s in self.blocks:
            sel = (s.start_jd <= jd) & (jd <= s.end_jd)
            if np.any(sel):
                whole = np.floor(jd[sel])
                fraction = jd[sel]-whole
                out[sel] = (s.compute_and_differentiate(whole,fraction)[1] if derivative
                            else s.compute(whole,fraction)).T
        if not np.isfinite(out).all():
            raise ValueError("SPK coverage gap or non-finite reference state")
        return out


def angles(a, b):
    return np.arctan2(np.linalg.norm(np.cross(a-b,b),axis=1),np.sum(a*b,axis=1))*(180 / np.pi * 3600 * 1000)


class Source:
    """One Type-2 SPK edge, evaluable at relative quadrature nodes."""
    def __init__(self, bsp, center, target):
        self.raw = RawSeries(bsp,center,target)
        self.degree = max(c.shape[0] - 1 for _, _, c, _ in self.raw.blocks)
        self.edges = self.raw.edges

    def quadrature(self, anchor, left, right, nodes):
        blocks = self.raw.blocks
        if len(blocks) == 1:
            return self._evaluate(blocks[0], anchor, left, right, nodes)
        # Honour SPK priority when multiple blocks cover a piece. Projection
        # already split at both the polynomial and descriptor boundaries.
        midpoint = anchor + left + (right - left) * .5
        pending = np.ones(len(left), dtype=bool)
        result = np.empty((len(left), len(nodes), 3))
        for block in reversed(blocks):
            segment = block[3]
            use = pending & (segment.start_jd <= midpoint) & (midpoint <= segment.end_jd)
            if np.any(use):
                result[use] = self._evaluate(block, anchor, left[use], right[use], nodes)
                pending[use] = False
        if pending.any():
            raise ValueError(f"SPK coverage gap near JD {midpoint[pending][0]:.9f}")
        return result

    @staticmethod
    def _evaluate(block, anchor, left, right, nodes):
        start_jd, step, descending, segment = block
        if np.any(left < segment.start_jd - anchor - 1e-9) or np.any(right > segment.end_jd - anchor + 1e-9):
            raise ValueError(f"fit interval outside the SPK descriptor near JD {anchor}")
        coefficients = descending[::-1]
        width = right-left
        origin = anchor-start_jd
        k = np.floor((origin+left+width/2)/step).astype(np.int64)
        if not np.all((k >= 0) & (k < coefficients.shape[-1])):
            raise ValueError(f"SPK record index out of range near JD {anchor}")
        start = origin-step*k
        if not np.all((start+left >= -1e-9) & (start+right <= step+1e-9)):
            raise ValueError(f"fit interval crosses an SPK record near JD {anchor}")
        # Work relative to the raw record origin. Forming single-double JDs
        # for every node loses enough time precision to perturb Moon fits.
        x = 2*((start+left)[:,None]+width[:,None]*(nodes+1)/2)/step-1
        return chebvander(x,coefficients.shape[0]-1)@coefficients[:,:,k].transpose(2,0,1)


class Template:
    """Use a release file's grid, shared reference, and quantization schedule."""

    def __init__(self, path, arithmetic, reference_padding_degree=None):
        self.model = model = codec.read_opm2(path)
        self.bounds = np.array([
            codec.segment_bounds(model.grid, i) for i in range(model.grid.segment_count)
        ])
        self.edges = np.r_[self.bounds[:, 0], self.bounds[-1, 1]]
        pad = len(model.quant_steps) if reference_padding_degree is None else reference_padding_degree + 1
        if model.ephe.model_id == fmt.MODEL_RAW_XYZ_CHEB_V1:
            self.ref = np.zeros((pad, 3))
            self.rot = np.broadcast_to(np.eye(3), (model.grid.segment_count, 3, 3))
        elif model.ephe.model_id in (fmt.MODEL_FIXED_FRAME_SHARED_SHAPE_V1,
                                     fmt.MODEL_MEAN_APSIS_SHARED_SHAPE_V1):
            params = codec.frame_params_for_segments(model)
            n = max(pad, len(model.shape_x), len(model.shape_y))
            self.ref = np.zeros((n, 3))
            self.ref[:len(model.shape_x), 0] = model.shape_x
            self.ref[:len(model.shape_y), 1] = model.shape_y
            self.rot = np.array([
                codec.unalign_positions_normal(np.eye(3), f[:3], float(f[3]))
                if len(f) == 4 else codec.unalign_positions(np.eye(3), *f)
                for f in params
            ])
        elif model.ephe.model_id == fmt.MODEL_LUNAR_FIXED_COEFF_REF_V1:
            self.ref = model.lunar_coeff_ref.ref_coeff.T
            frames = []
            for u, v, angle in codec.lunar_frame_params(model):
                s, c = np.sin(angle), np.cos(angle)
                frames.append(np.array([[c, s, 0], [-s, c, 0], [0, 0, 1]]) @ codec.plane_frame(u, v).T)
            self.rot = np.array(frames)
        else:
            raise ValueError(f"{path}: unsupported OPM2 model")
        align_starts(self, arithmetic)


def native_edges(body, raw):
    e = body.model.ephe
    if e.body_id==301:
        return ((1,raw[3,301]),(-1,raw[3,399]))
    if e.center_id==10:
        return ((1,raw[0,e.body_id]),(-1,raw[0,10]))
    assert e.center_id==0
    return ((1,raw[0,e.body_id]),)


def padding(body):
    period, d = body.model.grid.period_days,body.model.domain
    if d.expansion_fraction is not None:
        p = period*d.expansion_fraction
        return p,period+p+p
    return d.left_expansion_days,period+d.left_expansion_days+d.right_expansion_days


def align_starts(body, arithmetic):
    if arithmetic=='plain':
        return
    if arithmetic != "fused":
        raise ValueError("grid arithmetic must be 'plain' or 'fused'")
    try:
        fma = ctypes.CDLL(None).fma
    except AttributeError:
        fma = ctypes.CDLL(ctypes.util.find_library('m')).fma
    fma.argtypes = [ctypes.c_double]*3
    fma.restype = ctypes.c_double
    grid = body.model.grid
    first,period,origin = grid.first_segment_index,grid.period_days,grid.origin_jd
    body.bounds[:,0] = [fma(i+first,period,origin) for i in range(grid.segment_count)]
    body.bounds[:,1] = body.bounds[:,0]+period
    body.edges = np.r_[body.bounds[:,0],body.bounds[-1,1]]


def project(body, edges, max_count):
    """Integrate Chebyshev projections against the original SPK polynomials.

    Break at each SPK record edge; Gauss-Legendre quadrature on each piece is
    exact for the polynomial product, up to floating-point arithmetic.
    """
    max_degree = max(len(body.ref)-1,max(s.degree for _,s in edges))
    nodes,weights = leggauss((max_count-1+max_degree+2)//2)
    splits = np.unique(np.concatenate([s.edges for _,s in edges]))
    lo = max(s.edges[0] for _,s in edges)
    hi = min(s.edges[-1] for _,s in edges)
    pad,span = padding(body)
    a,b = -pad,span-pad
    out = np.empty((body.model.grid.segment_count,max_count,3))
    for i,anchor in enumerate(body.bounds[:,0]):
        # Match the C++ domain: the padded time is relative to the nominal
        # start, rather than a rounded absolute padded Julian day.
        if a<lo-anchor or b>hi-anchor:
            raise ValueError(f'{body.model.path.name} expanded record {i} out of JPL coverage')
        middle = splits[np.searchsorted(splits,anchor+a,'left'):
                        np.searchsorted(splits,anchor+b,'right')]-anchor
        middle = middle[(a<middle)&(middle<b)]
        bounds = np.r_[a,middle,b]
        left,right = bounds[:-1],bounds[1:]
        width = right-left
        x = 2*((left+pad)[:,None]+width[:,None]*(nodes+1)/2)/span-1
        residual = sum(sign*s.quadrature(anchor,left,right,nodes) for sign,s in edges) @ body.rot[i].T
        if np.any(body.ref):
            residual -= chebvander(x,len(body.ref)-1)@body.ref
        # (dx/2) normalization to match gram's uniform average.
        measure = width[:,None]*weights[None,:]/(2*span)
        basis = chebvander(x,max_count-1)
        out[i] = basis.reshape(-1,max_count).T@(residual*measure[:,:,None]).reshape(-1,3)
    return out


def fit_coefficients(template, raw, projection_degree, steps):
    """Fit all records to the shared-axis steps without using old RCOF values."""
    count = len(steps)
    if projection_degree + 1 < count:
        raise ValueError("projection degree must cover the residual degree")
    projected = project(template, native_edges(template, raw), projection_degree + 1)
    weighted = projected[:, :count, :].transpose(1, 0, 2).reshape(count, -1)
    coefficients = np.linalg.solve(gram(count), weighted)
    coefficients = coefficients.reshape(count, template.model.grid.segment_count, 3).transpose(1, 2, 0)
    rounded = np.rint(coefficients / steps)
    if not np.isfinite(rounded).all() or np.max(np.abs(rounded)) >= 2**52:
        raise ValueError("invalid or excessively large quantized residual")
    return rounded.astype(np.int64)


def widths_for(q):
    code = np.where(q>=0,2*q,-2*q-1).max(axis=0)
    if code.max()>=2**53:
        raise ValueError('coefficient exceeds exact float64 integer width calculation')
    return np.maximum(1,np.frexp(code.astype(float))[1]).astype(np.uint8)


def pstats(x):
    p50,p99 = np.percentile(x,[50,99])
    return dict(p50=float(p50),p99=float(p99),max=float(np.max(x)))

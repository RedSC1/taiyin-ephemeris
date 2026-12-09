"""Independent dense C ABI verification of an OPM2 bundle."""
import time

import numpy as np

from jplephem.spk import SPK

from fit import RawSeries, angles, pstats
from probe import load_geometric


CHUNK = 32768
PHASE = .73127
SEAM_EPS = np.array([2e-6,2e-5,2e-4])


def raw_states(raw,t,center,bodies):
    def state(c,b):
        item = raw[c,b]
        return np.column_stack([item.evaluate(t),item.evaluate(t,True)])

    if center == 399:
        earth_edge = state(3,399)
        earth = state(0,3) + earth_edge
        return np.stack([state(3,301)-earth_edge if b==301 else state(0,b)-earth for b in bodies],axis=1)
    if center == 10:
        sun = state(0, 10)
        return np.stack([
            state(0, 3) + state(3, b) - sun if b in (301, 399) else state(0, b) - sun
            for b in bodies
        ], axis=1)
    assert center == 0
    return np.stack([state(0,3)+state(3,399) if b==399 else state(0,b) for b in bodies],axis=1)


def errors(probe, folders, raw, jd, target, center, direction):
    ref = raw_states(raw,jd,center,[target])[:,0]
    result = np.empty((len(folders),2,len(jd)))
    for i,folder in enumerate(folders):
        pos = probe(folder,jd,[target],center)[:,0]
        # A native SSB-to-EMB vector can also be scored in metres.
        result[i,0] = (angles(pos[:,:3],ref[:,:3]) if direction
                       else np.linalg.norm(pos[:,:3]-ref[:,:3],axis=1)*1000)
        result[i,1] = np.linalg.norm(pos[:,3:]-ref[:,3:],axis=1)*1e6/86400
    return result


def own_grid(bounds,nodes,phase=PHASE):
    return bounds[:-1,None]+np.diff(bounds)[:,None]*(np.arange(nodes)+phase)/nodes


def seam_errors(probe, folders, raw, seam, target, center, eps, direction):
    jd = (seam[:,None]+np.array([-eps,eps])).ravel()
    result = np.empty((len(folders),2,len(seam)))
    for start in range(0,len(jd),CHUNK):
        sel = slice(start,start+CHUNK)
        t = jd[sel]
        ref = raw_states(raw,t,center,[target])[:,0]
        true_step = ref[1::2]-ref[::2]
        for i,folder in enumerate(folders):
            state = probe(folder,t,[target],center)[:,0]
            jump = state[1::2]-state[::2]-true_step
            row = result[i,:,start//2:(start+len(t))//2]
            if direction:
                row[0] = angles(ref[1::2,:3]+jump[:,:3],ref[1::2,:3])
            else:
                row[0] = np.linalg.norm(jump[:,:3],axis=1)*1000
            row[1] = np.linalg.norm(jump[:,3:],axis=1)*1e6/86400
    return result


def summarize(values, dates, primary, variants):
    labels = primary,'velocity_mm_s'
    out = {}
    for label,row in zip(variants,values):
        out[label] = {}
        for name,x in zip(labels,row):
            out[label][name] = {**pstats(x),'max_jd_tdb':float(dates[np.argmax(x)])}
    return out


def refine_grid(values, bounds, extra, own_count, nodes, keep=20, samples=2048):
    """Independent diagnostics around each variant's largest sampled peaks."""
    spans = np.diff(bounds)/nodes
    windows = set()
    for row in values.reshape(-1,values.shape[-1]):
        main = row[:own_count].reshape(-1,nodes)
        col = np.argmax(main,axis=1)
        rank = main[np.arange(len(col)),col]
        for i in np.argsort(rank)[-keep:]:
            x = bounds[i]+spans[i]*(col[i]+PHASE)
            w = 2*spans[i]
            windows.add((max(x-w,bounds[i]),min(x+w,bounds[i+1])))
        extra_values = row[own_count:]
        for k in np.argsort(extra_values)[-keep:]:
            x = extra[k]
            w = min(.25,2*spans[np.clip(np.searchsorted(bounds,x)-1,0,len(spans)-1)])
            windows.add((max(x-w,bounds[0]),min(x+w,bounds[-1])))
    return np.unique(np.concatenate([a+(b-a)*(np.arange(samples)+.389)/samples
                                    for a,b in sorted(windows) if b>a]))


def eval_body(name, target, center, deps, folders, shared, spk, lo, hi, nodes,
              variants, refine_peaks, direction):
    t0 = time.monotonic()
    probe = load_geometric(shared)
    primary = 'angle_mas' if direction else 'position_m'
    with SPK.open(str(spk)) as bsp:
        if center == 0:
            keys = [(0, target)]
        elif center == 10:
            keys = ([(0, 10), (0, 3), (3, target)] if target in (301, 399)
                    else [(0, target), (0, 10)])
        elif target == 301:
            keys = [(0, 3), (3, 399), (3, 301)]
        else:
            keys = [(0, 3), (3, 399), (0, target)]
        raw = {key: RawSeries(bsp, *key) for key in keys}
        own = deps[0]
        bounds = np.r_[lo,own[(own>lo)&(own<hi)],hi]
        oedges = np.unique(np.concatenate(deps))
        oedges = oedges[(oedges>lo+SEAM_EPS[-1])&(oedges<hi-SEAM_EPS[-1])]
        jpl = np.unique(np.concatenate([s.edges for s in raw.values()]))
        jpl = jpl[(jpl>lo+SEAM_EPS[-1])&(jpl<hi-SEAM_EPS[-1])]
        edge_union = np.union1d(oedges,jpl)
        extra = np.unique((edge_union[:,None]+np.r_[-SEAM_EPS,SEAM_EPS]).ravel())
        own_count = nodes*(len(bounds)-1)
        counts = (own_count,len(extra))
        values = np.empty((len(folders),2,sum(counts)))
        # No repeats from the prior uniform/stratified model-selection grids.
        legacy = lo+(hi-lo)*(np.arange(65536)+np.random.default_rng(442).random(65536))/65536
        for step in range(0,len(bounds)-1,max(1,CHUNK//nodes)):
            end = min(len(bounds),step+max(1,CHUNK//nodes)+1)
            jd = own_grid(bounds[step:end],nodes).ravel()
            assert not np.intersect1d(jd,legacy,assume_unique=True).size
            assert not np.intersect1d(jd,own_grid(bounds[step:end],64,.371).ravel(),assume_unique=True).size
            values[:,:,step*nodes:(end-1)*nodes] = errors(probe,folders,raw,jd,target,center,direction)
        for i in range(0,len(extra),CHUNK):
            jd = extra[i:i+CHUNK]
            values[:,:,own_count+i:own_count+i+len(jd)] = errors(probe,folders,raw,jd,target,center,direction)
        held_out = {}
        for label,variant in zip(variants,values):
            dst = held_out[label] = {}
            for m,x in zip((primary,"velocity_mm_s"),variant):
                k = np.argmax(x)
                if k>=own_count:
                    jd = extra[k-own_count]
                else:
                    s,c = divmod(k,nodes)
                    jd = bounds[s]+(bounds[s+1]-bounds[s])*(c+PHASE)/nodes
                dst[m] = {**pstats(x),'max_jd_tdb':float(jd)}
        refine = (refine_grid(values,bounds,extra,own_count,nodes)
                  if refine_peaks else np.empty(0))
        del values
        rvalues = np.concatenate([errors(probe,folders,raw,refine[i:i+CHUNK],target,center,direction)
                                  for i in range(0,len(refine),CHUNK)],axis=2) if len(refine) else None
        seam = seam_errors(probe,folders,raw,oedges,target,center,SEAM_EPS[0],direction)
        return name,dict(main_count=counts[0],extra_count=counts[1],held_out=held_out,
                         zoom_count=len(refine),zoom=summarize(rvalues,refine,primary,variants) if len(refine) else None,
                         opm_seam_count=len(oedges),opm_seams=summarize(seam,oedges,primary,variants) if len(oedges) else None,
                         seconds=time.monotonic()-t0)

"""Unified interface for every reconstruction method compared in the study.

A method is a callable  P (N,2) -> Recon.
"""
from __future__ import annotations

import os
import subprocess
import tempfile
from dataclasses import dataclass, field

import numpy as np
import torch
from skimage import measure

from . import proximity as prox
from .decode import extract_curves, threshold_edges
from .features import build_graph
from .geometry import edges_to_polylines, unique_edges


@dataclass
class Recon:
    polylines: list = field(default_factory=list)   # list of (K,2) vertex arrays
    closed: list = field(default_factory=list)      # closed flag per polyline
    edges: np.ndarray | None = None                  # (E,2) indices into the input points (interpolating methods)
    failed: bool = False


def recon_from_edges(P, edges, offset=None) -> Recon:
    edges = unique_edges(edges)
    V = P if offset is None else P + offset
    paths, closed = edges_to_polylines(edges, len(P))
    return Recon([V[p] for p in paths], closed, edges)


# =========================================================================== classical (in-house)
def crust(P):
    return recon_from_edges(P, prox.crust_edges(P))


def nn_crust(P):
    dg = prox.DelaunayGraph(P)
    return recon_from_edges(P, dg.edges[prox.nn_crust_mask(dg)])


def beta_skeleton(P, beta=1.7):
    dg = prox.DelaunayGraph(P)
    return recon_from_edges(P, dg.edges[prox.beta_skeleton_mask(dg, beta)])


def gabriel(P):
    return beta_skeleton(P, 1.0)


def alpha_shape(P, scale=0.6):
    dg = prox.DelaunayGraph(P)
    return recon_from_edges(P, dg.edges[prox.alpha_shape_mask(dg, prox.default_alpha(P, scale))])


# =========================================================================== external (curve-benchmark binary)
BENCH_BIN = os.environ.get('CURVE_BENCHMARK_BIN', os.path.join(os.path.dirname(__file__), '..', 'data',
                                                               'curve-benchmark', 'src', 'CurveBenchmark'))
EXTERNAL_ALGS = ['lenz', 'connect2d', 'hnncrust', 'fitconnect', 'stretchdenoise', 'optimaltransport', 'discur',
                 'vicur', 'crawl', 'peel', 'crust', 'nncrust', 'ccrust', 'gathan1', 'gathang']


def external(alg, timeout=60):
    """Run one of the 15 published algorithms shipped with curve-benchmark (needs the built binary)."""
    binary = os.path.abspath(BENCH_BIN)
    if not os.path.exists(binary):
        raise FileNotFoundError(f'{binary} not built; see scripts/build_benchmark.sh')

    def run(P):
        with tempfile.TemporaryDirectory() as tmp:
            fi, fo = os.path.join(tmp, 'in.pts'), os.path.join(tmp, 'out.edg')
            np.savetxt(fi, P, fmt='%.9f')
            try:
                subprocess.run([binary, '-a', alg, '-i', fi, '-o', fo], cwd=os.path.dirname(binary),
                               timeout=timeout, capture_output=True, check=True)
                E = np.loadtxt(fo, dtype=np.int64, ndmin=2) if os.path.getsize(fo) else np.zeros((0, 2), int)
                # vertices the edges index into (written by our patch to CurveBenchmark.cpp); denoising methods
                # move the points, optimaltransport replaces them with its own simplified vertex set
                fv = fo + '.pts'
                V = np.loadtxt(fv, ndmin=2) if os.path.exists(fv) and os.path.getsize(fv) else P
            except (subprocess.SubprocessError, OSError, ValueError):
                return Recon(failed=True)
        bad = ~np.isfinite(V).all(1)
        if bad.any():
            if len(V) == len(P):
                # StretchDenoise (as built with current Eigen) returns NaN positions when its noise estimate is 0
                # (clean input: 0/0) while its connectivity is valid -> keep the input position for those points
                V = V.copy(); V[bad] = P[bad]
            else:
                return Recon(failed=True)  # new vertex set with NaNs: invalid output
        E = E[(E >= 0).all(1) & (E < len(V)).all(1)] if len(E) else E
        if len(V) == len(P):  # same vertex set (possibly moved): edge indices are comparable to the input
            return recon_from_edges(P, E, offset=V - P)
        paths, closed = edges_to_polylines(unique_edges(E), len(V))  # new vertex set: no edge-level metrics
        return Recon([V[p] for p in paths], closed, None)
    return run


# =========================================================================== learned
def _device():
    return 'cuda' if torch.cuda.is_available() else 'cpu'


def load_model(ckpt_path, device=None):
    from .models import build_model
    device = device or _device()
    ck = torch.load(ckpt_path, map_location=device, weights_only=False)
    model = build_model(ck['model_cfg']).to(device)
    model.load_state_dict(ck['state_dict'])
    model.eval()
    return model, ck['model_cfg']


def to_batch(graphs, device, with_targets=False, queries=None):
    """Collate a list of build_graph() dicts (optionally with occupancy queries) into a flat graph batch."""
    Ps, bs, nf, ef, es, eb = [], [], [], [], [], []
    off = 0
    for i, g in enumerate(graphs):
        n = len(g['P'])
        Ps.append(g['P']); bs.append(np.full(n, i)); nf.append(g['node_feat'])
        ef.append(g['edge_feat']); es.append(g['edges'] + off); eb.append(np.full(len(g['edges']), i))
        off += n
    t = lambda x, dt=torch.float32: torch.as_tensor(np.concatenate(x), dtype=dt, device=device)
    b = dict(P=t(Ps), batch=t(bs, torch.long), node_feat=t(nf), edge_feat=t(ef),
             edges=t(es, torch.long).view(-1, 2), edge_batch=t(eb, torch.long), B=len(graphs))
    if queries is not None:
        b['Q'] = t([q[0] for q in queries]).view(-1, 2)
        b['q_batch'] = t([np.full(len(q[0]), i) for i, q in enumerate(queries)], torch.long)
        b['occ_y'] = t([q[1] for q in queries])
        if len(queries[0]) >= 3:
            b['prox_y'] = t([q[2] for q in queries])
        if len(queries[0]) >= 4:
            b['occ_valid'] = torch.as_tensor([q[3] for q in queries], dtype=torch.float32, device=device)
    if with_targets:
        b['edge_y'] = t([g['edge_y'] for g in graphs])
        b['node_y'] = t([g['node_y'] for g in graphs])
        if 'node_deg_y' in graphs[0]:
            b['node_deg_y'] = t([g['node_deg_y'] for g in graphs], torch.long)
        b['offset_y'] = t([g['offset_y'] for g in graphs]).view(-1, 2)
    return b


def query_grid(res):
    xs = (np.arange(res) + 0.5) / res - 0.5
    xx, yy = np.meshgrid(xs, xs)
    return np.c_[xx.ravel(), yy.ravel()].astype(np.float32)


@torch.no_grad()
def occupancy_grid(model, P, res=128, device=None):
    """Predicted occupancy on a res x res grid (rows = y). Works for OccNet and OGDGN."""
    device = device or next(model.parameters()).device
    occ = model.occ if hasattr(model, 'occ') else model
    Pt = torch.as_tensor(P, dtype=torch.float32, device=device)
    fmap = occ.encode(Pt, torch.zeros(len(P), dtype=torch.long, device=device), 1)
    Q = torch.as_tensor(query_grid(res), device=device)
    lg = occ.occ_logits(fmap, Q, torch.zeros(len(Q), dtype=torch.long, device=device))
    return torch.sigmoid(lg).view(res, res).cpu().numpy()


def contour_recon(occ_grid) -> Recon:
    res = occ_grid.shape[0]
    cs = [c for c in measure.find_contours(occ_grid, 0.5) if len(c) >= 5]
    lines, closed = [], []
    for c in cs:
        L = np.c_[(c[:, 1] + 0.5) / res - 0.5, (c[:, 0] + 0.5) / res - 0.5]
        cl = bool(np.allclose(c[0], c[-1]))
        lines.append(L[:-1] if cl else L); closed.append(cl)
    return Recon(lines, closed, None)


def occnet(ckpt, res=128):
    """Baseline: occupancy network + marching squares (the original notebook method)."""
    model, _ = load_model(ckpt)

    def run(P):
        return contour_recon(occupancy_grid(model, P, res))
    return run


def ogdgn(ckpt, decode='topo', denoise=True, tau=0.5, tau_low=0.1, bridge_factor=3.0, min_component=4,
          close_frac=0.1, iters=1, fallback=False):
    """Proposed method.

    decode   'topo' (topology-constrained, default) | 'threshold' (ablation)
    iters    >1: iterative denoise-and-reconnect - move points by the predicted offsets, rebuild the Delaunay
             graph on the cleaned points and predict again (helps when noise exceeds the point spacing)
    fallback True: if no closed curve is found, return the contour of the model's own occupancy field
    """
    model, cfg = load_model(ckpt)
    device = next(model.parameters()).device
    iters = int(iters)

    @torch.no_grad()
    def predict(X):
        g = build_graph(X)
        if len(g['edges']) == 0:
            return g, None
        out = model(to_batch([g], device))
        return g, {k: (v.cpu().numpy() if torch.is_tensor(v) else v) for k, v in out.items() if k != 'fmap'}

    @torch.no_grad()
    def run(P):
        X = P
        for _ in range(iters - 1):  # refinement passes: only move points, keep indices
            _, out = predict(X)
            if out is None or 'offset' not in out:
                break
            X = X + out['offset']
        g, out = predict(X)
        if out is None:
            return Recon(failed=True)
        prob, node_prob = 1 / (1 + np.exp(-out['edge'])), 1 / (1 + np.exp(-out['node']))
        offset = out['offset'] if (denoise and 'offset' in out) else None
        if decode == 'topo':
            deg_pred = out['node_deg'].argmax(-1) if 'node_deg' in out else None
            is_general = bool(cfg.get('use_prox', False) or cfg.get('use_deg', False))
            E = extract_curves(X, g['edges'], prob, node_prob, tau=tau, tau_low=tau_low,
                               bridge_factor=bridge_factor, min_component=min_component, close_frac=close_frac,
                               spacing=g['spacing'], node_deg=deg_pred,
                               allow_open=is_general, allow_nonmanifold=is_general)
        else:
            E = threshold_edges(g['edges'], prob, tau)
        rec = recon_from_edges(X, E, offset)
        if fallback and not any(rec.closed) and hasattr(model, 'occ'):
            return contour_recon(occupancy_grid(model, P))
        return rec
    run.model = model
    return run


# =========================================================================== registry
def get_method(spec: str, ckpt_dir='runs'):
    """spec examples: 'crust', 'alpha_shape', 'ext:fitconnect', 'occnet:runs/occnet_s0/best.pt',
    'ogdgn:runs/ogdgn_s0/best.pt', 'ogdgn:runs/ogdgn_s0/best.pt?decode=threshold&denoise=0'."""
    name, _, arg = spec.partition(':')
    if name == 'ext':
        return external(arg)
    builtin = dict(crust=crust, nn_crust=nn_crust, beta_skeleton=beta_skeleton, gabriel=gabriel,
                   alpha_shape=alpha_shape)
    if name in builtin:
        return builtin[name]
    path, _, query = arg.partition('?')
    kw = {}
    for kv in filter(None, query.split('&')):
        k, v = kv.split('=')
        kw[k] = {'0': False, '1': True}.get(v, float(v) if v.replace('.', '', 1).isdigit() else v)
    if name == 'occnet':
        if 'res' in kw:
            kw['res'] = int(kw['res'])
        return occnet(path, **kw)
    if name == 'ogdgn':
        return ogdgn(path, **kw)
    raise KeyError(spec)


def gt_recon(sample) -> Recon:
    """Oracle: ground-truth connectivity on the (possibly noisy) input points - an upper bound for
    interpolating methods."""
    from .geometry import gt_edges
    closed_ids = ({i for i, c in enumerate(sample['closed']) if c}
                  if 'closed' in sample else None)
    return recon_from_edges(sample['P'], gt_edges(sample['param'], sample['curve_id'], closed_ids=closed_ids))


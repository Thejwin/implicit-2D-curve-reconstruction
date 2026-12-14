"""Evaluation metrics. All distances are in normalised units (shape extent 0.8, box [-0.5,0.5]^2).

geometry : chamfer (symmetric mean), hausdorff, rms_dist (benchmark-style, recon -> GT)
region   : iou of the even-odd interior on a 256^2 grid (only closed output pieces bound a region)
topology : n_pieces, n_open, out_simple (no self-crossings), topo_correct (exactly as many closed, non-crossing
           curves as GT and no open pieces)
edges    : precision / recall / f1 / exact against ground-truth connectivity (interpolating methods only)
"""
from __future__ import annotations

import numpy as np
from scipy.spatial import cKDTree
from shapely.geometry import LinearRing

from .data import inside
from .geometry import gt_edges, sample_polylines, unique_edges
from .methods import Recon, query_grid

IOU_RES = 256
_QG = query_grid(IOU_RES).astype(np.float64)
FAIL_DIST = 1.0


def region_mask(polylines, closed):
    m = np.zeros(len(_QG), bool)
    for L, c in zip(polylines, closed):
        if c and len(L) >= 3:
            m ^= inside([L], _QG)
    return m


def evaluate(recon: Recon, sample: dict, gt_dense: np.ndarray | None = None, gt_mask=None) -> dict:
    curves = sample['curves']
    gt_closed = sample.get('closed', [True] * len(curves))
    if gt_dense is None:
        gt_dense = sample_polylines(curves, gt_closed, 4000)
    S = sample_polylines(recon.polylines, recon.closed, 4000) if not recon.failed else np.zeros((0, 2))
    r = {}
    if len(S):
        d_rg = cKDTree(gt_dense).query(S)[0]
        d_gr = cKDTree(S).query(gt_dense)[0]
        r['chamfer'] = 0.5 * (d_rg.mean() + d_gr.mean())
        r['hausdorff'] = max(d_rg.max(), d_gr.max())
        r['rms_dist'] = float(np.sqrt((d_rg ** 2).mean()))
    else:
        r['chamfer'] = r['hausdorff'] = r['rms_dist'] = FAIL_DIST

    if sample.get('simple', True):
        if gt_mask is None:
            gt_mask = inside(curves, _QG)
        pm = region_mask(recon.polylines, recon.closed)
        r['iou'] = np.logical_and(pm, gt_mask).sum() / max(np.logical_or(pm, gt_mask).sum(), 1)
    else:
        r['iou'] = np.nan  # self-touching GT outline: interior not well defined

    n_closed = int(sum(recon.closed))
    n_open = len(recon.closed) - n_closed
    r['n_pieces'] = len(recon.closed)
    r['n_open'] = n_open
    # output curves must not cross themselves or each other (a self-crossing tangle is not a valid outline)
    simple = True
    if not recon.failed and n_closed:
        rings = [LinearRing(L) for L, c in zip(recon.polylines, recon.closed) if c and len(L) >= 3]
        simple = all(rg.is_valid and rg.is_simple for rg in rings) and not any(
            rings[i].intersects(rings[j]) for i in range(len(rings)) for j in range(i + 1, len(rings)))
    r['out_simple'] = float(simple)
    r['topo_correct'] = float((not recon.failed) and n_open == 0 and n_closed == len(curves) and simple)
    r['failed'] = float(recon.failed)

    if recon.edges is not None and not recon.failed:
        closed_ids = {i for i, c in enumerate(gt_closed) if c}
        G = gt_edges(sample['param'], sample['curve_id'], closed_ids=closed_ids)
        E = unique_edges(recon.edges)
        m = max(len(sample['P']), 1)
        g_code = set((G[:, 0] * m + G[:, 1]).tolist())
        e_code = (E[:, 0] * m + E[:, 1]).tolist() if len(E) else []
        tp = sum(c in g_code for c in e_code)
        r['edge_precision'] = tp / max(len(e_code), 1)
        r['edge_recall'] = tp / max(len(g_code), 1)
        r['edge_f1'] = 2 * tp / max(len(e_code) + len(g_code), 1)
        r['exact'] = float(tp == len(g_code) == len(e_code))
    else:
        r['edge_precision'] = r['edge_recall'] = r['edge_f1'] = r['exact'] = np.nan
    return r

"""Candidate graph + hand-crafted, scale-invariant node/edge descriptors (numpy, CPU, per sample)."""
from __future__ import annotations

import numpy as np

from .geometry import gt_edges, knn_dists, local_pca
from .proximity import (DelaunayGraph, beta_skeleton_mask, crust_mask, gabriel_mask, nn_crust_mask,
                        _mask_from)

NODE_FEATS = ['log_d1', 'log_d2', 'log_d4', 'lin8', 'lin16']
EDGE_FEATS = ['log_len_global', 'log_len_min_local', 'log_len_max_local', 'cos_tan_min', 'cos_tan_max',
              'rank_min', 'rank_max', 'opp_angle_1', 'opp_angle_2', 'hull', 'crust', 'nn_crust', 'gabriel',
              'beta_1.7']
# indices of the classical-algorithm indicator features (removed in the 'no classical cues' ablation)
CLASSICAL_EDGE_IDX = [EDGE_FEATS.index(k) for k in ('crust', 'nn_crust', 'gabriel', 'beta_1.7')]


def _edge_ranks(E, L, n):
    """Rank (0 = shortest) of each edge among the incident edges of each endpoint."""
    rank = np.zeros((len(E), 2), int)
    # each edge appears once per endpoint; rank within each vertex's incident edges by length
    inc_v = np.r_[E[:, 0], E[:, 1]]
    inc_e = np.r_[np.arange(len(E)), np.arange(len(E))]
    order = np.lexsort((L[inc_e], inc_v))
    v_sorted = inc_v[order]
    start = np.r_[0, np.flatnonzero(v_sorted[1:] != v_sorted[:-1]) + 1]
    r = np.arange(len(order)) - np.repeat(start, np.diff(np.r_[start, len(order)]))
    rr = np.empty(len(order), int)
    rr[order] = r
    rank[:, 0], rank[:, 1] = rr[:len(E)], rr[len(E):]
    return rank


def build_graph(P: np.ndarray, sample: dict | None = None) -> dict:
    """Delaunay candidate graph with features; adds labels if a ground-truth `sample` is given."""
    n = len(P)
    dg = DelaunayGraph(P)
    E = dg.edges
    d, _ = knn_dists(P, 4)
    s_loc = d[:, :2].mean(1)                       # local spacing
    s_glob = float(np.median(s_loc)) + 1e-12       # global spacing
    t8, lin8 = local_pca(P, 8)
    _, lin16 = local_pca(P, 16)
    node = np.c_[np.log(d[:, 0] / s_glob + 1e-6), np.log(d[:, 1] / s_glob + 1e-6),
                 np.log(d.mean(1) / s_glob + 1e-6), lin8, lin16].astype(np.float32)

    if len(E):
        a, b = E[:, 0], E[:, 1]
        vec = P[b] - P[a]
        L = np.linalg.norm(vec, axis=1) + 1e-12
        u = vec / L[:, None]
        ca, cb = np.abs((u * t8[a]).sum(1)), np.abs((u * t8[b]).sum(1))
        smin, smax = np.minimum(s_loc[a], s_loc[b]) + 1e-12, np.maximum(s_loc[a], s_loc[b]) + 1e-12
        rank = np.minimum(_edge_ranks(E, L, n), 5) / 5.0
        edge = np.c_[np.log(L / s_glob), np.log(L / smin), np.log(L / smax),
                     np.minimum(ca, cb), np.maximum(ca, cb), rank.min(1), rank.max(1),
                     dg.opp_angles / np.pi, (dg.tri_count == 1),
                     crust_mask(dg), nn_crust_mask(dg), gabriel_mask(dg), beta_skeleton_mask(dg, 1.7)
                     ].astype(np.float32)
    else:
        edge = np.zeros((0, len(EDGE_FEATS)), np.float32)

    g = dict(P=P.astype(np.float32), edges=E.astype(np.int64), node_feat=node, edge_feat=edge,
             spacing=s_glob)
    if sample is not None:
        closed_ids = ({i for i, c in enumerate(sample['closed']) if c}
                      if 'closed' in sample else None)
        G = gt_edges(sample['param'], sample['curve_id'], closed_ids=closed_ids)
        g['edge_y'] = _mask_from(E, G).astype(np.float32) if len(E) else np.zeros(0, np.float32)
        g['gt_edges'] = G
        g['node_y'] = (sample['curve_id'] >= 0).astype(np.float32)
        deg = np.zeros(n, dtype=np.int64)
        if len(G):
            np.add.at(deg, G[:, 0], 1)
            np.add.at(deg, G[:, 1], 1)
        deg[sample['curve_id'] < 0] = 0
        g['node_deg_y'] = np.clip(deg, 0, 3)
        g['offset_y'] = (sample['foot'] - P).astype(np.float32)
        g['n_gt_edges'] = len(G)
    return g

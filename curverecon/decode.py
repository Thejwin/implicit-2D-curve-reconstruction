"""Topology-constrained extraction of curves from edge probabilities.

Greedy degree-constrained selection (a 2-matching heuristic):
  phase 1  accept edges in decreasing probability while both endpoints have degree < 2; a cycle may only be
           closed if it has >= min_cycle vertices.
  phase 2  continue down to tau_low but only to *extend or join* existing chains (repairs fragments).
  phase 3  bridge remaining open-chain endpoints that are close (any pair, not only Delaunay edges).
  phase 3b close a long chain whose two ends are within close_frac x (chain length) of each other.
  phase 4  drop tiny components (noise / outliers).
The output is always a 1-manifold (every vertex degree <= 2), unlike threshold-based selection.
"""
from __future__ import annotations

import numpy as np
from scipy.spatial import cKDTree


class _DSU:
    def __init__(self, n):
        self.p = np.arange(n)
        self.size = np.ones(n, int)

    def find(self, x):
        while self.p[x] != x:
            self.p[x] = self.p[self.p[x]]
            x = self.p[x]
        return x

    def union(self, a, b):
        a, b = self.find(a), self.find(b)
        if a == b:
            return a
        if self.size[a] < self.size[b]:
            a, b = b, a
        self.p[b] = a
        self.size[a] += self.size[b]
        return a


def extract_curves(P, edges, prob, node_prob=None, tau=0.5, tau_low=0.1, node_tau=0.5, min_cycle=4,
                   min_component=4, bridge_factor=3.0, close_frac=0.1, spacing=None, return_phases=False,
                   node_deg=None, allow_open=False, allow_nonmanifold=False):
    """Return the selected edges (K,2) forming a set of paths/cycles (or non-manifold graphs).

    With return_phases=True also returns, per selected edge, the phase that added it (1, 2, 3 = bridge,
    4 = loop closing) and the edges dropped as tiny components.
    """
    n = len(P)
    empty = np.zeros((0, 2), np.int64)
    if len(edges) == 0:
        return (empty, np.zeros(0, int), empty) if return_phases else empty
    alive = np.ones(n, bool) if node_prob is None else node_prob >= node_tau
    max_deg = np.full(n, 2, int)
    if allow_nonmanifold:
        if node_deg is not None:
            max_deg[node_deg == 3] = 4
        else:
            max_deg[:] = 4
    true_end = (node_deg == 1) if (allow_open and node_deg is not None) else np.zeros(n, bool)

    deg = np.zeros(n, int)
    dsu = _DSU(n)
    chosen, phase_of = [], []
    cur = [1]

    def try_add(a, b, extend_only=False, edge_prob=1.0):
        ma = 4 if (allow_nonmanifold and edge_prob >= max(tau, 0.7)) else max_deg[a]
        mb = 4 if (allow_nonmanifold and edge_prob >= max(tau, 0.7)) else max_deg[b]
        if not (alive[a] and alive[b]) or deg[a] >= ma or deg[b] >= mb:
            return False
        if extend_only and deg[a] == 0 and deg[b] == 0:
            return False
        ra, rb = dsu.find(a), dsu.find(b)
        if ra == rb and dsu.size[ra] < min_cycle:
            return False
        dsu.union(a, b)
        deg[a] += 1; deg[b] += 1
        chosen.append((a, b)); phase_of.append(cur[0])
        return True

    order = np.argsort(-prob, kind='stable')
    for k in order:
        if prob[k] < tau:
            break
        try_add(*edges[k], edge_prob=float(prob[k]))
    cur[0] = 2
    for k in order:
        if prob[k] < tau_low:
            break
        if tau_low <= prob[k] < tau:
            try_add(*edges[k], extend_only=True, edge_prob=float(prob[k]))

    # phase 3: bridge open ends (skipping vertices predicted as true open-curve endpoints)
    cur[0] = 3
    if bridge_factor and bridge_factor > 0:
        ends = np.flatnonzero((deg == 1) & alive & (~true_end))
        if len(ends) >= 2:
            sp = spacing if spacing is not None else _spacing(P)
            tree = cKDTree(P[ends])
            pairs = tree.query_pairs(bridge_factor * sp, output_type='ndarray')
            if len(pairs):
                d = np.linalg.norm(P[ends[pairs[:, 0]]] - P[ends[pairs[:, 1]]], axis=1)
                for i in np.argsort(d):
                    try_add(ends[pairs[i, 0]], ends[pairs[i, 1]])

    # phase 3b: close nearly-closed chains (skipped for open-curve mode without endpoint predictions).
    cur[0] = 4
    if close_frac and close_frac > 0 and not (allow_open and node_deg is None):
        sp = spacing if spacing is not None else _spacing(P)
        ends = np.flatnonzero((deg == 1) & alive & (~true_end))
        by_root = {}
        for v in ends:
            by_root.setdefault(dsu.find(int(v)), []).append(v)
        cands = []
        for r, vs in by_root.items():
            if len(vs) == 2 and dsu.size[r] >= max(min_cycle, 8):
                gap = float(np.linalg.norm(P[vs[0]] - P[vs[1]]))
                if gap <= max(bridge_factor * sp, close_frac * dsu.size[r] * sp):
                    cands.append((gap, vs[0], vs[1]))
        for _, a, b in sorted(cands):
            try_add(a, b)

    if not chosen:
        return (empty, np.zeros(0, int), empty) if return_phases else empty
    E = np.array(chosen, np.int64)
    roots = np.array([dsu.find(int(a)) for a in E[:, 0]])
    keep = dsu.size[roots] >= min_component
    if return_phases:
        return np.sort(E[keep], axis=1), np.array(phase_of)[keep], np.sort(E[~keep], axis=1)
    return np.sort(E[keep], axis=1)


def threshold_edges(edges, prob, tau=0.5):
    """Plain thresholding (ablation: no topology constraint)."""
    return edges[prob >= tau]


def _spacing(P):
    d, _ = cKDTree(P).query(P, k=min(3, len(P)))
    return float(np.median(d[:, 1:].mean(1))) if len(P) > 1 else 1.0

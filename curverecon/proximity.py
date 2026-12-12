"""Delaunay-based proximity graphs: the candidate graph of the proposed method and classical baselines.

References
----------
Crust      : Amenta, Bern, Eppstein. The crust and the beta-skeleton. Graph. Models Image Proc. 1998.
NN-crust   : Dey, Kumar. A simple provable algorithm for curve reconstruction. SODA 1999.
beta-skel. : Kirkpatrick, Radke 1985; for curves see Amenta et al. 1998 (beta ~ 1.7).
alpha-shape: Edelsbrunner, Kirkpatrick, Seidel 1983.
"""
from __future__ import annotations

import numpy as np
from scipy.spatial import Delaunay, Voronoi, cKDTree, QhullError

from .geometry import unique_edges, knn_dists


class DelaunayGraph:
    """Delaunay triangulation of P with edge list and, per edge, the angles opposite to it."""

    def __init__(self, P: np.ndarray):
        self.P = P
        n = len(P)
        self.ok = n >= 3
        if self.ok:
            try:
                self.simplices = Delaunay(P).simplices
            except (QhullError, ValueError):
                self.ok = False
        if not self.ok:  # degenerate (collinear / tiny): fall back to a 2-NN graph
            self.simplices = np.zeros((0, 3), np.int64)
            if n >= 2:
                _, nn = knn_dists(P, min(2, n - 1))
                self.edges = unique_edges(np.c_[np.repeat(np.arange(n), nn.shape[1]), nn.ravel()])
            else:
                self.edges = np.zeros((0, 2), np.int64)
            self.opp_angles = np.zeros((len(self.edges), 2))
            self.tri_count = np.zeros(len(self.edges), int)
            return
        S = self.simplices
        # each triangle contributes 3 (edge, opposite vertex) pairs
        e = np.vstack([S[:, [0, 1]], S[:, [1, 2]], S[:, [2, 0]]])
        o = np.r_[S[:, 2], S[:, 0], S[:, 1]]
        e_sorted = np.sort(e, axis=1)
        self.edges, inv = np.unique(e_sorted, axis=0, return_inverse=True)
        inv = inv.ravel()
        a, b, c = P[e_sorted[:, 0]], P[e_sorted[:, 1]], P[o]
        u, v = a - c, b - c
        cosang = (u * v).sum(1) / np.maximum(np.linalg.norm(u, axis=1) * np.linalg.norm(v, axis=1), 1e-18)
        ang = np.arccos(np.clip(cosang, -1, 1))
        # store up to two opposite angles per edge, largest first (0 if hull edge)
        self.opp_angles = np.zeros((len(self.edges), 2))
        self.tri_count = np.bincount(inv, minlength=len(self.edges))
        order = np.lexsort((-ang, inv))
        slot = np.zeros(len(inv), int)
        inv_o = inv[order]
        slot[1:] = (inv_o[1:] == inv_o[:-1]).astype(int)
        self.opp_angles[inv_o, slot] = ang[order]

    def edge_index(self):
        """dict (i,j) -> row in self.edges."""
        return {(int(a), int(b)): k for k, (a, b) in enumerate(self.edges)}


def _mask_from(edges: np.ndarray, subset: np.ndarray) -> np.ndarray:
    if len(subset) == 0 or len(edges) == 0:
        return np.zeros(len(edges), bool)
    m = edges.max() + 1
    m = max(m, subset.max() + 1)
    code = edges[:, 0] * m + edges[:, 1]
    sub = subset[:, 0] * m + subset[:, 1]
    return np.isin(code, sub)


# --------------------------------------------------------------------------- crust
def crust_edges(P: np.ndarray) -> np.ndarray:
    """Crust: Delaunay edges of P that survive in Del(P u Voronoi vertices of P)."""
    n = len(P)
    if n < 4:
        return DelaunayGraph(P).edges
    try:
        V = Voronoi(P).vertices
        span = np.abs(P).max() + 1.0
        V = V[np.abs(V).max(1) < 10 * span]
        S = Delaunay(np.vstack([P, V])).simplices
    except (QhullError, ValueError):
        return DelaunayGraph(P).edges
    E = np.vstack([S[:, [0, 1]], S[:, [1, 2]], S[:, [0, 2]]])
    return unique_edges(E[(E < n).all(1)])


def crust_mask(dg: DelaunayGraph) -> np.ndarray:
    return _mask_from(dg.edges, crust_edges(dg.P))


# --------------------------------------------------------------------------- NN-crust
def nn_crust_mask(dg: DelaunayGraph) -> np.ndarray:
    """NN-crust: nearest-neighbour edge plus the shortest 'half-neighbour' edge pointing the other way."""
    P, E = dg.P, dg.edges
    n = len(P)
    keep = np.zeros(len(E), bool)
    if len(E) == 0:
        return keep
    L = np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1)
    inc = [[] for _ in range(n)]
    for k, (a, b) in enumerate(E):
        inc[a].append(k)
        inc[b].append(k)
    for p in range(n):
        ks = inc[p]
        if not ks:
            continue
        ks = np.array(ks)
        ks = ks[np.argsort(L[ks])]
        k0 = ks[0]
        keep[k0] = True
        q = E[k0, 1] if E[k0, 0] == p else E[k0, 0]
        dq = P[q] - P[p]
        for k in ks[1:]:
            r = E[k, 1] if E[k, 0] == p else E[k, 0]
            if np.dot(P[r] - P[p], dq) < 0:  # angle > 90 degrees
                keep[k] = True
                break
    return keep


# --------------------------------------------------------------------------- beta-skeleton (lune based)
def beta_skeleton_mask(dg: DelaunayGraph, beta: float = 1.7) -> np.ndarray:
    """Lune-based beta-skeleton (beta >= 1): keep edge pq if its lune contains no other point."""
    P, E = dg.P, dg.edges
    if len(E) == 0:
        return np.zeros(0, bool)
    a, b = P[E[:, 0]], P[E[:, 1]]
    d = np.linalg.norm(b - a, axis=1)
    r = beta * d / 2
    c1 = (1 - beta / 2) * a + (beta / 2) * b
    c2 = (beta / 2) * a + (1 - beta / 2) * b
    tree = cKDTree(P)
    cand = tree.query_ball_point(c1, r * (1 - 1e-9))
    keep = np.ones(len(E), bool)
    for k, idx in enumerate(cand):
        if not idx:
            continue
        idx = np.asarray(idx)
        idx = idx[(idx != E[k, 0]) & (idx != E[k, 1])]
        if len(idx) and (np.linalg.norm(P[idx] - c2[k], axis=1) < r[k] * (1 - 1e-9)).any():
            keep[k] = False
    return keep


def gabriel_mask(dg: DelaunayGraph) -> np.ndarray:
    return beta_skeleton_mask(dg, 1.0)


# --------------------------------------------------------------------------- alpha shape
def alpha_shape_mask(dg: DelaunayGraph, alpha: float) -> np.ndarray:
    """Boundary of the alpha-complex: edges of the complex with at most one alpha-triangle."""
    P, E, S = dg.P, dg.edges, dg.simplices
    if len(E) == 0:
        return np.zeros(0, bool)
    if len(S):
        A, B, C = P[S[:, 0]], P[S[:, 1]], P[S[:, 2]]
        la, lb, lc = (np.linalg.norm(B - C, axis=1), np.linalg.norm(A - C, axis=1),
                      np.linalg.norm(A - B, axis=1))
        area2 = np.abs((B - A)[:, 0] * (C - A)[:, 1] - (B - A)[:, 1] * (C - A)[:, 0])
        R = la * lb * lc / np.maximum(2 * area2, 1e-18)
        kept = S[R < alpha]
    else:
        kept = np.zeros((0, 3), int)
    eidx = dg.edge_index()
    cnt = np.zeros(len(E), int)
    for t in kept:
        for i, j in ((t[0], t[1]), (t[1], t[2]), (t[0], t[2])):
            cnt[eidx[(min(i, j), max(i, j))]] += 1
    # singular edges: Gabriel edges with half-length < alpha
    L = np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1)
    singular = (cnt == 0) & (L / 2 < alpha) & gabriel_mask(dg)
    return (cnt == 1) | singular


def default_alpha(P: np.ndarray, scale: float = 0.6) -> float:
    """alpha relative to sampling density: `scale` x 98th percentile of 2nd-NN distance."""
    d, _ = knn_dists(P, 2)
    return float(scale * np.percentile(d[:, -1], 98))

"""Basic planar geometry used everywhere: normalisation, arclength, projection, graph -> polylines."""
from __future__ import annotations

import numpy as np
from scipy.spatial import cKDTree

EXTENT = 0.8  # longest bounding-box side after normalisation; working box is [-0.5, 0.5]^2


# --------------------------------------------------------------------------- normalisation
def normalize(P: np.ndarray, ref: np.ndarray | None = None, extent: float = EXTENT):
    """Centre on the bounding box of `ref` (default P) and scale its longest side to `extent`.

    Returns (P_normalised, centre, scale) so that P = P_normalised / scale + centre.
    """
    ref = P if ref is None else ref
    lo, hi = ref.min(0), ref.max(0)
    c = (lo + hi) / 2
    s = extent / max(float((hi - lo).max()), 1e-12)
    return (P - c) * s, c, s


# --------------------------------------------------------------------------- arclength helpers
def closed_cumlen(G: np.ndarray):
    """Closed polyline G (M,2) -> (G with first vertex appended, cumulative arclength (M+1,))."""
    H = np.vstack([G, G[:1]])
    seg = np.linalg.norm(np.diff(H, axis=0), axis=1)
    return H, np.r_[0.0, np.cumsum(seg)]


def open_cumlen(G: np.ndarray):
    """Open polyline G (M,2) -> (G, cumulative arclength (M,))."""
    seg = np.linalg.norm(np.diff(G, axis=0), axis=1)
    return G, np.r_[0.0, np.cumsum(seg)]


def polyline_length(L: np.ndarray, closed: bool) -> float:
    H = np.vstack([L, L[:1]]) if closed else L
    return float(np.linalg.norm(np.diff(H, axis=0), axis=1).sum())


def sample_closed(G: np.ndarray, t: np.ndarray) -> np.ndarray:
    """Points at arclength fractions t in [0,1) along closed polyline G."""
    H, cum = closed_cumlen(G)
    s = (np.asarray(t) % 1.0) * cum[-1]
    return np.c_[np.interp(s, cum, H[:, 0]), np.interp(s, cum, H[:, 1])]


def sample_open(G: np.ndarray, t: np.ndarray) -> np.ndarray:
    """Points at arclength fractions t in [0,1] along open polyline G."""
    H, cum = open_cumlen(G)
    s = np.clip(np.asarray(t), 0.0, 1.0) * cum[-1]
    return np.c_[np.interp(s, cum, H[:, 0]), np.interp(s, cum, H[:, 1])]


def arclength_resample(G: np.ndarray, n: int, closed: bool = True) -> np.ndarray:
    if closed:
        return sample_closed(G, np.arange(n) / n)
    return sample_open(G, np.linspace(0.0, 1.0, n))


def sample_polylines(polylines, closed, n: int = 2000) -> np.ndarray:
    """About n points spread uniformly (by length) over a set of open/closed polylines."""
    lines = [np.vstack([L, L[:1]]) if c else L for L, c in zip(polylines, closed) if len(L) >= 2]
    lens = [float(np.linalg.norm(np.diff(L, axis=0), axis=1).sum()) for L in lines]
    tot = sum(lens)
    if tot <= 0:
        return np.zeros((0, 2))
    out = []
    for L, ln in zip(lines, lens):
        if ln <= 0:
            continue
        cum = np.r_[0.0, np.cumsum(np.linalg.norm(np.diff(L, axis=0), axis=1))]
        s = np.linspace(0, ln, max(2, int(round(n * ln / tot))))
        out.append(np.c_[np.interp(s, cum, L[:, 0]), np.interp(s, cum, L[:, 1])])
    return np.vstack(out)


def project_to_closed(P: np.ndarray, G: np.ndarray):
    """Project points onto closed polyline G.

    Returns (foot points (N,2), distances (N,), arclength fraction in [0,1) (N,)).
    """
    A = G
    B = np.roll(G, -1, axis=0)
    AB = B - A
    L2 = np.maximum((AB ** 2).sum(-1), 1e-18)
    _, cum = closed_cumlen(G)
    total = max(cum[-1], 1e-18)
    foot = np.empty_like(P, dtype=float)
    dist = np.empty(len(P))
    frac = np.empty(len(P))
    # chunk to bound memory: N x M x 2
    for s in range(0, len(P), 512):
        Pc = P[s:s + 512]
        AP = Pc[:, None, :] - A[None]
        t = np.clip((AP * AB[None]).sum(-1) / L2[None], 0.0, 1.0)
        proj = A[None] + t[..., None] * AB[None]
        d = np.linalg.norm(Pc[:, None, :] - proj, axis=-1)
        j = d.argmin(1)
        r = np.arange(len(Pc))
        foot[s:s + 512] = proj[r, j]
        dist[s:s + 512] = d[r, j]
        frac[s:s + 512] = (cum[j] + t[r, j] * np.sqrt(L2[j])) / total
    return foot, dist, frac % 1.0


# --------------------------------------------------------------------------- point-set helpers
def dedupe(P: np.ndarray, decimals: int = 9):
    """Remove exact/near duplicate points. Returns (unique points, index of kept rows)."""
    _, idx = np.unique(np.round(P, decimals), axis=0, return_index=True)
    idx = np.sort(idx)
    return P[idx], idx


def knn_dists(P: np.ndarray, k: int):
    """Distances/indices to k nearest *other* points (N,k)."""
    k_eff = min(k + 1, len(P))
    d, i = cKDTree(P).query(P, k=k_eff)
    d, i = np.atleast_2d(d)[:, 1:], np.atleast_2d(i)[:, 1:]
    if d.shape[1] < k:  # tiny inputs: pad with last column
        pad = k - d.shape[1]
        d = np.c_[d, np.repeat(d[:, -1:], pad, 1)] if d.shape[1] else np.ones((len(P), k))
        i = np.c_[i, np.repeat(i[:, -1:], pad, 1)] if i.shape[1] else np.zeros((len(P), k), int)
    return d, i


def local_pca(P: np.ndarray, k: int = 8):
    """Per-point dominant direction (unit tangent) and linearity in [0,1] from k-NN PCA."""
    _, nn = knn_dists(P, k)
    X = P[nn] - P[nn].mean(1, keepdims=True)
    C = np.einsum('nki,nkj->nij', X, X) / max(k, 1)
    w, v = np.linalg.eigh(C)                     # ascending eigenvalues
    tangent = v[:, :, 1]
    linearity = (w[:, 1] - w[:, 0]) / np.maximum(w[:, 1], 1e-18)
    return tangent, linearity


# --------------------------------------------------------------------------- graphs
def unique_edges(E: np.ndarray) -> np.ndarray:
    if len(E) == 0:
        return np.zeros((0, 2), dtype=np.int64)
    E = np.sort(np.asarray(E, dtype=np.int64), axis=1)
    E = E[E[:, 0] != E[:, 1]]
    return np.unique(E, axis=0)


def edges_to_polylines(edges: np.ndarray, n: int):
    """Split an edge graph into maximal paths/cycles.

    Vertices of degree != 2 are path ends, so a manifold result (all degree 2) gives pure cycles.
    Returns (list of index arrays, list of closed flags).
    """
    edges = unique_edges(edges)
    adj = [[] for _ in range(n)]
    for a, b in edges:
        adj[a].append(b)
        adj[b].append(a)
    deg = np.array([len(a) for a in adj])
    used = set()
    paths, closed = [], []

    def key(a, b):
        return (a, b) if a < b else (b, a)

    def walk(start, nxt):
        path = [start, nxt]
        used.add(key(start, nxt))
        prev, cur = start, nxt
        while deg[cur] == 2:
            cand = [w for w in adj[cur] if key(cur, w) not in used]
            if not cand:
                break
            prev, cur = cur, cand[0]
            used.add(key(prev, cur))
            path.append(cur)
        return path

    for v in np.flatnonzero((deg > 0) & (deg != 2)):
        for w in adj[v]:
            if key(v, w) in used:
                continue
            p = walk(v, w)
            if len(p) > 2 and p[-1] == p[0]:
                paths.append(np.array(p[:-1])); closed.append(True)
            else:
                paths.append(np.array(p)); closed.append(False)
    for v in np.flatnonzero(deg == 2):
        for w in adj[v]:
            if key(v, w) in used:
                continue
            p = walk(v, w)
            if p[-1] == p[0]:
                paths.append(np.array(p[:-1])); closed.append(True)
            else:
                paths.append(np.array(p)); closed.append(False)
    return paths, closed


def gt_edges(param: np.ndarray, curve_id: np.ndarray, closed_ids=None) -> np.ndarray:
    """Ground-truth connectivity: consecutive points by arclength parameter on each curve.

    param in [0,1), curve_id >= 0 for curve points, -1 for outliers. Curves are closed unless their
    id is missing from `closed_ids` (None = all closed).
    """
    out = []
    for c in np.unique(curve_id[curve_id >= 0]):
        idx = np.flatnonzero(curve_id == c)
        if len(idx) < 2:
            continue
        order = idx[np.argsort(param[idx], kind='stable')]
        out.append(np.c_[order[:-1], order[1:]])
        if (closed_ids is None or c in closed_ids) and len(order) >= 3:
            out.append(np.array([[order[-1], order[0]]]))
    return unique_edges(np.vstack(out)) if out else np.zeros((0, 2), np.int64)

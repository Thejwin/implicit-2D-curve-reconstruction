"""Data: synthetic training shapes, curve-benchmark loader, and the test-time corruption protocol.

Every sample is a dict
    P        (N,2) float   input points (normalised to [-0.5,0.5]^2, shape extent ~0.8)
    curve_id (N,)  int     index of the ground-truth curve a point was sampled from, -1 = outlier
    param    (N,)  float   arclength fraction of the point's *clean* position on its curve
    foot     (N,2) float   clean position on the curve (= P for outliers); target of the denoising head
    curves   list[(M,2)]   ground-truth curves (closed or open)
    closed   list[bool]    whether each ground-truth curve is closed
"""
from __future__ import annotations

import os
import zlib
from dataclasses import dataclass

import numpy as np
from matplotlib.path import Path
from shapely.geometry import LinearRing, LineString, Polygon

from .geometry import (arclength_resample, dedupe, normalize, polyline_length,
                       project_to_closed, sample_closed, sample_open)


# =========================================================================== synthetic shapes
def _fourier_shape(rng, M=800):
    K, p = rng.integers(3, 9), rng.uniform(1.0, 2.0)
    t = np.linspace(0, 2 * np.pi, M, endpoint=False)
    x, y = np.zeros(M), np.zeros(M)
    for k in range(1, K + 1):
        a = rng.normal(0, 1 / k ** p, 4)
        x += a[0] * np.cos(k * t) + a[1] * np.sin(k * t)
        y += a[2] * np.cos(k * t) + a[3] * np.sin(k * t)
    return np.c_[x, y]


def _star_polygon(rng):
    m = rng.integers(5, 14)
    ang = np.sort(rng.uniform(0, 2 * np.pi, m))
    r = rng.uniform(0.35, 1.0, m)
    return np.c_[r * np.cos(ang), r * np.sin(ang)]


def _sharp_corner_polygon(rng):
    """Simple polygon with pronounced sharp acute/right/reflex corners."""
    mode = rng.choice(['gear', 'zigzag_ring', 'poly'])
    if mode == 'gear':
        m = int(rng.integers(4, 10)) * 2
        ang = np.linspace(0, 2 * np.pi, m, endpoint=False) + rng.uniform(-0.08, 0.08, m)
        r_lo, r_hi = rng.uniform(0.25, 0.48), rng.uniform(0.75, 1.0)
        r = np.where(np.arange(m) % 2 == 0, r_hi, r_lo) * rng.uniform(0.85, 1.05, m)
        return np.c_[r * np.cos(ang), r * np.sin(ang)]
    if mode == 'zigzag_ring':
        m = int(rng.integers(6, 14))
        ang = np.sort(rng.uniform(0, 2 * np.pi, m))
        r = rng.uniform(0.25, 1.0, m)
        pts = np.c_[r * np.cos(ang), r * np.sin(ang)]
        # insert sharp inward/outward notches on a few edges
        out = []
        for i in range(m):
            a, b = pts[i], pts[(i + 1) % m]
            out.append(a)
            if rng.random() < 0.5:
                mid = 0.5 * (a + b)
                nrm = np.array([-(b[1] - a[1]), b[0] - a[0]])
                nrm /= max(np.linalg.norm(nrm), 1e-12)
                out.append(mid + rng.uniform(-0.35, 0.35) * np.linalg.norm(b - a) * nrm)
        return np.array(out)
    m = int(rng.integers(5, 12))
    ang = np.sort(rng.uniform(0, 2 * np.pi, m))
    r = rng.uniform(0.2, 1.0, m)
    return np.c_[r * np.cos(ang), r * np.sin(ang)]


def random_curve(rng, M=800) -> np.ndarray:
    """One simple closed curve: smooth, star, decimated, or sharp-cornered polygon."""
    for _ in range(200):
        kind = rng.choice(['smooth', 'star', 'decimated', 'sharp'], p=[0.35, 0.20, 0.20, 0.25])
        if kind == 'smooth':
            G = _fourier_shape(rng, M)
        elif kind == 'star':
            G = arclength_resample(_star_polygon(rng), M)
        elif kind == 'sharp':
            G = arclength_resample(_sharp_corner_polygon(rng), M)
        else:
            S = _fourier_shape(rng, 400)
            G = arclength_resample(S[np.sort(rng.choice(len(S), rng.integers(8, 31), replace=False))], M)
        if not LinearRing(G).is_simple:
            continue
        lo, hi = G.min(0), G.max(0)
        if Polygon(G).area < 0.12 * np.prod(hi - lo):  # reject slivers
            continue
        return G
    raise RuntimeError('could not generate a simple curve')


def random_open_curve(rng, M=800) -> np.ndarray:
    """One simple open curve: smooth arc/spiral/wave or sharp-cornered open polyline."""
    for _ in range(200):
        kind = rng.choice(['arc', 'spiral', 'sharp_open'], p=[0.40, 0.25, 0.35])
        if kind == 'arc':
            t = np.linspace(0.0, 1.0, M)
            K = int(rng.integers(2, 6))
            x = t * rng.uniform(0.8, 1.4)
            y = np.zeros(M)
            for k in range(1, K + 1):
                amp = rng.normal(0, 0.35 / k ** 1.3)
                ph = rng.uniform(0, 2 * np.pi)
                x += rng.normal(0, 0.15 / k ** 1.5) * np.sin(k * np.pi * t + ph)
                y += amp * np.sin(k * np.pi * t + rng.uniform(0, 2 * np.pi))
            G = np.c_[x, y]
        elif kind == 'spiral':
            turns = rng.uniform(0.75, 2.2)
            t = np.linspace(0.15, 1.0, M)
            ang = 2 * np.pi * turns * t + rng.uniform(0, 2 * np.pi)
            r = 0.15 + 0.85 * t + rng.uniform(-0.08, 0.08) * np.sin(4 * np.pi * t)
            G = np.c_[r * np.cos(ang), r * np.sin(ang)]
        else:
            m = int(rng.integers(4, 11))
            pts = [np.zeros(2)]
            ang = rng.uniform(0, 2 * np.pi)
            for _ in range(m - 1):
                ang += rng.choice([-1, 1]) * rng.uniform(0.45, 2.2)
                step = rng.uniform(0.2, 0.8)
                pts.append(pts[-1] + step * np.array([np.cos(ang), np.sin(ang)]))
            G = arclength_resample(np.array(pts), M, closed=False)
        G, _, _ = normalize(G, extent=1.0)
        if not LineString(G).is_simple:
            continue
        if np.linalg.norm(G[0] - G[-1]) < 0.18:  # keep endpoints clearly separated
            continue
        return arclength_resample(G, M, closed=False)
    raise RuntimeError('could not generate a simple open curve')


def random_self_intersecting_curve(rng, M=800) -> tuple[np.ndarray, bool]:
    """One self-intersecting curve (closed figure-8 / Lissajous / crossing loop, or open loop)."""
    for _ in range(200):
        kind = rng.choice(['lissajous', 'fourier_cross', 'open_loop'], p=[0.45, 0.35, 0.20])
        if kind == 'lissajous':
            a, b = rng.choice([(1, 2), (2, 3), (1, 3), (3, 4), (2, 5)])
            t = np.linspace(0, 2 * np.pi, M, endpoint=False)
            ph = rng.uniform(0, np.pi)
            x = np.sin(a * t + ph) + rng.normal(0, 0.12) * np.cos((a + 1) * t)
            y = np.sin(b * t) + rng.normal(0, 0.12) * np.sin((b + 1) * t)
            G = np.c_[x, y]
            closed = True
        elif kind == 'fourier_cross':
            G = _fourier_shape(rng, M)
            closed = True
        else:
            t = np.linspace(-1.0, 1.0, M)
            loops = rng.uniform(1.1, 1.8)
            x = t + rng.uniform(0.35, 0.65) * np.sin(loops * np.pi * t)
            y = rng.uniform(0.35, 0.7) * np.cos(loops * np.pi * t) + rng.normal(0, 0.15) * t
            G = np.c_[x, y]
            closed = False
        G, _, _ = normalize(G, extent=1.0)
        lo, hi = G.min(0), G.max(0)
        if min(hi - lo) < 0.2:
            continue
        geom = LinearRing(G) if closed else LineString(G)
        if geom.is_simple:
            continue
        if not closed and np.linalg.norm(G[0] - G[-1]) < 0.15:
            continue
        return arclength_resample(G, M, closed=closed), closed
    raise RuntimeError('could not generate a self-intersecting curve')


def random_scene(rng, p_two=0.20, p_hole=0.15, p_multi_conn=0.15, p_open=0.20, p_self_intersect=0.15):
    """Compose a 2D scene: closed, multi-curve, hole, multiply connected, open, or self-intersecting.

    Returns (curves, closed_flags).
    """
    u = rng.random()
    c1 = p_two
    c2 = c1 + p_hole
    c3 = c2 + p_multi_conn
    c4 = c3 + p_open
    c5 = c4 + p_self_intersect

    if u < c1:  # two disjoint closed curves side by side
        for _ in range(50):
            A, B = random_curve(rng), random_curve(rng)
            A, _, _ = normalize(A, extent=rng.uniform(0.3, 0.42))
            B, _, _ = normalize(B, extent=rng.uniform(0.3, 0.42))
            ang = rng.uniform(0, np.pi)
            off = 0.22 * np.array([np.cos(ang), np.sin(ang)])
            A, B = A + off, B - off
            if not Polygon(A).buffer(0.02).intersects(Polygon(B)):
                return [A, B], [True, True]

    if u < c2:  # outer curve with 1 inner hole
        for _ in range(50):
            A = random_curve(rng)
            A, _, _ = normalize(A, extent=rng.uniform(0.65, 0.85))
            B = random_curve(rng)
            B, _, _ = normalize(B, extent=rng.uniform(0.15, 0.3))
            B = B + rng.uniform(-0.15, 0.15, 2)
            if Polygon(A).buffer(-0.03).contains(Polygon(B)):
                return [A, B], [True, True]

    if u < c3:  # multiply connected: outer curve with 2-4 disjoint inner holes
        n_holes = int(rng.integers(2, 5))
        for _ in range(40):
            outer = random_curve(rng)
            outer, _, _ = normalize(outer, extent=rng.uniform(0.72, 0.85))
            outer_poly = Polygon(outer).buffer(-0.025)
            holes, hole_polys = [], []
            for _ in range(n_holes * 15):
                if len(holes) == n_holes:
                    break
                h = random_curve(rng)
                h, _, _ = normalize(h, extent=rng.uniform(0.11, 0.22))
                h = h + rng.uniform(-0.26, 0.26, 2)
                hp = Polygon(h)
                if outer_poly.contains(hp) and not any(hp.buffer(0.02).intersects(q) for q in hole_polys):
                    holes.append(h)
                    hole_polys.append(hp)
            if len(holes) >= 2:
                curves = [outer] + holes
                return curves, [True] * len(curves)

    if u < c4:  # 1 or 2 disjoint open curves
        if rng.random() < 0.35:
            for _ in range(40):
                A, B = random_open_curve(rng), random_open_curve(rng)
                A, _, _ = normalize(A, extent=rng.uniform(0.35, 0.50))
                B, _, _ = normalize(B, extent=rng.uniform(0.35, 0.50))
                ang = rng.uniform(0, np.pi)
                off = 0.22 * np.array([np.cos(ang), np.sin(ang)])
                A, B = A + off, B - off
                if not LineString(A).buffer(0.025).intersects(LineString(B)):
                    return [A, B], [False, False]
        G = random_open_curve(rng)
        G, _, _ = normalize(G, extent=rng.uniform(0.6, 0.85))
        return [G + rng.uniform(-0.02, 0.02, 2)], [False]

    if u < c5:  # self-intersecting curve
        G, is_closed = random_self_intersecting_curve(rng)
        G, _, _ = normalize(G, extent=rng.uniform(0.6, 0.85))
        return [G + rng.uniform(-0.02, 0.02, 2)], [is_closed]

    G = random_curve(rng)
    G, _, _ = normalize(G, extent=rng.uniform(0.6, 0.85))
    return [G + rng.uniform(-0.02, 0.02, 2)], [True]


def inside(curves, Q: np.ndarray, closed=None) -> np.ndarray:
    """Even-odd inside test against closed curves (open curves do not bound an interior)."""
    y = np.zeros(len(Q), bool)
    if closed is None:
        closed = [True] * len(curves)
    for G, is_closed in zip(curves, closed):
        if is_closed:
            y ^= Path(G).contains_points(Q)
    return y


def _sample_param(rng, n, uniform_jitter=True, nonuniform=False, closed=True):
    if nonuniform:  # density varying smoothly along the curve (up to ~6x)
        t = np.linspace(0, 1, 2048, endpoint=not closed)
        k = rng.integers(1, 4)
        dens = 1 + rng.uniform(0.5, 0.85) * np.sin(2 * np.pi * k * t + rng.uniform(0, 2 * np.pi))
        cdf = np.r_[0, np.cumsum(dens)]; cdf /= cdf[-1]
        u = np.sort(rng.uniform(0, 1, n))
        res = np.interp(u, cdf, np.r_[t, 1.0])
        return res % 1.0 if closed else np.clip(res, 0.0, 1.0)
    if uniform_jitter:
        t = np.sort(rng.uniform(0, 1, n))
        if not closed and n >= 2:
            t[0], t[-1] = 0.0, 1.0
        return t
    if closed:
        return (np.arange(n) + rng.uniform()) / n % 1.0
    return np.linspace(0.0, 1.0, n)


def sample_scene(curves, rng, n_total, sigma=0.0, outlier_frac=0.0, nonuniform=False, closed=None):
    """Sample points on curves (length-proportional), add Gaussian noise and uniform outliers."""
    if closed is None:
        closed = [True] * len(curves)
    lens = np.array([max(polyline_length(G, c), 1e-12) for G, c in zip(curves, closed)])
    counts = np.maximum(12, np.round(n_total * lens / lens.sum()).astype(int))
    P, cid, par = [], [], []
    for c_idx, (G, n, is_closed) in enumerate(zip(curves, counts, closed)):
        t = _sample_param(rng, n, uniform_jitter=rng.random() < 0.5, nonuniform=nonuniform, closed=is_closed)
        pts = sample_closed(G, t) if is_closed else sample_open(G, t)
        P.append(pts); cid.append(np.full(n, c_idx)); par.append(t)
    P, cid, par = np.vstack(P), np.concatenate(cid), np.concatenate(par)
    foot = P.copy()
    if sigma > 0:
        P = P + rng.normal(0, sigma, P.shape)
    k = int(round(outlier_frac * len(P)))
    if k > 0:
        P = np.vstack([P, rng.uniform(-0.45, 0.45, (k, 2))])
        foot = np.vstack([foot, P[-k:]])
        cid = np.r_[cid, -np.ones(k, int)]
        par = np.r_[par, np.zeros(k)]
    return _finish(dict(P=P, curve_id=cid, param=par, foot=foot, curves=curves, closed=list(closed)))


def _finish(s):
    P, idx = dedupe(s['P'])
    s.update(P=P.astype(np.float64), curve_id=s['curve_id'][idx], param=s['param'][idx], foot=s['foot'][idx])
    return s


def random_training_sample(rng, cfg=None):
    """One training example with randomised curve topology, density, noise, outliers and non-uniformity."""
    cfg = cfg or {}
    curves, closed = random_scene(
        rng,
        p_two=cfg.get('p_two', 0.20),
        p_hole=cfg.get('p_hole', 0.15),
        p_multi_conn=cfg.get('p_multi_conn', 0.15),
        p_open=cfg.get('p_open', 0.20),
        p_self_intersect=cfg.get('p_self_intersect', 0.15),
    )
    n = int(np.exp(rng.uniform(np.log(cfg.get('n_min', 40)), np.log(cfg.get('n_max', 900)))))
    sigma = 0.0 if rng.random() < cfg.get('p_clean', 0.35) else rng.uniform(0, cfg.get('sigma_max', 0.02))
    outl = 0.0 if rng.random() < cfg.get('p_no_outlier', 0.7) else rng.uniform(0, cfg.get('outlier_max', 0.1))
    nonuni = rng.random() < cfg.get('p_nonuniform', 0.3)
    s = sample_scene(curves, rng, n, sigma, outl, nonuni, closed=closed)
    k, flip = int(rng.integers(0, 4)), bool(rng.integers(0, 2))  # dihedral augmentation
    for key in ('P', 'foot'):
        s[key] = dihedral(s[key], k, flip)
    s['curves'] = [dihedral(G, k, flip) for G in s['curves']]
    return s


def dihedral(X, k, flip):
    X = X.copy()
    if flip:
        X[:, 0] = -X[:, 0]
    for _ in range(k):
        X = np.c_[-X[:, 1], X[:, 0]]
    return X


# =========================================================================== curve-benchmark
BENCH_ROOT = os.environ.get('CURVE_BENCHMARK', os.path.join(os.path.dirname(__file__), '..', 'data',
                                                            'curve-benchmark'))

# (tag, variant) pairs shipped in curve-benchmark/imagedataset
BENCH_SETS = {
    'mpeg7_5_50': ('mpeg7png', '5_50'), 'mpeg7_5_20': ('mpeg7png', '5_20'),
    'flipped1070_5_50': ('Flipped1070', '5_50'), 'flipped1070_5_20': ('Flipped1070', '5_20'),
    'etu10_2_50': ('ETU10', '2_50'), 'etu10_2_20': ('ETU10', '2_20'),
    'kitchen_1_50': ('kitchen', '1_50'), 'kitchen_1_20': ('kitchen', '1_20'),
}


@dataclass
class BenchShape:
    name: str
    points: np.ndarray        # raw input points (pixel units)
    curve: np.ndarray         # ordered ground-truth closed polygon (pixel units)
    simple: bool              # False if the GT polygon touches/crosses itself


def load_benchmark(set_name: str, root: str = BENCH_ROOT, simple_only: bool = False):
    tag, var = BENCH_SETS[set_name]
    pdir = os.path.join(root, 'imagedataset', f'{tag}Points_{var}')
    gdir = os.path.join(root, 'imagedataset', f'{tag}OrderedVertices_{var}')
    if not os.path.isdir(pdir):
        raise FileNotFoundError(f'{pdir} not found - run scripts/get_data.sh')
    out = []
    for f in sorted(os.listdir(pdir)):
        if not f.endswith('.txt') or not os.path.exists(os.path.join(gdir, f)):
            continue
        P, G = np.loadtxt(os.path.join(pdir, f), ndmin=2), np.loadtxt(os.path.join(gdir, f), ndmin=2)
        if len(P) < 5 or len(G) < 5:
            continue
        simple = LinearRing(G).is_simple
        if simple_only and not simple:
            continue
        out.append(BenchShape(f.replace('.png.txt', '').replace('.txt', ''), P, G, simple))
    return out


# =========================================================================== test-time corruption
# name -> (sigma, keep fraction, outlier fraction). sigma is in normalised units (shape extent 0.8).
CONDITIONS = {
    'clean': (0.0, 1.0, 0.0),
    'noise_0.005': (0.005, 1.0, 0.0),
    'noise_0.01': (0.01, 1.0, 0.0),
    'noise_0.02': (0.02, 1.0, 0.0),
    'keep_50': (0.0, 0.5, 0.0),
    'keep_25': (0.0, 0.25, 0.0),
    'outliers_5': (0.0, 1.0, 0.05),
    'outliers_10': (0.0, 1.0, 0.10),
    'noise_0.01+outliers_5': (0.01, 1.0, 0.05),
}


def stable_seed(*parts) -> int:
    return zlib.crc32('|'.join(map(str, parts)).encode()) & 0x7FFFFFFF


def make_test_sample(shape: BenchShape, condition: str, seed: int = 0):
    """Normalise a benchmark shape and apply a corruption condition, deterministically."""
    sigma, keep, outl = CONDITIONS[condition]
    rng = np.random.default_rng(stable_seed(shape.name, condition, seed))
    P, c, s = normalize(shape.points.astype(float), shape.curve.astype(float))
    G = (shape.curve.astype(float) - c) * s
    foot, _, par = project_to_closed(P, G)
    cid = np.zeros(len(P), int)
    if keep < 1.0:
        k = min(len(P), max(20, int(round(keep * len(P)))))
        idx = np.sort(rng.choice(len(P), k, replace=False))
        P, foot, par, cid = P[idx], foot[idx], par[idx], cid[idx]
    if sigma > 0:
        P = P + rng.normal(0, sigma, P.shape)
    k = int(round(outl * len(P)))
    if k > 0:
        O = rng.uniform(-0.45, 0.45, (k, 2))
        P, foot = np.vstack([P, O]), np.vstack([foot, O])
        cid, par = np.r_[cid, -np.ones(k, int)], np.r_[par, np.zeros(k)]
    smp = _finish(dict(P=P, curve_id=cid, param=par, foot=foot, curves=[G]))
    smp.update(name=shape.name, condition=condition, simple=shape.simple)
    return smp

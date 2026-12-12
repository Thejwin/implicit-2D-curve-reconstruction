"""Data: synthetic training shapes, curve-benchmark loader, and the test-time corruption protocol.

Every sample is a dict
    P        (N,2) float   input points (normalised to [-0.5,0.5]^2, shape extent ~0.8)
    curve_id (N,)  int     index of the ground-truth curve a point was sampled from, -1 = outlier
    param    (N,)  float   arclength fraction of the point's *clean* position on its curve
    foot     (N,2) float   clean position on the curve (= P for outliers); target of the denoising head
    curves   list[(M,2)]   ground-truth closed curves
"""
from __future__ import annotations

import os
import zlib
from dataclasses import dataclass

import numpy as np
from matplotlib.path import Path
from shapely.geometry import LinearRing, Polygon

from .geometry import (arclength_resample, dedupe, normalize, project_to_closed, sample_closed)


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


def random_curve(rng, M=800) -> np.ndarray:
    """One simple closed curve: smooth, star polygon (sharp corners) or decimated (corners + concavities)."""
    for _ in range(200):
        kind = rng.choice(['smooth', 'star', 'decimated'], p=[0.45, 0.25, 0.30])
        if kind == 'smooth':
            G = _fourier_shape(rng, M)
        elif kind == 'star':
            G = arclength_resample(_star_polygon(rng), M)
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


def random_scene(rng, p_two=0.25, p_hole=0.15):
    """1 curve, 2 disjoint curves, or a curve with a hole (nested). Returns list of closed curves."""
    u = rng.random()
    if u < p_two:  # two disjoint curves side by side
        for _ in range(50):
            A, B = random_curve(rng), random_curve(rng)
            A, _, _ = normalize(A, extent=rng.uniform(0.3, 0.42))
            B, _, _ = normalize(B, extent=rng.uniform(0.3, 0.42))
            ang = rng.uniform(0, np.pi)
            off = 0.22 * np.array([np.cos(ang), np.sin(ang)])
            A, B = A + off, B - off
            if not Polygon(A).buffer(0.02).intersects(Polygon(B)):
                return [A, B]
    if u < p_two + p_hole:  # outer curve with an inner hole
        for _ in range(50):
            A = random_curve(rng)
            A, _, _ = normalize(A, extent=rng.uniform(0.65, 0.85))
            B = random_curve(rng)
            B, _, _ = normalize(B, extent=rng.uniform(0.15, 0.3))
            B = B + rng.uniform(-0.15, 0.15, 2)
            if Polygon(A).buffer(-0.03).contains(Polygon(B)):
                return [A, B]
    G = random_curve(rng)
    G, _, _ = normalize(G, extent=rng.uniform(0.6, 0.85))
    return [G + rng.uniform(-0.02, 0.02, 2)]


def inside(curves, Q: np.ndarray) -> np.ndarray:
    """Even-odd inside test against a set of closed curves."""
    y = np.zeros(len(Q), bool)
    for G in curves:
        y ^= Path(G).contains_points(Q)
    return y


def _sample_param(rng, n, uniform_jitter=True, nonuniform=False):
    if nonuniform:  # density varying smoothly along the curve (up to ~6x)
        t = np.linspace(0, 1, 2048, endpoint=False)
        k = rng.integers(1, 4)
        dens = 1 + rng.uniform(0.5, 0.85) * np.sin(2 * np.pi * k * t + rng.uniform(0, 2 * np.pi))
        cdf = np.r_[0, np.cumsum(dens)]; cdf /= cdf[-1]
        u = np.sort(rng.uniform(0, 1, n))
        return np.interp(u, cdf, np.r_[t, 1.0]) % 1.0
    if uniform_jitter:
        return np.sort(rng.uniform(0, 1, n))
    return (np.arange(n) + rng.uniform()) / n % 1.0


def sample_scene(curves, rng, n_total, sigma=0.0, outlier_frac=0.0, nonuniform=False):
    """Sample points on curves (length-proportional), add Gaussian noise and uniform outliers."""
    lens = np.array([np.linalg.norm(np.diff(np.vstack([G, G[:1]]), axis=0), axis=1).sum() for G in curves])
    counts = np.maximum(12, np.round(n_total * lens / lens.sum()).astype(int))
    P, cid, par = [], [], []
    for c, (G, n) in enumerate(zip(curves, counts)):
        t = _sample_param(rng, n, uniform_jitter=rng.random() < 0.5, nonuniform=nonuniform)
        P.append(sample_closed(G, t)); cid.append(np.full(n, c)); par.append(t)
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
    return _finish(dict(P=P, curve_id=cid, param=par, foot=foot, curves=curves))


def _finish(s):
    P, idx = dedupe(s['P'])
    s.update(P=P.astype(np.float64), curve_id=s['curve_id'][idx], param=s['param'][idx], foot=s['foot'][idx])
    return s


def random_training_sample(rng, cfg=None):
    """One training example with randomised density, noise, outliers and non-uniformity."""
    cfg = cfg or {}
    curves = random_scene(rng, cfg.get('p_two', 0.25), cfg.get('p_hole', 0.15))
    n = int(np.exp(rng.uniform(np.log(cfg.get('n_min', 40)), np.log(cfg.get('n_max', 900)))))
    sigma = 0.0 if rng.random() < cfg.get('p_clean', 0.35) else rng.uniform(0, cfg.get('sigma_max', 0.02))
    outl = 0.0 if rng.random() < cfg.get('p_no_outlier', 0.7) else rng.uniform(0, cfg.get('outlier_max', 0.1))
    nonuni = rng.random() < cfg.get('p_nonuniform', 0.3)
    s = sample_scene(curves, rng, n, sigma, outl, nonuni)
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

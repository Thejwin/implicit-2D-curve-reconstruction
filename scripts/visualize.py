#!/usr/bin/env python
"""Qualitative figures: input | ground truth | each method, for chosen shapes and conditions.

python scripts/visualize.py --methods crust occnet:runs/occnet_s0/best.pt ogdgn:runs/ogdgn_s0/best.pt \
    --conditions clean noise_0.01 outliers_5 --n 6 --out results/figures

Shapes: --shapes apple-1 bat-3 ...   or   --n K (random, fixed seed)   or
        --from-csv results/x/raw.csv --pick worst|best --ref ogdgn_s0 (worst/best shapes for that method)
"""
import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.data import load_benchmark, make_test_sample  # noqa: E402
from curverecon.methods import get_method  # noqa: E402
from curverecon.metrics import evaluate  # noqa: E402
from scripts.evaluate import _label  # noqa: E402

PT, CURVE, GT, OPEN, OUTL = '#9c9c9c', '#257de0', '#1f1f1f', '#f47230', '#ec4647'


def draw(ax, smp, rec=None, title=None, metric=None):
    P = smp['P']
    out = smp['curve_id'] < 0
    ax.scatter(P[~out, 0], P[~out, 1], s=2.5, c=PT, lw=0, zorder=1)
    ax.scatter(P[out, 0], P[out, 1], s=4, c=OUTL, marker='x', lw=0.6, zorder=1)
    if rec is None:  # ground truth panel
        gt_closed = smp.get('closed', [True] * len(smp['curves']))
        for G, c in zip(smp['curves'], gt_closed):
            H = np.vstack([G, G[:1]]) if c else G
            ax.plot(H[:, 0], H[:, 1], c=GT if c else OPEN, lw=1.2, zorder=2)
    elif rec is not False:
        for L, c in zip(rec.polylines, rec.closed):
            H = np.vstack([L, L[:1]]) if c else L
            ax.plot(H[:, 0], H[:, 1], c=CURVE if c else OPEN, lw=1.1, zorder=2)
    ax.set_xlim(-0.5, 0.5); ax.set_ylim(0.5, -0.5)  # image coordinates: y down
    ax.set_aspect('equal'); ax.set_xticks([]); ax.set_yticks([])
    for s in ax.spines.values():
        s.set_color('#e0e0e0')
    if title:
        ax.set_title(title, fontsize=8)
    if metric:
        ax.text(0.02, 0.02, metric, transform=ax.transAxes, fontsize=6.5, color='#444', va='bottom')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--methods', nargs='+', required=True)
    ap.add_argument('--dataset', default='mpeg7_5_50')
    ap.add_argument('--conditions', nargs='+', default=['clean', 'noise_0.01', 'keep_25', 'outliers_5'])
    ap.add_argument('--shapes', nargs='*')
    ap.add_argument('--n', type=int, default=5)
    ap.add_argument('--from-csv')
    ap.add_argument('--pick', choices=['worst', 'best'], default='worst')
    ap.add_argument('--ref', default=None)
    ap.add_argument('--metric', default='chamfer')
    ap.add_argument('--out', default='results/figures')
    a = ap.parse_args()

    shapes = {s.name: s for s in load_benchmark(a.dataset) if s.simple}
    if a.shapes:
        names = a.shapes
    elif a.from_csv:
        import pandas as pd
        d = pd.read_csv(a.from_csv)
        d = d[(d.dataset == a.dataset) & (d.method == a.ref)]
        g = d.groupby('name')[a.metric].mean().sort_values(ascending=(a.pick == 'best'))
        names = list(g.index[:a.n])
    else:
        rng = np.random.default_rng(1)
        names = list(rng.choice(sorted(shapes), a.n, replace=False))
    methods = {_label(s): get_method(s) for s in a.methods}
    os.makedirs(a.out, exist_ok=True)

    for cond in a.conditions:
        cols = ['input', 'ground truth'] + list(methods)
        fig, axs = plt.subplots(len(names), len(cols), figsize=(1.75 * len(cols), 1.8 * len(names)), squeeze=False)
        for r, name in enumerate(names):
            smp = make_test_sample(shapes[name], cond, 0)
            draw(axs[r, 0], smp, False, 'input' if r == 0 else None)
            axs[r, 0].set_ylabel(name, fontsize=7)
            draw(axs[r, 1], smp, None, 'ground truth' if r == 0 else None)
            for c, (lab, fn) in enumerate(methods.items(), start=2):
                rec = fn(smp['P'])
                m = evaluate(rec, smp)
                txt = f"CD {100 * m['chamfer']:.2f}  IoU {m['iou']:.2f}" + ('' if m['topo_correct'] else '  ✗topo')
                draw(axs[r, c], smp, rec, lab if r == 0 else None, txt)
        fig.suptitle(f'{a.dataset} - {cond}   (blue = closed curve, orange = open piece, red x = outliers, '
                     f'CD = Chamfer x100)', fontsize=8)
        fig.tight_layout()
        for ext in ('png', 'pdf'):
            fig.savefig(os.path.join(a.out, f'qualitative_{cond}.{ext}'), dpi=220, bbox_inches='tight')
        plt.close(fig)
        print('wrote', os.path.join(a.out, f'qualitative_{cond}.png'))


if __name__ == '__main__':
    main()

#!/usr/bin/env python
"""Show every intermediate stage of OG-DGN on one shape.

python scripts/visualize_pipeline.py --ckpt runs/ogdgn_s0/best.pt --shape bell-20 --condition noise_0.01

Panels:  1 input | 2 Delaunay candidates | 3 classical cue (Crust) | 4 learned occupancy field |
         5 edge probabilities + outlier scores | 6 point correction | 7 decoder phases | 8 result vs truth
"""
import argparse
import os
import sys

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import torch  # noqa: E402
from matplotlib.collections import LineCollection  # noqa: E402
from matplotlib.colors import LinearSegmentedColormap  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.data import load_benchmark, make_test_sample  # noqa: E402
from curverecon.decode import extract_curves  # noqa: E402
from curverecon.features import EDGE_FEATS, build_graph  # noqa: E402
from curverecon.methods import load_model, occupancy_grid, recon_from_edges, to_batch  # noqa: E402
from curverecon.metrics import evaluate  # noqa: E402

INK, INK2, FAINT = '#1f1f1f', '#6b6b6b', '#d9d9d9'
BLUE, ORANGE, AQUA, MAGENTA, RED = '#257de0', '#f47230', '#00b894', '#ee7fac', '#ec4647'
# one-hue sequential ramp (light -> dark blue) for probabilities / occupancy
SEQ = LinearSegmentedColormap.from_list('seq', ['#eef5fe', '#9dc8f7', '#338ced', '#1757ac', '#0e3d7e'])


def frame(ax, title, sub=None):
    ax.set_xlim(-0.5, 0.5); ax.set_ylim(0.5, -0.5); ax.set_aspect('equal')
    ax.set_xticks([]); ax.set_yticks([])
    for s in ax.spines.values():
        s.set_color('#e0e0e0')
    ax.set_title(title, fontsize=9, color=INK, loc='left', fontweight='bold')
    if sub:
        ax.text(0.02, 0.02, sub, transform=ax.transAxes, fontsize=7, color=INK2, va='bottom')


def segs(P, E):
    return np.stack([P[E[:, 0]], P[E[:, 1]]], 1) if len(E) else np.zeros((0, 2, 2))


def pts(ax, P, c=INK2, s=3, z=3):
    ax.scatter(P[:, 0], P[:, 1], s=s, c=c, lw=0, zorder=z)


def render(model, shape, condition, base, dpi=170, pdf=True):
    """Draw the 8-stage figure for one benchmark shape; returns the evaluation metrics."""
    smp = make_test_sample(shape, condition, 0)
    P = smp['P']
    device = next(model.parameters()).device

    g = build_graph(P, smp)
    E, y = g['edges'], g['edge_y'] > 0.5
    with torch.no_grad():
        out = model(to_batch([g], device))
    prob = torch.sigmoid(out['edge']).cpu().numpy()
    node_prob = torch.sigmoid(out['node']).cpu().numpy()
    offset = out['offset'].cpu().numpy() if 'offset' in out else np.zeros_like(P)
    occ = occupancy_grid(model, P, 192)
    Ed, phases, dropped = extract_curves(P, E, prob, node_prob, spacing=g['spacing'], return_phases=True)
    rec = recon_from_edges(P, Ed, offset)
    m = evaluate(rec, smp)
    outlier_true = smp['curve_id'] < 0

    fig, axs = plt.subplots(2, 4, figsize=(15, 8.2))
    ax = axs.ravel()

    # 1 input
    pts(ax[0], P[~outlier_true], s=5)
    ax[0].scatter(P[outlier_true, 0], P[outlier_true, 1], s=12, c=RED, marker='x', lw=0.8, zorder=3)
    frame(ax[0], '1. Input points', f'{len(P)} points  ({outlier_true.sum()} true outliers, red x)')

    # 2 Delaunay candidates
    ax[1].add_collection(LineCollection(segs(P, E[~y]), colors=FAINT, lw=0.5))
    ax[1].add_collection(LineCollection(segs(P, E[y]), colors=INK, lw=1.1))
    pts(ax[1], P)
    frame(ax[1], '2. Candidate edges (Delaunay)',
          f'{len(E)} candidates; {y.sum()} are true curve edges (black) = {100 * y.mean():.0f}%')

    # 3 classical cue
    cr = g['edge_feat'][:, EDGE_FEATS.index('crust')] > 0.5
    ax[2].add_collection(LineCollection(segs(P, E[~cr]), colors=FAINT, lw=0.5))
    ax[2].add_collection(LineCollection(segs(P, E[cr]), colors=ORANGE, lw=1.0))
    pts(ax[2], P)
    prec = (cr & y).sum() / max(cr.sum(), 1); rec_ = (cr & y).sum() / max(y.sum(), 1)
    frame(ax[2], '3. Classical cue: Crust edges (orange)',
          f'one of 14 edge features; alone: precision {prec:.2f}, recall {rec_:.2f}')

    # 4 occupancy field
    ax[3].imshow(occ, extent=(-0.5, 0.5, 0.5, -0.5), cmap=SEQ, vmin=0, vmax=1, origin='upper', zorder=0)
    xs = (np.arange(occ.shape[0]) + 0.5) / occ.shape[0] - 0.5
    ax[3].contour(xs, xs, occ, levels=[0.5], colors=[ORANGE], linewidths=1.2, zorder=2)
    pts(ax[3], P, c=INK, s=3)
    frame(ax[3], '4. Learned inside/outside field', 'dark = inside, orange = 0.5 level; probed across each edge')

    # 5 edge probabilities + node scores
    order = np.argsort(prob)
    lc = LineCollection(segs(P, E[order]), cmap=SEQ, lw=1.1)
    lc.set_array(prob[order]); lc.set_clim(0, 1)
    ax[4].add_collection(lc)
    rej = node_prob < 0.5
    pts(ax[4], P[~rej], c=INK2, s=3)
    ax[4].scatter(P[rej, 0], P[rej, 1], s=14, c=RED, marker='x', lw=0.9, zorder=4)
    cb = fig.colorbar(lc, ax=ax[4], fraction=0.035, pad=0.01)
    cb.set_label('P(edge on curve)', fontsize=7); cb.ax.tick_params(labelsize=6)
    frame(ax[4], '5. Graph network: edge probabilities',
          f'red x = points rejected as outliers ({rej.sum()}; truly {outlier_true.sum()})')

    # 6 point correction
    keep = ~rej
    ax[5].quiver(P[keep, 0], P[keep, 1], offset[keep, 0], offset[keep, 1], angles='xy', scale_units='xy',
                 scale=1, color=BLUE, width=0.004, headwidth=3, zorder=3)
    pts(ax[5], P[keep], c=INK2, s=4)
    for G in smp['curves']:
        H = np.vstack([G, G[:1]])
        ax[5].plot(H[:, 0], H[:, 1], c=FAINT, lw=1.0, zorder=1)
    err0 = np.linalg.norm(smp['foot'][keep] - P[keep], axis=1).mean()
    err1 = np.linalg.norm(smp['foot'][keep] - (P + offset)[keep], axis=1).mean()
    frame(ax[5], '6. Point correction (arrows)',
          f'mean distance to true curve: {100 * err0:.2f} -> {100 * err1:.2f} (x100)')

    # 7 decoder phases
    names = {1: 'confident (p >= 0.5)', 2: 'extend chain (0.1 <= p < 0.5)', 3: 'bridge gap', 4: 'close loop'}
    cols = {1: BLUE, 2: AQUA, 3: ORANGE, 4: MAGENTA}
    ax[6].add_collection(LineCollection(segs(P, dropped), colors=INK2, lw=0.8, linestyles='dotted'))
    for ph in (1, 2, 3, 4):
        sel = Ed[phases == ph]
        ax[6].add_collection(LineCollection(segs(P, sel), colors=cols[ph], lw=1.6 if ph > 1 else 1.1,
                                            label=f'{names[ph]}: {len(sel)}'))
    ax[6].plot([], [], c=INK2, ls=':', label=f'dropped tiny pieces: {len(dropped)}')
    pts(ax[6], P, s=2)
    ax[6].legend(fontsize=6.5, loc='upper right', frameon=False)
    frame(ax[6], '7. Decoder: each point joins <= 2 others')

    # 8 result
    for G in smp['curves']:
        H = np.vstack([G, G[:1]])
        ax[7].plot(H[:, 0], H[:, 1], c=INK, lw=0.9, zorder=1, label='truth')
    for i, (L, c) in enumerate(zip(rec.polylines, rec.closed)):
        H = np.vstack([L, L[:1]]) if c else L
        ax[7].plot(H[:, 0], H[:, 1], c=BLUE if c else ORANGE, lw=1.6, zorder=2,
                   label=('result' if i == 0 else None))
    ax[7].legend(fontsize=7, loc='upper right', frameon=False)
    frame(ax[7], '8. Result vs truth',
          f"Chamfer {100 * m['chamfer']:.2f}  IoU {m['iou']:.2f}  edge F1 {m['edge_f1']:.2f}  "
          f"{'topology OK' if m['topo_correct'] else 'topology wrong'}")

    fig.suptitle(f'OG-DGN step by step - {shape.name}, {condition}', fontsize=11, x=0.01, ha='left')
    fig.tight_layout()
    os.makedirs(os.path.dirname(base) or '.', exist_ok=True)
    fig.savefig(base + '.png', dpi=dpi, bbox_inches='tight')
    if pdf:
        fig.savefig(base + '.pdf', bbox_inches='tight')
    plt.close(fig)
    return m


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ckpt', default='runs/ogdgn_s0/best.pt')
    ap.add_argument('--dataset', default='mpeg7_5_50')
    ap.add_argument('--shape', default='bell-20')
    ap.add_argument('--condition', default='noise_0.01')
    ap.add_argument('--out', default='results/pipeline')
    a = ap.parse_args()
    shape = {s.name: s for s in load_benchmark(a.dataset)}[a.shape]
    model, _ = load_model(a.ckpt)
    base = os.path.join(a.out, f'pipeline_{a.shape}_{a.condition}')
    render(model, shape, a.condition, base)
    print('wrote', base + '.png')


if __name__ == '__main__':
    main()

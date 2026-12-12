#!/usr/bin/env python
"""Turn raw.csv from evaluate.py into paper-ready tables, significance tests and figures.

python scripts/analyze.py results/main/raw.csv --ref ogdgn_s0

Outputs (next to raw.csv):
  summary.csv / summary.md   mean and 95% bootstrap CI per dataset x condition x method
  significance.csv / .md     paired Wilcoxon signed-rank test of --ref vs every other method
                             (Holm-corrected per metric), win rate, median paired difference
  table_<condition>.tex      LaTeX table rows
  robustness_<axis>.png/pdf  metric vs noise / density / outlier level
"""
import argparse
import os
import re

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import pandas as pd  # noqa: E402
from scipy.stats import wilcoxon  # noqa: E402

# metric -> True if higher is better
METRICS = {'chamfer': False, 'hausdorff': False, 'iou': True, 'topo_correct': True, 'edge_f1': True}
LABEL = {'chamfer': 'Chamfer distance (x100)', 'hausdorff': 'Hausdorff distance (x100)', 'iou': 'IoU',
         'topo_correct': 'Correct topology (%)', 'edge_f1': 'Edge F1'}
SCALE = {'chamfer': 100, 'hausdorff': 100, 'iou': 1, 'topo_correct': 100, 'edge_f1': 1}
# reference categorical palette (fixed order; validated for CVD separation) - see dataviz skill palette.md
PALETTE = ['#257de0', '#f47230', '#00b894', '#f2a600', '#ee7fac', '#008a17', '#6a4ce2', '#ec4647']
MARKERS = ['o', 's', '^', 'D', 'v', 'P', 'X', '*']
INK, INK2, GRID = '#1f1f1f', '#6b6b6b', '#e6e6e6'
KEYS = ['dataset', 'name', 'condition', 'seed']


def boot_ci(x, n=1000, seed=0):
    x = np.asarray(x, float)
    x = x[~np.isnan(x)]
    if len(x) < 2:
        return np.nan, np.nan
    rng = np.random.default_rng(seed)
    m = rng.choice(x, (n, len(x))).mean(1)
    return np.percentile(m, 2.5), np.percentile(m, 97.5)


def summarize(df):
    rows = []
    for (ds, cond, meth), g in df.groupby(['dataset', 'condition', 'method'], sort=False):
        r = dict(dataset=ds, condition=cond, method=meth, n=len(g), time_ms=g.time_ms.mean())
        for m in METRICS:
            lo, hi = boot_ci(g[m])
            r[m], r[m + '_lo'], r[m + '_hi'] = g[m].mean(), lo, hi
        rows.append(r)
    return pd.DataFrame(rows)


def holm(p):
    p = np.asarray(p, float)
    order = np.argsort(p)
    adj = np.empty_like(p)
    running = 0.0
    for rank, i in enumerate(order):
        running = max(running, (len(p) - rank) * p[i])
        adj[i] = min(1.0, running)
    return adj


def significance(df, ref):
    out = []
    for m, higher in METRICS.items():
        piv = df.pivot_table(index=KEYS, columns='method', values=m)
        if ref not in piv:
            continue
        block = []
        for other in piv.columns:
            if other == ref:
                continue
            for cond, g in piv[[ref, other]].dropna().groupby(level='condition', sort=False):
                d = (g[ref] - g[other]).values * (1 if higher else -1)  # > 0 means ref is better
                if len(d) < 5 or np.allclose(d, 0):
                    p = 1.0
                else:
                    p = wilcoxon(d, zero_method='zsplit').pvalue
                block.append(dict(metric=m, condition=cond, other=other, n=len(d), ref_better_rate=(d > 0).mean(),
                                  ref_worse_rate=(d < 0).mean(), median_gain=np.median(d), p=p))
        if block:
            b = pd.DataFrame(block)
            b['p_holm'] = holm(b.p.values)
            b['significant'] = b.p_holm < 0.05
            out.append(b)
    return pd.concat(out) if out else pd.DataFrame()


def write_md(summary, path):
    lines = []
    for (ds, cond), g in summary.groupby(['dataset', 'condition'], sort=False):
        lines.append(f'\n### {ds} - {cond}\n')
        lines.append('| method | ' + ' | '.join(LABEL[m] for m in METRICS) + ' | time (ms) |')
        lines.append('|---|' + '---|' * (len(METRICS) + 1))
        for _, r in g.iterrows():
            cells = []
            for m, higher in METRICS.items():
                v = r[m] * SCALE[m]
                best = g[m].max() if higher else g[m].min()
                s = '-' if np.isnan(v) else f'{v:.3f} [{r[m + "_lo"] * SCALE[m]:.3f}, {r[m + "_hi"] * SCALE[m]:.3f}]'
                cells.append(f'**{s}**' if (not np.isnan(v) and np.isclose(r[m], best)) else s)
            lines.append(f'| {r.method} | ' + ' | '.join(cells) + f' | {r.time_ms:.1f} |')
    open(path, 'w').write('\n'.join(lines) + '\n')


def write_tex(summary, out_dir):
    for cond, g in summary.groupby('condition', sort=False):
        g = g.groupby('method', sort=False)[list(METRICS)].mean()
        fn = os.path.join(out_dir, f'table_{re.sub(r"[^A-Za-z0-9_.]+", "_", cond)}.tex')
        with open(fn, 'w') as f:
            f.write('% method & ' + ' & '.join(LABEL[m] for m in METRICS) + ' \\\\\n')
            for meth, r in g.iterrows():
                vals = ['--' if np.isnan(r[m]) else f'{r[m] * SCALE[m]:.2f}' for m in METRICS]
                f.write(f'{meth.replace("_", chr(92) + "_")} & ' + ' & '.join(vals) + ' \\\\\n')


AXES = {  # x-axis family -> list of (condition, x value)
    'noise': [('clean', 0.0), ('noise_0.005', 0.005), ('noise_0.01', 0.01), ('noise_0.02', 0.02)],
    'density': [('clean', 100), ('keep_50', 50), ('keep_25', 25)],
    'outliers': [('clean', 0), ('outliers_5', 5), ('outliers_10', 10)],
}
XLABEL = {'noise': 'Gaussian noise sigma (shape width = 0.8)', 'density': 'Points kept (%)',
          'outliers': 'Outliers added (%)'}


def plot_robustness(summary, out_dir, ref=None, metrics=('chamfer', 'iou', 'topo_correct', 'edge_f1')):
    methods = list(dict.fromkeys(summary.method))
    has_oracle = 'oracle' in methods
    if has_oracle:  # upper bound: drawn as a neutral dashed reference, not a competing series
        methods.remove('oracle')
    if ref in methods:  # the proposed method always takes slot 1
        methods.remove(ref); methods.insert(0, ref)
    if len(methods) > len(PALETTE):  # keep the proposed method + the strongest competitors by mean IoU
        others = [m for m in methods if m != ref]
        strength = summary[summary.method.isin(others)].groupby('method')['iou'].mean().sort_values(ascending=False)
        keep = ([ref] if ref in methods else []) + list(strength.index[:len(PALETTE) - (ref in methods)])
        print(f'note: {len(methods)} methods; plots show {", ".join(keep)} (tables include all)')
        methods = [m for m in methods if m in keep]
    plt.rcParams.update({'font.size': 9, 'axes.edgecolor': INK2, 'axes.labelcolor': INK, 'xtick.color': INK2,
                         'ytick.color': INK2, 'axes.spines.top': False, 'axes.spines.right': False})
    for axis, pts in AXES.items():
        conds = [c for c, _ in pts]
        if not set(conds[1:]) & set(summary.condition):
            continue
        for ds, sd in summary.groupby('dataset', sort=False):
            fig, axs = plt.subplots(1, len(metrics), figsize=(3.1 * len(metrics), 2.9))
            for ax, m in zip(np.atleast_1d(axs), metrics):
                for i, meth in enumerate(methods):
                    g = sd[sd.method == meth].set_index('condition')
                    xs = [x for c, x in pts if c in g.index and not np.isnan(g.loc[c, m])]
                    if not xs:
                        continue
                    cs = [c for c, x in pts if c in g.index and not np.isnan(g.loc[c, m])]
                    y = g.loc[cs, m].values * SCALE[m]
                    lo, hi = g.loc[cs, m + '_lo'].values * SCALE[m], g.loc[cs, m + '_hi'].values * SCALE[m]
                    lw = 2.4 if meth == ref else 1.6
                    ax.fill_between(xs, lo, hi, color=PALETTE[i], alpha=0.12, lw=0)
                    ax.plot(xs, y, color=PALETTE[i], lw=lw, marker=MARKERS[i], ms=5.5,
                            mec='white', mew=1.0, label=meth, zorder=3 if meth == ref else 2)
                if has_oracle:
                    g = sd[sd.method == 'oracle'].set_index('condition')
                    cs = [c for c, _ in pts if c in g.index and not np.isnan(g.loc[c, m])]
                    if cs:
                        ax.plot([x for c, x in pts if c in cs], g.loc[cs, m].values * SCALE[m], color=INK2,
                                lw=1.2, ls='--', label='oracle (GT connectivity)', zorder=1)
                ax.set_title(LABEL[m], fontsize=9, color=INK)
                ax.set_xlabel(XLABEL[axis], fontsize=8)
                ax.grid(True, color=GRID, lw=0.6); ax.set_axisbelow(True)
                if axis == 'density':
                    ax.invert_xaxis()
            h, lab = np.atleast_1d(axs)[0].get_legend_handles_labels()
            fig.legend(h, lab, loc='lower center', ncol=min(len(lab), 4), frameon=False, fontsize=8,
                       bbox_to_anchor=(0.5, -0.02))
            fig.tight_layout(rect=(0, 0.12 if len(lab) <= 4 else 0.18, 1, 1))
            for ext in ('png', 'pdf'):
                fig.savefig(os.path.join(out_dir, f'robustness_{axis}_{ds}.{ext}'), dpi=200, bbox_inches='tight')
            plt.close(fig)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('raw', nargs='+', help='one or more raw.csv files (merged)')
    ap.add_argument('--out', default=None, help='output folder (default: folder of the first raw.csv)')
    ap.add_argument('--ref', default=None, help='method label of the proposed method (for tests/plots)')
    a = ap.parse_args()
    df = pd.concat([pd.read_csv(r) for r in a.raw], ignore_index=True)
    df = df.drop_duplicates(subset=KEYS + ['method'], keep='last')
    out = a.out or os.path.dirname(os.path.abspath(a.raw[0]))
    os.makedirs(out, exist_ok=True)
    if len(a.raw) > 1:
        df.to_csv(os.path.join(out, 'merged_raw.csv'), index=False)
    s = summarize(df)
    s.to_csv(os.path.join(out, 'summary.csv'), index=False)
    write_md(s, os.path.join(out, 'summary.md'))
    write_tex(s, out)
    ref = a.ref or next((m for m in s.method.unique() if m.startswith('ogdgn')), None)
    if ref:
        sig = significance(df, ref)
        if len(sig):
            sig.to_csv(os.path.join(out, 'significance.csv'), index=False)
            with open(os.path.join(out, 'significance.md'), 'w') as f:
                f.write(f'Paired Wilcoxon signed-rank, {ref} vs others; gain > 0 means {ref} is better. '
                        'Holm correction per metric.\n\n')
                f.write(sig.round(4).to_markdown(index=False) if hasattr(sig, 'to_markdown') else sig.round(4).to_string())
    plot_robustness(s, out, ref)
    with pd.option_context('display.width', 220, 'display.max_rows', 500):
        cols = ['dataset', 'condition', 'method', 'n'] + list(METRICS) + ['time_ms']
        print(s[cols].round(4).to_string(index=False))
    print('outputs in', out)


if __name__ == '__main__':
    main()

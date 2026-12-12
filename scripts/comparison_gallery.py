#!/usr/bin/env python
"""Render a per-shape comparison grid across all methods and build a browsable HTML gallery.

Example (run in an environment with PyTorch, shapely, scikit-image, and the built CurveBenchmark binary):
    python scripts/comparison_gallery.py --conditions clean noise_0.01 outliers_5 --limit 100
then open results/comparison_gallery/index.html in a browser.

Uses the same seeded shape selection as `evaluate.py --limit N` and `pipeline_gallery.py`.
"""
import argparse
import json
import math
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.data import load_benchmark, make_test_sample  # noqa: E402
from scripts.evaluate import _label  # noqa: E402

DEFAULT_EXT = [
    'lenz', 'connect2d', 'hnncrust', 'fitconnect', 'stretchdenoise', 'discur',
    'vicur', 'crawl', 'peel', 'crust', 'nncrust', 'ccrust', 'gathan1', 'gathang',
]
DEFAULT_METHODS = (
    [f'ext:{a}' for a in DEFAULT_EXT]
    + ['crust', 'nn_crust', 'alpha_shape']
    + ['occnet:runs/occnet_s0/best.pt', 'ogdgn:runs/ogdgn_s0/best.pt', 'ogdgn:runs/ogdgn_s0/best.pt?iters=2']
)


def _render_one(shape, cond, method_specs, methods, out_base, ncols=6, dpi=110):
    from curverecon.metrics import evaluate
    from scripts.visualize import draw

    smp = make_test_sample(shape, cond, 0)
    panels = [('input', False, None), ('ground truth', None, None)]
    metrics_by_method = {}

    for spec in method_specs:
        lab = _label(spec)
        fn = methods[lab]
        rec = fn(smp['P'])
        m = evaluate(rec, smp)
        cd = 100.0 * float(m['chamfer'])
        iou = float(m['iou'])
        topo = bool(m['topo_correct'])
        txt = f'CD {cd:.2f}  IoU {iou:.2f}' + ('' if topo else '  ✗topo')
        panels.append((lab, rec, txt))
        metrics_by_method[lab] = {
            'chamfer': round(cd, 3),
            'iou': round(iou, 3),
            'topo': topo,
            'edge_f1': round(float(m['edge_f1']), 3) if np.isfinite(m['edge_f1']) else None,
            'pieces': int(m['n_pieces']),
        }

    nrows = math.ceil(len(panels) / ncols)
    fig, axs = plt.subplots(nrows, ncols, figsize=(2.1 * ncols, 2.25 * nrows), squeeze=False)
    for idx, ax in enumerate(axs.ravel()):
        if idx < len(panels):
            title, rec, txt = panels[idx]
            draw(ax, smp, rec, title, txt)
        else:
            ax.axis('off')

    fig.suptitle(
        f'{shape.name} ({cond})   —   blue = closed curve, orange = open piece, red x = outliers, CD = Chamfer x100',
        fontsize=9,
    )
    fig.tight_layout()
    os.makedirs(os.path.dirname(out_base), exist_ok=True)
    fig.savefig(out_base + '.png', dpi=dpi, bbox_inches='tight')
    plt.close(fig)
    return metrics_by_method


def _work(job):
    import torch
    torch.set_num_threads(1)
    from curverecon.methods import get_method

    method_specs, items, out, ncols, dpi, ref_label, occ_label = job
    methods = {_label(s): get_method(s) for s in method_specs}
    rows = []
    for shape, cond in items:
        rel = os.path.join(cond, shape.name).replace('\\', '/')
        out_base = os.path.join(out, rel)
        per_m = _render_one(shape, cond, method_specs, methods, out_base, ncols=ncols, dpi=dpi)
        ref = per_m.get(ref_label) or next(iter(per_m.values()))
        occ = per_m.get(occ_label)
        rows.append({
            'name': shape.name,
            'condition': cond,
            'img': rel + '.png',
            'chamfer': ref['chamfer'],
            'iou': ref['iou'],
            'topo': ref['topo'],
            'edge_f1': ref['edge_f1'],
            'pieces': ref['pieces'],
            'occnet_iou': occ['iou'] if occ else None,
            'methods': per_m,
        })
        print('.', end='', flush=True)
    return rows


PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>All Methods Comparison Gallery</title>
<style>
body{font:14px system-ui,sans-serif;margin:0;color:#1f1f1f;background:#fafafa}
header{position:sticky;top:0;background:#fff;border-bottom:1px solid #e3e3e3;padding:10px 16px;display:flex;gap:14px;
 align-items:center;flex-wrap:wrap;z-index:2}
h1{font-size:16px;margin:0 12px 0 0}
select,input{font:inherit;padding:4px 6px}
.stats{color:#6b6b6b;font-size:13px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(560px,1fr));gap:14px;padding:16px}
.card{background:#fff;border:1px solid #e3e3e3;border-radius:6px;overflow:hidden;cursor:zoom-in}
.card img{width:100%;display:block}
.cap{padding:6px 10px;font-size:13px;display:flex;justify-content:space-between;gap:8px}
.ok{color:#006c10}.bad{color:#b3261e}
.cmp{color:#6b6b6b;font-size:12px;padding:0 10px 8px;line-height:1.4}
#zoom{position:fixed;inset:0;background:rgba(0,0,0,.85);display:none;align-items:center;justify-content:center;z-index:5;cursor:zoom-out}
#zoom img{max-width:96vw;max-height:94vh;background:#fff}
</style></head><body>
<header><h1>All Methods vs OG-DGN — per-shape comparison</h1>
<label>Condition <select id="cond"></select></label>
<label>Sort <select id="sort"><option value="name">name</option><option value="iou">OG-DGN IoU (worst first)</option>
<option value="chamfer">OG-DGN Chamfer (worst first)</option><option value="gain">vs OccNet IoU (worst first)</option></select></label>
<label>Show <select id="filt"><option value="all">all</option><option value="bad">OG-DGN topology wrong</option>
<option value="ok">OG-DGN topology correct</option></select></label>
<input id="q" placeholder="search shape name…">
<span class="stats" id="stats"></span></header>
<div class="grid" id="grid"></div><div id="zoom"><img></div>
<script>
const DATA = __DATA__;
const REF = __REF__;
const conds=[...new Set(DATA.map(d=>d.condition))];
const $=id=>document.getElementById(id);
$('cond').innerHTML=conds.map(c=>`<option>${c}</option>`).join('');
function draw(){
  const c=$('cond').value,s=$('sort').value,f=$('filt').value,q=$('q').value.toLowerCase();
  let rows=DATA.filter(d=>d.condition===c&&d.name.toLowerCase().includes(q));
  if(f!=='all')rows=rows.filter(d=>f==='ok'?d.topo:!d.topo);
  const key={name:d=>d.name,iou:d=>d.iou,chamfer:d=>-d.chamfer,gain:d=>d.iou-(d.occnet_iou??d.iou)}[s];
  rows.sort((a,b)=>{const x=key(a),y=key(b);return x<y?-1:x>y?1:0});
  const all=DATA.filter(d=>d.condition===c),n=all.length;
  const mean=k=>(all.reduce((t,d)=>t+(d[k]??0),0)/n).toFixed(3);
  $('stats').textContent=`${rows.length} shown / ${n} shapes · ${REF} topo ${(100*all.filter(d=>d.topo).length/n).toFixed(0)}% · mean IoU ${mean('iou')} · mean CD×100 ${mean('chamfer')}`;
  $('grid').innerHTML=rows.map(d=>{
    const top=Object.entries(d.methods).sort((a,b)=>b[1].iou-a[1].iou).slice(0,5)
      .map(([m,v])=>`${m}: ${v.iou.toFixed(2)}`).join(' · ');
    return `<div class="card" data-img="${d.img}"><img loading="lazy" src="${d.img}">
     <div class="cap"><b>${d.name}</b><span>${REF}: IoU ${d.iou.toFixed(2)} · CD ${d.chamfer.toFixed(2)}
     · <span class="${d.topo?'ok':'bad'}">${d.topo?'✓ topology':'✗ topology ('+d.pieces+' pieces)'}</span></span></div>
     <div class="cmp">top IoU: ${top}</div></div>`;
  }).join('');
}
['cond','sort','filt'].forEach(i=>$(i).onchange=draw);$('q').oninput=draw;
$('grid').onclick=e=>{const c=e.target.closest('.card');if(!c)return;$('zoom').querySelector('img').src=c.dataset.img;$('zoom').style.display='flex'};
$('zoom').onclick=()=>$('zoom').style.display='none';
draw();
</script></body></html>"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--methods', nargs='+', default=DEFAULT_METHODS)
    ap.add_argument('--dataset', default='mpeg7_5_50')
    ap.add_argument('--conditions', nargs='+', default=['clean', 'noise_0.01', 'outliers_5'])
    ap.add_argument('--limit', type=int, default=100)
    ap.add_argument('--ncols', type=int, default=6)
    ap.add_argument('--dpi', type=int, default=110)
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--ref', default='ogdgn_s0')
    ap.add_argument('--occnet', default='occnet_s0')
    ap.add_argument('--out', default='results/comparison_gallery')
    a = ap.parse_args()

    shapes = [s for s in load_benchmark(a.dataset) if s.simple]
    if a.limit and a.limit < len(shapes):  # identical selection to evaluate.py and pipeline_gallery.py
        rng = np.random.default_rng(0)
        shapes = [shapes[i] for i in sorted(rng.choice(len(shapes), a.limit, replace=False))]
    items = [(s, c) for c in a.conditions for s in shapes]
    jobs = [(a.methods, items[i::a.jobs], a.out, a.ncols, a.dpi, a.ref, a.occnet) for i in range(a.jobs)]
    print(f'rendering {len(items)} comparison figures ({len(a.methods)} methods each) with {a.jobs} workers', flush=True)
    with ProcessPoolExecutor(a.jobs) as ex:
        rows = [r for part in ex.map(_work, jobs) for r in part]

    rows.sort(key=lambda r: (r['condition'], r['name']))
    page = PAGE.replace('__DATA__', json.dumps(rows).replace('</', '<\\/'))
    page = page.replace('__REF__', json.dumps(a.ref))
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, 'index.html'), 'w', encoding='utf-8') as f:
        f.write(page)
    print('\nopen', os.path.abspath(os.path.join(a.out, 'index.html')))


if __name__ == '__main__':
    main()

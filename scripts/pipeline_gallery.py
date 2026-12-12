#!/usr/bin/env python
"""Render the 8-stage OG-DGN figure for every test shape and build a browsable local gallery.

python scripts/pipeline_gallery.py --conditions clean noise_0.01 outliers_5 --limit 100
then open results/gallery/index.html in a browser.

Uses the same shape subset as `evaluate.py --limit N` (seeded), so the gallery matches the result tables.
"""
import argparse
import json
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.data import load_benchmark  # noqa: E402


def _work(job):
    import torch
    torch.set_num_threads(2)
    from curverecon.methods import load_model
    from scripts.visualize_pipeline import render
    ckpt, items, out = job
    model, _ = load_model(ckpt)
    rows = []
    for shape, cond in items:
        rel = os.path.join(cond, shape.name)
        m = render(model, shape, cond, os.path.join(out, rel), dpi=110, pdf=False)
        rows.append(dict(name=shape.name, condition=cond, img=rel + '.png',
                         chamfer=round(100 * float(m['chamfer']), 3), iou=round(float(m['iou']), 3),
                         topo=bool(m['topo_correct']), edge_f1=round(float(m['edge_f1']), 3),
                         pieces=int(m['n_pieces'])))
        print('.', end='', flush=True)
    return rows


PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>OG-DGN pipeline gallery</title>
<style>
body{font:14px system-ui,sans-serif;margin:0;color:#1f1f1f;background:#fafafa}
header{position:sticky;top:0;background:#fff;border-bottom:1px solid #e3e3e3;padding:10px 16px;display:flex;gap:14px;
 align-items:center;flex-wrap:wrap;z-index:2}
h1{font-size:16px;margin:0 12px 0 0}
select,input{font:inherit;padding:4px 6px}
.stats{color:#6b6b6b;font-size:13px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(420px,1fr));gap:14px;padding:16px}
.card{background:#fff;border:1px solid #e3e3e3;border-radius:6px;overflow:hidden;cursor:zoom-in}
.card img{width:100%;display:block}
.cap{padding:6px 10px;font-size:13px;display:flex;justify-content:space-between;gap:8px}
.ok{color:#006c10}.bad{color:#b3261e}
.cmp{color:#6b6b6b;font-size:12px;padding:0 10px 8px}
#zoom{position:fixed;inset:0;background:rgba(0,0,0,.85);display:none;align-items:center;justify-content:center;z-index:5;cursor:zoom-out}
#zoom img{max-width:96vw;max-height:94vh;background:#fff}
</style></head><body>
<header><h1>OG-DGN, every test shape step by step</h1>
<label>Condition <select id="cond"></select></label>
<label>Sort <select id="sort"><option value="name">name</option><option value="iou">IoU (worst first)</option>
<option value="chamfer">Chamfer (worst first)</option><option value="gain">vs OccNet IoU (worst first)</option></select></label>
<label>Show <select id="filt"><option value="all">all</option><option value="bad">topology wrong</option>
<option value="ok">topology correct</option></select></label>
<input id="q" placeholder="search shape name…">
<span class="stats" id="stats"></span></header>
<div class="grid" id="grid"></div><div id="zoom"><img></div>
<script>
const DATA = __DATA__;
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
  $('stats').textContent=`${rows.length} shown / ${n} shapes · topology correct ${(100*all.filter(d=>d.topo).length/n).toFixed(0)}% · mean IoU ${mean('iou')} · mean Chamfer×100 ${mean('chamfer')}`;
  $('grid').innerHTML=rows.map(d=>`<div class="card" data-img="${d.img}"><img loading="lazy" src="${d.img}">
   <div class="cap"><b>${d.name}</b><span>IoU ${d.iou.toFixed(2)} · CD ${d.chamfer.toFixed(2)} · F1 ${d.edge_f1.toFixed(2)}
   · <span class="${d.topo?'ok':'bad'}">${d.topo?'✓ topology':'✗ topology ('+d.pieces+' pieces)'}</span></span></div>
   ${d.crust_iou!=null?`<div class="cmp">same shape, other methods: Crust IoU ${d.crust_iou.toFixed(2)} · OccNet IoU ${d.occnet_iou.toFixed(2)}</div>`:''}</div>`).join('');
}
['cond','sort','filt'].forEach(i=>$(i).onchange=draw);$('q').oninput=draw;
$('grid').onclick=e=>{const c=e.target.closest('.card');if(!c)return;$('zoom').querySelector('img').src=c.dataset.img;$('zoom').style.display='flex'};
$('zoom').onclick=()=>$('zoom').style.display='none';
draw();
</script></body></html>"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ckpt', default='runs/ogdgn_s0/best.pt')
    ap.add_argument('--dataset', default='mpeg7_5_50')
    ap.add_argument('--conditions', nargs='+', default=['clean', 'noise_0.01', 'outliers_5'])
    ap.add_argument('--limit', type=int, default=100)
    ap.add_argument('--compare-csv', default='results/first_s0/raw.csv', help='adds Crust/OccNet IoU per shape')
    ap.add_argument('--jobs', type=int, default=6)
    ap.add_argument('--out', default='results/gallery')
    a = ap.parse_args()

    shapes = [s for s in load_benchmark(a.dataset) if s.simple]
    if a.limit and a.limit < len(shapes):  # identical selection to evaluate.py
        rng = np.random.default_rng(0)
        shapes = [shapes[i] for i in sorted(rng.choice(len(shapes), a.limit, replace=False))]
    items = [(s, c) for c in a.conditions for s in shapes]
    jobs = [(a.ckpt, items[i::a.jobs], a.out) for i in range(a.jobs)]
    print(f'rendering {len(items)} figures with {a.jobs} workers', flush=True)
    with ProcessPoolExecutor(a.jobs) as ex:
        rows = [r for part in ex.map(_work, jobs) for r in part]

    if a.compare_csv and os.path.exists(a.compare_csv):
        import pandas as pd
        d = pd.read_csv(a.compare_csv)
        d = d[d.dataset == a.dataset]
        ref = d.set_index(['name', 'condition', 'method'])['iou'].to_dict()
        for r in rows:
            r['crust_iou'] = ref.get((r['name'], r['condition'], 'crust'))
            r['occnet_iou'] = ref.get((r['name'], r['condition'], 'occnet_s0'))
    rows.sort(key=lambda r: (r['condition'], r['name']))
    page = PAGE.replace('__DATA__', json.dumps(rows).replace('</', '<\\/'))
    with open(os.path.join(a.out, 'index.html'), 'w') as f:
        f.write(page)
    print('\nopen', os.path.abspath(os.path.join(a.out, 'index.html')))


if __name__ == '__main__':
    main()

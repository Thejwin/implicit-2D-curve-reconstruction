#!/usr/bin/env python
"""Compare reconstruction methods on curve-benchmark shapes under controlled corruptions.

Examples
--------
# classical baselines only, 100 shapes, all conditions
python scripts/evaluate.py --methods crust nn_crust beta_skeleton alpha_shape --limit 100 --out results/classical

# full comparison (after training)
python scripts/evaluate.py --methods crust nn_crust beta_skeleton alpha_shape \
    occnet:runs/occnet_s0/best.pt ogdgn:runs/ogdgn_s0/best.pt \
    ext:fitconnect ext:stretchdenoise ext:hnncrust \
    --datasets mpeg7_5_50 flipped1070_5_50 etu10_2_50 kitchen_1_50 --out results/main

Method specs: crust | nn_crust | beta_skeleton | gabriel | alpha_shape | oracle |
              ext:<alg> (curve-benchmark binary) | occnet:<ckpt>[?res=256] |
              ogdgn:<ckpt>[?decode=threshold&denoise=0&tau=0.5]
"""
import argparse
import os
import sys
import time
from concurrent.futures import ProcessPoolExecutor

import numpy as np
import pandas as pd

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.data import CONDITIONS, load_benchmark, make_test_sample  # noqa: E402


def _label(spec):
    """Readable method name for tables: drop checkpoint paths but keep options."""
    name, _, arg = spec.partition(':')
    if name in ('occnet', 'ogdgn'):
        path, _, q = arg.partition('?')
        run = os.path.basename(os.path.dirname(path)) or name
        if name == 'occnet' and not run.startswith('occnet'):
            run += '[contour]'  # occupancy head of another model, extracted by marching squares
        return run + (f'[{q}]' if q else '')
    return spec


def _worker(job):
    import torch
    torch.set_num_threads(1)
    from curverecon.geometry import sample_polylines
    from curverecon.data import inside
    from curverecon.metrics import _QG, evaluate
    from curverecon.methods import Recon, get_method, gt_recon

    specs, shapes, conditions, seeds, dataset = job
    methods = {s: (None if s == 'oracle' else get_method(s)) for s in specs}
    rows = []
    for shape in shapes:
        for cond in conditions:
            for seed in seeds:
                smp = make_test_sample(shape, cond, seed)
                gt_dense = sample_polylines(smp['curves'], [True], 4000)
                gt_mask = inside(smp['curves'], _QG) if smp['simple'] else None
                for spec, fn in methods.items():
                    t = time.perf_counter()
                    try:
                        rec = gt_recon(smp) if fn is None else fn(smp['P'])
                    except Exception as e:  # a crashing method is scored as a failure, not skipped
                        rec = Recon(failed=True)
                        print(f'  ! {spec} failed on {shape.name}/{cond}: {e}', flush=True)
                    dt = time.perf_counter() - t
                    if not rec.failed and any(not np.isfinite(L).all() for L in rec.polylines):
                        rec = Recon(failed=True)  # NaN/inf output = invalid curve
                    try:
                        r = evaluate(rec, smp, gt_dense, gt_mask)
                    except Exception as e:  # never let one shape abort the whole run
                        print(f'  ! scoring {spec} on {shape.name}/{cond} failed: {e}', flush=True)
                        r = evaluate(Recon(failed=True), smp, gt_dense, gt_mask)
                    rows.append(dict(dataset=dataset, name=shape.name, condition=cond, seed=seed,
                                     method=_label(spec), n_pts=len(smp['P']), simple=smp['simple'],
                                     time_ms=1000 * dt, **r))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--methods', nargs='+', required=True)
    ap.add_argument('--datasets', nargs='+', default=['mpeg7_5_50'])
    ap.add_argument('--conditions', nargs='+', default=list(CONDITIONS))
    ap.add_argument('--seeds', nargs='+', type=int, default=[0], help='corruption seeds')
    ap.add_argument('--limit', type=int, default=0, help='random subset of shapes per dataset (0 = all)')
    ap.add_argument('--include-hard', action='store_true', help='also evaluate self-touching GT outlines')
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument('--out', required=True)
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    all_rows = []
    for ds in a.datasets:
        shapes = load_benchmark(ds)
        if not a.include_hard:
            shapes = [s for s in shapes if s.simple]
        if a.limit and a.limit < len(shapes):
            rng = np.random.default_rng(0)
            shapes = [shapes[i] for i in sorted(rng.choice(len(shapes), a.limit, replace=False))]
        print(f'{ds}: {len(shapes)} shapes x {len(a.conditions)} conditions x {len(a.seeds)} seeds '
              f'x {len(a.methods)} methods', flush=True)
        # learned models on GPU: avoid many processes each grabbing the GPU
        learned = any(m.split(':')[0] in ('occnet', 'ogdgn') for m in a.methods)
        jobs = 1 if learned and _cuda() else a.jobs
        chunks = [shapes[i::jobs] for i in range(jobs)]
        job_args = [(a.methods, c, a.conditions, a.seeds, ds) for c in chunks if c]
        t0 = time.time()
        if jobs == 1:
            res = [_worker(j) for j in job_args]
        else:
            with ProcessPoolExecutor(jobs) as ex:
                res = list(ex.map(_worker, job_args))
        rows = [r for part in res for r in part]
        all_rows += rows
        print(f'  done in {time.time() - t0:.0f}s', flush=True)
    df = pd.DataFrame(all_rows)
    path = os.path.join(a.out, 'raw.csv')
    df.to_csv(path, index=False)
    print('wrote', path)
    cols = ['chamfer', 'hausdorff', 'iou', 'topo_correct', 'edge_f1', 'time_ms']
    with pd.option_context('display.width', 200, 'display.max_rows', 500):
        print((df.groupby(['dataset', 'condition', 'method'], sort=False)[cols].mean()).round(4))


def _cuda():
    try:
        import torch
        return torch.cuda.is_available()
    except Exception:
        return False


if __name__ == '__main__':
    main()

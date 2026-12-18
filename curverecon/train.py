"""Training loop (shared by OGDGN and the OccNet baseline). Training data is 100% synthetic."""
from __future__ import annotations

import csv
import json
import os
import time

import numpy as np
import torch
import torch.nn.functional as F
from scipy.spatial import cKDTree
from torch.utils.data import DataLoader, Dataset

from .data import inside, random_training_sample, stable_seed
from .features import build_graph
from .geometry import sample_closed, sample_open, sample_polylines
from .methods import to_batch
from .models import build_model


def occupancy_queries(curves, rng, n_q=1024, closed=None):
    if closed is None:
        closed = [True] * len(curves)
    nu = n_q // 2
    Qu = rng.uniform(-0.5, 0.5, (nu, 2))
    c = rng.integers(0, len(curves), n_q - nu)
    Qb = np.vstack([
        sample_closed(curves[k], rng.uniform(0, 1, 1)) if closed[k]
        else sample_open(curves[k], rng.uniform(0, 1, 1))
        for k in c
    ])
    Qb = np.clip(Qb + rng.normal(0, 1, Qb.shape) * rng.choice([0.005, 0.01, 0.03], (len(Qb), 1)), -0.5, 0.5)
    Q = np.vstack([Qu, Qb]).astype(np.float32)
    return Q, inside(curves, Q, closed=closed).astype(np.float32)


def field_queries(curves, rng, n_q=1024, closed=None, band=0.025):
    """Query points with both inside/outside occupancy and universal curve-proximity targets."""
    if closed is None:
        closed = [True] * len(curves)
    Q, occ_y = occupancy_queries(curves, rng, n_q, closed=closed)
    dense = sample_polylines(curves, closed, 2000)
    if len(dense):
        d = cKDTree(dense).query(Q)[0]
        prox_y = np.exp(- (d / band) ** 2).astype(np.float32)
    else:
        prox_y = np.zeros(len(Q), dtype=np.float32)
    occ_valid = float(all(closed))
    return Q, occ_y, prox_y, occ_valid


class SyntheticGraphs(Dataset):
    """On-the-fly synthetic samples. Deterministic per (seed, epoch, index)."""

    def __init__(self, size, seed, data_cfg=None, fixed=False, n_q=1024):
        self.size, self.seed, self.cfg, self.fixed, self.n_q = size, seed, data_cfg or {}, fixed, n_q
        self.epoch = 0

    def __len__(self):
        return self.size

    def __getitem__(self, i):
        rng = np.random.default_rng(stable_seed(self.seed, 0 if self.fixed else self.epoch, i))
        s = random_training_sample(rng, self.cfg)
        g = build_graph(s['P'], s)
        q = field_queries(s['curves'], rng, self.n_q, closed=s.get('closed'))
        return g, q


def _collate(items):
    return [g for g, _ in items], [q for _, q in items]


def compute_loss(model_kind, out, b, w):
    logs = {}
    loss = 0.0
    if 'occ' in out:
        if 'occ_valid' in b:
            m_occ = b['occ_valid'][b['q_batch']] > 0.5
            if m_occ.any():
                l_occ = F.binary_cross_entropy_with_logits(out['occ'][m_occ], b['occ_y'][m_occ])
                loss = loss + w.get('occ', 1.0) * l_occ
                logs['occ'] = l_occ.item()
        else:
            l_occ = F.binary_cross_entropy_with_logits(out['occ'], b['occ_y'])
            loss = loss + w.get('occ', 1.0) * l_occ
            logs['occ'] = l_occ.item()
    if 'prox' in out and 'prox_y' in b:
        l_prox = F.binary_cross_entropy_with_logits(out['prox'], b['prox_y'])
        loss = loss + w.get('prox', 1.0) * l_prox
        logs['prox'] = l_prox.item()
    if model_kind == 'ogdgn':
        pw = torch.tensor(w.get('edge_pos_weight', 2.0), device=out['edge'].device)
        l_e = F.binary_cross_entropy_with_logits(out['edge'], b['edge_y'], pos_weight=pw)
        l_n = F.binary_cross_entropy_with_logits(out['node'], b['node_y'])
        loss = loss + w.get('edge', 1.0) * l_e + w.get('node', 0.2) * l_n
        logs.update(edge=l_e.item(), node=l_n.item())
        if 'node_deg' in out and 'node_deg_y' in b:
            l_d = F.cross_entropy(out['node_deg'], b['node_deg_y'])
            loss = loss + w.get('deg', 0.2) * l_d
            logs['deg'] = l_d.item()
        if 'offset' in out:
            m = b['node_y'] > 0.5
            if m.any():
                l_o = F.smooth_l1_loss(out['offset'][m] / 0.01, b['offset_y'][m] / 0.01)
                loss = loss + w.get('offset', 0.5) * l_o
                logs['offset'] = l_o.item()
    logs['total'] = float(loss.detach()) if torch.is_tensor(loss) else float(loss)
    return loss, logs


def _edge_stats(out, b):
    if 'edge' not in out:
        return 0, 0, 0
    pred = out['edge'] > 0
    y = b['edge_y'] > 0.5
    return (pred & y).sum().item(), pred.sum().item(), y.sum().item()


def train(cfg: dict, out_dir: str):
    os.makedirs(out_dir, exist_ok=True)
    seed = int(cfg.get('seed', 0))
    torch.manual_seed(seed); np.random.seed(seed)
    device = cfg.get('device') or ('cuda' if torch.cuda.is_available() else 'cpu')
    mcfg, tcfg, dcfg = cfg['model'], cfg['train'], cfg.get('data', {})
    kind = mcfg.get('model', 'ogdgn')
    model = build_model(mcfg).to(device)
    n_params = sum(p.numel() for p in model.parameters())
    print(f'[{kind}] {n_params / 1e6:.2f}M parameters on {device}')

    train_ds = SyntheticGraphs(tcfg['train_size'], seed * 1000 + 1, dcfg)
    val_ds = SyntheticGraphs(tcfg['val_size'], 999_999, dcfg, fixed=True)  # same val set for every run
    workers = int(tcfg.get('workers', min(8, os.cpu_count() or 1)))
    dl = DataLoader(train_ds, batch_size=tcfg['batch_size'], shuffle=True, collate_fn=_collate,
                    num_workers=workers, drop_last=True)
    vl = DataLoader(val_ds, batch_size=tcfg['batch_size'], collate_fn=_collate, num_workers=workers)
    opt = torch.optim.AdamW(model.parameters(), lr=tcfg['lr'], weight_decay=tcfg.get('weight_decay', 1e-4))
    epochs = tcfg['epochs']
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=tcfg['lr'], total_steps=epochs * len(dl),
                                                pct_start=0.05)
    w = tcfg.get('loss_weights', {})
    best, log_rows = -1e9, []
    with open(os.path.join(out_dir, 'config.json'), 'w') as f:
        json.dump(cfg, f, indent=2)

    for ep in range(epochs):
        train_ds.epoch = ep
        model.train(); t0 = time.time(); agg = {}
        for graphs, qs in dl:
            b = to_batch(graphs, device, with_targets=True, queries=qs)
            loss, logs = compute_loss(kind, model(b), b, w)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step(); sched.step()
            for k, v in logs.items():
                agg[k] = agg.get(k, 0.0) + v / len(dl)

        model.eval(); vagg, tp, npred, npos, nb = {}, 0, 0, 0, 0
        with torch.no_grad():
            for graphs, qs in vl:
                b = to_batch(graphs, device, with_targets=True, queries=qs)
                out = model(b)
                _, logs = compute_loss(kind, out, b, w)
                for k, v in logs.items():
                    vagg[k] = vagg.get(k, 0.0) + v
                a, p_, y_ = _edge_stats(out, b); tp += a; npred += p_; npos += y_; nb += 1
        vagg = {k: v / nb for k, v in vagg.items()}
        f1 = 2 * tp / max(npred + npos, 1)
        score = f1 if kind == 'ogdgn' else -vagg['occ']
        row = dict(epoch=ep + 1, time=round(time.time() - t0, 1), **{f'train_{k}': round(v, 5) for k, v in agg.items()},
                   **{f'val_{k}': round(v, 5) for k, v in vagg.items()}, val_edge_f1=round(f1, 5))
        log_rows.append(row)
        print(' '.join(f'{k}={v}' for k, v in row.items()), flush=True)
        ck = dict(model_cfg=mcfg, state_dict=model.state_dict(), epoch=ep + 1, score=score, cfg=cfg)
        torch.save(ck, os.path.join(out_dir, 'last.pt'))
        if score > best:
            best = score
            torch.save(ck, os.path.join(out_dir, 'best.pt'))
        with open(os.path.join(out_dir, 'log.csv'), 'w', newline='') as f:
            wr = csv.DictWriter(f, fieldnames=list(dict.fromkeys(k for r in log_rows for k in r)))
            wr.writeheader(); wr.writerows(log_rows)
    return os.path.join(out_dir, 'best.pt')

#!/usr/bin/env python
"""Train a model.  Example:
    python scripts/train.py --config configs/ogdgn.yaml --seed 0
    python scripts/train.py --config configs/ogdgn.yaml --seed 0 --set model.use_field=false --name ogdgn_no_field
    python scripts/train.py --config configs/ogdgn.yaml --set train.epochs=2 train.train_size=64 --name smoke
"""
import argparse
import os
import sys

import yaml

sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..'))
from curverecon.train import train  # noqa: E402


def set_key(cfg, dotted, value):
    keys = dotted.split('.')
    d = cfg
    for k in keys[:-1]:
        d = d.setdefault(k, {})
    d[keys[-1]] = yaml.safe_load(value) if isinstance(value, str) else value


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--config', required=True)
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--name', default=None, help='run name (default: <config name>)')
    ap.add_argument('--set', nargs='*', default=[], help='overrides key.sub=value')
    ap.add_argument('--runs', default='runs')
    ap.add_argument('--device', default=None)
    a = ap.parse_args()
    cfg = yaml.safe_load(open(a.config))
    for kv in a.set:
        k, v = kv.split('=', 1)
        set_key(cfg, k, v)
    cfg['seed'] = a.seed
    if a.device:
        cfg['device'] = a.device
    name = f"{a.name or cfg.get('name', 'run')}_s{a.seed}"
    out = os.path.join(a.runs, name)
    print('->', out)
    print('best checkpoint:', train(cfg, out))


if __name__ == '__main__':
    main()

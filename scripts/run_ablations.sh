#!/bin/bash
# Train the full model, the baseline and every ablation for several seeds.
# Usage: bash scripts/run_ablations.sh "0 1 2"
set -e
SEEDS=${1:-"0 1 2"}
cd "$(dirname "$0")/.."
for s in $SEEDS; do
  python scripts/train.py --config configs/ogdgn.yaml  --seed $s
  python scripts/train.py --config configs/occnet.yaml --seed $s
  python - "$s" <<'PY'
import subprocess, sys, yaml
s = sys.argv[1]
for name, ov in yaml.safe_load(open('configs/ablations.yaml')).items():
    sets = [f'{k}={str(v).lower() if isinstance(v, bool) else v}' for k, v in ov.items()]
    subprocess.run([sys.executable, 'scripts/train.py', '--config', 'configs/ogdgn.yaml', '--seed', s,
                    '--name', f'ogdgn_{name}', '--set', *sets], check=True)
PY
done

#!/bin/bash
# Full comparison after training (edit SEEDS / EXT to taste).
set -e
cd "$(dirname "$0")/.."
SEEDS=${SEEDS:-"0"}
EXT=${EXT:-""}   # e.g. EXT="ext:fitconnect ext:stretchdenoise ext:hnncrust ext:peel"
M="crust nn_crust beta_skeleton alpha_shape oracle $EXT"
for s in $SEEDS; do
  M="$M occnet:runs/occnet_s$s/best.pt ogdgn:runs/ogdgn_s$s/best.pt"
done
python scripts/evaluate.py --methods $M \
  --datasets mpeg7_5_50 mpeg7_5_20 flipped1070_5_50 etu10_2_50 kitchen_1_50 \
  --out results/main
python scripts/analyze.py results/main/raw.csv --ref ogdgn_s0

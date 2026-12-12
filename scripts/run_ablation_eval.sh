#!/bin/bash
# Evaluate trained ablation models + decoding ablations on MPEG-7 (run after run_ablations.sh).
set -e
cd "$(dirname "$0")/.."
S=${1:-0}
M="ogdgn:runs/ogdgn_s$S/best.pt"
M="$M ogdgn:runs/ogdgn_s$S/best.pt?decode=threshold"   # no topology-constrained decoding
M="$M ogdgn:runs/ogdgn_s$S/best.pt?denoise=0"          # no offset applied
M="$M occnet:runs/ogdgn_s$S/best.pt"                   # contour of OGDGN's own occupancy head
M="$M ogdgn:runs/ogdgn_s$S/best.pt?close_frac=0"      # no loop-closing step in the decoder
M="$M ogdgn:runs/ogdgn_s$S/best.pt?iters=2"           # iterative denoise-and-reconnect (2 passes)
M="$M ogdgn:runs/ogdgn_s$S/best.pt?iters=3&fallback=1" # 3 passes + occupancy fallback
for a in no_field no_grid no_grid_field no_classical no_mp no_offset; do
  M="$M ogdgn:runs/ogdgn_${a}_s$S/best.pt"
done
python scripts/evaluate.py --methods $M --datasets mpeg7_5_50 --out results/ablation_s$S
python scripts/analyze.py results/ablation_s$S/raw.csv --ref ogdgn_s$S

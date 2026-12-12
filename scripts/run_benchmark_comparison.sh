#!/bin/bash
# Compare OG-DGN and OccNet with all 15 published algorithms of curve-benchmark + in-house baselines.
# Prerequisites: trained models in runs/, and the built binary (scripts/install_benchmark_deps.sh, build_benchmark.sh).
# Usage: bash scripts/run_benchmark_comparison.sh [limit=100] [datasets="mpeg7_5_50"]
set -e
cd "$(dirname "$0")/.."
LIMIT=${1:-100}
DATASETS=${2:-mpeg7_5_50}
OUT=results/benchmark_comparison
# optimaltransport (de Goes et al.) is excluded: with CGAL 5.6 (Ubuntu 24.04) it aborts on a CGAL assertion, and
# with assertions disabled it returns uninitialised vertices. Re-add it if you build against CGAL 4.x.
EXT="lenz connect2d hnncrust fitconnect stretchdenoise discur vicur crawl peel crust nncrust ccrust gathan1 gathang"
EXTM=$(for a in $EXT; do printf "ext:%s " $a; done)

# 1) published algorithms + in-house classical baselines: CPU, many processes
python scripts/evaluate.py --methods $EXTM crust nn_crust alpha_shape oracle \
  --datasets $DATASETS --limit $LIMIT --out $OUT/classical
# 2) learned methods: GPU, one process
python scripts/evaluate.py --methods occnet:runs/occnet_s0/best.pt ogdgn:runs/ogdgn_s0/best.pt \
  "ogdgn:runs/ogdgn_s0/best.pt?iters=2" \
  --datasets $DATASETS --limit $LIMIT --out $OUT/learned
# 3) merged tables, significance tests, plots
python scripts/analyze.py $OUT/classical/raw.csv $OUT/learned/raw.csv --out $OUT --ref ogdgn_s0

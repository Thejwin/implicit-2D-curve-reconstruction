# 2D curve reconstruction: OG-DGN

This project proposes the **Occupancy-Guided Delaunay Graph Network (OG-DGN)**, which reconstructs closed curves from unorganised 2D points.

- It selects edges of the Delaunay graph using classical geometric cues, a learned inside/outside field, and message passing between neighbouring edges.
- A topology-constrained decoder guarantees the output is a valid set of curves (every point joined to at most two others).
- It is compared against classical methods (Crust family, α-shapes, 15 published algorithms through the curve-benchmark) and against an occupancy-network baseline.

The research plan, hypotheses and evaluation protocol are in [docs/METHODOLOGY.md](docs/METHODOLOGY.md).

## Setup and startup

From the repository root, create and activate the environment in PowerShell:

```powershell
conda env create -f environment.yml
conda activate curverecon
Copy-Item .env.example .env
python -m pytest -q
```

Start training the proposed model:

```powershell
python scripts/train.py --config configs/ogdgn.yaml --seed 0
python scripts/train.py --config configs/ogdgn.yaml --seed 0 --name ogdgn_all
```

Training uses synthetic data and does not require downloading the benchmark. For benchmark evaluation, download its data with `bash scripts/get_data.sh` from Git Bash or WSL. To run the included external algorithms as well, build them with `bash scripts/build_benchmark.sh` after installing the system dependencies described at the top of that script.

The optional `.env` file sets `CURVE_BENCHMARK` and `CURVE_BENCHMARK_BIN`; the defaults point to `data/curve-benchmark` and its `src/CurveBenchmark` executable. Edit these paths if the benchmark is stored elsewhere. Keep personal `.env` settings out of version control; `.env.example` is the shareable template.

## Train

```bash
python scripts/train.py --config configs/ogdgn.yaml  --seed 0     # proposed model  -> runs/ogdgn_s0/
python scripts/train.py --config configs/occnet.yaml --seed 0     # baseline        -> runs/occnet_s0/
bash scripts/run_ablations.sh "0 1 2"                             # everything, 3 seeds
```

Training uses only synthetic shapes. The benchmark is never seen during training, so every benchmark number is zero-shot.

## Compare

```bash
# any combination of methods, datasets and corruption conditions
python scripts/evaluate.py --methods crust nn_crust alpha_shape oracle \
    occnet:runs/occnet_s0/best.pt ogdgn:runs/ogdgn_s0/best.pt \
    --datasets mpeg7_5_50 --limit 200 --out results/quick
python scripts/analyze.py results/quick/raw.csv --ref ogdgn_s0
```

`analyze.py` writes:

- `summary.md` / `summary.csv`: means with 95% confidence intervals
- `significance.md`: paired Wilcoxon tests with Holm correction
- LaTeX table rows
- robustness plots (metric vs. noise / density / outliers)

The complete experiments are in `scripts/run_main_experiment.sh` and `scripts/run_ablation_eval.sh`.

Method specs accepted by `--methods`:

| spec                                                                  | method                                                      |
| --------------------------------------------------------------------- | ----------------------------------------------------------- |
| `crust`, `nn_crust`, `beta_skeleton`, `gabriel`, `alpha_shape`        | classical, in Python                                        |
| `ext:fitconnect`, `ext:stretchdenoise`, `ext:hnncrust`, `ext:peel`, … | curve-benchmark binary                                      |
| `occnet:<ckpt>[?res=256]`                                             | occupancy network + marching squares                        |
| `ogdgn:<ckpt>[?decode=threshold&denoise=0&tau=0.5]`                   | proposed method, with ablation switches                     |
| `oracle`                                                              | ground-truth connectivity of the input points (upper bound) |

## Layout

```
curverecon/   geometry.py  proximity.py  data.py  features.py  models.py  decode.py
              methods.py   metrics.py    train.py
configs/      ogdgn.yaml  occnet.yaml  ablations.yaml
scripts/      train.py  evaluate.py  analyze.py  run_*.sh  get_data.sh  build_benchmark.sh
tests/        smoke tests
docs/         METHODOLOGY.md
2D_curve_reconstruction.ipynb   original exploratory notebook (kept unchanged)
```

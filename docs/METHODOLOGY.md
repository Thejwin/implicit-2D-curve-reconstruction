# Research methodology: Occupancy-Guided Delaunay Graph Networks for robust 2D curve reconstruction

## 1. Problem

**Input:** an unordered set of 2D points P = {p_1 … p_N}. The points are sampled from one or more unknown closed curves and may be non-uniform, sparse, noisy, and contain outliers.

**Output:** a set of polylines that approximates the curves, with correct topology (the right number of closed curves and no spurious pieces).

## 2. Gap (what the preliminary notebook showed)

| | Classical (Crust family) | Learned occupancy (notebook) |
|---|---|---|
| Clean, dense input | near-exact (connects the real points) | limited by the grid, about 4× worse Chamfer |
| Noise σ ≥ 0.01 | breaks down (IoU ≈ 0, never one closed curve) | robust (IoU 0.85–0.89) |
| Topology guarantee | none under noise | none (23% of clean shapes split into pieces) |

Neither family is good in every regime:

- Classical methods are precise but brittle.
- Occupancy networks are robust but imprecise, because accuracy is capped by grid resolution. They also cannot guarantee a single closed curve.

## 3. Idea and hypotheses

Do not output the curve from a grid. Output a **subset of Delaunay edges of the input points**, chosen by a network that sees:

1. classical geometric evidence for each edge,
2. a learned occupancy (inside/outside) field probed on both sides of the edge, and
3. its neighbourhood in the Delaunay graph.

Then extract curves with a **degree-constrained decoder** that always produces a 1-manifold.

- **H1 (precision):** on clean inputs the method matches Crust/NN-crust (edge F1 ≥ 0.99), because Delaunay edges of the points contain the true curve under ε-sampling (Amenta et al. 1998).
- **H2 (robustness):** under noise, sparsity and outliers it matches or beats the occupancy network on IoU/Chamfer and beats all classical methods.
- **H3 (topology):** the constrained decoder gives significantly more topologically correct outputs than plain thresholding and than occupancy contouring.
- **H4 (each component matters):** removing the occupancy probes, the grid context, the classical features, or message passing each significantly reduces edge F1 on at least one corruption type.

H1–H4 are written so they can fail. A negative result on any of them is still reportable, with an explanation.

## 4. Method (OG-DGN), implemented in `curverecon/`

```
P ──► Delaunay graph D(P)  ──► node features (k-NN spacing ratios, PCA linearity)
  │                           edge features (scale-invariant length ratios, tangent alignment,
  │                           neighbour ranks, opposite Delaunay angles, hull flag,
  │                           Crust / NN-crust / Gabriel / β-skeleton membership)
  └─► GridEncoder (PointNet → 64² grid → UNet) ──► feature map F
                                              └─► occupancy head o(x) ∈ [0,1]   (aux. supervised)
For each edge (a,b), with midpoint m and unit normal n:
    field probes  o(m+δn), o(m−δn), o(m)   → an edge on the curve separates inside (≈1) from outside (≈0)
    grid feature  F(m)
Message passing on D(P), 4 layers (symmetric in a,b):
    e_ab ← e_ab + φ_e([h_a+h_b, |h_a−h_b|, e_ab])
    h_a  ← h_a  + φ_h([h_a, mean_b e_ab, max_b e_ab])
Heads: edge logit, node "on curve" logit (outlier rejection), node offset Δ_a (denoising, |Δ| ≤ 0.05)
Decoder (decode.py): greedy degree-≤2 selection → chain extension → gap bridging → drop tiny pieces
Output vertices: p_a + Δ_a
```

**Training loss:** L = BCE_edge (pos. weight 2) + BCE_occ + 0.2·BCE_node + 0.5·SmoothL1(Δ).

**Edge labels:** consecutive points along each ground-truth curve's arclength (`geometry.gt_edges`). These remain correct under noise because each point keeps the parameter of its clean position.

**Training data:** 100% synthetic, regenerated every epoch (`data.random_training_sample`):

- Shapes: Fourier curves, star polygons and decimated curves, giving smooth parts, sharp corners and concavities.
- Scenes: one curve, two disjoint curves, or a curve with a hole.
- Sampling: 40–900 points, uniform or density-varying (up to about 6×).
- Corruptions: noise σ ≤ 0.02, ≤ 10% outliers.
- Augmentation: the 8 dihedral symmetries.

**The benchmark is never used for training or tuning.** All benchmark results are zero-shot. This answers the obvious reviewer question about overfitting.

## 5. Evaluation protocol

**Data:** curve-benchmark (Ohrhallinger et al., CGF 2021): MPEG-7, Flipped1070, ETU10 and Kitchen, each at two sampling densities. Shapes whose ground-truth outline touches itself are reported separately, because IoU is undefined for them.

**Corruptions** (`data.CONDITIONS`, deterministic per shape and seed):

- clean
- Gaussian noise σ ∈ {0.005, 0.01, 0.02}
- keep 50% or 25% of the points
- 5% or 10% outliers
- noise 0.01 combined with 5% outliers

Units: the shape's longest side is 0.8.

**Metrics** (`metrics.py`):

| group | metric | why |
|---|---|---|
| geometry | Chamfer, Hausdorff, RMS distance | accuracy of the output curve |
| region | IoU of the even–odd interior | whether it is a usable shape |
| topology | correct number of closed curves and no open pieces | what classical methods fail at |
| connectivity | edge precision / recall / F1, exact | the standard criterion in the curve-reconstruction literature |
| cost | runtime (ms) | practicality |

**Methods compared:**

- **In-house:** Crust, NN-crust, β-skeleton (β = 1.7), Gabriel graph, α-shape.
- **Published:** 15 algorithms through the benchmark binary (`ext:<name>`). These include FitConnect and StretchDenoise (noise-aware), HNN-crust, Peel, Crawl, DISCUR/VICUR, Connect2D, Lenz, Optimal Transport and the Gathan variants.
- **Learned baseline:** OccNet (the notebook model, retrained under the identical protocol).
- **Oracle:** ground-truth connectivity on the corrupted points. This is the upper bound for any method that connects input points.

**Statistics** (`scripts/analyze.py`):

- means with 95% bootstrap confidence intervals;
- a paired Wilcoxon signed-rank test per shape (proposed vs. each method, per condition), with Holm correction per metric;
- win rates;
- every learned model trained with **3 seeds**, reported as mean ± std across seeds.

## 6. Experiments

| # | Question | Script |
|---|---|---|
| E1 | Main comparison: all methods × all datasets × all corruptions | `scripts/run_main_experiment.sh` |
| E2 | Robustness curves: metric vs. noise / density / outliers | `analyze.py` → `robustness_*.png` |
| E3 | Ablation of model components (H4) | `run_ablations.sh`, then `run_ablation_eval.sh` |
| E4 | Decoder ablation: threshold vs. topology-constrained; no denoising (H3) | `run_ablation_eval.sh` |
| E5 | Generalisation: multiple curves, holes and sharp corners (benchmark `testdata/` sets) | to add: loader for `.edg` ground truth |
| E6 | Failure analysis: worst 5% of shapes per method, with figures | to add |
| E7 | Sampling-condition study: edge F1 vs. ε (local feature size), compared with the theory | to add |

## 6b. Preliminary findings (mid-training checkpoint, 60 MPEG-7 shapes, 2026-12-09)

These come from a checkpoint at about epoch 15 of 40, on 60 shapes, with one training seed. Treat them as direction, not results.

- **Clean inputs:** OG-DGN closes more shapes correctly than Crust or OccNet (85% vs 47% vs 73% correct topology). It is sharper than OccNet (Chamfer 0.18 vs 0.24 ×100), but still less precise than Crust (0.03).
- **Loop closing (decoder phase 3b)** fixes curves that are almost closed but miss one edge. On clean inputs IoU rose from 0.88 to 0.96.
- **Strong noise (σ = 0.02, larger than the point spacing):** single-pass edge selection fails (IoU 0.11, some outputs empty). Connectivity among noisy points is not recoverable from the input, so this limits *every* method that connects the input points, Crust included (about 50 fragments per shape).
- **Iterative denoise-and-reconnect (`iters=2`)** moves points by the predicted offsets and rebuilds the graph. It recovers most of the loss: at σ = 0.02 Chamfer drops from 4.89 to 0.86 (better than OccNet's 0.93), and IoU rises from 0.11 to 0.66 (OccNet: 0.85).
- **Open problem:** under noise, IoU and topology are still below OccNet. Candidate fixes:
  - train with the refinement loop inside (the model sees its own denoised points);
  - estimate the noise level and adapt the number of passes;
  - use the occupancy field to decide the topology and the edges to decide the geometry.

## 6c. First full comparison (final checkpoint, seed 0, 100 MPEG-7 shapes, 2026-12-09)

Raw data: `results/first_s0/` and `results/iters_s0/`. Chamfer values are ×100.

| condition | Crust: Chamfer / IoU / topology | OccNet | OG-DGN | OG-DGN, 2 passes |
|---|---|---|---|---|
| clean | **0.025** / 0.59 / 53% | 0.19 / 0.96 / 74% | 0.086 / **0.97** / **92%** | 0.10 / 0.97 / 88% |
| outliers 5% | 1.19 / 0.43 / 4% | 0.20 / 0.96 / 68% | **0.11** / **0.98** / **90%** | - |
| outliers 10% | 2.14 / 0.36 / 1% | 0.24 / 0.96 / 58% | **0.13** / **0.97** / **87%** | - |
| keep 25% | 0.86 / 0.19 / 16% | **0.79** / **0.88** / 64% | 0.86 / 0.78 / **70%** | - |
| noise 0.01 | 0.69 / 0.01 / 1% | **0.55** / **0.91** / **76%** | 2.75* / 0.52 / 32% | 0.56 / 0.82 / 63% |
| noise 0.02 | 1.30 / 0.00 / 0% | 0.87 / **0.87** / **76%** | 5.71* / 0.14 / 5% | **0.85** / 0.69 / 51% |

\* The mean is inflated by 2 and 4 shapes (out of 100) where single-pass OG-DGN outputs nothing. Each such shape counts as the worst case, 1.0. The medians are 0.51 and 0.99. Two passes remove every empty output.

**Findings so far:**

- **H3 is strongly supported.** Plain thresholding instead of the topology-constrained decoder lowers correct topology from 92% to 65% on clean inputs and from 77% to 16% at σ = 0.005.
- **The point-correction head should be gated.** Turning it off improves clean inputs (Chamfer 0.086 → 0.040, IoU 0.979), and it is only needed under noise. Next step: an adaptive rule, for example apply the offsets and the second pass only when the predicted offsets are large compared with the point spacing.
- **Under noise, OccNet still wins on IoU and topology.** This is the main open problem (see 6b).

## 6d. Comparison with the curve-benchmark algorithms (seed 0, 100 MPEG-7 shapes, 2026-12-09)

Raw data: `results/benchmark_comparison/`. This covers 14 of the benchmark's 15 algorithms. Optimal Transport is excluded because it is incompatible with CGAL 5.6.

**Fairness fixes:**
- **Output-vertex patch:** a small patch makes the benchmark program write out the moved point positions, so FitConnect and StretchDenoise are scored on their *denoised* points (`patches/`).
- **StretchDenoise NaN positions:** on clean input StretchDenoise returns NaN positions (its noise estimate is 0, giving 0/0). For those points we keep the input position, because its connectivity is valid.
- **Stricter topology:** "correct topology" now also requires the output curves to be non-self-intersecting.

Values below are mean IoU / % correct topology / median Chamfer ×100.

| condition | **OG-DGN** | **OG-DGN 2-pass** | OccNet | FitConnect | StretchDenoise | Crust |
|---|---|---|---|---|---|---|
| clean | **0.97** / **89%** / 0.05 | 0.97 / 87% / 0.07 | 0.96 / 74% / 0.15 | 0.93 / **89%** / **0.03** | 0.93 / 87% / 0.03 | 0.59 / 53% / 0.02 |
| noise 0.01 | 0.52 / 24% / 0.51 | 0.82 / 55% / 0.51 | **0.91** / **76%** / **0.49** | 0.75 / 75% / 0.89 | 0.74 / 71% / 0.88 | 0.01 / 1% / 0.68 |
| noise 0.02 | 0.14 / 4% / 0.99 | 0.69 / 42% / **0.79** | **0.87** / **76%** / 0.83 | 0.60 / 59% / 1.98 | 0.60 / 56% / 2.02 | 0 / 0% / 1.32 |
| keep 25% | 0.78 / 69% / 0.72 | 0.80 / **73%** / 0.77 | **0.88** / 64% / **0.67** | 0.60 / 61% / 1.69 | 0.58 / 59% / 1.92 | 0.19 / 16% / 0.79 |
| outliers 5% | **0.98** / **86%** / **0.05** | 0.96 / 84% / 0.07 | 0.96 / 68% / 0.16 | 0.84 / 76% / 0.20 | 0.83 / 73% / 0.25 | 0.43 / 4% / 0.70 |
| outliers 10% | **0.97** / 81% / **0.05** | 0.95 / **82%** / 0.08 | 0.96 / 58% / 0.17 | 0.78 / 59% / 1.45 | 0.79 / 57% / 1.39 | 0.36 / 1% / 1.85 |

**Statistics** (paired Wilcoxon test with Holm correction; single-pass OG-DGN is the reference):
- **vs FitConnect and StretchDenoise:** OG-DGN has significantly lower Chamfer under every noise, sparsity and outlier condition (it wins on 64–96% of shapes, p < 0.001). On clean data the difference is not significant.
- **vs OccNet:** OG-DGN is significantly better on clean data and with outliers (it wins on 93–99% of shapes). OccNet is significantly better on IoU under noise and sparsity.

**Runtime per shape:** OG-DGN 28 ms (52 ms with 2 passes), OccNet 5 ms, Crust family 5–10 ms, FitConnect and StretchDenoise about 1.2 s.

**New weakness found:** under noise, OG-DGN's output curves cross themselves in 25–45% of shapes (single pass; about 25% with 2 passes). Every classical method and OccNet stays at 90–100% non-crossing. The cause is the point-correction offsets: neighbouring points can be pushed past each other. Fix: limit the offsets relative to the local point spacing, and/or repair crossings in the decoder.

## 7. Threats to validity (address these before submission)

1. **Novelty.** Run a fresh literature search for 2023–2026 work on learned 2D curve reconstruction and learned Delaunay edge selection. 3D analogues exist (DeepDT, Luo et al. 2021; Sulzer et al., SGP 2021, Delaunay-graph neural networks). Position the work as the 2D curve analogue, with topology-constrained decoding and occupancy-guided edge features, and state the differences explicitly.
2. **Unfair baselines.** Tune α-shape and β-skeleton parameters on the synthetic validation set only, never on the benchmark. Use the published defaults for the external methods.
3. **IoU for open outputs.** Methods that output open pieces get no interior. Always report IoU together with Chamfer and edge F1, never alone.
4. **Synthetic-to-real gap.** If benchmark results are much worse than synthetic validation, report that and analyse which shape classes fail.
5. **Seeds.** One training run is anecdotal. Use 3 or more seeds and report the variance across them.

## 8. Suggested timeline (about 12 weeks)

| weeks | work |
|---|---|
| 1–2 | Train OG-DGN and OccNet with 3 seeds; build the benchmark binary; run E1 on MPEG-7 |
| 3–4 | E1 on all datasets, E2; tune decoder thresholds on synthetic validation only |
| 5–6 | E3/E4 ablations; fix the weakest component |
| 7–8 | E5 (multi-curve, open curves) and E7 (sampling theory study) |
| 9–10 | Failure analysis, figures, related-work search |
| 11–12 | Write the paper (structure below); internal review with your guide |

**Paper outline:**

1. Introduction (the precision/robustness gap, with a teaser figure)
2. Related work (classical, learned implicit, learned Delaunay)
3. Method
4. Experimental protocol
5. Results (E1–E4)
6. Analysis (E5–E7, failure cases)
7. Limitations and conclusion

## 9. Key references

- N. Amenta, M. Bern, D. Eppstein. *The crust and the β-skeleton: combinatorial curve reconstruction.* Graphical Models and Image Processing, 1998.
- T. K. Dey, P. Kumar. *A simple provable algorithm for curve reconstruction.* SODA 1999.
- H. Edelsbrunner, D. Kirkpatrick, R. Seidel. *On the shape of a set of points in the plane.* IEEE TIT, 1983.
- S. Ohrhallinger, J. Peethambaran, A. D. Parakkat, T. K. Dey, R. Muthuganapathy. *2D points curve reconstruction survey and benchmark.* Computer Graphics Forum (Eurographics STAR), 2021.
- S. Ohrhallinger, M. Wimmer. *FitConnect* (2018) and *StretchDenoise* (2019): noise-aware curve reconstruction.
- L. Mescheder et al. *Occupancy Networks.* CVPR 2019. S. Peng et al. *Convolutional Occupancy Networks.* ECCV 2020.
- Y. Luo et al. *DeepDT: learning geometry from Delaunay triangulation for surface reconstruction.* 2021.
- R. Sulzer et al. *Scalable surface reconstruction with Delaunay-graph neural networks.* SGP 2021.

Check every citation against the actual paper before using it; the venues and years above are from memory.

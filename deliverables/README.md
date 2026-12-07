# CK-MPM deliverable sources

> On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.

- [Claims ledger](claims.md) records the number, conditions, source and
  calculation for each claim. Use the `T-` rows for the matched G-link
  headline and the `BEST-` rows for each kernel's best main-sweep strategy.
  The `ABL-` rows cover the broader strategy sets measured in the ablations.
- [Figure captions](figures/captions.md) give the measurement conditions and
  corresponding claim IDs. The figures are available as PDF for the report,
  SVG for scalable display and PNG for pages and slides.

## Regenerate the figures

From the repository root, use Python with Matplotlib and NumPy, plus
`rsvg-convert` for the pipeline PDF and PNG. The scripts read the recorded raw
data under `docs/results/` and write to `deliverables/figures/`. The pipeline
is a hand-drawn SVG based on the documented buffer layout and captured
dispatch order.

```sh
export MPLCONFIGDIR=/tmp/mpl
python3 scripts/figures/time_ratio.py
python3 scripts/figures/pass_breakdown.py
python3 scripts/figures/p2g_strategies.py
python3 scripts/figures/cantilever_error.py
python3 scripts/figures/pipeline.py
```

The completed-time figures use the Iris Xe text-console runs and the RTX
3050 Laptop main and fine-grid runs. The per-pass figure uses the separate
timestamp runs from those sets. The accuracy figure reruns the original beam
estimator over the recorded cantilever traces.

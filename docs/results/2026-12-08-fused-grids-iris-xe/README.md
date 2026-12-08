# Intel Iris Xe (Linux): fused grid dispatch, before/after

Does recording CK's per-grid passes as one dispatch over both grids
(`--fuse-grids`, [`docs/methods/sim-base.md`](../../methods/sim-base.md),
"Fused grid dispatch") save time? It drops the barrier between the two grids
of `clear_grid`, `p2g` and `grid_update`: 3 of CK's 8 barriers per substep
with G-link, found in the
[RenderDoc capture](../2026-12-07-renderdoc-iris-xe/). Each strategy was run
plain and `+fused` in the same randomized blocks. Q has one grid and records the
same commands either way, so its rows show the noise.

- **Date (UTC):** 2026-12-07T17:59Z–18:12Z (2026-12-08 00:59–01:12 local)
- **Commit:** `e1111c8` (`exp/fused-grid-dispatch`, PR #48), clean
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (ANV, Vulkan 1.4.363)
- **OS / machine:** Linux 7.3.7-arch1-1 x86_64, DMI product name `82EV`, on AC
- **Environment** ([`machine/system.txt`](machine/system.txt)): text console
  `/dev/tty1`, no `WAYLAND_DISPLAY` / `DISPLAY`; power profile `performance`;
  top CPU users at the start <= 1.9 % (`systemd`). The first attempt in
  [`run.log`](run.log) stopped at the power-mode prompt (profile was
  `balanced`); the run started 6 s later in `performance`.
- **Build:** `make release`
- **Protocol:** as every other run: 5 randomized paired blocks, 32 warm-up
  substeps, >= 500 ms GPU time per run (steps per case in
  `bench/manifest.json`), `--no-pass-timers` runs for completed time and
  separate pass-timer runs for the per-pass split. S-atom is not supported
  on Iris Xe.
- **Data:** [`bench/`](bench/) (`manifest.json`, `raw/`, `report.md` from
  `scripts/bench/report.py`), [`checks/`](checks/), [`run.log`](run.log),
  [`tables.md`](tables.md), [`renderdoc-ck-fused/`](renderdoc-ck-fused/).
  The run wrote to an untracked local folder, so the
  paths inside `manifest.json` and `run.log` start with `results-local/`.

Command: an untracked local script that ran `make release`, the release
selftest, the two checks below, then

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm --out-dir <dir>/bench \
  --blocks 5 --warmup 32 --min-gpu-ms 500 --kernels q ck \
  --cases block:32 clustered:32 uniform:64 clustered:64 uniform:128 clustered:128 \
  --strategies glink glink+fused gcoop16 gcoop16+fused
python3 scripts/bench/report.py --input <dir>/bench --out <dir>/bench/report.md
python3 scripts/bench/fused_pairs.py docs/results/2026-12-08-fused-grids-iris-xe/bench > tables.md
```

## Correctness

- Release selftest: PASS, including the `fused_grids` checks (CK `block`; G-link,
  G-coop 16, G-cser: identical after 1 step; after 200 steps fused vs per-grid
  position RMSE 3.1e-8–4.9e-8, per-grid vs per-grid 3.2e-8–4.5e-8).
  Validation is off in release; the debug selftest and validation-on runs are
  in PR #48 (0 errors).
- GPU vs CPU with `--fuse-grids`, CK `block`, 2000 steps, checked every 50:
  PASS for G-link (step 2000: pos 1.46e-5, vel 1.88e-4, F 1.13e-4) and
  G-coop 16 (pos 3.50e-5, vel 3.41e-4, F 2.69e-4).
- The plain (unfused) medians match the
  [2026-12-07 text-console run](../2026-12-07-intel-iris-xe-linux-tty/) within
  3.5 % in every case (G-link and G-coop 16, both kernels).

## Command structure (RenderDoc)

[`renderdoc-ck-fused/`](renderdoc-ck-fused/): a headless capture of CK
`clustered` 64^3 G-link with `--fuse-grids`, taken after the benchmark (same
commit, release build, RenderDoc 1.46) with the commands of the
[2026-12-07 capture](../2026-12-07-renderdoc-iris-xe/) plus `--fuse-grids`.
16 substeps: **80 dispatches and 80 barriers** (the plain CK capture has 128
and 128; Q has 80 and 80). Per substep clear/material/p2g/update/g2p =
1/1/1/1/1 dispatches, the grid ones as `groups=(4292, 2, 1)`, i.e. both grids.
The barrier is the same single global compute write -> read|write barrier.
The times in its `run.log` and `actions.txt` are under RenderDoc's hooks or
replayed and are not measurements.

## Completed time

Saving = 1 - fused / plain within each block; the table gives the median over
the 5 blocks and every block's value. Full table with Q and G-coop:
[`tables.md`](tables.md).

| Scene | Grid | CK G-link plain (ms) | CK G-link fused (ms) | CK G-link saving | Per-block (%) | CK G-coop 16 saving | Q G-link saving (control) |
|---|---|---:|---:|---:|---|---:|---:|
| block | 32^3 | 0.2145 | 0.1898 | **+13.8 %** | +8.3, +14.8, +10.6, +13.8, +18.9 | +0.6 % | -0.8 % |
| clustered | 32^3 | 0.6935 | 0.5022 | **+27.7 %** | +27.4, +28.2, +26.7, +27.7, +29.0 | +0.6 % | +0.1 % |
| clustered | 64^3 | 2.2589 | 1.9618 | **+9.1 %** | +15.0, +8.6, +9.1, +5.5, +14.1 | -0.1 % | -3.1 % |
| uniform | 64^3 | 2.0215 | 1.9816 | +1.2 % | +8.1, -2.9, +1.2, +6.8, +0.7 | +1.0 % | +2.1 % |
| clustered | 128^3 | 11.6694 | 11.7764 | -0.3 % | +1.2, -0.2, -0.3, -0.9, -3.7 | +0.1 % | +0.2 % |
| uniform | 128^3 | 14.2840 | 14.1346 | +1.0 % | +1.1, +1.0, +2.1, +1.0, -1.0 | -0.0 % | +0.2 % |

Noise floor: the Q rows (no change in the commands) have medians from -3.1 %
to +2.1 % and single blocks from -13.7 % to +10.6 % (G-link and G-coop 16
together, all six cases). So only the three bold CK G-link rows are clearly
above noise: every block of those saves more than 5 %. `uniform` 64^3 and
both 128^3 cases, and CK G-coop 16 everywhere, show no measurable change.

## Where the time goes (CK, pass-timer runs, median ms/substep)

| Scene | Grid | Strategy | `p2g` plain -> fused | `clear_grid` | `grid_update` |
|---|---|---|---|---|---|
| block | 32^3 | G-link | 0.1569 -> 0.1275 | 0.0107 -> 0.0099 | 0.0122 -> 0.0112 |
| clustered | 32^3 | G-link | 0.5738 -> 0.3813 | 0.0133 -> 0.0127 | 0.0125 -> 0.0116 |
| clustered | 64^3 | G-link | 1.4070 -> 1.2632 | 0.1792 -> 0.1781 | 0.1163 -> 0.1153 |
| clustered | 32^3 | G-coop 16 | 0.3534 -> 0.3514 | 0.0127 -> 0.0118 | 0.0165 -> 0.0153 |

(All passes and cases: [`tables.md`](tables.md). A plain run has two scopes per
CK grid pass, summed here; a fused run has one.)

Almost all of the saving is in G-link's `p2g`: -0.19 ms per substep at
`clustered` 32^3, the size of the whole completed-time saving
(0.6935 -> 0.5022 ms). In the three cases above, `clear_grid` and
`grid_update` gain about 1 us each; the largest change in any case is 19 us
(`clear_grid`, `uniform` 128^3, G-coop 16: 1.4 % of that pass).

**Interpretation (not tested directly):** the cost removed is not the
barrier itself. Fusion removes the same three barriers for G-coop, and G-coop
gains nothing, so a barrier costs little on this GPU. What G-link gains is
overlap. G-link's `p2g` is one thread per grid node walking that node's
particle lists serially, so when particles are concentrated a few threads
run much longer than the rest. Per grid, the barrier makes grid 1 wait for
grid 0's slowest threads; fused, grid 1's nodes fill the GPU while they
finish. This fits the pattern: the gain is largest where particles are
concentrated (`clustered` > `block` > `uniform`) and where one dispatch is
too small to keep the GPU busy (32^3 > 64^3 > 128^3, none at 128^3). G-coop
spreads each node over a workgroup, so it has no such tail.

## Effect on the comparisons

These are within this run (same blocks), not the main sweep:
- CK vs Q, both G-link, `clustered` 32^3: Q / CK = 1.0586 / 0.6935 = 1.53x
  plain, 1.0586 / 0.5022 = 2.11x with CK fused (Q's fused median, 1.0594, is
  the same commands).
- CK's fastest strategy at `clustered` 32^3 changes: plain G-link 0.6935 >
  G-coop 16 0.5783 > fused G-link 0.5022 ms.

Not measured: the RTX 3050 Laptop (a different GPU may hide or show the tail
differently), and S-atom (not supported here; its `p2g` is already one
dispatch, only `clear_grid` and `grid_update` would be fused).

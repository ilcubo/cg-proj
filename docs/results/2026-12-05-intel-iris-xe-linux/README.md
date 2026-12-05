# Intel Iris Xe (Linux) — Preliminary P2G Strategy & Kernel Benchmark

> **Superseded** by [`../2026-12-05-intel-iris-xe-linux-validated/`](../2026-12-05-intel-iris-xe-linux-validated/):
> these numbers predate the slip-wall fix and overstate CK's saving at 64^3.

- **Status:** preliminary (pre-validation) — GPU physics has passed selftests, but
  a full GPU-vs-CPU reference check (Lane C) has not yet been run across scenes;
  timings may change if equations or material parameters are revised.
- **Date (UTC):** 2026-12-05T08:34:50Z
- **Commit:** `3934fd2c0b9d5a9d81c76b3a9b8ac8c3e0120d42` (plus Lane A uncommitted changes)
- **GPU:** `Intel(R) Iris(R) Xe Graphics (TGL GT2)`
- **OS:** `Linux 7.3.6-arch1-2 x86_64`
- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Power mode:** `balanced` (`powerprofilesctl get`)
- **Host hash:** `f74e1459a728`
- **S-atom (`shaderBufferFloat32AtomicAdd`):** `false` (Iris Xe Mesa ANV advertises
  `VK_EXT_shader_atomic_float` with `shaderBufferFloat32AtomicAdd = false`; S-atom
  was probed, rejected cleanly, and skipped)
- **Raw data:** [`raw/`](raw/) and [`manifest.json`](manifest.json)
- **Full tables:** [`report.md`](report.md)

## Exact commands

```sh
make release
python3 scripts/bench/run_bench.py \
  --binary build/release/ckmpm \
  --out-dir docs/results/2026-12-05-intel-iris-xe-linux \
  --blocks 5 --warmup 32 --min-gpu-ms 500 --preliminary \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64
python3 scripts/bench/report.py \
  --input docs/results/2026-12-05-intel-iris-xe-linux \
  --out docs/results/2026-12-05-intel-iris-xe-linux/report.md
```

## Summary of findings

1. **G-coop vs G-link:** On `clustered@32` (64 particles/cell), `q/gcoop` cuts the
   `p2g` pass from `1.2346 ms` to `0.5357 ms` (**2.305x** faster `p2g`, **2.016x**
   including bin setup, **1.828x** faster completed `ms/substep`: `0.7441` vs
   `1.3604 ms`), and `ck/gcoop` speeds up `p2g` by **1.210x** (`0.5254` vs
   `0.6359 ms`). On low-occupancy scenes (`uniform`, `block`, `jelly`) and on
   `64^3` (274,625 grid nodes, where >99% of nodes are empty in `clustered@64`),
   G-coop's per-node workgroup launch + `s_any` barrier overhead makes it slower
   than G-link.
2. **CK vs Q (headline best strategy per kernel):** At `64^3` (where G-link wins
   for both kernels on Iris Xe), CK reduces completed `ms/substep` by **26.7%**
   on `uniform` (`2.6521` vs `3.6196 ms`, `1.365x`) and **34.9%** on `clustered`
   (`2.6317` vs `4.0402 ms`, `1.535x`). Note spec §6's caveat: without S-atom on
   Iris Xe, G-link favors CK's 8-cell gather vs Q's 27-cell gather; RTX 3050 runs
   including S-atom are needed for the S-atom baseline comparison.
3. **Spec §9 criteria (Iris Xe only):** P2G pass $\ge 1.2\times$ faster than
   G-link on $\ge 1$ scene is **MET** (`2.305x`); CK vs Q $\ge 10\%$ lower
   `ms/substep` at $64^3$ is **MET** (`+26.7%`, `+34.9%`).

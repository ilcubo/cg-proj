# RTX 3050 Laptop (Windows): 128^3 benchmark

> **Superseded:** grid placement bias — see
> [`2026-12-08-rtx3050-laptop-windows-final`](../2026-12-08-rtx3050-laptop-windows-final/)
> and [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md).

Same machine, binary and protocol as
[`../2026-12-06-rtx3050-laptop-windows/`](../2026-12-06-rtx3050-laptop-windows/)
(machine info, power-mode caveat and correctness checks are there), at 128^3
with 262,144 particles. Iris Xe counterpart:
[`../2026-12-05-intel-iris-xe-linux-128/`](../2026-12-05-intel-iris-xe-linux-128/).

- **Date (UTC):** 2026-12-06T09:42Z–09:49Z
- **Binary:** release `v1.0.0` (commit `1f63fcc`)
- **GPU / driver / OS:** NVIDIA GeForce RTX 3050 Laptop GPU, NVIDIA 610.91
  (Vulkan 1.4.341), Windows 11 10.0.26300
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json), log
  [`run.log`](run.log); tables: [`report.md`](report.md)

```powershell
python scripts/bench/run_bench.py --binary $BIN --adapter 3050 --out-dir rtx3050-windows/bench-128 `
  --blocks 5 --warmup 32 --min-gpu-ms 500 --cases uniform:128 clustered:128
```

## Findings

Median ms/substep, n = 5, IQR <= 0.07 ms.

| Case | Strategy | Q | CK | Q / CK | CK saving |
|---|---|---:|---:|---:|---:|
| `uniform@128` | G-link | 6.269 | 6.440 | 0.973 | -2.7 % |
| `uniform@128` | S-atom | 19.094 | 15.994 | 1.194 | +16.2 % |
| `uniform@128` | G-coop | 28.713 | 43.784 | 0.656 | -52.5 % |
| `clustered@128` | G-link | 8.738 | 7.206 | 1.213 | +17.5 % |
| `clustered@128` | S-atom | 3.053 | 2.678 | 1.140 | +12.3 % |
| `clustered@128` | G-coop | 9.716 | 17.729 | 0.548 | -82.5 % |

1. **Each kernel at its best strategy:** `uniform@128` CK is **2.7 % slower**
   (G-link both, 6.269 -> 6.440 ms); `clustered@128` CK is **12.3 % faster**
   (S-atom both, 3.053 -> 2.678 ms). On Iris Xe (G-link) they are 5.5 % and
   13.6 % (2026-12-05), 5.0 % and 11.1 % on the same code as here
   ([rerun](../2026-12-06-intel-iris-xe-linux-rerun/)), so CK's advantage shrinks at 128^3 on both GPUs, and on this one it
   disappears for `uniform`.
2. **Why `uniform@128` G-link loses (pass timers):** CK's `p2g` is 0.56 ms
   faster (3.203 -> 2.639 ms), but its two grids cost more elsewhere: `clear`
   +0.23 ms, `grid_update` +0.34 ms, and `material` +0.31 ms (0.421 -> 0.731,
   the D_p computation over both grids). Net +0.15 ms.
3. **Strategy choice matters more than the kernel here:** on `uniform` S-atom
   is 3.0x (Q) and 2.5x (CK) slower than G-link; on `clustered` it is 2.9x
   (Q) and 2.7x (CK) faster. `p2g` alone: S-atom 4.41x faster than G-link on
   `clustered@128` CK.
4. **Memory:** Q 86.0 MiB, CK 127.9 MiB (G-link/S-atom), 111.5 and 179.1 MiB
   with G-coop's bins, all within the 4 GiB card.

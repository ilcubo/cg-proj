# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-05T17:18:30.273112+00:00
- **Commit:** `2287ece6321c5d73ee0bcdfae406fe97391e5bae` (dirty)
- **Power mode:** `balanced`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| clustered | 32^3 | 16384 | 896 | ck | glink | 0.6900 | 0.0004 | 618.2 | 4.25 | 3 |
| clustered | 32^3 | 16384 | 896 | ck | gcoop16 | 0.5628 | 0.0001 | 504.2 | 5.19 | 3 |
| clustered | 32^3 | 16384 | 896 | ck | gcoop | 0.6694 | 0.0007 | 599.8 | 5.19 | 3 |
| uniform | 64^3 | 65536 | 256 | ck | glink | 1.9027 | 0.0065 | 487.1 | 21.98 | 3 |
| uniform | 64^3 | 65536 | 256 | ck | gcoop16 | 7.4104 | 0.0056 | 1897.1 | 28.77 | 3 |
| uniform | 64^3 | 65536 | 256 | ck | gcoop | 8.6657 | 0.0136 | 2218.4 | 28.77 | 3 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| clustered | 32^3 | ck | gcoop16 | 0.5705 | 0.3391 | 1.683x | 0.4419 | 1.291x | 1.226x |
| clustered | 32^3 | ck | gcoop | 0.5705 | 0.4457 | 1.280x | 0.5496 | 1.038x | 1.031x |
| uniform | 64^3 | ck | gcoop16 | 0.9949 | 6.2110 | 0.160x | 6.5352 | 0.152x | 0.257x |
| uniform | 64^3 | ck | gcoop | 0.9949 | 7.4612 | 0.133x | 7.7862 | 0.128x | 0.220x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| clustered | 32^3 | ck | glink | 0.0133 | 0.0556 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.5705 | 0.0125 | 0.0417 | 0.6936 |
| clustered | 32^3 | ck | gcoop16 | 0.0123 | 0.0565 | 0.0066 | 0.0285 | 0.0327 | 0.0350 | 0.3391 | 0.0160 | 0.0415 | 0.5681 |
| clustered | 32^3 | ck | gcoop | 0.0123 | 0.0564 | 0.0066 | 0.0286 | 0.0330 | 0.0356 | 0.4457 | 0.0160 | 0.0419 | 0.6762 |
| uniform | 64^3 | ck | glink | 0.1216 | 0.3102 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.9949 | 0.1544 | 0.3340 | 1.9150 |
| uniform | 64^3 | ck | gcoop16 | 0.1290 | 0.3055 | 0.0410 | 0.0388 | 0.1708 | 0.0736 | 6.2110 | 0.1301 | 0.3192 | 7.4189 |
| uniform | 64^3 | ck | gcoop | 0.1285 | 0.3065 | 0.0411 | 0.0387 | 0.1712 | 0.0740 | 7.4612 | 0.1358 | 0.3199 | 8.6769 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 1.683x on clustered@32 ck/gcoop16)
- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset

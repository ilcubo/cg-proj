# Benchmark Report (Per Device — Never Pooled)

## Device: NVIDIA GeForce RTX 3050 Laptop GPU (windows)

- **Driver:** `NVIDIA 610.91 (Vulkan 1.4.341)`
- **Status:** validated
- **Date (UTC):** 2026-12-06T09:49:16.194128+00:00
- **Commit:** `1f63fcc1dfbc1b9eba707b52f8015b187b418ad0` (dirty)
- **Power mode:** `unknown`
- **Host hash:** `0be336c047fb`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `True`

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| uniform | 128^3 | 262144 | 80 | q | glink | 6.2690 | 0.0192 | 501.5 | 85.95 | 5 |
| uniform | 128^3 | 262144 | 80 | q | gcoop | 28.7131 | 0.0404 | 2297.0 | 111.54 | 5 |
| uniform | 128^3 | 262144 | 80 | q | satom | 19.0939 | 0.0086 | 1527.5 | 85.95 | 5 |
| uniform | 128^3 | 262144 | 80 | ck | glink | 6.4400 | 0.0062 | 515.2 | 127.89 | 5 |
| uniform | 128^3 | 262144 | 80 | ck | gcoop | 43.7838 | 0.0215 | 3502.7 | 179.06 | 5 |
| uniform | 128^3 | 262144 | 80 | ck | satom | 15.9937 | 0.0046 | 1279.5 | 127.89 | 5 |
| clustered | 128^3 | 262144 | 192 | q | glink | 8.7379 | 0.0015 | 1677.7 | 85.95 | 5 |
| clustered | 128^3 | 262144 | 192 | q | gcoop | 9.7162 | 0.0701 | 1865.5 | 111.54 | 5 |
| clustered | 128^3 | 262144 | 192 | q | satom | 3.0526 | 0.0365 | 586.1 | 85.95 | 5 |
| clustered | 128^3 | 262144 | 192 | ck | glink | 7.2055 | 0.0016 | 1383.4 | 127.89 | 5 |
| clustered | 128^3 | 262144 | 192 | ck | gcoop | 17.7291 | 0.0492 | 3404.0 | 179.06 | 5 |
| clustered | 128^3 | 262144 | 192 | ck | satom | 2.6775 | 0.0506 | 514.1 | 127.89 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| uniform | 128^3 | glink | 6.2690 | 6.4400 | 0.973x | -2.7% |
| uniform | 128^3 | gcoop | 28.7131 | 43.7838 | 0.656x | -52.5% |
| uniform | 128^3 | satom | 19.0939 | 15.9937 | 1.194x | +16.2% |
| clustered | 128^3 | glink | 8.7379 | 7.2055 | 1.213x | +17.5% |
| clustered | 128^3 | gcoop | 9.7162 | 17.7291 | 0.548x | -82.5% |
| clustered | 128^3 | satom | 3.0526 | 2.6775 | 1.140x | +12.3% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| uniform | 128^3 | glink | 6.2690 | glink | 6.4400 | 0.973x | -2.7% |
| clustered | 128^3 | satom | 3.0526 | satom | 2.6775 | 1.140x | +12.3% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | gcoop | 3.2029 | 24.6368 | 0.130x | 25.6497 | 0.125x | 0.218x |
| uniform | 128^3 | q | satom | 3.2029 | 16.1915 | 0.198x | 16.1915 | 0.198x | 0.328x |
| uniform | 128^3 | ck | gcoop | 2.6393 | 37.7774 | 0.070x | 39.9886 | 0.066x | 0.147x |
| uniform | 128^3 | ck | satom | 2.6393 | 12.3130 | 0.214x | 12.3130 | 0.214x | 0.403x |
| clustered | 128^3 | q | gcoop | 7.8128 | 8.3318 | 0.938x | 8.8072 | 0.887x | 0.899x |
| clustered | 128^3 | q | satom | 7.8128 | 2.1326 | 3.663x | 2.1326 | 3.663x | 2.862x |
| clustered | 128^3 | ck | gcoop | 5.8604 | 15.4992 | 0.378x | 16.3861 | 0.358x | 0.406x |
| clustered | 128^3 | ck | satom | 5.8604 | 1.3286 | 4.411x | 1.3286 | 4.411x | 2.691x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | glink | 0.2311 | 0.4206 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 3.2029 | 0.3477 | 2.0835 | 6.2859 |
| uniform | 128^3 | q | gcoop | 0.2306 | 0.4202 | 0.0541 | 0.2421 | 0.3401 | 0.3767 | 24.6368 | 0.3448 | 2.0836 | 28.7290 |
| uniform | 128^3 | q | satom | 0.2310 | 0.4204 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 16.1915 | 0.3461 | 2.0841 | 19.2731 |
| uniform | 128^3 | ck | glink | 0.4628 | 0.7307 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.6393 | 0.6882 | 1.9187 | 6.4397 |
| uniform | 128^3 | ck | gcoop | 0.4627 | 0.7306 | 0.1064 | 0.5975 | 0.6681 | 0.8392 | 37.7774 | 0.6852 | 1.9186 | 43.7857 |
| uniform | 128^3 | ck | satom | 0.4629 | 0.7304 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 12.3130 | 0.6869 | 1.9186 | 16.1118 |
| clustered | 128^3 | q | glink | 0.2314 | 0.2331 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 7.8128 | 0.1829 | 0.2798 | 8.7401 |
| clustered | 128^3 | q | gcoop | 0.2309 | 0.2331 | 0.0540 | 0.0381 | 0.3402 | 0.0431 | 8.3318 | 0.1827 | 0.2798 | 9.7338 |
| clustered | 128^3 | q | satom | 0.2315 | 0.2333 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.1326 | 0.1832 | 0.2801 | 3.0607 |
| clustered | 128^3 | ck | glink | 0.4631 | 0.2410 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 5.8604 | 0.3652 | 0.2810 | 7.2106 |
| clustered | 128^3 | ck | gcoop | 0.4629 | 0.2411 | 0.1064 | 0.0487 | 0.6679 | 0.0638 | 15.4992 | 0.3649 | 0.2811 | 17.7360 |
| clustered | 128^3 | ck | satom | 0.4633 | 0.2415 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.3286 | 0.3657 | 0.2815 | 2.6805 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 4.411x on clustered@128 ck/satom)
- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset

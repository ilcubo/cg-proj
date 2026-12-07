# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-06T19:33:01.925298+00:00
- **Commit:** `bcf5c2057e83817c55f01aa941ef03952b5df6c3` (dirty)
- **Power mode:** `performance`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| block | 32^3 | 6480 | 2192 | q | glink | 0.2923 | 0.0083 | 640.8 | 1.80 | 5 |
| block | 32^3 | 6480 | 2192 | q | gcoop | 0.3844 | 0.0274 | 842.6 | 2.23 | 5 |
| block | 32^3 | 6480 | 2192 | ck | glink | 0.2211 | 0.0049 | 484.6 | 2.51 | 5 |
| block | 32^3 | 6480 | 2192 | ck | gcoop | 0.5061 | 0.0042 | 1109.3 | 3.38 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | glink | 0.5526 | 0.0340 | 751.5 | 3.50 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | gcoop | 0.9351 | 0.0066 | 1271.7 | 3.97 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | glink | 0.4009 | 0.0021 | 545.2 | 4.25 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | gcoop | 1.0446 | 0.0070 | 1420.7 | 5.19 | 5 |
| clustered | 32^3 | 16384 | 880 | q | glink | 1.0567 | 0.0208 | 929.9 | 3.50 | 5 |
| clustered | 32^3 | 16384 | 880 | q | gcoop | 0.6322 | 0.0075 | 556.4 | 3.97 | 5 |
| clustered | 32^3 | 16384 | 880 | ck | glink | 0.7180 | 0.0193 | 631.9 | 4.25 | 5 |
| clustered | 32^3 | 16384 | 880 | ck | gcoop | 0.7150 | 0.0163 | 629.2 | 5.19 | 5 |
| jelly | 32^3 | 4096 | 2784 | q | glink | 0.2150 | 0.0088 | 598.5 | 1.39 | 5 |
| jelly | 32^3 | 4096 | 2784 | q | gcoop | 0.3341 | 0.0100 | 930.2 | 1.82 | 5 |
| jelly | 32^3 | 4096 | 2784 | ck | glink | 0.1740 | 0.0043 | 484.4 | 2.09 | 5 |
| jelly | 32^3 | 4096 | 2784 | ck | gcoop | 0.4620 | 0.0115 | 1286.1 | 2.94 | 5 |
| uniform | 64^3 | 65536 | 272 | q | glink | 2.5467 | 0.1301 | 692.7 | 16.49 | 5 |
| uniform | 64^3 | 65536 | 272 | q | gcoop | 7.0180 | 0.0609 | 1908.9 | 19.89 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | glink | 2.0279 | 0.1555 | 551.6 | 21.98 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | gcoop | 9.4226 | 0.0294 | 2562.9 | 28.77 | 5 |
| clustered | 64^3 | 65536 | 256 | q | glink | 2.8101 | 0.0316 | 719.4 | 16.49 | 5 |
| clustered | 64^3 | 65536 | 256 | q | gcoop | 3.3381 | 0.1434 | 854.6 | 19.89 | 5 |
| clustered | 64^3 | 65536 | 256 | ck | glink | 2.2338 | 0.0577 | 571.8 | 21.98 | 5 |
| clustered | 64^3 | 65536 | 256 | ck | gcoop | 4.4274 | 0.0849 | 1133.4 | 28.77 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| block | 32^3 | glink | 0.2923 | 0.2211 | 1.322x | +24.4% |
| block | 32^3 | gcoop | 0.3844 | 0.5061 | 0.760x | -31.7% |
| uniform | 32^3 | glink | 0.5526 | 0.4009 | 1.378x | +27.5% |
| uniform | 32^3 | gcoop | 0.9351 | 1.0446 | 0.895x | -11.7% |
| clustered | 32^3 | glink | 1.0567 | 0.7180 | 1.472x | +32.0% |
| clustered | 32^3 | gcoop | 0.6322 | 0.7150 | 0.884x | -13.1% |
| jelly | 32^3 | glink | 0.2150 | 0.1740 | 1.236x | +19.1% |
| jelly | 32^3 | gcoop | 0.3341 | 0.4620 | 0.723x | -38.3% |
| uniform | 64^3 | glink | 2.5467 | 2.0279 | 1.256x | +20.4% |
| uniform | 64^3 | gcoop | 7.0180 | 9.4226 | 0.745x | -34.3% |
| clustered | 64^3 | glink | 2.8101 | 2.2338 | 1.258x | +20.5% |
| clustered | 64^3 | gcoop | 3.3381 | 4.4274 | 0.754x | -32.6% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| block | 32^3 | glink | 0.2923 | glink | 0.2211 | 1.322x | +24.4% |
| uniform | 32^3 | glink | 0.5526 | glink | 0.4009 | 1.378x | +27.5% |
| clustered | 32^3 | gcoop | 0.6322 | gcoop | 0.7150 | 0.884x | -13.1% |
| jelly | 32^3 | glink | 0.2150 | glink | 0.1740 | 1.236x | +19.1% |
| uniform | 64^3 | glink | 2.5467 | glink | 2.0279 | 1.256x | +20.4% |
| clustered | 64^3 | glink | 2.8101 | glink | 2.2338 | 1.258x | +20.5% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | gcoop | 0.2358 | 0.3197 | 0.738x | 0.3509 | 0.672x | 0.760x |
| block | 32^3 | ck | gcoop | 0.1605 | 0.3935 | 0.408x | 0.4509 | 0.356x | 0.437x |
| uniform | 32^3 | q | gcoop | 0.4328 | 0.7632 | 0.567x | 0.8037 | 0.539x | 0.591x |
| uniform | 32^3 | ck | gcoop | 0.2663 | 0.8412 | 0.317x | 0.9150 | 0.291x | 0.384x |
| clustered | 32^3 | q | gcoop | 0.9528 | 0.4503 | 2.116x | 0.5182 | 1.839x | 1.671x |
| clustered | 32^3 | ck | gcoop | 0.5703 | 0.4695 | 1.215x | 0.5785 | 0.986x | 1.004x |
| jelly | 32^3 | q | gcoop | 0.1791 | 0.2743 | 0.653x | 0.3038 | 0.590x | 0.643x |
| jelly | 32^3 | ck | gcoop | 0.1244 | 0.3628 | 0.343x | 0.4175 | 0.298x | 0.377x |
| uniform | 64^3 | q | gcoop | 1.8400 | 6.1054 | 0.301x | 6.2832 | 0.293x | 0.363x |
| uniform | 64^3 | ck | gcoop | 1.1608 | 8.1660 | 0.142x | 8.5203 | 0.136x | 0.215x |
| clustered | 64^3 | q | gcoop | 2.3046 | 2.6022 | 0.886x | 2.8287 | 0.815x | 0.842x |
| clustered | 64^3 | ck | gcoop | 1.4454 | 3.1651 | 0.457x | 3.5903 | 0.403x | 0.505x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | glink | 0.0055 | 0.0133 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2358 | 0.0061 | 0.0246 | 0.2853 |
| block | 32^3 | q | gcoop | 0.0058 | 0.0138 | 0.0040 | 0.0042 | 0.0174 | 0.0057 | 0.3197 | 0.0064 | 0.0261 | 0.4030 |
| block | 32^3 | ck | glink | 0.0108 | 0.0163 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1605 | 0.0123 | 0.0170 | 0.2169 |
| block | 32^3 | ck | gcoop | 0.0116 | 0.0172 | 0.0068 | 0.0062 | 0.0352 | 0.0093 | 0.3935 | 0.0136 | 0.0192 | 0.5126 |
| uniform | 32^3 | q | glink | 0.0061 | 0.0315 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.4328 | 0.0074 | 0.0902 | 0.5680 |
| uniform | 32^3 | q | gcoop | 0.0064 | 0.0329 | 0.0043 | 0.0069 | 0.0184 | 0.0109 | 0.7632 | 0.0081 | 0.0936 | 0.9446 |
| uniform | 32^3 | ck | glink | 0.0133 | 0.0411 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2663 | 0.0150 | 0.0694 | 0.4051 |
| uniform | 32^3 | ck | gcoop | 0.0132 | 0.0411 | 0.0073 | 0.0113 | 0.0365 | 0.0187 | 0.8412 | 0.0166 | 0.0689 | 1.0547 |
| clustered | 32^3 | q | glink | 0.0056 | 0.0372 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.9528 | 0.0059 | 0.0509 | 1.0524 |
| clustered | 32^3 | q | gcoop | 0.0059 | 0.0395 | 0.0040 | 0.0221 | 0.0173 | 0.0244 | 0.4503 | 0.0079 | 0.0549 | 0.6265 |
| clustered | 32^3 | ck | glink | 0.0132 | 0.0556 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.5703 | 0.0125 | 0.0417 | 0.6934 |
| clustered | 32^3 | ck | gcoop | 0.0129 | 0.0596 | 0.0069 | 0.0302 | 0.0347 | 0.0372 | 0.4695 | 0.0168 | 0.0441 | 0.7119 |
| jelly | 32^3 | q | glink | 0.0054 | 0.0093 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1791 | 0.0059 | 0.0169 | 0.2166 |
| jelly | 32^3 | q | gcoop | 0.0057 | 0.0100 | 0.0040 | 0.0034 | 0.0175 | 0.0046 | 0.2743 | 0.0063 | 0.0182 | 0.3441 |
| jelly | 32^3 | ck | glink | 0.0108 | 0.0124 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1244 | 0.0122 | 0.0120 | 0.1718 |
| jelly | 32^3 | ck | gcoop | 0.0115 | 0.0131 | 0.0066 | 0.0055 | 0.0345 | 0.0081 | 0.3628 | 0.0132 | 0.0132 | 0.4685 |
| uniform | 64^3 | q | glink | 0.0558 | 0.2264 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.8400 | 0.0607 | 0.4284 | 2.6114 |
| uniform | 64^3 | q | gcoop | 0.0525 | 0.2260 | 0.0233 | 0.0217 | 0.0891 | 0.0437 | 6.1054 | 0.0609 | 0.4102 | 7.0328 |
| uniform | 64^3 | ck | glink | 0.1276 | 0.3080 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.1608 | 0.1593 | 0.3582 | 2.1138 |
| uniform | 64^3 | ck | gcoop | 0.1290 | 0.3083 | 0.0451 | 0.0413 | 0.1880 | 0.0799 | 8.1660 | 0.1390 | 0.3343 | 9.4309 |
| clustered | 64^3 | q | glink | 0.0585 | 0.2324 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.3046 | 0.0532 | 0.2296 | 2.8783 |
| clustered | 64^3 | q | gcoop | 0.0590 | 0.2405 | 0.0231 | 0.0524 | 0.0882 | 0.0629 | 2.6022 | 0.0728 | 0.2172 | 3.4183 |
| clustered | 64^3 | ck | glink | 0.1791 | 0.3086 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.4454 | 0.1199 | 0.2075 | 2.2605 |
| clustered | 64^3 | ck | gcoop | 0.1636 | 0.3106 | 0.0448 | 0.0863 | 0.1873 | 0.1069 | 3.1651 | 0.1685 | 0.2018 | 4.4348 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 2.116x on clustered@32 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3 (headline best):** **MET** (uniform: +20.4%, clustered: +20.5%)

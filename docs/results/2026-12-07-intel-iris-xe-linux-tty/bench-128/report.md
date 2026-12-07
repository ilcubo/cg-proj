# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-06T19:36:43.551451+00:00
- **Commit:** `bcf5c2057e83817c55f01aa941ef03952b5df6c3` (dirty)
- **Power mode:** `performance`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| uniform | 128^3 | 262144 | 48 | q | glink | 15.2932 | 0.0226 | 734.1 | 85.95 | 5 |
| uniform | 128^3 | 262144 | 48 | q | gcoop | 57.2548 | 0.1448 | 2748.2 | 111.54 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | glink | 14.5079 | 0.0345 | 696.4 | 127.89 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | gcoop | 78.8765 | 0.1910 | 3786.1 | 179.06 | 5 |
| clustered | 128^3 | 262144 | 48 | q | glink | 13.5149 | 0.2095 | 648.7 | 85.95 | 5 |
| clustered | 128^3 | 262144 | 48 | q | gcoop | 20.9014 | 0.0852 | 1003.3 | 111.54 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | glink | 11.9816 | 0.0384 | 575.1 | 127.89 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | gcoop | 30.4510 | 0.0048 | 1461.6 | 179.06 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| uniform | 128^3 | glink | 15.2932 | 14.5079 | 1.054x | +5.1% |
| uniform | 128^3 | gcoop | 57.2548 | 78.8765 | 0.726x | -37.8% |
| clustered | 128^3 | glink | 13.5149 | 11.9816 | 1.128x | +11.3% |
| clustered | 128^3 | gcoop | 20.9014 | 30.4510 | 0.686x | -45.7% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| uniform | 128^3 | glink | 15.2932 | glink | 14.5079 | 1.054x | +5.1% |
| clustered | 128^3 | glink | 13.5149 | glink | 11.9816 | 1.128x | +11.3% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | gcoop | 10.4580 | 50.9048 | 0.205x | 52.3643 | 0.200x | 0.267x |
| uniform | 128^3 | ck | gcoop | 6.3084 | 67.4323 | 0.094x | 70.6621 | 0.089x | 0.184x |
| clustered | 128^3 | q | gcoop | 10.2349 | 16.3796 | 0.625x | 17.7162 | 0.578x | 0.647x |
| clustered | 128^3 | ck | gcoop | 7.3098 | 23.1253 | 0.316x | 25.7888 | 0.283x | 0.393x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | glink | 0.5977 | 1.2874 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 10.4580 | 0.9322 | 2.1977 | 15.4729 |
| uniform | 128^3 | q | gcoop | 0.5960 | 1.2877 | 0.1908 | 0.1353 | 0.8059 | 0.3275 | 50.9048 | 0.9177 | 2.0632 | 57.2289 |
| uniform | 128^3 | ck | glink | 1.4221 | 1.5766 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 6.3084 | 1.9808 | 3.2852 | 14.5731 |
| uniform | 128^3 | ck | gcoop | 1.4422 | 1.5885 | 0.3863 | 0.4748 | 1.5624 | 0.8063 | 67.4323 | 1.9565 | 3.2658 | 78.9152 |
| clustered | 128^3 | q | glink | 0.6725 | 1.0384 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 10.2349 | 0.5612 | 0.9705 | 13.4775 |
| clustered | 128^3 | q | gcoop | 0.6689 | 1.0330 | 0.1964 | 0.1538 | 0.7853 | 0.2011 | 16.3796 | 0.5320 | 0.9521 | 20.9022 |
| clustered | 128^3 | ck | glink | 1.5177 | 1.1049 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 7.3098 | 1.0988 | 0.9669 | 11.9981 |
| clustered | 128^3 | ck | gcoop | 1.5162 | 1.0939 | 0.3918 | 0.2850 | 1.5966 | 0.3901 | 23.1253 | 1.0622 | 0.9551 | 30.4162 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **NOT MET** (best `p2g`-only speedup: 0.625x on clustered@128 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset

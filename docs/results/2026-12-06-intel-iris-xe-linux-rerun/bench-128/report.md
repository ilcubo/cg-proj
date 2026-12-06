# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-06T14:15:48.727847+00:00
- **Commit:** `24f5203d8acd68a97c53cc396427e9febf31f5fa` (dirty)
- **Power mode:** `performance`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| uniform | 128^3 | 262144 | 48 | q | glink | 15.3662 | 0.0672 | 737.6 | 85.95 | 5 |
| uniform | 128^3 | 262144 | 48 | q | gcoop | 57.2299 | 0.1694 | 2747.0 | 111.54 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | glink | 14.5936 | 0.1612 | 700.5 | 127.89 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | gcoop | 78.7731 | 0.1434 | 3781.1 | 179.06 | 5 |
| clustered | 128^3 | 262144 | 48 | q | glink | 13.5859 | 0.3767 | 652.1 | 85.95 | 5 |
| clustered | 128^3 | 262144 | 48 | q | gcoop | 20.8909 | 0.0943 | 1002.8 | 111.54 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | glink | 12.0766 | 0.0132 | 579.7 | 127.89 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | gcoop | 30.4459 | 0.0832 | 1461.4 | 179.06 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| uniform | 128^3 | glink | 15.3662 | 14.5936 | 1.053x | +5.0% |
| uniform | 128^3 | gcoop | 57.2299 | 78.7731 | 0.727x | -37.6% |
| clustered | 128^3 | glink | 13.5859 | 12.0766 | 1.125x | +11.1% |
| clustered | 128^3 | gcoop | 20.8909 | 30.4459 | 0.686x | -45.7% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| uniform | 128^3 | glink | 15.3662 | glink | 14.5936 | 1.053x | +5.0% |
| clustered | 128^3 | glink | 13.5859 | glink | 12.0766 | 1.125x | +11.1% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | gcoop | 10.4844 | 50.8201 | 0.206x | 52.2446 | 0.201x | 0.268x |
| uniform | 128^3 | ck | gcoop | 6.3788 | 67.4371 | 0.095x | 70.6327 | 0.090x | 0.185x |
| clustered | 128^3 | q | gcoop | 10.3656 | 16.3477 | 0.634x | 17.6709 | 0.587x | 0.650x |
| clustered | 128^3 | ck | gcoop | 7.3652 | 23.0992 | 0.319x | 25.7447 | 0.286x | 0.397x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | glink | 0.6207 | 1.3010 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 10.4844 | 0.9267 | 2.2016 | 15.5344 |
| uniform | 128^3 | q | gcoop | 0.5925 | 1.2756 | 0.1850 | 0.1327 | 0.7804 | 0.3264 | 50.8201 | 0.9176 | 2.0638 | 57.0942 |
| uniform | 128^3 | ck | glink | 1.4515 | 1.5924 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 6.3788 | 1.9819 | 3.2881 | 14.6927 |
| uniform | 128^3 | ck | gcoop | 1.4426 | 1.5728 | 0.3811 | 0.4738 | 1.5387 | 0.8020 | 67.4371 | 1.9611 | 3.2725 | 78.8818 |
| clustered | 128^3 | q | glink | 0.6607 | 1.0269 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 10.3656 | 0.5609 | 0.9767 | 13.5908 |
| clustered | 128^3 | q | gcoop | 0.6734 | 1.0313 | 0.1958 | 0.1522 | 0.7726 | 0.2026 | 16.3477 | 0.5340 | 0.9531 | 20.8627 |
| clustered | 128^3 | ck | glink | 1.5220 | 1.1069 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 7.3652 | 1.1015 | 0.9685 | 12.0641 |
| clustered | 128^3 | ck | gcoop | 1.5209 | 1.0917 | 0.3920 | 0.2810 | 1.5816 | 0.3909 | 23.0992 | 1.0643 | 0.9547 | 30.3763 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **NOT MET** (best `p2g`-only speedup: 0.634x on clustered@128 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset

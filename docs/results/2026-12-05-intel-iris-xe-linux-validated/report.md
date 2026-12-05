# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-05T09:42:15.186163+00:00
- **Commit:** `33a51420570a3d9ee520224d2c7a2356b448ee36` (dirty)
- **Power mode:** `balanced`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| block | 32^3 | 6480 | 2416 | q | glink | 0.3403 | 0.0047 | 822.2 | 1.80 | 5 |
| block | 32^3 | 6480 | 2416 | q | gcoop | 0.4696 | 0.0164 | 1134.5 | 2.23 | 5 |
| block | 32^3 | 6480 | 2416 | ck | glink | 0.2512 | 0.0061 | 606.9 | 2.51 | 5 |
| block | 32^3 | 6480 | 2416 | ck | gcoop | 0.5747 | 0.0095 | 1388.4 | 3.38 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | glink | 0.7123 | 0.0191 | 968.7 | 3.50 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | gcoop | 1.1146 | 0.0181 | 1515.9 | 3.97 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | glink | 0.5020 | 0.0132 | 682.7 | 4.25 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | gcoop | 1.2342 | 0.0091 | 1678.5 | 5.19 | 5 |
| clustered | 32^3 | 16384 | 864 | q | glink | 1.2106 | 0.0645 | 1045.9 | 3.50 | 5 |
| clustered | 32^3 | 16384 | 864 | q | gcoop | 0.7590 | 0.0289 | 655.7 | 3.97 | 5 |
| clustered | 32^3 | 16384 | 864 | ck | glink | 0.7916 | 0.0389 | 683.9 | 4.25 | 5 |
| clustered | 32^3 | 16384 | 864 | ck | gcoop | 0.8325 | 0.0147 | 719.2 | 5.19 | 5 |
| jelly | 32^3 | 4096 | 1520 | q | glink | 0.2505 | 0.0105 | 380.8 | 1.39 | 5 |
| jelly | 32^3 | 4096 | 1520 | q | gcoop | 0.3896 | 0.0143 | 592.2 | 1.82 | 5 |
| jelly | 32^3 | 4096 | 1520 | ck | glink | 0.2044 | 0.0163 | 310.7 | 2.09 | 5 |
| jelly | 32^3 | 4096 | 1520 | ck | gcoop | 0.5257 | 0.0127 | 799.0 | 2.94 | 5 |
| uniform | 64^3 | 65536 | 240 | q | glink | 3.1865 | 0.0810 | 764.8 | 16.49 | 5 |
| uniform | 64^3 | 65536 | 240 | q | gcoop | 8.2476 | 0.1127 | 1979.4 | 19.89 | 5 |
| uniform | 64^3 | 65536 | 240 | ck | glink | 2.4750 | 0.0617 | 594.0 | 21.98 | 5 |
| uniform | 64^3 | 65536 | 240 | ck | gcoop | 11.3143 | 0.1499 | 2715.4 | 28.77 | 5 |
| clustered | 64^3 | 65536 | 240 | q | glink | 3.4467 | 0.0394 | 827.2 | 16.49 | 5 |
| clustered | 64^3 | 65536 | 240 | q | gcoop | 3.8881 | 0.0427 | 933.1 | 19.89 | 5 |
| clustered | 64^3 | 65536 | 240 | ck | glink | 2.6385 | 0.0428 | 633.2 | 21.98 | 5 |
| clustered | 64^3 | 65536 | 240 | ck | gcoop | 4.8999 | 0.2582 | 1176.0 | 28.77 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| block | 32^3 | glink | 0.3403 | 0.2512 | 1.355x | +26.2% |
| block | 32^3 | gcoop | 0.4696 | 0.5747 | 0.817x | -22.4% |
| uniform | 32^3 | glink | 0.7123 | 0.5020 | 1.419x | +29.5% |
| uniform | 32^3 | gcoop | 1.1146 | 1.2342 | 0.903x | -10.7% |
| clustered | 32^3 | glink | 1.2106 | 0.7916 | 1.529x | +34.6% |
| clustered | 32^3 | gcoop | 0.7590 | 0.8325 | 0.912x | -9.7% |
| jelly | 32^3 | glink | 0.2505 | 0.2044 | 1.226x | +18.4% |
| jelly | 32^3 | gcoop | 0.3896 | 0.5257 | 0.741x | -34.9% |
| uniform | 64^3 | glink | 3.1865 | 2.4750 | 1.287x | +22.3% |
| uniform | 64^3 | gcoop | 8.2476 | 11.3143 | 0.729x | -37.2% |
| clustered | 64^3 | glink | 3.4467 | 2.6385 | 1.306x | +23.4% |
| clustered | 64^3 | gcoop | 3.8881 | 4.8999 | 0.793x | -26.0% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| block | 32^3 | glink | 0.3403 | glink | 0.2512 | 1.355x | +26.2% |
| uniform | 32^3 | glink | 0.7123 | glink | 0.5020 | 1.419x | +29.5% |
| clustered | 32^3 | gcoop | 0.7590 | glink | 0.7916 | 0.959x | -4.3% |
| jelly | 32^3 | glink | 0.2505 | glink | 0.2044 | 1.226x | +18.4% |
| uniform | 64^3 | glink | 3.1865 | glink | 2.4750 | 1.287x | +22.3% |
| clustered | 64^3 | glink | 3.4467 | glink | 2.6385 | 1.306x | +23.4% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | gcoop | 0.2795 | 0.3717 | 0.752x | 0.4083 | 0.684x | 0.725x |
| block | 32^3 | ck | gcoop | 0.1878 | 0.4446 | 0.422x | 0.5108 | 0.368x | 0.437x |
| uniform | 32^3 | q | gcoop | 0.5407 | 0.9028 | 0.599x | 0.9505 | 0.569x | 0.639x |
| uniform | 32^3 | ck | gcoop | 0.3278 | 0.9969 | 0.329x | 1.0815 | 0.303x | 0.407x |
| clustered | 32^3 | q | gcoop | 1.0907 | 0.5405 | 2.018x | 0.6186 | 1.763x | 1.595x |
| clustered | 32^3 | ck | gcoop | 0.6513 | 0.5382 | 1.210x | 0.6643 | 0.980x | 0.951x |
| jelly | 32^3 | q | gcoop | 0.2046 | 0.3114 | 0.657x | 0.3452 | 0.593x | 0.643x |
| jelly | 32^3 | ck | gcoop | 0.1463 | 0.4015 | 0.364x | 0.4610 | 0.317x | 0.389x |
| uniform | 64^3 | q | gcoop | 2.2884 | 7.2925 | 0.314x | 7.4971 | 0.305x | 0.386x |
| uniform | 64^3 | ck | gcoop | 1.4165 | 9.8966 | 0.143x | 10.2966 | 0.138x | 0.219x |
| clustered | 64^3 | q | gcoop | 2.7825 | 2.9964 | 0.929x | 3.2553 | 0.855x | 0.886x |
| clustered | 64^3 | ck | gcoop | 1.7733 | 3.5546 | 0.499x | 4.0315 | 0.440x | 0.538x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | glink | 0.0065 | 0.0157 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2795 | 0.0070 | 0.0292 | 0.3378 |
| block | 32^3 | q | gcoop | 0.0068 | 0.0163 | 0.0045 | 0.0052 | 0.0204 | 0.0065 | 0.3717 | 0.0076 | 0.0304 | 0.4694 |
| block | 32^3 | ck | glink | 0.0125 | 0.0196 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1878 | 0.0143 | 0.0197 | 0.2539 |
| block | 32^3 | ck | gcoop | 0.0134 | 0.0201 | 0.0077 | 0.0071 | 0.0409 | 0.0105 | 0.4446 | 0.0155 | 0.0220 | 0.5817 |
| uniform | 32^3 | q | glink | 0.0076 | 0.0393 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.5407 | 0.0092 | 0.1125 | 0.7092 |
| uniform | 32^3 | q | gcoop | 0.0076 | 0.0390 | 0.0051 | 0.0080 | 0.0220 | 0.0127 | 0.9028 | 0.0097 | 0.1109 | 1.1177 |
| uniform | 32^3 | ck | glink | 0.0167 | 0.0506 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.3278 | 0.0187 | 0.0855 | 0.4993 |
| uniform | 32^3 | ck | gcoop | 0.0152 | 0.0481 | 0.0084 | 0.0127 | 0.0422 | 0.0214 | 0.9969 | 0.0192 | 0.0811 | 1.2451 |
| clustered | 32^3 | q | glink | 0.0062 | 0.0418 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.0907 | 0.0067 | 0.0576 | 1.2030 |
| clustered | 32^3 | q | gcoop | 0.0069 | 0.0471 | 0.0046 | 0.0254 | 0.0201 | 0.0280 | 0.5405 | 0.0092 | 0.0637 | 0.7456 |
| clustered | 32^3 | ck | glink | 0.0151 | 0.0625 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.6513 | 0.0141 | 0.0479 | 0.7908 |
| clustered | 32^3 | ck | gcoop | 0.0146 | 0.0682 | 0.0079 | 0.0354 | 0.0403 | 0.0425 | 0.5382 | 0.0197 | 0.0519 | 0.8186 |
| jelly | 32^3 | q | glink | 0.0061 | 0.0105 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2046 | 0.0067 | 0.0194 | 0.2473 |
| jelly | 32^3 | q | gcoop | 0.0066 | 0.0114 | 0.0045 | 0.0038 | 0.0201 | 0.0053 | 0.3114 | 0.0073 | 0.0211 | 0.3915 |
| jelly | 32^3 | ck | glink | 0.0120 | 0.0136 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1463 | 0.0136 | 0.0130 | 0.1984 |
| jelly | 32^3 | ck | gcoop | 0.0129 | 0.0140 | 0.0074 | 0.0054 | 0.0386 | 0.0081 | 0.4015 | 0.0148 | 0.0142 | 0.5170 |
| uniform | 64^3 | q | glink | 0.0642 | 0.2408 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.2884 | 0.0763 | 0.5129 | 3.1826 |
| uniform | 64^3 | q | gcoop | 0.0601 | 0.2336 | 0.0270 | 0.0253 | 0.1027 | 0.0497 | 7.2925 | 0.0683 | 0.4728 | 8.3320 |
| uniform | 64^3 | ck | glink | 0.1440 | 0.3158 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.4165 | 0.1698 | 0.4155 | 2.4617 |
| uniform | 64^3 | ck | gcoop | 0.1360 | 0.3177 | 0.0514 | 0.0458 | 0.2147 | 0.0881 | 9.8966 | 0.1530 | 0.3921 | 11.2955 |
| clustered | 64^3 | q | glink | 0.0708 | 0.2631 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.7825 | 0.0644 | 0.2659 | 3.4467 |
| clustered | 64^3 | q | gcoop | 0.0683 | 0.2520 | 0.0264 | 0.0600 | 0.1006 | 0.0720 | 2.9964 | 0.0772 | 0.2514 | 3.9042 |
| clustered | 64^3 | ck | glink | 0.1950 | 0.3371 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.7733 | 0.1370 | 0.2448 | 2.6871 |
| clustered | 64^3 | ck | gcoop | 0.1886 | 0.3221 | 0.0498 | 0.0958 | 0.2132 | 0.1182 | 3.5546 | 0.1589 | 0.2252 | 4.9264 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 2.018x on clustered@32 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3 (headline best):** **MET** (uniform: +22.3%, clustered: +23.4%)

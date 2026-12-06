# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-06T14:12:08.750715+00:00
- **Commit:** `24f5203d8acd68a97c53cc396427e9febf31f5fa` (dirty)
- **Power mode:** `performance`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| block | 32^3 | 6480 | 2240 | q | glink | 0.2955 | 0.0044 | 661.9 | 1.80 | 5 |
| block | 32^3 | 6480 | 2240 | q | gcoop | 0.3931 | 0.0094 | 880.6 | 2.23 | 5 |
| block | 32^3 | 6480 | 2240 | ck | glink | 0.2194 | 0.0152 | 491.5 | 2.51 | 5 |
| block | 32^3 | 6480 | 2240 | ck | gcoop | 0.5063 | 0.0320 | 1134.0 | 3.38 | 5 |
| uniform | 32^3 | 16384 | 1376 | q | glink | 0.5465 | 0.0265 | 752.0 | 3.50 | 5 |
| uniform | 32^3 | 16384 | 1376 | q | gcoop | 0.9372 | 0.0084 | 1289.6 | 3.97 | 5 |
| uniform | 32^3 | 16384 | 1376 | ck | glink | 0.4032 | 0.0240 | 554.8 | 4.25 | 5 |
| uniform | 32^3 | 16384 | 1376 | ck | gcoop | 1.0182 | 0.1055 | 1401.0 | 5.19 | 5 |
| clustered | 32^3 | 16384 | 880 | q | glink | 1.0533 | 0.0255 | 926.9 | 3.50 | 5 |
| clustered | 32^3 | 16384 | 880 | q | gcoop | 0.6243 | 0.0471 | 549.4 | 3.97 | 5 |
| clustered | 32^3 | 16384 | 880 | ck | glink | 0.7194 | 0.0243 | 633.1 | 4.25 | 5 |
| clustered | 32^3 | 16384 | 880 | ck | gcoop | 0.7210 | 0.0490 | 634.5 | 5.19 | 5 |
| jelly | 32^3 | 4096 | 2160 | q | glink | 0.2151 | 0.0009 | 464.7 | 1.39 | 5 |
| jelly | 32^3 | 4096 | 2160 | q | gcoop | 0.3330 | 0.0028 | 719.2 | 1.82 | 5 |
| jelly | 32^3 | 4096 | 2160 | ck | glink | 0.1789 | 0.0037 | 386.3 | 2.09 | 5 |
| jelly | 32^3 | 4096 | 2160 | ck | gcoop | 0.4610 | 0.0125 | 995.9 | 2.94 | 5 |
| uniform | 64^3 | 65536 | 272 | q | glink | 2.5490 | 0.2919 | 693.3 | 16.49 | 5 |
| uniform | 64^3 | 65536 | 272 | q | gcoop | 7.0152 | 0.3809 | 1908.1 | 19.89 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | glink | 2.0035 | 0.0758 | 545.0 | 21.98 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | gcoop | 9.4280 | 0.0836 | 2564.4 | 28.77 | 5 |
| clustered | 64^3 | 65536 | 256 | q | glink | 2.8436 | 0.0822 | 728.0 | 16.49 | 5 |
| clustered | 64^3 | 65536 | 256 | q | gcoop | 3.2453 | 0.3155 | 830.8 | 19.89 | 5 |
| clustered | 64^3 | 65536 | 256 | ck | glink | 2.2278 | 0.0780 | 570.3 | 21.98 | 5 |
| clustered | 64^3 | 65536 | 256 | ck | gcoop | 4.3743 | 0.3946 | 1119.8 | 28.77 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| block | 32^3 | glink | 0.2955 | 0.2194 | 1.347x | +25.7% |
| block | 32^3 | gcoop | 0.3931 | 0.5063 | 0.777x | -28.8% |
| uniform | 32^3 | glink | 0.5465 | 0.4032 | 1.355x | +26.2% |
| uniform | 32^3 | gcoop | 0.9372 | 1.0182 | 0.920x | -8.6% |
| clustered | 32^3 | glink | 1.0533 | 0.7194 | 1.464x | +31.7% |
| clustered | 32^3 | gcoop | 0.6243 | 0.7210 | 0.866x | -15.5% |
| jelly | 32^3 | glink | 0.2151 | 0.1789 | 1.203x | +16.9% |
| jelly | 32^3 | gcoop | 0.3330 | 0.4610 | 0.722x | -38.5% |
| uniform | 64^3 | glink | 2.5490 | 2.0035 | 1.272x | +21.4% |
| uniform | 64^3 | gcoop | 7.0152 | 9.4280 | 0.744x | -34.4% |
| clustered | 64^3 | glink | 2.8436 | 2.2278 | 1.276x | +21.7% |
| clustered | 64^3 | gcoop | 3.2453 | 4.3743 | 0.742x | -34.8% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| block | 32^3 | glink | 0.2955 | glink | 0.2194 | 1.347x | +25.7% |
| uniform | 32^3 | glink | 0.5465 | glink | 0.4032 | 1.355x | +26.2% |
| clustered | 32^3 | gcoop | 0.6243 | glink | 0.7194 | 0.868x | -15.2% |
| jelly | 32^3 | glink | 0.2151 | glink | 0.1789 | 1.203x | +16.9% |
| uniform | 64^3 | glink | 2.5490 | glink | 2.0035 | 1.272x | +21.4% |
| clustered | 64^3 | glink | 2.8436 | glink | 2.2278 | 1.276x | +21.7% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | gcoop | 0.2381 | 0.3247 | 0.733x | 0.3564 | 0.668x | 0.752x |
| block | 32^3 | ck | gcoop | 0.1599 | 0.3963 | 0.403x | 0.4542 | 0.352x | 0.433x |
| uniform | 32^3 | q | gcoop | 0.4413 | 0.7674 | 0.575x | 0.8082 | 0.546x | 0.583x |
| uniform | 32^3 | ck | gcoop | 0.2678 | 0.8470 | 0.316x | 0.9214 | 0.291x | 0.396x |
| clustered | 32^3 | q | gcoop | 0.9517 | 0.4536 | 2.098x | 0.5220 | 1.823x | 1.687x |
| clustered | 32^3 | ck | gcoop | 0.5707 | 0.4733 | 1.206x | 0.5832 | 0.979x | 0.998x |
| jelly | 32^3 | q | gcoop | 0.1800 | 0.2740 | 0.657x | 0.3034 | 0.593x | 0.646x |
| jelly | 32^3 | ck | gcoop | 0.1280 | 0.3652 | 0.351x | 0.4191 | 0.305x | 0.388x |
| uniform | 64^3 | q | gcoop | 1.8560 | 6.1234 | 0.303x | 6.3015 | 0.295x | 0.363x |
| uniform | 64^3 | ck | gcoop | 1.1641 | 8.1711 | 0.142x | 8.5266 | 0.137x | 0.213x |
| clustered | 64^3 | q | gcoop | 2.3145 | 2.6078 | 0.888x | 2.8350 | 0.816x | 0.876x |
| clustered | 64^3 | ck | gcoop | 1.4627 | 3.1687 | 0.462x | 3.5930 | 0.407x | 0.509x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | glink | 0.0056 | 0.0134 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2381 | 0.0062 | 0.0248 | 0.2881 |
| block | 32^3 | q | gcoop | 0.0059 | 0.0141 | 0.0040 | 0.0043 | 0.0176 | 0.0058 | 0.3247 | 0.0065 | 0.0264 | 0.4093 |
| block | 32^3 | ck | glink | 0.0108 | 0.0162 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1599 | 0.0123 | 0.0170 | 0.2162 |
| block | 32^3 | ck | gcoop | 0.0117 | 0.0174 | 0.0068 | 0.0062 | 0.0355 | 0.0093 | 0.3963 | 0.0137 | 0.0194 | 0.5163 |
| uniform | 32^3 | q | glink | 0.0063 | 0.0321 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.4413 | 0.0075 | 0.0920 | 0.5791 |
| uniform | 32^3 | q | gcoop | 0.0064 | 0.0331 | 0.0043 | 0.0069 | 0.0185 | 0.0110 | 0.7674 | 0.0081 | 0.0941 | 0.9498 |
| uniform | 32^3 | ck | glink | 0.0133 | 0.0413 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2678 | 0.0151 | 0.0698 | 0.4073 |
| uniform | 32^3 | ck | gcoop | 0.0132 | 0.0413 | 0.0073 | 0.0114 | 0.0368 | 0.0189 | 0.8470 | 0.0167 | 0.0693 | 1.0619 |
| clustered | 32^3 | q | glink | 0.0056 | 0.0372 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.9517 | 0.0059 | 0.0509 | 1.0512 |
| clustered | 32^3 | q | gcoop | 0.0060 | 0.0397 | 0.0040 | 0.0223 | 0.0175 | 0.0246 | 0.4536 | 0.0080 | 0.0554 | 0.6310 |
| clustered | 32^3 | ck | glink | 0.0132 | 0.0557 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.5707 | 0.0125 | 0.0417 | 0.6939 |
| clustered | 32^3 | ck | gcoop | 0.0130 | 0.0601 | 0.0071 | 0.0304 | 0.0350 | 0.0375 | 0.4733 | 0.0170 | 0.0444 | 0.7176 |
| jelly | 32^3 | q | glink | 0.0054 | 0.0093 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1800 | 0.0059 | 0.0170 | 0.2176 |
| jelly | 32^3 | q | gcoop | 0.0057 | 0.0099 | 0.0040 | 0.0034 | 0.0175 | 0.0046 | 0.2740 | 0.0063 | 0.0183 | 0.3438 |
| jelly | 32^3 | ck | glink | 0.0109 | 0.0121 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1280 | 0.0123 | 0.0120 | 0.1754 |
| jelly | 32^3 | ck | gcoop | 0.0116 | 0.0128 | 0.0066 | 0.0051 | 0.0347 | 0.0076 | 0.3652 | 0.0133 | 0.0132 | 0.4700 |
| uniform | 64^3 | q | glink | 0.0560 | 0.2291 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.8560 | 0.0613 | 0.4318 | 2.6342 |
| uniform | 64^3 | q | gcoop | 0.0532 | 0.2242 | 0.0234 | 0.0217 | 0.0894 | 0.0436 | 6.1234 | 0.0612 | 0.4108 | 7.0508 |
| uniform | 64^3 | ck | glink | 0.1255 | 0.3084 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.1641 | 0.1609 | 0.3651 | 2.1239 |
| uniform | 64^3 | ck | gcoop | 0.1293 | 0.3086 | 0.0452 | 0.0422 | 0.1884 | 0.0797 | 8.1711 | 0.1377 | 0.3402 | 9.4424 |
| clustered | 64^3 | q | glink | 0.0589 | 0.2382 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.3145 | 0.0534 | 0.2303 | 2.8952 |
| clustered | 64^3 | q | gcoop | 0.0627 | 0.2285 | 0.0232 | 0.0525 | 0.0883 | 0.0632 | 2.6078 | 0.0771 | 0.2143 | 3.4176 |
| clustered | 64^3 | ck | glink | 0.1784 | 0.3111 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.4627 | 0.1195 | 0.2096 | 2.2813 |
| clustered | 64^3 | ck | gcoop | 0.1705 | 0.3021 | 0.0448 | 0.0854 | 0.1875 | 0.1067 | 3.1687 | 0.1661 | 0.2025 | 4.4341 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 2.098x on clustered@32 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3 (headline best):** **MET** (uniform: +21.4%, clustered: +21.7%)

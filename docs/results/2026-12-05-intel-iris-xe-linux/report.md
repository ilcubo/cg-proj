# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** preliminary (pre-validation)
- **Date (UTC):** 2026-12-05T08:34:50.258941+00:00
- **Commit:** `3934fd2c0b9d5a9d81c76b3a9b8ac8c3e0120d42` (dirty)
- **Power mode:** `balanced`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| block | 32^3 | 6480 | 1808 | q | glink | 0.3497 | 0.1010 | 632.2 | 1.80 | 5 |
| block | 32^3 | 6480 | 1808 | q | gcoop | 0.4423 | 0.0771 | 799.6 | 2.23 | 5 |
| block | 32^3 | 6480 | 1808 | ck | glink | 0.2450 | 0.0787 | 442.9 | 2.51 | 5 |
| block | 32^3 | 6480 | 1808 | ck | gcoop | 0.7361 | 0.3010 | 1330.9 | 3.38 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | glink | 0.7051 | 0.0714 | 958.9 | 3.50 | 5 |
| uniform | 32^3 | 16384 | 1360 | q | gcoop | 1.2383 | 0.3218 | 1684.1 | 3.97 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | glink | 0.4797 | 0.1278 | 652.4 | 4.25 | 5 |
| uniform | 32^3 | 16384 | 1360 | ck | gcoop | 1.3520 | 0.3189 | 1838.8 | 5.19 | 5 |
| clustered | 32^3 | 16384 | 864 | q | glink | 1.3604 | 0.3986 | 1175.4 | 3.50 | 5 |
| clustered | 32^3 | 16384 | 864 | q | gcoop | 0.7441 | 0.0191 | 642.9 | 3.97 | 5 |
| clustered | 32^3 | 16384 | 864 | ck | glink | 0.7788 | 0.2617 | 672.9 | 4.25 | 5 |
| clustered | 32^3 | 16384 | 864 | ck | gcoop | 0.7784 | 0.0332 | 672.6 | 5.19 | 5 |
| jelly | 32^3 | 4096 | 2032 | q | glink | 0.2506 | 0.0091 | 509.2 | 1.39 | 5 |
| jelly | 32^3 | 4096 | 2032 | q | gcoop | 0.3736 | 0.1439 | 759.2 | 1.82 | 5 |
| jelly | 32^3 | 4096 | 2032 | ck | glink | 0.2142 | 0.0776 | 435.2 | 2.09 | 5 |
| jelly | 32^3 | 4096 | 2032 | ck | gcoop | 0.5956 | 0.1766 | 1210.3 | 2.94 | 5 |
| uniform | 64^3 | 65536 | 272 | q | glink | 3.6196 | 0.9050 | 984.5 | 16.49 | 5 |
| uniform | 64^3 | 65536 | 272 | q | gcoop | 7.9833 | 2.8543 | 2171.5 | 19.89 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | glink | 2.6521 | 0.2041 | 721.4 | 21.98 | 5 |
| uniform | 64^3 | 65536 | 272 | ck | gcoop | 10.6309 | 0.5124 | 2891.6 | 28.77 | 5 |
| clustered | 64^3 | 65536 | 240 | q | glink | 4.0402 | 0.5228 | 969.7 | 16.49 | 5 |
| clustered | 64^3 | 65536 | 240 | q | gcoop | 4.5992 | 0.8642 | 1103.8 | 19.89 | 5 |
| clustered | 64^3 | 65536 | 240 | ck | glink | 2.6317 | 1.0457 | 631.6 | 21.98 | 5 |
| clustered | 64^3 | 65536 | 240 | ck | gcoop | 5.4254 | 0.9178 | 1302.1 | 28.77 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| block | 32^3 | glink | 0.3497 | 0.2450 | 1.427x | +29.9% |
| block | 32^3 | gcoop | 0.4423 | 0.7361 | 0.601x | -66.4% |
| uniform | 32^3 | glink | 0.7051 | 0.4797 | 1.470x | +32.0% |
| uniform | 32^3 | gcoop | 1.2383 | 1.3520 | 0.916x | -9.2% |
| clustered | 32^3 | glink | 1.3604 | 0.7788 | 1.747x | +42.8% |
| clustered | 32^3 | gcoop | 0.7441 | 0.7784 | 0.956x | -4.6% |
| jelly | 32^3 | glink | 0.2506 | 0.2142 | 1.170x | +14.5% |
| jelly | 32^3 | gcoop | 0.3736 | 0.5956 | 0.627x | -59.4% |
| uniform | 64^3 | glink | 3.6196 | 2.6521 | 1.365x | +26.7% |
| uniform | 64^3 | gcoop | 7.9833 | 10.6309 | 0.751x | -33.2% |
| clustered | 64^3 | glink | 4.0402 | 2.6317 | 1.535x | +34.9% |
| clustered | 64^3 | gcoop | 4.5992 | 5.4254 | 0.848x | -18.0% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| block | 32^3 | glink | 0.3497 | glink | 0.2450 | 1.427x | +29.9% |
| uniform | 32^3 | glink | 0.7051 | glink | 0.4797 | 1.470x | +32.0% |
| clustered | 32^3 | gcoop | 0.7441 | gcoop | 0.7784 | 0.956x | -4.6% |
| jelly | 32^3 | glink | 0.2506 | glink | 0.2142 | 1.170x | +14.5% |
| uniform | 64^3 | glink | 3.6196 | glink | 2.6521 | 1.365x | +26.7% |
| clustered | 64^3 | glink | 4.0402 | glink | 2.6317 | 1.535x | +34.9% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | gcoop | 0.3009 | 0.3460 | 0.869x | 0.3826 | 0.786x | 0.791x |
| block | 32^3 | ck | gcoop | 0.1848 | 0.4555 | 0.406x | 0.5298 | 0.349x | 0.333x |
| uniform | 32^3 | q | gcoop | 0.5462 | 0.9855 | 0.554x | 1.0403 | 0.525x | 0.569x |
| uniform | 32^3 | ck | gcoop | 0.3127 | 1.2367 | 0.253x | 1.3466 | 0.232x | 0.355x |
| clustered | 32^3 | q | gcoop | 1.2346 | 0.5357 | 2.305x | 0.6125 | 2.016x | 1.828x |
| clustered | 32^3 | ck | gcoop | 0.6359 | 0.5254 | 1.210x | 0.6459 | 0.984x | 1.000x |
| jelly | 32^3 | q | gcoop | 0.2131 | 0.2953 | 0.722x | 0.3308 | 0.644x | 0.671x |
| jelly | 32^3 | ck | gcoop | 0.1598 | 0.4507 | 0.355x | 0.5167 | 0.309x | 0.360x |
| uniform | 64^3 | q | gcoop | 2.6400 | 6.9725 | 0.379x | 7.1687 | 0.368x | 0.453x |
| uniform | 64^3 | ck | gcoop | 1.4953 | 9.2217 | 0.162x | 9.6065 | 0.156x | 0.249x |
| clustered | 64^3 | q | gcoop | 3.3439 | 3.4118 | 0.980x | 3.7176 | 0.899x | 0.878x |
| clustered | 64^3 | ck | gcoop | 1.6773 | 3.9306 | 0.427x | 4.4318 | 0.378x | 0.485x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| block | 32^3 | q | glink | 0.0072 | 0.0160 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.3009 | 0.0072 | 0.0298 | 0.3611 |
| block | 32^3 | q | gcoop | 0.0069 | 0.0165 | 0.0042 | 0.0052 | 0.0200 | 0.0072 | 0.3460 | 0.0074 | 0.0299 | 0.4433 |
| block | 32^3 | ck | glink | 0.0136 | 0.0180 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1848 | 0.0152 | 0.0202 | 0.2517 |
| block | 32^3 | ck | gcoop | 0.0161 | 0.0207 | 0.0082 | 0.0095 | 0.0452 | 0.0114 | 0.4555 | 0.0179 | 0.0258 | 0.6102 |
| uniform | 32^3 | q | glink | 0.0074 | 0.0377 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.5462 | 0.0101 | 0.1136 | 0.7151 |
| uniform | 32^3 | q | gcoop | 0.0076 | 0.0417 | 0.0052 | 0.0083 | 0.0254 | 0.0159 | 0.9855 | 0.0096 | 0.1212 | 1.2204 |
| uniform | 32^3 | ck | glink | 0.0168 | 0.0479 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.3127 | 0.0176 | 0.0867 | 0.4818 |
| uniform | 32^3 | ck | gcoop | 0.0174 | 0.0569 | 0.0099 | 0.0177 | 0.0565 | 0.0259 | 1.2367 | 0.0274 | 0.0921 | 1.5405 |
| clustered | 32^3 | q | glink | 0.0075 | 0.0487 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.2346 | 0.0069 | 0.0676 | 1.3652 |
| clustered | 32^3 | q | gcoop | 0.0065 | 0.0461 | 0.0044 | 0.0257 | 0.0200 | 0.0267 | 0.5357 | 0.0086 | 0.0645 | 0.7381 |
| clustered | 32^3 | ck | glink | 0.0181 | 0.0612 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.6359 | 0.0168 | 0.0489 | 0.7808 |
| clustered | 32^3 | ck | gcoop | 0.0137 | 0.0688 | 0.0074 | 0.0322 | 0.0377 | 0.0432 | 0.5254 | 0.0192 | 0.0479 | 0.7955 |
| jelly | 32^3 | q | glink | 0.0058 | 0.0098 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.2131 | 0.0064 | 0.0199 | 0.2551 |
| jelly | 32^3 | q | gcoop | 0.0064 | 0.0106 | 0.0041 | 0.0041 | 0.0224 | 0.0050 | 0.2953 | 0.0081 | 0.0189 | 0.3748 |
| jelly | 32^3 | ck | glink | 0.0123 | 0.0137 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 0.1598 | 0.0161 | 0.0158 | 0.2177 |
| jelly | 32^3 | ck | gcoop | 0.0136 | 0.0149 | 0.0082 | 0.0065 | 0.0424 | 0.0090 | 0.4507 | 0.0163 | 0.0186 | 0.5802 |
| uniform | 64^3 | q | glink | 0.0713 | 0.2564 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 2.6400 | 0.0844 | 0.5802 | 3.6323 |
| uniform | 64^3 | q | gcoop | 0.0679 | 0.2495 | 0.0246 | 0.0281 | 0.0974 | 0.0461 | 6.9725 | 0.0628 | 0.4451 | 7.9939 |
| uniform | 64^3 | ck | glink | 0.1650 | 0.3367 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.4953 | 0.2051 | 0.4531 | 2.6552 |
| uniform | 64^3 | ck | gcoop | 0.1307 | 0.3385 | 0.0460 | 0.0459 | 0.2120 | 0.0809 | 9.2217 | 0.1598 | 0.3712 | 10.6067 |
| clustered | 64^3 | q | glink | 0.0839 | 0.2609 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 3.3439 | 0.0890 | 0.3034 | 4.0810 |
| clustered | 64^3 | q | gcoop | 0.0752 | 0.2699 | 0.0296 | 0.0647 | 0.1341 | 0.0774 | 3.4118 | 0.0772 | 0.2967 | 4.4368 |
| clustered | 64^3 | ck | glink | 0.2104 | 0.3515 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 1.6773 | 0.1407 | 0.2282 | 2.6082 |
| clustered | 64^3 | ck | gcoop | 0.1891 | 0.3610 | 0.0523 | 0.1017 | 0.2189 | 0.1283 | 3.9306 | 0.1612 | 0.2576 | 5.4007 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **MET** (best `p2g`-only speedup: 2.305x on clustered@32 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3 (headline best):** **MET** (uniform: +26.7%, clustered: +34.9%)

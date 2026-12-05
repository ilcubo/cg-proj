# Benchmark Report (Per Device — Never Pooled)

## Device: Intel(R) Iris(R) Xe Graphics (TGL GT2) (linux)

- **Driver:** `Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)`
- **Status:** validated
- **Date (UTC):** 2026-12-05T10:30:31.877153+00:00
- **Commit:** `6ec13ca70b6a888911ef5b2057c4bd53ee084889` (dirty)
- **Power mode:** `balanced`
- **Host hash:** `f74e1459a728`
- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** `False`
- **Skipped strategy `satom`:** ckmpm: GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float (shaderBufferFloat32AtomicAdd), which is not supported on 'Intel(R) Iris(R) Xe Graphics (TGL GT2)'

### 1. Completed simulation time (`--no-pass-timers`)

| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |
|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|
| uniform | 128^3 | 262144 | 48 | q | glink | 16.0097 | 0.8533 | 768.5 | 85.95 | 5 |
| uniform | 128^3 | 262144 | 48 | q | gcoop | 61.4724 | 4.1149 | 2950.7 | 111.54 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | glink | 15.1265 | 1.0933 | 726.1 | 127.89 | 5 |
| uniform | 128^3 | 262144 | 48 | ck | gcoop | 82.4376 | 8.6916 | 3957.0 | 179.06 | 5 |
| clustered | 128^3 | 262144 | 48 | q | glink | 14.3281 | 1.0007 | 687.8 | 85.95 | 5 |
| clustered | 128^3 | 262144 | 48 | q | gcoop | 21.4018 | 1.8545 | 1027.3 | 111.54 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | glink | 12.3861 | 0.5911 | 594.5 | 127.89 | 5 |
| clustered | 128^3 | 262144 | 48 | ck | gcoop | 31.1423 | 2.5405 | 1494.8 | 179.06 | 5 |

### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)

| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |
|---|---|---|---:|---:|---:|---:|
| uniform | 128^3 | glink | 16.0097 | 15.1265 | 1.058x | +5.5% |
| uniform | 128^3 | gcoop | 61.4724 | 82.4376 | 0.746x | -34.1% |
| clustered | 128^3 | glink | 14.3281 | 12.3861 | 1.157x | +13.6% |
| clustered | 128^3 | gcoop | 21.4018 | 31.1423 | 0.687x | -45.5% |

### 3. Headline Q vs CK (each kernel at its best strategy)

| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |
|---|---|---|---:|---|---:|---:|---:|
| uniform | 128^3 | glink | 16.0097 | glink | 15.1265 | 1.058x | +5.5% |
| clustered | 128^3 | glink | 14.3281 | glink | 12.3861 | 1.157x | +13.6% |

### 4. P2G strategy speedup vs G-link

| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | gcoop | 11.2554 | 55.0971 | 0.204x | 56.5567 | 0.199x | 0.260x |
| uniform | 128^3 | ck | gcoop | 6.8513 | 74.2136 | 0.092x | 77.4959 | 0.088x | 0.183x |
| clustered | 128^3 | q | gcoop | 11.1555 | 16.8063 | 0.664x | 18.1837 | 0.613x | 0.669x |
| clustered | 128^3 | ck | gcoop | 7.8178 | 23.7121 | 0.330x | 26.4270 | 0.296x | 0.398x |

### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)

| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform | 128^3 | q | glink | 0.6189 | 1.3039 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 11.2554 | 0.9314 | 2.3188 | 16.4284 |
| uniform | 128^3 | q | gcoop | 0.6151 | 1.2894 | 0.1996 | 0.1377 | 0.8078 | 0.3144 | 55.0971 | 0.9177 | 2.1294 | 61.5083 |
| uniform | 128^3 | ck | glink | 1.5292 | 1.6193 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 6.8513 | 1.9864 | 3.3220 | 15.3082 |
| uniform | 128^3 | ck | gcoop | 1.4480 | 1.6093 | 0.4052 | 0.4670 | 1.6008 | 0.8093 | 74.2136 | 1.9660 | 3.2978 | 85.8170 |
| clustered | 128^3 | q | glink | 0.7036 | 1.0750 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 11.1555 | 0.5565 | 1.0260 | 14.5165 |
| clustered | 128^3 | q | gcoop | 0.6677 | 1.0332 | 0.2036 | 0.1569 | 0.8089 | 0.2080 | 16.8063 | 0.5338 | 0.9660 | 21.3844 |
| clustered | 128^3 | ck | glink | 1.5619 | 1.1567 | 0.0000 | 0.0000 | 0.0000 | 0.0000 | 7.8178 | 1.1134 | 1.0176 | 12.6674 |
| clustered | 128^3 | ck | gcoop | 1.5266 | 1.1298 | 0.3979 | 0.2893 | 1.6261 | 0.4016 | 23.7121 | 1.0736 | 0.9718 | 31.1288 |

### 6. Spec §9 performance criteria check (this device only)

- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** **NOT MET** (best `p2g`-only speedup: 0.664x on clustered@128 q/gcoop)
- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset

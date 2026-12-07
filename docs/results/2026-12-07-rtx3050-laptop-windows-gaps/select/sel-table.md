| Case | Kernel | Best fixed | Best ms | Picked (5 runs) | Selector ms | Selector / best | Overhead GPU / wall (ms) | Break-even, GPU | Break-even, wall |
|---|---|---|---:|---|---:|---:|---:|---:|---:|
| `block@32` | Q | S-atom | 0.0864 | S-atom x5 | 0.0866 | 1.002 | 36 / 54 | 8,340 | 12,433 |
| `block@32` | CK | S-atom | 0.0726 | G-link x5 | 0.0823 | 1.133 | 29 / 47 | 7,998 | 12,967 |
| `uniform@32` | Q | S-atom | 0.1875 | S-atom x5 | 0.1880 | 1.002 | 64 / 86 | 6,856 | 9,118 |
| `uniform@32` | CK | S-atom | 0.1405 | S-atom x5 | 0.1457 | 1.037 | 54 / 75 | 7,705 | 10,709 |
| `clustered@32` | Q | G-coop 32 | 0.2324 | G-coop 32 x5 | 0.2287 | 0.984 | 124 / 147 | 10,655 | 12,613 |
| `clustered@32` | CK | S-atom | 0.2052 | S-atom x5 | 0.2013 | 0.981 | 88 / 110 | 8,576 | 10,728 |
| `jelly@32` | Q | S-atom | 0.0579 | S-atom x5 | 0.0605 | 1.045 | 31 / 48 | 10,770 | 16,520 |
| `jelly@32` | CK | S-atom | 0.0544 | S-atom x5 | 0.0532 | 0.977 | 25 / 41 | 9,093 | 15,179 |
| `uniform@64` | Q | G-link | 1.1828 | G-link x5 | 1.1846 | 1.002 | 216 / 256 | 3,660 | 4,333 |
| `uniform@64` | CK | G-link | 1.0032 | G-link x5 | 1.0042 | 1.001 | 225 / 269 | 4,484 | 5,366 |
| `clustered@64` | Q | S-atom | 0.7942 | S-atom x5 | 0.7960 | 1.002 | 162 / 201 | 4,084 | 5,051 |
| `clustered@64` | CK | S-atom | 0.6106 | S-atom x5 | 0.6098 | 0.999 | 168 / 211 | 5,519 | 6,909 |

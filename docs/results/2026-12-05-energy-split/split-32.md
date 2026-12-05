dx = 0.03125 m; flight = every particle farther than reach + 0.5 dx from every wall at both ends of the interval (reach: Q 1.5 dx, CK 0.75 dx)

| run | E0 (J) | lost | in contact | in flight | flight time (s) | mean loss rate in flight (W) | largest 1-interval gain (J) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `block-q` | 159.14 | 83.64 J (52.6%) | 56.76 J (35.7%) | 26.88 J (16.9%) | 2.052 of 4.040 | 13.099 | 2.14e-01 |
| `block-ck` | 159.14 | 93.87 J (59.0%) | 75.54 J (47.5%) | 18.33 J (11.5%) | 1.301 of 4.040 | 14.093 | 5.16e-01 |
| `jelly-q` | 84.45 | 42.37 J (50.2%) | 28.79 J (34.1%) | 13.58 J (16.1%) | 1.737 of 4.040 | 7.819 | 1.29e-01 |
| `jelly-ck` | 84.45 | 48.40 J (57.3%) | 39.35 J (46.6%) | 9.05 J (10.7%) | 0.816 of 4.040 | 11.086 | 3.35e-01 |

First contact episode (from the first interval that is not flight to the next flight):

| run | contact (s) | kinetic energy in (J) | lost (J) | lost / kinetic in |
|---|---|---:|---:|---:|
| `block-q` | 0.267-0.372 | 84.57 | 11.35 | 13.4% |
| `block-ck` | 0.275-0.376 | 89.77 | 15.38 | 17.1% |
| `jelly-q` | 0.133-0.230 | 41.61 | 6.36 | 15.3% |
| `jelly-ck` | 0.145-0.234 | 46.01 | 8.09 | 17.6% |

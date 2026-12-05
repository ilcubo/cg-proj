dx = 0.015625 m; flight = every particle farther than reach + 0.5 dx from every wall at both ends of the interval (reach: Q 1.5 dx, CK 0.75 dx)

| run | E0 (J) | lost | in contact | in flight | flight time (s) | mean loss rate in flight (W) | largest 1-interval gain (J) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `block-q-64` | 177.31 | 15.99 J (9.0%) | 11.02 J (6.2%) | 4.97 J (2.8%) | 0.432 of 0.525 | 11.489 | 4.05e-01 |
| `block-ck-64` | 177.31 | 28.91 J (16.3%) | 16.98 J (9.6%) | 11.93 J (6.7%) | 0.436 of 0.525 | 27.331 | 3.03e-01 |
| `jelly-q-64` | 84.45 | 9.68 J (11.5%) | 5.56 J (6.6%) | 4.12 J (4.9%) | 0.448 of 0.525 | 9.193 | 2.50e-01 |
| `jelly-ck-64` | 84.45 | 13.73 J (16.3%) | 8.56 J (10.1%) | 5.17 J (6.1%) | 0.448 of 0.525 | 11.531 | 2.64e-01 |

First contact episode (from the first interval that is not flight to the next flight):

| run | contact (s) | kinetic energy in (J) | lost (J) | lost / kinetic in |
|---|---|---:|---:|---:|
| `block-q-64` | 0.291-0.384 | 112.14 | 11.02 | 9.8% |
| `block-ck-64` | 0.295-0.384 | 115.28 | 16.98 | 14.7% |
| `jelly-q-64` | 0.166-0.242 | 53.83 | 5.56 | 10.3% |
| `jelly-ck-64` | 0.170-0.246 | 55.47 | 8.56 | 15.4% |

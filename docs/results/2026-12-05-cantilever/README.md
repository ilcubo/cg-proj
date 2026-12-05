# Cantilever accuracy: Q vs CK against beam theory

- **Date:** 2026-12-05
- **Commit:** `3a7936d` (`feat/accuracy`: adds `--trace` and
  `scripts/accuracy/cantilever.py`)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build; strategy G-link
- **Scene:** `cantilever-small` (`docs/methods/scenes.md`): square beam
  `h = b = 0.125 m`, free length `L = 0.5 m` (`L/h = 4`), held by the pinned
  plane `x < 0.25 m`, `E = 5e6 Pa`, `nu = 0.3`, `rho = 1000 kg/m^3`,
  self-weight `q = 153.28 N/m`, released from rest with no damping
- **Raw data:** [`traces/`](traces/) (one `--trace` CSV per run),
  [`run.log`](run.log); table: [`analysis.md`](analysis.md)
- **Method:** `docs/methods/accuracy.md`

## Commands

```sh
make release
for c in "32 12300 40" "64 24600 80" "128 49100 160"; do set -- $c
  for k in q ck; do
    ./build/release/ckmpm --run --scene cantilever-small --kernel $k \
      --cells $1 --steps $2 --no-pass-timers \
      --trace docs/results/2026-12-05-cantilever/traces/$k-$1.csv --trace-every $3
  done
done
python3 scripts/accuracy/cantilever.py \
  docs/results/2026-12-05-cantilever/traces/{q,ck}-{32,64,128}.csv \
  --markdown docs/results/2026-12-05-cantilever/analysis.md
```

Every run simulates 1.40 s (about 6–7 oscillation periods). Release builds
run without validation layers, so the `validation errors: 0` lines in
`run.log` carry no information; the same passes run clean under validation
in the debug selftest.

## Reference values

- Euler–Bernoulli: `delta = qL^4 / (8EI) = 11.772 mm`, `f1 = 5.711 Hz`.
- Timoshenko (adds shear `qL^2 / (2 k G A)`, Cowper `k = 0.85`):
  `delta = 12.523 mm`. The beam is stubby (`L/h = 4`), so shear adds 6.4 %;
  Timoshenko is the better reference for the deflection. Shear and rotary
  inertia also lower the true first frequency below the Euler–Bernoulli
  value, so the frequency column overstates the error somewhat.

## Results

Static deflection = mean tip displacement over whole periods.

| Grid | Q deflection (mm) | Q vs Timoshenko | CK deflection (mm) | CK vs Timoshenko | Q f1 (Hz) | CK f1 (Hz) |
|---|---:|---:|---:|---:|---:|---:|
| 32^3 (dx = 31.3 mm) | 15.938 | +27.3 % | 13.608 | +8.7 % | 4.78 | 5.20 |
| 64^3 (dx = 15.6 mm) | 14.075 | +12.4 % | 13.002 | +3.8 % | 5.14 | 5.35 |
| 128^3 (dx = 7.8 mm) | 13.182 | +5.3 % | 12.803 | +2.2 % | 5.32 | 5.43 |

Energy (kinetic + elastic + gravitational) over the 1.40 s:

| Grid | Q change | CK change |
|---|---:|---:|
| 32^3 | −0.188 % | −0.077 % |
| 64^3 | −0.065 % | −0.041 % |
| 128^3 | −0.033 % | −0.045 % |

No run gains energy beyond FP32 noise (largest rise between two samples:
2.4e-4 J of 47.9 J). Oscillation amplitude, first vs last whole period: Q 32^3 loses 8.0 %,
CK 32^3 2.4 %, Q 64^3 1.7 %; the other three change by < 1 %.

## Findings

1. **Both kernels converge to beam theory, and both are too soft** (deflection
   too large, frequency too low) at every resolution. Q's error vs Timoshenko
   roughly halves per grid doubling (27.3 -> 12.4 -> 5.3 %), i.e. first-order
   convergence; CK's goes 8.7 -> 3.8 -> 2.2 %.
2. **CK is more accurate at the same resolution:** its error is 3.1x, 3.3x
   and 2.4x smaller than Q's at 32^3, 64^3 and 128^3. **CK at 32^3 (8.7 %) is
   already closer than Q at 64^3 (12.4 %)**.
3. **Cost of that accuracy (indicative, single runs with tracing, not the
   benchmark protocol):** GPU time to simulate the 1.40 s was 2.1 s for CK at
   32^3 (0.171 ms/substep x 12,300) against 30.3 s for Q at 64^3
   (1.231 ms/substep x 24,600), about 14x less for a smaller error.
4. **Numerical dissipation is small for both** in this smooth, contact-free
   case; CK dissipates less than Q at 32^3 and 64^3, about the same at 128^3.
   (On the `block` and `jelly` drops, which include floor impacts, CK loses
   *more* total energy than Q; see `../2026-12-05-jelly-gpu-vs-cpu/`.)
5. The remaining CK error at 128^3 (+2.2 %) is not only discretisation: the
   pinned plane holds grid nodes, not the beam's material, so the root is
   slightly compliant, and the beam is a 3D solid rather than an ideal
   Timoshenko beam. These were not separated.

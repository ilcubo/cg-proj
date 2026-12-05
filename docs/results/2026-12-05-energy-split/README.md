# Where CK's extra energy loss goes: wall contact vs free flight

Follow-up to `../2026-12-05-jelly-gpu-vs-cpu/`: in drops onto the floor CK
loses more mechanical energy than Q, although it dissipates less in the
contact-free cantilever (`../2026-12-05-cantilever/`).

- **Date:** 2026-12-05
- **Commit:** `exp/energy-budget` on `dev` `91f86c2` (adds the
  `min_wall_gap_m` trace column and `scripts/accuracy/energy_split.py`)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build; strategy G-link
- **Raw data:** [`traces/`](traces/) (`<scene>-<kernel>[-64].csv`),
  [`run.log`](run.log); tables: [`split-32.md`](split-32.md),
  [`split-64.md`](split-64.md)
- **Method:** `docs/methods/accuracy.md` section 3

## Commands

```sh
# 32^3: 5000 steps (4.04 s), sample every 5 steps (4 ms)
./build/release/ckmpm --run --scene block|jelly --kernel q|ck --steps 5000 \
  --no-pass-timers --trace traces/<scene>-<kernel>.csv --trace-every 5
# 64^3: first impact only, 1300 steps (0.525 s), sample every 10 steps (4 ms)
./build/release/ckmpm --run --scene block|jelly --kernel q|ck --cells 64 \
  --steps 1300 --no-pass-timers --trace traces/<scene>-<kernel>-64.csv --trace-every 10
python3 scripts/accuracy/energy_split.py traces/{block,jelly}-{q,ck}.csv --cells 32
python3 scripts/accuracy/energy_split.py traces/{block,jelly}-{q,ck}-64.csv --cells 64
```

## Why not instrument the walls directly

The first attempt summed, in the CPU reference, the kinetic energy each slip
wall removes from grid nodes (`0.5 m (|v*|^2 - |v|^2)`). It reported 145 J
removed while the block lost only 19 J in total: the cancelled velocity `v*`
includes that step's elastic-force impulse, and cancelling a push into the
floor keeps the energy as strain energy instead of destroying it. An ideal
slip wall does no work, so per-node bookkeeping cannot attribute the loss;
the attempt was dropped (not committed). Instead, the trace classifies time.

## Method

Each interval between two samples is **flight** if, at both ends, every
particle is farther from every wall than the kernel's reach plus 0.5 dx
(reach: the distance at which a particle's stencil includes a constrained
node: Q 1.5 dx, CK 0.75 dx, because CK's grids sit at +-dx/4 and its support
is 1 dx). Otherwise it is **contact**. Loss in flight is bulk dissipation
only; loss in contact is wall loss plus the bulk loss at the same time.

## Results

### 32^3, 4.04 s (whole run)

| Run | Lost | In contact | In flight | Time in flight |
|---|---:|---:|---:|---:|
| block Q | 52.6 % | 35.7 % | 16.9 % | 2.05 s |
| block CK | 59.0 % | **47.5 %** | 11.5 % | 1.30 s |
| jelly Q | 50.2 % | 34.1 % | 16.1 % | 1.74 s |
| jelly CK | 57.3 % | **46.6 %** | 10.7 % | 0.82 s |

(percent of the initial energy: block 159.14 J, jelly 84.45 J)

### First impact (lost / kinetic energy when contact starts)

| Scene | Q 32^3 | CK 32^3 | Q 64^3 | CK 64^3 |
|---|---:|---:|---:|---:|
| block | 13.4 % | 17.1 % | 9.8 % | 14.7 % |
| jelly | 15.3 % | 17.6 % | 10.3 % | 15.4 % |

## Findings

1. **CK's extra loss happens in contact.** Over the whole run CK loses about
   12 percentage points (11.8 block, 12.5 jelly) more than Q while touching the floor and *less* in
   flight, partly because it bounces lower and so spends less time in
   flight (1.30 vs 2.05 s for block, 0.82 vs 1.74 s for jelly).
2. **Each impact is more inelastic with CK, and refining the grid does not
   close the gap.** From 32^3 to 64^3 Q's first-impact loss drops by about a
   third (13.4 -> 9.8 %, 15.3 -> 10.3 %); CK's drops much less
   (17.1 -> 14.7 %, 17.6 -> 15.4 %).
3. **Bulk dissipation after an impact: mixed.** The flight right after the
   first bounce costs about the same at 32^3 (CK 7.8 vs Q 8.2 J for block,
   4.8 vs 5.1 J for jelly) but more for CK at 64^3 (11.8 vs 4.8 J, 5.1 vs
   4.1 J, over the same window up to 0.525 s). Free fall before the impact
   loses <= 0.26 J in every run. So CK is not generally less dissipative in
   the bulk either: it was in the smooth cantilever bending mode, it is not
   after impacts at 64^3. Why (e.g. which frequencies each kernel damps) was
   not measured.
4. **Not the wall rule.** The candidate explanation, CK's two grids
   constraining their last wall nodes at 2.25 dx and 2.75 dx, was tested
   with the same impact against a mirror image instead of a wall
   (`../2026-12-05-impact-wall-vs-mirror/`): CK loses more than Q there too,
   and more than at its own wall, so the extra loss is in CK's bulk response
   to the impact.
5. **Energy is not strictly monotone at fine sampling.** At 4 ms sampling
   7–12 % of intervals show a small rise (largest 0.52 J, 0.3 % of E0, mostly
   in flight while the body vibrates); the 50-step sampling of the earlier
   runs did not catch them. This is the explicit integrator's energy
   oscillating around a falling trend (the total from particle states is not
   the scheme's conserved quantity), not growth: every run loses energy
   overall and no rise persists.

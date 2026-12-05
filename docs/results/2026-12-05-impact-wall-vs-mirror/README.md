# Impact against a grid wall vs against a mirror image (Q vs CK)

Tests whether CK's extra impact loss (`../2026-12-05-energy-split/`) comes
from the slip-wall condition: CK's two staggered grids constrain their last
wall nodes at 2.25 dx and 2.75 dx, so a wall-specific effect was plausible.

- **Date:** 2026-12-05
- **Code:** `2aec645` (`feat/impact-scenes`; runs used the same code before clang-format) (adds the scenes)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build; G-link
- **Scenes:** `jelly-wall` (jelly cube at 2.5 m/s into the x slip wall) and
  `jelly-collide` (two mirror-image cubes at +-2.5 m/s), no gravity
  (`docs/methods/scenes.md`)
- **Raw data:** [`traces/`](traces/), [`run.log`](run.log); table:
  [`compression.md`](compression.md)

```sh
for c in "32 500 2" "64 1000 4"; do set -- $c
  for s in jelly-wall jelly-collide; do for k in q ck; do
    ./build/release/ckmpm --run --scene $s --kernel $k --cells $1 --steps $2 \
      --no-pass-timers --trace traces/$s-$k-$1.csv --trace-every $3
  done; done
done
python3 scripts/accuracy/compression_loss.py traces/jelly-{wall,collide}-{q,ck}-{32,64}.csv
```

## Why this comparison works

In the continuum, a cube hitting a frictionless wall at speed v and two
identical cubes hitting each other at +-v are the same problem: the symmetry
plane acts as the wall. In the simulation only the wall case uses a grid
boundary condition. Up to maximum compression (the first kinetic-energy
minimum) the two must therefore lose the same fraction of energy unless the
wall condition itself adds or removes energy. After that they need not stay
equivalent (the mirror cubes share grid nodes as they separate), so the
end-of-run losses are reported but not compared.

## Results (fraction of the initial energy, all kinetic)

| Grid | Q wall | Q mirror | CK wall | CK mirror |
|---|---:|---:|---:|---:|
| 32^3 | 7.19 % | 7.01 % | 8.24 % | 9.17 % |
| 64^3 | 4.72 % | 4.78 % | 5.43 % | 6.65 % |

## Findings

1. **The comparison is sound:** Q loses the same at the wall and at the mirror
   plane (within 0.2 percentage points at both resolutions).
2. **The wall-rule hypothesis is rejected.** CK loses more than Q in both
   set-ups, and *more* without any wall (mirror: +2.2 and +1.9 points over Q;
   wall: +1.1 and +0.7). So CK's extra impact loss comes from how its
   discretisation handles the sudden compression of the material, not from
   the slip-wall condition; if anything, CK's wall loses less than its
   mirror plane.
3. Both kernels lose less at 64^3 than at 32^3 (Q 7.2 -> 4.7 %, CK 8.2 -> 5.4 %
   at the wall), as expected from a discretisation error.
4. Over the whole 0.4 s the picture is mixed (wall: CK loses less than Q at
   32^3, 21.6 vs 25.6 %, more at 64^3, 22.9 vs 15.4 %); these include the
   rebound and the vibration afterwards and are not a clean comparison.

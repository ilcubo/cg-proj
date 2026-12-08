### final_u64q (clean fix build, 5 alternating reps)
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed_same | 0.785, 0.786, 0.786, 0.786, 0.786 | 0.786 | nan |
| select | 0.778, 0.778, 0.778, 0.779, 0.778 | 0.778 | nan |
      5 strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
### final_c32ck STEPS=2944 (fixed = satomfx direct, the selector's pick with the fix)
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed_same | 0.186, 0.186, 0.187, 0.186, 0.186 | 0.186 | nan |
| select | 0.183, 0.187, 0.187, 0.186, 0.187 | 0.187 | nan |
      5 strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)

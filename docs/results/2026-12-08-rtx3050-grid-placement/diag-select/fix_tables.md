### fix_u64q 3 uniform 64 q --strategy satomfx
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.785, 0.787, 0.787 | 0.787 | 1.000 |
| fixed_nofix | 1.497, 1.452, 1.501 | 1.497 | 1.902 |
| select | 0.779, 0.779, 0.781 | 0.779 | 0.990 |
| select_nofix | 0.781, 0.781, 0.789 | 0.781 | 0.993 |
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
### fix_c32ck 3 clustered 32 ck --strategy satomfx
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.215, 0.216, 0.172 | 0.215 | 1.000 |
| fixed_nofix | 0.229, 0.181, 0.182 | 0.182 | 0.846 |
| select | 0.196, 0.198, 0.197 | 0.197 | 0.914 |
| select_nofix | 0.180, 0.180, 0.194 | 0.180 | 0.837 |
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
### fix_c64q 3 clustered 64 q --strategy satom
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.816, 0.777, 0.777 | 0.777 | 1.000 |
| fixed_nofix | 0.834, 0.835, 0.834 | 0.834 | 1.073 |
| select | 0.787, 0.789, 0.789 | 0.789 | 1.015 |
| select_nofix | 0.775, 0.785, 0.779 | 0.779 | 1.002 |
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
### fix_u64ck 3 uniform 64 ck --strategy glink
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 1.011, 1.007, 1.027 | 1.011 | 1.000 |
| fixed_nofix | 1.058, 1.062, 1.065 | 1.062 | 1.050 |
| select | 1.007, 1.018, 1.012 | 1.012 | 1.001 |
| select_nofix | 1.039, 1.054, 1.054 | 1.054 | 1.042 |
strategy: glink (selected)
### fix_c32ck_direct STEPS=2944 clustered 32 ck --strategy satomfx --fx-no-subgroup
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.187, 0.186, 0.186 | 0.186 | 1.000 |
| fixed_nofix | 0.198, 0.199, 0.198 | 0.198 | 1.064 |
| select | 0.187, 0.187, 0.187 | 0.187 | 1.002 |
| select_nofix | 0.180, 0.180, 0.180 | 0.180 | 0.967 |
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
### fix_c64q_direct clustered 64 q --strategy satomfx --fx-no-subgroup
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.817, 0.817, 0.817 | 0.817 | 1.000 |
| fixed_nofix | 0.826, 0.826, 0.829 | 0.826 | 1.011 |
| select | 0.788, 0.807, 0.795 | 0.795 | 0.972 |
| select_nofix | 0.784, 0.779, 0.788 | 0.784 | 0.959 |
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)
### c64q_direct_rest clustered 64 q --strategy satomfx --fx-no-subgroup
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.815, 0.815, 0.816 | 0.815 | 1.000 |
| fixed_dedicated_all | 0.816, 0.818, 0.817 | 0.817 | 1.002 |
| fixed_dummies5 | 0.814, 0.814, 0.817 | 0.814 | 0.999 |
| select | 0.783, 0.788, 0.785 | 0.785 | 0.962 |
| select_dedicated_all | 0.772, 0.775, 0.780 | 0.775 | 0.951 |
      5 strategy: satom (selected)
      1 strategy: satomfx (fixed-point scale 2^18, direct atomics) (selected)
### c32ck_merged STEPS=2944 clustered 32 ck --strategy satomfx (merged)
| config | runs (ms/substep) | median | / fixed |
|---|---|---|---|
| fixed | 0.182, 0.182, 0.182 | 0.182 | 1.000 |
| fixed_nofix | 0.190, 0.190, 0.190 | 0.190 | 1.042 |
| select_nofix | 0.180, 0.180, 0.180 | 0.180 | 0.990 |
      3 strategy: satomfx (fixed-point scale 2^18, subgroup merge) (selected)

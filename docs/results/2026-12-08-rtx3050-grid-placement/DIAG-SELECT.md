# DIAG-SELECT: why `--strategy select` beat the fixed strategy on the RTX 3050

Date 2026-12-08. Base commit `9740540` (`feat/select-satomfx`), fix on local
branch `diag/select-speed`, commit `4c11957` (`select-speed.patch`).
Machine: RTX 3050 Laptop GPU (4 GiB), NVIDIA driver 610.91 (Vulkan 1.4.341),
Windows 11, WDDM. Power scheme `Turbo`, on AC (Win32_Battery status 2), other
apps closed. `nvidia-smi` before and after: `diag-select/nvidia-smi-{before,after}.txt`
(P0, 0 MiB used, 56 C / 64 C). Release build (`cmake --preset release`,
`cmake --build --preset release`). Every run uses `--adapter 3050`.

## Result in one paragraph

It was a **code-level performance bug in buffer placement, not a protocol
problem and not different work**. All buffers are suballocated by VMA. In a
fixed run, the simulator's buffers, the **grid** among them, go into VMA's
first `VkDeviceMemory` block, which is 32 MiB. On this GPU/driver, a grid
suballocated in a block of 20-48 MiB makes `p2g` and `g2p` ~2x slower than
the same grid at the same offset in a block of 64 MiB or more, or in its own
allocation. `--strategy select` creates all six candidates first. The winner
is usually one of the last ones created (S-atom-fx), so its grid lands in
VMA's 64/128 MiB blocks: fast. Only the grid's placement matters. Alignment,
warm-up, clocks and which allocation came first do not. Fix: give `grid_` a
dedicated `VkDeviceMemory` (3 lines). With the fix, fixed and select agree
(select / fixed-same 0.990 and 1.005 on the two cases below), results are
bit-identical before and after, and Intel UHD is unchanged.

## How to reproduce

Base commands (from the brief):

```
build\release\ckmpm.exe --run --adapter 3050 --scene uniform --cells 64 --kernel q --strategy select  --steps 752 --warmup 32 --no-pass-timers --bench sel.json
build\release\ckmpm.exe --run --adapter 3050 --scene uniform --cells 64 --kernel q --strategy satomfx --steps 752 --warmup 32 --no-pass-timers --bench fix.json
```

All tables below come from `diag-select/matrix.sh <tag> <reps> <scene> <cells>
<kernel> <fixed-strategy args>`. It runs every config once per repeat, in
alternating order, and writes `diag-select/<tag>/<config>_<rep>.{json,log}`.
`STEPS` (default 752) and `ADAPTER` (default 3050) are env overrides.
Configs with `CKMPM_DIAG_*` env vars need the temporary diagnostic hooks in
`diag-select/diag-hooks-and-fix.diff` (applies to `9740540`; not part of the
fix patch):

| env var | effect |
|---|---|
| `CKMPM_DIAG_ALLOC=1` | print every buffer's size, `VkDeviceMemory`, offset, memory type; dump `vmaBuildStatsString` |
| `CKMPM_DIAG_DUMMIES=N` (`CKMPM_DIAG_KEEP=1`) | create N extra simulators before the fixed one; free them (or keep them alive) |
| `CKMPM_DIAG_DEDICATED=1` | every buffer gets its own `VkDeviceMemory` |
| `CKMPM_DIAG_DED_SIZES=a,b` | dedicated only for buffers of these byte sizes |
| `CKMPM_DIAG_ALIGN=bytes` | minimum alignment for every buffer (`vmaCreateBufferWithAlignment`) |
| `CKMPM_DIAG_PAD=bytes` (`CKMPM_DIAG_FIRST_DEDICATED=1`) | allocate one pad buffer before any simulator (make the process's first buffer dedicated) |
| `CKMPM_DIAG_BLOCK=bytes` | VMA `preferredLargeHeapBlockSize` (first block = 1/8 of it) |
| `CKMPM_DIAG_NOFIX=1` | with the fix built in: undo the dedicated grid, for A/B in one binary |

All numbers are `ms_per_substep` from the `--bench` JSON (GPU, whole batch).
"/ fixed" = median / median of the `fixed` row.

## 0. Reproduction (3 alternating repeats, `diag-select/repro_*`)

| run | ms/substep |
|---|---|
| fixed `satomfx` (merged) | 1.485, 1.489, 1.489 |
| select (picks satomfx merged) | 0.778, 0.778, 0.779 |

Ratio 0.52, as in the campaign. The fixed log confirms the same variant:
`satomfx (fixed-point scale 2^18, subgroup merge)`.

## 1. Same work? Yes

`--steps 300 --warmup 32 --dump`, 3 alternating repeats each
(`diag-select/hashes_uniform64q.txt`):

| dump | SHA-256 |
|---|---|
| fixed 1-3, select 1-3 (base build) | `2518d0fa06d0e1ad89b46378c00f97b3ccd9338c5d71514b66e927a15aafc68f` (all 6) |
| fixed, select, fixed with `CKMPM_DIAG_NOFIX` (fix build) | same hash (all 3) |

Identical final state, so both runs do the same work. The fix does not change
results.

## 2. GPU clock / warm-up: ruled out

Fixed run with `--warmup 32 / 1000 / 5000`, select with `--warmup 32`,
alternating, 3 repeats (`diag-select/warm_*`). Clocks logged with
`nvidia-smi --query-gpu=timestamp,clocks.sm,clocks.mem,pstate,power.draw --format=csv -lms 100`
(`diag-select/clocks_warmup.csv`, 474 samples):

| run | ms/substep |
|---|---|
| fixed, warm-up 32 | 1.490, 1.495, 1.497 |
| fixed, warm-up 1000 | 1.447, 1.456, 1.459 |
| fixed, warm-up 5000 | 1.454, 1.459, 1.497 |
| select, warm-up 32 | 0.781, 0.783, 0.801 |

SM clock 1987-2025 MHz and memory 6121 MHz in every busy sample, always P0.
The 1500 MHz samples (50 of 474) fall in the gaps between processes. A 150x
longer warm-up moves the fixed run by at most 3%, nowhere near 0.78.

## 3. Memory placement: the cause

`src/gpu/buffer.cpp`: one `vmaCreateBuffer` per buffer, `VMA_MEMORY_USAGE_AUTO`,
no flags. VMA suballocates from shared blocks, it does not call
`vkAllocateMemory` per buffer. Every simulator buffer uses memory type 1
(`DEVICE_LOCAL`, heap 0). VMA's blocks for type 1 are 32 MiB, then 64 MiB,
then 128 MiB (`diag-select/vma_stats_{fixed,select}.txt`). Placement logs are in
`diag-select/alloc_{fixed,select}.txt`:

| buffer | fixed run | select winner (satomfx merged, created 6th) |
|---|---|---|
| x, v, F | block 0 (32 MiB), offsets 0xc0, 0x1000c0, 0x2000c0 | block 1 (64 MiB), 0x394c2d0... |
| C, affine | block 0, 0x5000c0, 0x8000c0 | block 2 (128 MiB), 0x0, 0x300000 |
| grid (4 394 000 B) | block 0, 0xb000c0 | block 2, 0x600000 |

### 3a. Dummy simulators, dedicated memory, alignment (`diag-select/u64q/`)

uniform 64^3 Q, fixed = `satomfx` merged, 3 alternating repeats:

| config | runs | median | / fixed |
|---|---|---|---|
| fixed | 1.491, 1.497, 1.501 | 1.497 | 1.000 |
| select | 0.779, 0.780, 0.783 | 0.780 | 0.521 |
| 5 dummy sims created first, freed before the run | 0.784, 0.784, 0.785 | 0.784 | 0.524 |
| 5 dummy sims created first, kept alive | 0.784, 0.785, 0.785 | 0.785 | 0.525 |
| every buffer dedicated | 0.802, 0.803, 0.803 | 0.803 | 0.537 |
| alignment 256 B | 1.447, 1.498, 1.501 | 1.498 | 1.001 |
| alignment 64 KiB | 1.496, 1.499, 1.499 | 1.499 | 1.002 |
| alignment 2 MiB | 1.448, 1.497, 1.500 | 1.497 | 1.000 |
| select, every buffer dedicated | 0.770, 0.771, 0.774 | 0.771 | 0.515 |

Creating dummies first is enough to reproduce select's speed in a fixed run.
Whether they stay alive does not matter. Aligning offsets inside block 0 does
nothing.

### 3b. Is it "first allocation" or "the small block"? The block (`u64q_pad/`, `u64q_block/`)

| config | what it does to placement | runs | median |
|---|---|---|---|
| fixed | sim in 32 MiB block 0 | 1.493, 1.451, 1.500 | 1.493 |
| pad 1 B | sim offsets +64 B (x at 0x100 not 0xc0), still block 0 (`alloc_pad1.txt`) | 1.493, 1.450, 1.453 | 1.453 |
| pad 16 MiB | sim mostly in block 0 | 1.495, 1.488, 1.500 | 1.495 |
| 1 dummy sim, freed | sim (grid at 0x1b7d140) in block 0, only bin_head spilled (`alloc_dummies1.txt`) | 1.493, 1.455, 1.497 | 1.493 |
| pad 32 MiB | pad fills block 0, sim in later blocks | 0.807, 0.807, 0.809 | 0.807 |
| pad 1 B dedicated, all dedicated | | 0.791, 0.792, 0.804 | 0.792 |
| pad 1 B as the process's first (dedicated) allocation | sim still in a new 32 MiB VMA block | 1.492, 1.452, 1.452 | 1.452 |
| VMA preferred block 2 GiB (first block 256 MiB) | **same offsets as fixed**, bigger block | 0.790, 0.800, 0.800 | 0.800 |
| VMA preferred block 1 GiB (first block 128 MiB) | same offsets | 0.790, 0.801, 0.802 | 0.801 |
| VMA preferred block 64 MiB (blocks 8, 16 MiB) | sim split over two small blocks | 0.809, 0.810, 0.811 | 0.810 |

The process's first allocation is not the issue (the dedicated first pad
changes nothing). Same offsets in a bigger block are fast.

In the "1 dummy" row the grid still fits behind the dummy in block 0 (placement
logged afterwards with the hooks build), so it is slow for the same reason as
the fixed run.

### 3c. Sweep of the first block's size, whole sim inside it (`u64q_sweep/`)

`CKMPM_DIAG_BLOCK = 8 x S`, so block 0 = S and the whole sim (17.3 MB) sits in
it at the fixed run's offsets:

| block 0 size S | runs | median |
|---|---|---|
| 20 MiB | 1.498, 1.457, 1.502 | 1.498 |
| 24 MiB | 1.499, 1.503, 1.508 | 1.503 |
| 28 MiB | 1.499, 1.464, 1.508 | 1.499 |
| 31 MiB | 1.451, 1.503, 1.473 | 1.473 |
| 32 MiB (default) | 1.455, 1.474, 1.513 | 1.474 |
| 33 MiB | 1.500, 1.508, 1.513 | 1.508 |
| 36 MiB | 1.454, 1.504, 1.514 | 1.504 |
| 48 MiB | 1.500, 1.503, 1.491 | 1.500 |
| 64 MiB | 0.793, 0.805, 0.808 | 0.805 |
| 128 MiB | 0.802, 0.806, 0.804 | 0.804 |
| 256 MiB | 0.801, 0.804, 0.804 | 0.804 |

There is a sharp step between 48 and 64 MiB. Below the step the run is slow,
above it fast.

### 3d. Which buffer? The grid (`u64q_perbuf/`)

Only the listed buffers get their own `VkDeviceMemory`; the rest stay in the 32 MiB block:

| dedicated | runs | median | / fixed |
|---|---|---|---|
| none (fixed) | 1.492, 1.455, 1.499 | 1.492 | 1.000 |
| grid only | 0.774, 0.787, 0.788 | 0.787 | 0.528 |
| F, C, affine | 1.487, 1.494, 1.497 | 1.494 | 1.001 |
| x, v | 1.497, 1.499, 1.455 | 1.497 | 1.003 |
| everything except grid | 1.448, 1.497, 1.453 | 1.453 | 0.974 |
| everything | 0.791, 0.803, 0.804 | 0.803 | 0.538 |

Moving only the grid out gives the whole speed-up. This matches the pass
timers from the brief: the passes with scattered grid access slow down (`p2g`
scatters atomics into the grid, `g2p` gathers from it). The streaming passes
(`clear_grid`, `grid_update`) and `material`, which does not touch the grid,
do not.

Pass timers, uniform 64^3 Q, fix build, first of 3 repeats
(`diag-select/passes/`):

| pass (ms/substep) | fixed, fix | fixed, `NOFIX` | select, fix |
|---|---|---|---|
| clear_grid | 0.0306 | 0.0306 | 0.0308 |
| material | 0.0693 | 0.0689 | 0.0688 |
| p2g | 0.4950 | 1.1020 | 0.4899 |
| grid_update | 0.0466 | 0.0466 | 0.0463 |
| g2p | 0.1491 | 0.2547 | 0.1458 |

The `NOFIX` column reproduces the brief's 1.111 / 0.256.

## 4. The fix and proof

`select-speed.patch` (`git format-patch 9740540`): `Buffer::device_local`
gains `bool dedicated = false` (`VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT`),
and `GpuSimulator` passes `true` for `grid_`. Also added:
`docs/methods/gpu-memory.md`, its index line, and an `ai-use-log` row.

A/B in one binary (fix vs `CKMPM_DIAG_NOFIX=1`), 3 alternating repeats
(`diag-select/fix_*`, `c64q_direct_rest`, `c32ck_merged`; all tables in
`diag-select/fix_tables.md`):

| case | fixed, fix | fixed, no fix | select, fix | select, no fix | selector's pick (with fix) |
|---|---|---|---|---|---|
| uniform 64^3 Q, satomfx merged | 0.787 | 1.497 | 0.779 | 0.781 | merged (3/3) |
| clustered 32^3 CK, satomfx direct, 2944 steps | 0.186 | 0.198 | 0.187 | 0.180 (picks merged) | direct (3/3) |
| clustered 32^3 CK, satomfx merged, 2944 steps | 0.182 | 0.190 | n/a | 0.180 (merged 3/3) | |
| clustered 64^3 Q, satom | 0.777 | 0.834 | 0.789 | 0.779 | satom 5/6, satomfx direct 1/6 |
| clustered 64^3 Q, satomfx direct | 0.815-0.817 | 0.826 | n/a | n/a | |
| uniform 64^3 CK, glink | 1.011 | 1.062 | 1.012 | 1.054 | glink (3/3) |

Final check on the clean fix commit, 5 alternating repeats
(`diag-select/final_*`, `final_tables.md`; clocks in `clocks_final.csv`):

| case | fixed-same | select | select / fixed-same |
|---|---|---|---|
| uniform 64^3 Q (select picks satomfx merged 5/5) | 0.785, 0.786, 0.786, 0.786, 0.786 | 0.778, 0.778, 0.778, 0.779, 0.778 | **0.990** (was 0.512-0.535) |
| clustered 32^3 CK, 2944 steps (picks satomfx direct 5/5) | 0.186 x4, 0.187 | 0.183, 0.187, 0.187, 0.186, 0.187 | **1.005** (was 0.906-0.928) |

Other checks with the fix: `ctest` 100% pass, `ckmpm --selftest --adapter 3050`
PASS with 0 validation errors, dump hashes unchanged (section 1). Intel UHD
Graphics (this laptop's iGPU; Iris Xe was not available here), uniform 64^3 Q
satomfx: fixed 6.481/6.462/6.445 vs no-fix 6.444/6.479/6.458 ms/substep, no
change (`diag-select/uhd_table.md`).

The fix explains the earlier observations:
- uniform 64^3 CK picked glink with "no effect": glink is the **first**
  candidate created, so its grid was in block 0 just like the fixed run's. Both
  were equally slow (fix: 1.062 -> 1.011, 5%).
- The effect was smaller on clustered scenes because their `p2g` depends less
  on grid memory (5-7% there vs 2x on uniform 64^3 Q).
- Intel showed nothing: its driver does not have this placement sensitivity
  (UHD check above; Iris Xe not re-checked).

## 5. Consequences for the benchmark data

- **Every RTX 3050 fixed-strategy number measured before this fix is
  pessimistic.** It is up to ~1.9x too slow (uniform 64^3 Q satomfx), and 4-7%
  too slow for glink/satom and clustered scenes. The select numbers were
  already mostly "fast placement", except when the winner was glink. The
  RTX 3050 strategy comparisons and selector evaluations should be re-run with
  the fix. Iris Xe data is unaffected as far as the brief's evidence goes.
- No protocol change is needed. A longer warm-up does not help (section 2).
  If you want a guard: run each fixed case also with `--strategy select`. The
  winner should match the fixed run within noise; a large gap means placement
  again.
- Inside the selector, placement also biased the probes: without the fix the
  first candidate (glink) always probed in block 0. With the fix, the pick on
  clustered 32^3 CK changes from merged to direct, and the two are within 2%.

## 6. Left unexplained, stated plainly

1. **Why the driver behaves this way.** The data shows it depends on the size of
   the `VkDeviceMemory` that holds the grid. It is slow for 20-48 MiB and fast
   for 64 MiB and up, and also fast for a 4.4 MB dedicated allocation and for the
   8/16 MiB blocks of the 64 MiB-preferred run. That is not a simple "small
   allocations are slow" rule. A plausible mechanism is the driver choosing a
   GPU page size or physical placement per allocation size, making TLB misses
   or DRAM/L2-slice conflicts on scattered atomics more likely. I did not
   measure page size, TLB misses or physical addresses (no Nsight run), so this
   is a hypothesis.
2. **Residual ~1% on uniform 64^3 Q** (select 0.778 vs fixed 0.786 with the
   fix). The select winner's particle buffers sit in the 64/128 MiB blocks,
   the fixed run's in the 32 MiB block. With all buffers dedicated, select
   reached 0.771 vs fixed 0.803, so a few percent may still come from
   particle-buffer placement. Not pursued; within the campaign's block-to-block
   noise.
3. **Probe ms are below run ms** (e.g. probe 0.586 vs run 0.787 for satomfx
   merged, uniform 64^3 Q, with the fix). That holds for every candidate, so
   only the probe ranking is used, but the absolute probe numbers should not be
   compared to benchmark numbers. Likely the probe state (first 8-24 substeps
   from the initial layout) and one submission without per-batch timers; not
   verified.
4. Pre-commit hooks (clang-format, clang-tidy) were **not run**: neither
   `pre-commit` nor `clang-format` is installed on this machine. I checked
   lines <= 80 columns by hand. CI's Lint job will be the real check.

## Files in `rtx3050-diag-select.zip`

- `DIAG-SELECT.md` (this file), `select-speed.patch` (the fix, 1 commit on `9740540`)
- `diag-select/diag-hooks-and-fix.diff`: the temporary env-var hooks plus the fix, as used for sections 3-4
- `diag-select/matrix.sh`: the alternating runner
- `diag-select/*/`: every bench JSON and stdout/stderr log per config and repeat
- `diag-select/*table*.md`: the tables as printed
- `diag-select/clocks_*.csv`: nvidia-smi clock logs; `nvidia-smi-{before,after}.txt`
- `diag-select/alloc_*.txt`, `vma_stats_*.txt`: buffer placement and VMA block dumps (fixed, select, pad 1 B, 1 dummy)
- `diag-select/hashes_uniform64q.txt` (dump `.bin` files not included, 3 MB each; hashes are listed)

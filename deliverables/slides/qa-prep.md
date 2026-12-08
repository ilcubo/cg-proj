# Final demo Q&A

> On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.

The role on each question identifies who leads the answer. Every presenter
should rehearse the full set. The linked [claims ledger](../claims.md) maps
each cited ID to the raw file and calculation.

## Method and synchronization

### What did the paper contribute, and what did we reproduce?

**TODO(team): method lead.** Liu, Wang and Li proposed a smooth compact
transfer kernel on two staggered grids. We implemented that transfer and
compared it with quadratic MLS-MPM under the same elastic model in Vulkan.
(KERNEL) [Anchor paper](https://doi.org/10.1145/3731155) ·
[Implemented equations](../../docs/methods/mpm-equations.md)

### What changes when we switch kernels?

**TODO(team): method lead.** Q transfers across 27 nodes on one grid. CK
transfers across eight nodes on each of two grids, 16 total. CK shifts the
grids by ±Δx/4 and combines their reconstructed velocities. (KERNEL)
[Implemented equations](../../docs/methods/mpm-equations.md)

### Why does CK combine the grid contributions?

**TODO(team): method lead.** Each staggered grid has a different alignment
relative to a particle. CK takes the mean of the two velocity reconstructions
and combines their moments for the MLS velocity gradient. (KERNEL)
[Implemented equations](../../docs/methods/mpm-equations.md)

### What is stored on particles versus grid nodes?

**TODO(team): Vulkan lead.** Particles carry position, velocity and
deformation. Grid nodes temporarily hold mass and momentum, then velocity
after the update. Clear, material, P2G, grid update and G2P make up the five
named passes in the G-link path. (PIPE)
[Simulation layout](../../docs/methods/sim-base.md)

### Which dependencies require barriers?

**TODO(team): Vulkan lead.** The global compute barrier orders shader-storage
writes before downstream reads and writes. For example, grid update must see
P2G's stored mass and momentum, and the next substep must see G2P's updated
particle state. The viewer also makes positions visible to the vertex shader
before drawing. (PIPE, RDC-Q, RDC-CK)
[Simulation layout](../../docs/methods/sim-base.md) ·
[RenderDoc record](../../docs/results/2026-12-07-renderdoc-iris-xe/README.md)

### What did RenderDoc actually verify?

**TODO(team): Vulkan lead.** On Iris Xe Linux, clustered at 64³ with G-link,
the headless captures contain 80 Q and 128 CK dispatches over 16 substeps.
Each has a preceding global compute memory barrier. The capture confirms
sequence and masks. GPU timestamp records supply performance. (RDC-Q, RDC-CK, PROTO)
[RenderDoc record](../../docs/results/2026-12-07-renderdoc-iris-xe/README.md)

### Does clean validation prove synchronization is correct?

**TODO(team): Vulkan lead.** The recorded debug suites report zero validation
errors across 15 Iris Xe runs (campaign + selector) and 22 RTX 3050 runs
(6 final-campaign runs with dedicated grid memory and S-atom-fx, plus 16 earlier
headless and viewer runs). Shader-access coverage has limits even with sync
validation, so we inspect explicit dependencies and compare states with the CPU
reference. (VK-I, VK-R, RDC-Q, RDC-CK, RDC-CK-FUSED, CPU-BEAM-I, CPU-BEAM-R)
[Validation limitations](../../docs/methods/gpu-validation.md) ·
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

## Performance and ablations

### How did you isolate the kernel's performance effect?

**TODO(team): benchmark lead.** Compare Q and CK within a device and run set
at the same grid, particle layout, scene settings and G-link strategy. Use
median completed GPU ms/substep from paired randomized blocks with pass timers
disabled. The pass breakdown comes from separate runs. (PROTO, T-I-U64, T-R-U64)
[Benchmark protocol](../../docs/results/README.md) ·
[Benchmark runner](../../scripts/bench/run_bench.py)

### How much does CK save at matched resolution?

**TODO(team): benchmark lead.** Always state same-strategy and each-at-its-best
side by side. Under fixed G-link, CK is faster in 15 of 16 cells: 1.08–1.48× on
Iris Xe (at 64³: 19.3% uniform, 24.1% clustered) and 0.94–1.96× on RTX 3050 (at
64³: 13.4% uniform, 33.5% clustered). With each kernel at its best plain
strategy (including S-atom-fx), CK still wins small and clustered scenes
(1.12–1.87× Iris Xe, 1.19–1.37× RTX 3050; up to 1.93× / 1.41× with
`--fuse-grids`), while Q overtakes CK on `uniform` grids (32³–128³, Q/CK
0.63–0.98×) and Iris Xe 128³ (0.63–0.86×). (T-I-U64, T-I-C64, T-R-U64, T-R-C64,
BEST-I-C64, BEST-I-U128, BEST-R-C64, BEST-R-U64)
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### What do the per-pass timestamps say is faster?

**TODO(team): benchmark lead.** On RTX 3050 Laptop Windows, clustered at 64³
with G-link, median P2G time drops from 1.9684 to 1.1842 ms/substep while clear
and grid update roughly double (0.0306→0.0615 and 0.0258→0.0516 ms). The graph
sums individual pass medians, while headline timings use the separate
`--no-pass-timers` runs. (PASS-R-C64-Q, PASS-R-C64-CK, PROTO)
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### Where does CK lose, and why?

**TODO(team): benchmark lead.** Under G-link, CK loses only RTX 3050 `uniform`
at 128³ (Q 6.6549 vs CK 7.0738 ms/substep, −6.3%). Once each kernel uses its
best strategy, Q also overtakes CK on every `uniform` grid (32³–128³) and on
Iris Xe `clustered` 128³ (Q/CK 0.63–0.98×). Per-pass medians show two causes:
atomic scatter accelerates Q's 27-node stencil much more than CK's two 8-node
grids (on Iris `uniform@128`, `satomfx-direct` cuts Q P2G 10.71→3.33 ms vs CK
6.48→4.81 ms), and CK pays doubled `clear_grid` and `grid_update` (including
int32→float dequantization under S-atom-fx). (T-R-U128, BEST-I-U128,
BEST-I-C128, BEST-R-U64, PASS-BEST-WHY)
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### What is S-atom-fx, and how did you make it bitwise reproducible?

**TODO(team): Vulkan lead.** Iris Xe lacks FP32 buffer atomics
(`shaderBufferFloat32AtomicAdd=false`), so S-atom-fx scatters with core Vulkan
int32 `atomicAdd` at fixed-point scale 2¹⁸ (step 3.8e-6, range ±8,192/component)
and dequantizes in `grid_update`. Integer addition is associative, so repeated
runs, merged vs direct, and fused vs per-grid are bitwise identical (0 overflows
across all 32 scene/grid/kernel checks). On NVIDIA, the driver initially fused
`A * d` into FMAs only in the merged pipeline; writing the matrix-vector product
out as column × scalar sums with `precise` made merged == direct on both GPUs.
S-atom-fx wins all 16 Iris Xe cells (1.07–2.01× over G-link) and 7/16 RTX 3050
cells. (SATOMFX, FX-BITWISE, FX-OVERFLOW, GAIN-I-FX-C32-CK, SELECT-I-WINS)
[P2G strategy design](../../docs/methods/p2g-strategies.md)

### What was the NVIDIA VMA grid-placement bug (PR #51)?

**TODO(team): Vulkan lead.** On RTX 3050 (driver 610.91), `--strategy select`
initially ran up to 2× faster than a fixed run of the same strategy because
VMA suballocated the fixed run's grid in its initial 32 MiB block while the
selector's winner landed in a later 64/128 MiB block. We ruled out different
work (identical SHA-256 dump hashes), clocks/warm-up (1987–2025 MHz P0), and
alignment; a block-size sweep showed a sharp step between 48 MiB (1.500 ms) and
64 MiB (0.805 ms), and per-buffer tests isolated `grid_`. Giving `grid_` a
dedicated `VkDeviceMemory` on NVIDIA (`vendorID == 0x10DE`) cut `uniform@64` Q
S-atom-fx from 1.497 to 0.787 ms (`p2g` 1.102→0.495, `g2p` 0.255→0.149 ms).
Intel keeps suballocation because dedicated was 2–6% slower at 32³ on Iris Xe
and unchanged on Intel UHD. (MEM-R-SYMPTOM, MEM-R-SWEEP, MEM-R-PERBUF,
MEM-R-PASSES, MEM-R-AB, MEM-I-COUNTER)
[Grid placement diagnosis](../../docs/results/2026-12-08-rtx3050-grid-placement/README.md) ·
[GPU memory policy](../../docs/methods/gpu-memory.md)

### How much does `--fuse-grids` save?

**TODO(team): Vulkan lead.** Dispatching both CK staggered grids in one
workgroup grid cuts CK's 128 dispatches/barriers per 16 substeps to 80
(matching Q). In paired per-block measurements, CK G-link saves +29.6% (RTX) /
+24.5% (Iris) on `clustered@32`, +18.4% / +16.6% on `jelly@32`, and +15.3% /
+12.6% on `block@32`, shrinking to ≤1.7% at 128³. On each GPU's fastest
strategies (S-atom-fx, S-atom, G-coop), savings are 0–3% (except RTX `block@32`
S-atom-fx +8.2%), showing fusion mainly helps launch- and tail-bound small
G-link grids. (FUSE-I-C32, FUSE-I-B32, FUSE-I-C64, FUSE-I-NULL, RDC-CK-FUSED)
[Fused grids Iris run](../../docs/results/2026-12-08-fused-grids-iris-xe/README.md) ·
[RTX final tables](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/tables.md)

### What does G-cser isolate?

**TODO(team): Vulkan lead.** G-cser shares G-coop's contiguous particle bins
and retains the serial per-node gather. G-link versus G-cser changes the bin
layout and construction. G-cser versus G-coop isolates workgroup cooperation
for the same contiguous bins. Specify width in comparisons because the
benchmark's plain G-coop is W=32 (`gcoop`) and W=16 (`gcoop16`), with runtime
defaults Q W=32 and CK W=16. (WIDTH, ABL-I-C32)
[P2G strategy design](../../docs/methods/p2g-strategies.md)

### When does G-coop pay off?

**TODO(team): benchmark lead.** On Iris Xe Linux, clustered at 32³ with Q,
G-coop W=32 gives 2.111× the G-link P2G throughput and 1.677× the completed
substep throughput (though S-atom-fx merged is faster still at 0.5717 vs
0.6595 ms). On uniform at 64³ on the same device, Q slows from 2.7897 to
6.9512 ms/substep because sparse bins cannot amortize count/scan/fill and
workgroup reduction. (GAIN-I-MAIN, STRAT-I-C32, STRAT-I-U64)
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[P2G strategy design](../../docs/methods/p2g-strategies.md)

### Why doesn't S-atom win everywhere?

**TODO(team): Vulkan lead.** Float S-atom avoids bins and scatters with FP32
`atomicAdd`, available on RTX 3050 and absent on Iris Xe. On RTX 3050 at 64³,
CK clustered improves from 1.4310 to 0.6448 ms/substep (and 7.2301→2.6944 ms at
128³), whereas CK uniform slows from 1.0546 to 1.2471 ms (and Q/CK `uniform@128`
slow to 19.21 / 16.27 ms vs G-link 6.65 / 7.07 ms) under heavy spread atomic
traffic. (ATOM, STRAT-R-C64, STRAT-R-U64, STRAT-R-C128, STRAT-R-U128)
[P2G strategy design](../../docs/methods/p2g-strategies.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### What if each method can use its own fastest strategy?

**TODO(team): benchmark lead.** On RTX 3050 `clustered@64`, Q prefers S-atom-fx
merged (0.8196 ms) and CK prefers float S-atom (0.6448 ms), so CK leads by
1.27× (+21.3%, vs 1.50× under G-link). On RTX 3050 `uniform@64`, Q prefers
S-atom-fx direct (0.7796 ms) while CK stays on G-link (1.0546 ms), flipping the
lead to Q (Q/CK 0.74×). (BEST-R-C64, BEST-R-U64, T-R-C64)
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### How did you test more than the kernel switch?

**TODO(team): benchmark lead.** We sweep five P2G strategies (G-link, G-coop
W=16/32, G-cser, S-atom, and S-atom-fx merged/direct), opt-in `--fuse-grids`,
and grid scaling across 32³, 64³ (65,536 particles), and 128³ (262,144
particles). On RTX 3050, clustered G-link savings drop from 33.5% at 64³ to
17.7% at 128³ as particle count and grid size grow together. (STRAT-R-C64,
T-R-C64, T-R-C128)
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### Why does the strategy selector miss dynamic scenes?

**TODO(team): benchmark lead.** After the NVIDIA dedicated-grid fix, the old
RTX `block@32` CK miss disappeared (now 0.957× of best). The new characteristic
misses are dynamic scenes whose start-up probes cannot see later phases: RTX
`jelly@32` Q (picks S-atom 5/5, 1.137× vs S-atom-fx direct) and CK (picks
S-atom-fx, 1.167× vs S-atom), RTX `uniform@128` Q (picks S-atom-fx direct 4/5,
1.126× vs G-link), and Iris `block@32` Q (picks G-link 5/5 in free fall, 1.133×
vs S-atom-fx merged). `Sel / own pick` stays 0.96–1.07× (Iris) and 0.93–1.06×
(RTX), confirming no placement bias remains. (SELECT-I-TTY, SELECT-R,
SELECT-MISS)
[Iris selector results](../../docs/results/2026-12-08-strategy-select-iris-xe/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### Does the fastest strategy really change?

**TODO(team): benchmark lead.** Yes—now on *both* GPUs. On Iris Xe, S-atom-fx
wins all 16 cells (1.07–2.01× over G-link), but the winning variant flips by
scene: subgroup-merged wins `block`, `clustered`, and `jelly` (10/16), while
direct wins all 6 `uniform` cells. On RTX 3050, the strategy itself flips:
S-atom-fx wins 7 cells, float S-atom wins 5, and G-link wins 4 (1.00–2.74× over
G-link). (SELECT-I-WINS, GAIN-I-FX-C32-CK, GAIN-R-C128-Q)
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

### Why time the strategies instead of using the proposal's statistics rule?

**TODO(team): benchmark lead.** The proposal planned a rule on occupancy
statistics with thresholds trained offline and then frozen. We built a simpler
selector that times each candidate (5 on Iris Xe, 6 on RTX 3050; excluding
`--fuse-grids`) for a few 8-substep probes at start-up and keeps the fastest.
It is not workload-statistics based, and it does not switch strategy during a
run; the RTX `jelly@32` and Iris `block@32` Q misses show when online switching
would matter. (SELECT-MISS)
[Selector design](../../docs/methods/p2g-strategies.md)

### When is selection overhead small enough?

**TODO(team): benchmark lead.** With S-atom-fx in the candidate list (5
candidates Iris Xe, 6 RTX 3050), the selector stays within 5% of the best fixed
candidate in 10/12 Iris Xe and 12/16 RTX 3050 cases, but break-even is longer
than with fewer candidates: 2,847–22,881 GPU (3,721–29,981 wall) substeps on
Iris Xe and 3,904–15,608 GPU (4,417–22,473 wall) substeps on RTX 3050. In short
~0.5 s runs it adds 12–50% GPU time on Iris Xe and 11–38% (32³–64³) or
103–246% (128³) on RTX 3050, so it only pays off in long runs. (BREAK-I-TTY,
BREAK-R, BREAK-I-SHORT, SELECT-I-TTY, SELECT-R)
[Iris selector results](../../docs/results/2026-12-08-strategy-select-iris-xe/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md)

## Validation and physical accuracy

### What do the CPU comparisons test?

**TODO(team): validation lead.** We compare each GPU kernel to its own
double-precision CPU implementation using normalized position RMSE, relative
velocity L2 and relative deformation-gradient Frobenius error. Both devices
pass at every checkpoint of the 500-step beam runs, in both beam scenes at
32³ and 64³ with G-link. (CPU-METRIC, CPU-BEAM-I, CPU-BEAM-R)
[CPU reference](../../docs/methods/cpu-reference.md) ·
[Iris Xe beam checks](../../docs/results/2026-12-06-beam-every-step/README.md) ·
[RTX beam checks](../../docs/results/2026-12-07-rtx3050-laptop-windows-gaps/README.md)

### How did you check transfer against the authors' code?

**TODO(team): validation lead.** The limited transfer fixture starts from
identity deformation and zero affine momentum. It compares positions and
velocities after transfer with the 27-node Q stencil and 16-node CK stencil.
The authors' Python demo uses an exact-gradient deformation update. Our CPU
reference uses an MLS update, so the fixture evaluates that difference separately.
(KERNEL) [Authors' code cross-check](../../docs/results/2026-12-05-authors-crosscheck/README.md)

### Why use Timoshenko beam theory?

**TODO(team): validation lead.** The cantilever has length-to-depth ratio
L/h = 4. Shear matters for a relatively short beam, so the measured relative
errors use Timoshenko's 12.523 mm reference. Euler–Bernoulli predicts 11.772
mm for this geometry. (ACC-REF)
[Cantilever experiment](../../docs/results/2026-12-05-cantilever/README.md)

### How did you estimate static deflection from an oscillation?

**TODO(team): validation lead.** Average tip displacement over whole
oscillation periods and compare with the beam prediction for self-weight.
The simulated duration is 1.40 s for Q and CK on Iris Xe Linux,
cantilever-small, 32³/64³/128³ and G-link. (ACC-REF, ACC-32, ACC-64, ACC-128)
[Cantilever experiment](../../docs/results/2026-12-05-cantilever/README.md) ·
[Estimator](../../scripts/accuracy/cantilever.py)

### How large is the improvement with refinement?

**TODO(team): validation lead.** On Iris Xe Linux in cantilever-small with
G-link, errors against the Timoshenko reference fall from Q +27.3% and CK
+8.7% at 32³ to Q +5.3% and CK +2.2% at 128³. CK at 32³ also has lower error
than Q at 64³ (+12.4%) for this beam. (ACC-32, ACC-64, ACC-128, ACC-COARSE)
[Cantilever experiment](../../docs/results/2026-12-05-cantilever/README.md)

### Does CK reduce numerical diffusion?

**TODO(team): validation lead.** The energy results depend on the workload.
On Iris Xe Linux, G-link, cantilever-small at 64³, total energy changes by
−0.065% for Q and −0.041% for CK. At 128³ the order reverses. In jelly at
64³, first-impact loss is 10.3% for Q and 15.4% for CK. (ENERGY-BEAM-64, ENERGY-BEAM-128, ENERGY-IMPACT-JELLY)
[Cantilever experiment](../../docs/results/2026-12-05-cantilever/README.md) ·
[Contact and flight analysis](../../docs/results/2026-12-05-energy-split/README.md)

### Is the slip-wall rule responsible for CK's extra impact loss?

**TODO(team): validation lead.** On Iris Xe Linux at 64³ with G-link, the
wall test loses 4.72% for Q and 5.43% for CK by maximum compression. The
mirror collision, with no wall at the contact plane, loses 4.78% and 6.65%.
The excess persists without the boundary rule, so that rule alone cannot
explain it. (ENERGY-MIRROR-64)
[Wall versus mirror experiment](../../docs/results/2026-12-05-impact-wall-vs-mirror/README.md)

### What stability checks did you record?

**TODO(team): validation lead.** All sampled states were finite across the
96-run Iris Xe Linux sweep of both kernels with G-link and G-coop. Sampled
det F remained positive and the largest relative grid-mass error was
1.43e−06. The mass check takes the worst grid for each observation.
(VALID-MASS, VALID-STATE) [Mass and state sweep](../../docs/results/2026-12-05-mass-error/README.md)

## Demo and reproducibility

### Is the live overlay the benchmark?

**TODO(team): demo operator.** The viewer runs drawing and presentation as
well as simulation, and uses pass timers. The headline measures completed
GPU substeps headlessly with pass timers off. For example, the viewer study
records frame intervals at 1080p FIFO, while the matched kernel study records
GPU ms/substep. (PROTO, VIEW-I-RANGE, VIEW-R-GL-RANGE)
[Viewer timing](../../docs/methods/viewer-ui.md) ·
[Matched benchmark protocol](../../docs/results/README.md)

### Is the viewer real-time with 262,144 particles?

**TODO(team): demo operator.** Partly. In the RTX Windows 128³ runs at 1080p
FIFO (measured before the PR #51 dedicated-grid fix, so conservative lower
bounds), only clustered with S-atom exceeded 30 fps (Q 37.6 fps, CK 43.1 fps).
Uniform reached at most 22.4 fps across the tested strategies. (VIEW-R-LARGE)
[RTX large viewer runs](../../docs/results/2026-12-07-rtx3050-laptop-windows-gaps/README.md)

### How can a grader reproduce the main measurements?

**TODO(team): benchmark lead.** Build with `make release` on Linux or the
release CMake preset on Windows. Use the archived bench command and inspect
its raw JSON. Confirm the GPU, driver, `grid memory` mode, scene, grid and
strategy, then use the report script to reproduce the medians under the
recorded protocol (compare ratios strictly within one session because absolute
times can drift 5–10% across sessions). (PROTO, T-I-C64, T-R-C64)
[Build guide](../../README.md#getting-started) ·
[Iris Xe final campaign](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) ·
[RTX final campaign](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md) ·
[Report generator](../../scripts/bench/report.py)

### What limits the hardware comparison?

**TODO(team): benchmark lead.** We have measurements from Intel Iris Xe
Linux and RTX 3050 Laptop Windows. Our results compare kernels within each
configuration. The different drivers, operating systems and GPU hardware
limit attribution across configurations. S-atom availability is a concrete
difference we recorded. (PROTO, ATOM)
[Experiment index](../../docs/results/README.md)

### What did AI contribute, and what can you defend?

**TODO(team): all presenters.** The log records AI assistance with scaffolding,
implementation, analysis and deliverables, along with the recorded human
check or pending review. Explain a specific contribution and its evidence.
For example, the AI-assisted RenderDoc labeling and capture work can be
checked against the captured dispatches and barriers. The final-deliverables
review entry is pending. (RDC-Q, RDC-CK)
[AI-use log](../../docs/ai-use-log.md) ·
[RenderDoc record](../../docs/results/2026-12-07-renderdoc-iris-xe/README.md)

### Where did the scenes and visuals come from?

**TODO(team): demo operator.** The repository generates the scenes
procedurally. The talk uses our recorded results and simulator visuals, and
credits the paper and authors' code. Uniform and clustered use the same
particle count at matched resolution. (T-I-U64, T-I-C64)
[Scene definitions](../../docs/methods/scenes.md) ·
[Figure provenance](../figures/captions.md) ·
[Third-party notices](../../THIRD_PARTY_LICENSES.md)

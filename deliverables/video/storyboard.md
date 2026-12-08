# Video storyboard and narration

> On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.

The cuts use Q in blue and CK in orange. All shot times are edit cues.
The comparison footage shares a camera, scene, grid, strategy and capture
cadence. It is slowed for viewing and carries no performance measurements.
The numerical cards use the archived results in the [claims ledger](../claims.md).

## Long cut

| Time | Duration | Picture and on-screen text | Source |
|---|---:|---|---|
| 0:00–0:06 | 6 s | Title card, “CK-MPM on laptop GPUs.” Subtitle asks how time and accuracy change. | Project question above |
| 0:06–0:18 | 12 s | Matched side-by-side jelly drop. “Q Quadratic MLS-MPM,” “CK Compact-kernel MPM,” “Jelly / 64³ / G-link / slowed playback.” (VIEW-I-GL-JELLY-64-Q-GLINK, VIEW-I-GL-JELLY-64-CK-GLINK) | Both jelly recording commands below |
| 0:18–0:28 | 10 s | “Particle and grid updates on the GPU.” “Q transfers through 27 nodes. CK uses 16 across two grids.” (KERNEL, PIPE, RDC-Q, RDC-CK) | [Pipeline](../figures/pipeline.svg) |
| 0:28–0:39 | 11 s | “CK vs Q: G-link vs best strategy.” Under G-link CK is faster in 15/16 cases (1.08–1.48× Iris, 0.94–1.96× RTX); at best plain strategy CK wins small/clustered (1.12–1.87× Iris, 1.19–1.37× RTX) while Q wins uniform & Iris 128³. (T-I-U64, T-I-C64, T-R-U64, T-R-C64, BEST-I-C64, BEST-I-U128, BEST-R-U64, BEST-R-C64) | [Time ratio](../figures/time-ratio.svg) |
| 0:39–0:49 | 10 s | “Lower P2G cost, higher grid cost.” RTX Windows clustered at 64³, G-link. P2G 1.9684 to 1.1842 ms/substep. (PASS-R-C64-Q, PASS-R-C64-CK) | [Pass breakdown](../figures/pass-breakdown.svg) |
| 0:49–1:01 | 12 s | “CK reduces beam tip error under refinement.” At 64³, Q +12.4%, CK +3.8%, Iris Xe Linux, cantilever-small, G-link. (ACC-REF, ACC-32, ACC-64, ACC-128) | [Cantilever error](../figures/cantilever-error.svg) |
| 1:01–1:09 | 8 s | “CK loses more energy on impact.” Jelly first-impact loss, Q 10.3%, CK 15.4%, Iris Xe Linux, 64³, G-link. (ENERGY-IMPACT-JELLY) | Number card from the [energy split](../../docs/results/2026-12-05-energy-split/README.md) |
| 1:09–1:17 | 8 s | “Where Q overtakes CK.” RTX uniform 128³ G-link (+6.3% slower); at best plain strategy, Q wins uniform (32³–128³) and Iris 128³ (Q/CK 0.63× Iris uniform 128³). (T-R-U128, BEST-I-U128, BEST-R-U64) | Number card from the [Iris](../../docs/results/2026-12-08-intel-iris-xe-linux-campaign/README.md) and [RTX](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md) final campaigns |
| 1:17–1:25 | 8 s | “P2G strategy selector: within 5% in 10/12 Iris Xe and 12/16 RTX runs.” Break-even 2,847–22,881 (Iris Xe) and 3,904–15,608 (RTX 3050) GPU substeps. (SELECT-I-TTY, SELECT-R, BREAK-I-TTY, BREAK-R) | Number card from the [Iris Xe](../../docs/results/2026-12-08-strategy-select-iris-xe/README.md) and [RTX](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md) selector results |
| 1:25–1:30 | 5 s | “Speed and accuracy depend on the workload.” Point to the project repository for measurements and commands. | [Results index](../../docs/results/README.md) |

The time-ratio chart also includes the other fixed G-link cases
(T-I-B32, T-I-U32, T-I-C32, T-I-J32, T-I-U128, T-I-C128, T-R-B32, T-R-U32,
T-R-C32, T-R-J32, T-R-U128, T-R-C128, PROTO). The pass chart includes the
other per-pass medians at 64³ (PASS-I-U64-Q, PASS-I-U64-CK, PASS-I-C64-Q,
PASS-I-C64-CK, PASS-R-U64-Q, PASS-R-U64-CK). See the
[figure captions](../figures/captions.md) for measurement conditions.

### Long-cut voice-over

- **0:00.** “On laptop GPUs, how much time does compact-kernel MPM save, and
  how does accuracy change?”
- **0:06.** “This is a jelly drop in both methods. The recording shows the
  same setup and playback cadence. Blue is quadratic. Orange is compact.”
  (VIEW-I-GL-JELLY-64-Q-GLINK, VIEW-I-GL-JELLY-64-CK-GLINK)
- **0:18.** “Particles and the grid exchange mass and momentum. Quadratic
  uses twenty-seven stencil nodes per particle. Compact uses sixteen
  across two staggered grids.” (KERNEL, PIPE)
- **0:28.** “Under fixed G-link, compact is faster in fifteen of sixteen cases.
  With each kernel at its best strategy—adding fixed-point integer scatter—compact
  keeps its lead on small and clustered scenes, while quadratic overtakes it on
  uniform grids and Iris one-twenty-eight cubed.” (T-I-U64, T-R-C64, BEST-I-C64,
  BEST-I-U128, BEST-R-U64)
- **0:39.** “The RTX clustered profile shows the tradeoff. Particle-to-grid
  transfer costs less, while clearing and updating both grids costs more.”
  (PASS-R-C64-Q, PASS-R-C64-CK)
- **0:49.** “For the small-deflection beam on Iris Xe, compact gets closer
  to beam theory. At sixty-four cubed the tip error drops from twelve point
  four to three point eight percent.” (ACC-64)
- **1:01.** “In the jelly impact on the same GPU and grid, compact loses
  fifteen point four percent of mechanical energy at first impact.
  Quadratic loses ten point three.” (ENERGY-IMPACT-JELLY)
- **1:09.** “On uniform grids and Iris one-twenty-eight cubed, quadratic
  overtakes compact: atomic scatter speeds up quadratic's twenty-seven-node
  stencil more, while compact pays twice for grid clear and update.”
  (T-R-U128, BEST-I-U128, PASS-BEST-WHY)
- **1:17.** “Because the fastest strategy flips with scene and GPU, a start-up
  selector times each candidate and keeps the fastest. It lands within five
  percent in ten of twelve Iris and twelve of sixteen RTX cases, but repays its
  cost only after thousands of substeps.” (SELECT-I-TTY, SELECT-R, BREAK-I-TTY,
  BREAK-R)
- **1:25.** “The gain depends on the scene, the grid and the accuracy measure.”

## Short cut

| Time | Duration | Picture and on-screen text | Source |
|---|---:|---|---|
| 0:00–0:05 | 5 s | Matched jelly drop. “Q Quadratic MLS-MPM,” “CK Compact-kernel MPM,” “Jelly / 64³ / G-link / slowed playback.” (VIEW-I-GL-JELLY-64-Q-GLINK, VIEW-I-GL-JELLY-64-CK-GLINK) | Both jelly recording commands below |
| 0:05–0:11 | 6 s | “CK vs Q at 64³,” G-link 13.4–33.5% RTX / 19.3–24.1% Iris; best strategy CK wins clustered (1.12–1.27×), Q wins uniform (0.74–0.93×). (T-I-U64, T-I-C64, T-R-U64, T-R-C64, BEST-I-C64, BEST-R-C64) | Number card from the [claims ledger](../claims.md) |
| 0:11–0:17 | 6 s | “Cantilever tip error.” Q +12.4%, CK +3.8%, Iris Xe Linux, cantilever-small, 64³, G-link. (ACC-64) | Number card from the [cantilever experiment](../../docs/results/2026-12-05-cantilever/README.md) |
| 0:17–0:23 | 6 s | “Jelly first-impact energy loss.” Q 10.3%, CK 15.4%, Iris Xe Linux, 64³, G-link. (ENERGY-IMPACT-JELLY) | Number card from the [energy split](../../docs/results/2026-12-05-energy-split/README.md) |
| 0:23–0:28 | 5 s | “Where Q beats CK.” RTX uniform 128³ G-link (+6.3% slower); best strategy Q wins uniform 32³–128³ and Iris 128³. (T-R-U128, BEST-I-U128) | Number card from the [final campaigns](../../docs/results/2026-12-08-rtx3050-laptop-windows-final/README.md) |
| 0:28–0:30 | 2 s | “CK-MPM / Speed and accuracy by workload.” | Project takeaway |

### Short-cut voice-over

- **0:00.** “Quadratic and compact MPM, with the same jelly drop.”
- **0:05.** “Under G-link, compact saves thirteen to thirty-four percent at
  sixty-four cubed; at each kernel's best strategy, compact wins clustered while
  quadratic wins uniform.” (T-I-U64, T-I-C64, T-R-U64, T-R-C64, BEST-I-C64,
  BEST-R-U64)
- **0:11.** “On Iris Xe, compact predicts the beam's tip deflection more
  accurately.” (ACC-64)
- **0:17.** “It also loses more energy on the jelly's first impact.”
  (ENERGY-IMPACT-JELLY)
- **0:23.** “On fine uniform grids, quadratic overtakes compact under both
  G-link and best strategies.” (T-R-U128, BEST-I-U128)
- **0:28.** Leave the closing card silent.

## Capture and assembly

From the repository root, use the existing release binary and run:

```bash
bash deliverables/video/make_video.sh
```

Set `CKMPM_BIN` if the binary is elsewhere. The script uses `ffmpeg` with
`drawtext` and `libx264`, `rsvg-convert`, and a system font found through
`fc-match`. The two jelly runs are equivalent to these commands inside the
script's temporary working directory. Grid and strategy match the
documented setup (VIEW-I-GL-JELLY-64-Q-GLINK, VIEW-I-GL-JELLY-64-CK-GLINK).
The step count, frame rate and image size are production settings described
in the [recording guide](../../README.md#recording-a-video).

```bash
ckmpm --run --scene jelly --kernel q --strategy glink --cells 64 \
  --steps 5000 --no-pass-timers --record frames/q --record-fps 30 --record-size 960x540
ckmpm --run --scene jelly --kernel ck --strategy glink --cells 64 \
  --steps 5000 --no-pass-timers --record frames/ck --record-fps 30 --record-size 960x540
```

The script writes silent 1080p H.264/yuv420p cuts in
`deliverables/video/out/`. TODO(team): record narration locally, starting at
the time cues, and check the final cut with audio. For example, from the
output directory, mux a separately recorded `narration.wav` into the long
cut (swap filenames for the short cut):

```bash
ffmpeg -i ckmpm-90s.mp4 -i narration.wav -map 0:v -map 1:a \
  -af apad -c:v copy -c:a aac -shortest ckmpm-90s-narrated.mp4
```

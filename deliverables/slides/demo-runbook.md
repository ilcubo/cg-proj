# Final demo runbook

> On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.

Presentation slot **8:20–9:35** in the **10-minute** talk, followed by
**5 minutes** of Q&A. Use the `jelly` scene at 64³ with G-link (or S-atom-fx) and
scene defaults throughout. The archived viewer runs use 32,768 particles in this
setup (VIEW-I-GL-JELLY-64-Q-GLINK, VIEW-I-GL-JELLY-64-CK-GLINK,
VIEW-R-GL-JELLY-64-Q-GLINK, VIEW-R-GL-JELLY-64-CK-GLINK; note that the archived
RTX 3050 viewer fps were measured before the PR #51 dedicated-grid fix and are
conservative lower bounds). The times in the cue sheet are rehearsal cues.

## Before the talk

- TODO(team): assign the viewer operator, fallback operator and Q&A moderator.
- On the presentation laptop, open the Google Slides deck (TODO(team): link)
  in presenter view; speaker notes and timing are on each slide. Keep it on
  slide 11 (live demo) when handing over to the viewer. Download a PDF copy
  beforehand in case the venue has no internet.
- From the repository root on Linux, launch the existing binary in a
  separate terminal. Add `--adapter iris` or `--adapter nvidia` if you need
  to select an installed adapter. Launch windowed so you can switch quickly
  to the browser and player (ATOM, VIEW-I-GL-JELLY-64-Q-GLINK).

  ```bash
  "${CKMPM_BIN:-build/release/ckmpm}" --presentation --scene jelly \
    --kernel q --strategy glink --cells 64
  ```

- On Windows, use the matching release binary from PowerShell (ATOM,
  VIEW-R-GL-JELLY-64-Q-GLINK).

  ```powershell
  & .\build\release\ckmpm.exe --presentation --scene jelly --kernel q --strategy glink --cells 64
  ```

- Press `Space` to pause the running viewer. At the handoff, `R` restarts
  the drop. Rehearse `K`, `Tab`, `F1` and the window switch with the
  projector connected. Confirm the active badge, scene, grid and strategy.
  [Viewer controls](../../docs/methods/viewer-ui.md)
- TODO(team): generate and play both cuts locally before the presentation.
  Cue `deliverables/video/out/ckmpm-30s.mp4` at the beginning in an offline
  player and keep the longer cut available. The assembly command and edit
  cues are in the [storyboard](../video/storyboard.md).

  ```bash
  mpv --pause deliverables/video/out/ckmpm-30s.mp4
  ```

## Live cues

| Talk clock | Operator | Speaker |
|---|---|---|
| 8:20–8:35 | Focus the viewer. Press `R`, then `Space` if the viewer is paused. Leave the panel hidden. | “Blue is quadratic MLS-MPM. This is the jelly drop. The badge shows the grid and transfer strategy.” |
| 8:35–8:53 | Press `K` to rebuild and restart in CK. Resume with `Space` if paused. Keep the default camera. | “Orange is CK-MPM. We restart with the same scene, grid, G-link and material settings. The transfer now uses two staggered grids.” (KERNEL) |
| 8:53–9:10 | Press `Tab` to show the panel. Open **Performance** and point to P2G and grid update. If the comparison card has enough samples, point to both bars. | “These readings come from the live viewer with pass timers enabled. Our reported speed comparison uses the separate headless GPU benchmark.” (PROTO) |
| 9:10–9:25 | Press `Space` if running, then `.` to advance a frame of substeps. Press `Tab` to bring back the clean view. | “The measured first-impact loss on Iris Xe Linux at 64³ with G-link is 10.3% for Q and 15.4% for CK.” (ENERGY-IMPACT-JELLY) |
| 9:25–9:35 | Switch to the browser and advance to the takeaways. | “The same kernel that reduced beam tip error lost more energy in this impact.” (ACC-64, ENERGY-IMPACT-JELLY) |

The comparison card waits for sufficient running samples for both kernels on
a matching setup. Continue with the pass bars if a paired verdict is still
pending. The card and FPS can vary during the demo.
[Viewer controls and timing](../../docs/methods/viewer-ui.md)

## Fallback

If the GPU cannot start, the window freezes or its output becomes unreadable,
switch to the pre-opened short cut immediately. Say, “Here is the recorded
jelly comparison and the archived benchmark and accuracy results.” The cut
is ready for live narration with the
[short-cut script](../video/storyboard.md#short-cut). If fewer than 30 seconds
remain in the slot, show the first jelly shot and return to the takeaways at
9:35. If the player fails too, return to
the accuracy slide (slide 9), point to the beam and impact
values, then go straight to the takeaways (slide 12). (ACC-64,
ENERGY-IMPACT-JELLY)

# RTX 3050: remaining measurements (Windows)

One script that runs everything the project still needs from the RTX 3050
laptop, then zips the results. About 1 hour, mostly unattended.

## What you need

- The laptop **plugged in**.
- **Visual Studio Build Tools** (2022 or newer) with the *Desktop development
  with C++* workload (includes CMake and Ninja). Already there if you built
  the project before.
- **Python 3.10+** (python.org, tick "Add python.exe to PATH").
- **Vulkan SDK** (<https://vulkan.lunarg.com/sdk/home>, default options) for
  the validation step. Without it that one step is skipped and the rest runs.
- Git.

## Run it

In a normal PowerShell window:

```powershell
git clone https://github.com/ilcubo/cg-proj.git   # or, in an old clone: git checkout dev; git pull
cd cg-proj
git checkout dev
powershell -ExecutionPolicy Bypass -File scripts\rtx3050\run-gaps.ps1
```

1. It checks the machine and prints what it found (and anything to fix, in
   yellow or red). Close browsers, Discord, Steam and games; set Windows power
   mode to *Best performance* (and Turbo in Armoury Crate). Press **Enter**.
2. Leave the laptop alone. The last step opens fullscreen windows by itself;
   don't touch the mouse or keyboard.
3. At the end it prints a summary and writes **`rtx3050-gaps-windows.zip`** in
   the `cg-proj` folder. Send that zip back, even if a step says PROBLEM.

If it stops or the laptop restarts, run the same command again: steps that
already finished are skipped. To redo one step: `... run-gaps.ps1 -Only viewer -Force`.

## What it measures

| Step | What | Why |
|---|---|---|
| `build` | debug and release builds of this checkout | the released `v1.0.0` has no selector |
| `tests` | unit tests, GPU selftest | correctness of this build on this GPU |
| `validation` | selftest (also with the shader-access heuristic), 64 steps of every P2G strategy for both kernels, and the viewer resizing/minimizing itself, all with Vulkan validation on | spec: no validation errors (only shown on Iris Xe so far) |
| `check` | GPU vs CPU reference, 2000 steps, both kernels | correctness |
| `beam` | GPU vs CPU at every step of the 500-step cantilever, 8 runs | spec stretch goal (only on Iris Xe so far) |
| `select` | `--strategy select` vs G-link, G-coop 16/32 and S-atom, 6 scenes | selector stretch goal on a GPU with S-atom |
| `viewer` | 1080p fullscreen: 64^3 with S-atom (60 fps goal) and 128^3 = 262,144 particles with G-link and S-atom | viewer stretch goals |

Options: `-Adapter <name part>` (default `3050`), `-Only step1,step2`,
`-Force`, `-NoPause`, `-Out <folder>`.

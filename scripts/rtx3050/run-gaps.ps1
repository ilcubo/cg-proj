<#
.SYNOPSIS
  Runs the RTX 3050 measurements the project still lacks, then zips the results.

.DESCRIPTION
  One command, mostly unattended (about 1 hour; the first build is the longest
  part). From the cg-proj folder, in a normal PowerShell window:

      powershell -ExecutionPolicy Bypass -File scripts\rtx3050\run-gaps.ps1

  What it does, in order (each step is skipped next time once it succeeded,
  so after a crash or a fix just run the same command again):

    build       builds the debug and release versions from this checkout
    tests       unit tests + GPU selftest
    validation  short runs of every P2G strategy, the selftest and the viewer
                with Vulkan validation on (needs the Vulkan SDK)
    check       GPU vs CPU reference, 2000 steps, both kernels
    beam        GPU vs CPU at EVERY step of the 500-step cantilever (8 runs)
    select      benchmark of the --strategy select selector vs fixed strategies
    viewer      fullscreen viewer: 64^3 with S-atom, and 128^3 (262,144 particles)

  At the end it prints a summary and writes rtx3050-gaps-windows.zip next to
  the output folder. Send that zip back.

.PARAMETER Adapter
  Part of the GPU name to use (default "3050", so the NVIDIA GPU is used, not
  the integrated one).

.PARAMETER Only
  Run only these steps, e.g. -Only viewer or -Only check,beam.

.PARAMETER Force
  Run steps again even if they already succeeded.

.PARAMETER NoPause
  Start without waiting for Enter after the machine check.

.PARAMETER Out
  Output folder (default rtx3050-gaps-windows, in the cg-proj folder).
#>
param(
  [string]$Adapter = "3050",
  [string]$Out = "rtx3050-gaps-windows",
  [string[]]$Only = @(),
  [switch]$Force,
  [switch]$NoPause
)

$ErrorActionPreference = 'Stop'
$AllSteps = @('build', 'tests', 'validation', 'check', 'beam', 'select', 'viewer')
# "-Only check,beam" arrives as one string when started with -File: split it.
$Only = @($Only | ForEach-Object { $_ -split ',' } | ForEach-Object { $_.Trim() } | Where-Object { $_ })
foreach ($s in $Only) {
  if (-not ($AllSteps -contains $s)) {
    Write-Host "Unknown step '$s'. Steps: $($AllSteps -join ', ')" -ForegroundColor Red
    exit 1
  }
}

# Run from the repository root, wherever the script was started from.
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location $Root
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$Dbg = Join-Path $Root 'build\debug\ckmpm.exe'
$Rel = Join-Path $Root 'build\release\ckmpm.exe'
$Summary = [System.Collections.ArrayList]@()

# ---------------------------------------------------------------- helpers

function Say([string]$Text, [string]$Color = 'Gray') { Write-Host $Text -ForegroundColor $Color }
function Title([string]$Text) { Write-Host ''; Write-Host "=== $Text ===" -ForegroundColor Cyan }

function Log([string]$Path, [string]$Text) {
  Add-Content -Path $Path -Value $Text -Encoding UTF8
}

# Runs ckmpm (or any program) with output into $Log; kills it after $TimeoutSec.
# Returns the exit code, or 'timeout'.
function Invoke-Logged {
  param([string]$LogFile, [string]$Exe, [string[]]$ArgList, [int]$TimeoutSec = 1800)
  $argString = ($ArgList | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join ' '
  Log $LogFile "> $(Split-Path $Exe -Leaf) $argString"
  $o = "$LogFile.out.tmp"; $e = "$LogFile.err.tmp"
  $p = Start-Process -FilePath $Exe -ArgumentList $argString -NoNewWindow -PassThru `
    -RedirectStandardOutput $o -RedirectStandardError $e
  $null = $p.Handle   # keeps ExitCode readable after exit (PowerShell 5.1 quirk)
  if (-not $p.WaitForExit($TimeoutSec * 1000)) {
    try { $p.Kill() } catch { }
    $code = 'timeout'
  } else {
    $p.WaitForExit()
    $code = $p.ExitCode
  }
  foreach ($f in @($o, $e)) {
    if (Test-Path $f) { Get-Content $f | Add-Content -Path $LogFile -Encoding UTF8; Remove-Item $f }
  }
  Log $LogFile "exit=$code"
  return $code
}

# Runs a command with live output on screen and a copy in $LogFile.
function Invoke-Live {
  param([string]$LogFile, [string]$Exe, [string[]]$ArgList)
  Log $LogFile "> $Exe $($ArgList -join ' ')"
  $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
  try {
    & $Exe @ArgList 2>&1 | ForEach-Object { "$_" } | Tee-Object -Variable lines | Out-Host
    $code = $LASTEXITCODE
  } finally { $ErrorActionPreference = $old }
  if ($lines) { $lines | Add-Content -Path $LogFile -Encoding UTF8 }
  Log $LogFile "exit=$code"
  return $code
}

function Find-Python {
  foreach ($cand in @(@('python'), @('py', '-3'))) {
    $cmd = Get-Command $cand[0] -ErrorAction SilentlyContinue
    if (-not $cmd) { continue }
    $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $rest = @(); if ($cand.Count -gt 1) { $rest = $cand[1..($cand.Count - 1)] }
    $exe = & $cand[0] @rest -c "import sys; print(sys.executable if sys.version_info >= (3, 10) else '')" 2>$null
    $ErrorActionPreference = $old
    if ($LASTEXITCODE -eq 0 -and $exe) { return "$exe".Trim() }
  }
  return $null
}

# Puts MSVC, CMake and Ninja on PATH (like the "Developer PowerShell").
function Import-VsDevEnv {
  if (Get-Command cl.exe -ErrorAction SilentlyContinue) { return $true }
  $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
  if (-not (Test-Path $vswhere)) { return $false }
  $vs = & $vswhere -latest -prerelease -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $vs) { return $false }
  $bat = Join-Path "$vs".Trim() 'Common7\Tools\VsDevCmd.bat'
  $tmp = Join-Path $env:TEMP 'ckmpm-vsdevcmd.cmd'
  Set-Content -Path $tmp -Encoding ASCII -Value "@call `"$bat`" -arch=amd64 -host_arch=amd64 -no_logo >nul`r`n@set"
  $lines = & cmd.exe /c $tmp
  Remove-Item $tmp
  foreach ($l in $lines) {
    if ($l -match '^([^=]+)=(.*)$') {
      try { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] } catch { }
    }
  }
  return [bool](Get-Command cl.exe -ErrorAction SilentlyContinue)
}

function Test-ValidationLayer {
  foreach ($key in @('HKLM:\SOFTWARE\Khronos\Vulkan\ExplicitLayers', 'HKCU:\SOFTWARE\Khronos\Vulkan\ExplicitLayers')) {
    if (Test-Path $key) {
      $names = (Get-Item $key).GetValueNames()
      if ($names | Where-Object { $_ -match 'VkLayer_khronos_validation\.json$' }) { return $true }
    }
  }
  return $false
}

function Want([string]$Step) {
  if ($Only.Count -gt 0 -and -not ($Only -contains $Step)) { return $false }
  if (-not $Force -and (Test-Path (Join-Path $Out ".done-$Step"))) {
    Say "($Step already done; skipped. Use -Force to redo it.)" DarkGray
    [void]$Summary.Add([pscustomobject]@{ Step = $Step; Result = 'done earlier'; Minutes = '' })
    return $false
  }
  return $true
}

function Finish-Step([string]$Step, [bool]$Ok, [System.Diagnostics.Stopwatch]$Clock, [string]$Note = '') {
  $min = [math]::Round($Clock.Elapsed.TotalMinutes, 1)
  if ($Ok) {
    Set-Content -Path (Join-Path $Out ".done-$Step") -Value (Get-Date -Format o)
    Say "$Step finished OK ($min min) $Note" Green
    [void]$Summary.Add([pscustomobject]@{ Step = $Step; Result = "OK $Note"; Minutes = $min })
  } else {
    Say "$Step had a problem ($min min) $Note -- the log is in $Out" Yellow
    [void]$Summary.Add([pscustomobject]@{ Step = $Step; Result = "PROBLEM $Note"; Minutes = $min })
  }
}

# S-atom needs float atomics (the RTX 3050 has them, Intel Iris Xe does not).
$script:SAtom = $null
function Test-SAtom([string]$Exe) {
  if ($null -eq $script:SAtom) {
    $probe = Join-Path $Out 'satom-probe.txt'
    if (Test-Path $probe) { Remove-Item $probe }
    $script:SAtom = (Invoke-Logged $probe $Exe @('--run', '--adapter', $Adapter, '--strategy', 'satom', '--steps', '1')) -eq 0
    if (-not $script:SAtom) { Say '  (this GPU has no float atomics: S-atom runs are skipped)' DarkGray }
  }
  return $script:SAtom
}

function Require-Binary([string]$Path) {
  if (-not (Test-Path $Path)) {
    Say "Missing $Path. Run the build step first (run the script without -Only)." Red
    return $false
  }
  return $true
}

# ---------------------------------------------------------------- preflight

Title 'Checking the machine'
$machine = Join-Path $Out 'machine'
New-Item -ItemType Directory -Force -Path $machine | Out-Null
$problems = @()

if (-not (Test-Path (Join-Path $Root 'src\sim\strategy_select.cpp'))) {
  $problems += 'This checkout is too old (no selector). Run: git checkout dev; git pull'
}
# Win32_Battery BatteryStatus 1, 4, 5 = running on battery; 2, 3, 6-9, 11 = on AC.
$onAC = $true
$battery = Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue
if ($battery | Where-Object { @(1, 4, 5) -contains $_.BatteryStatus }) { $onAC = $false }
$python = Find-Python
if (-not $python) { $problems += 'Python 3.10+ not found (install it from python.org, tick "Add to PATH").' }
$hasLayer = Test-ValidationLayer
$busy = Get-Process -ErrorAction SilentlyContinue |
  Where-Object { $_.ProcessName -match '^(chrome|msedge|firefox|discord|steam|steamwebhelper|obs64|spotify|teams|ms-teams|code)$' } |
  Select-Object -ExpandProperty ProcessName -Unique

$info = @(
  "date (local): $(Get-Date -Format o)",
  "date (UTC):   $((Get-Date).ToUniversalTime().ToString('o'))",
  "commit: $(git rev-parse HEAD) ($(git rev-parse --abbrev-ref HEAD))",
  "adapter filter: $Adapter",
  "on AC: $onAC",
  "power scheme: $(powercfg /getactivescheme)",
  "python: $python",
  "validation layer registered: $hasLayer",
  "apps open that use the GPU or CPU: $($busy -join ', ')"
)
$info += @(git status --short --untracked-files=no | ForEach-Object { "dirty: $_" })
Set-Content -Path (Join-Path $machine 'system.txt') -Value $info -Encoding UTF8
Get-CimInstance Win32_VideoController |
  Format-List Name, DriverVersion, CurrentHorizontalResolution, CurrentVerticalResolution, CurrentRefreshRate |
  Out-String | Set-Content -Path (Join-Path $machine 'gpus.txt') -Encoding UTF8
Get-ComputerInfo -Property OsName, OsVersion, CsManufacturer, CsModel -ErrorAction SilentlyContinue |
  Format-List | Out-String | Add-Content -Path (Join-Path $machine 'system.txt') -Encoding UTF8
if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) {
  nvidia-smi | Set-Content -Path (Join-Path $machine 'nvidia-smi.txt') -Encoding UTF8
}
if (Get-Command vulkaninfo -ErrorAction SilentlyContinue) {
  $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
  vulkaninfo --summary 2>&1 | ForEach-Object { "$_" } | Set-Content -Path (Join-Path $machine 'vulkaninfo.txt') -Encoding UTF8
  $ErrorActionPreference = $old
}

$info | ForEach-Object { Say "  $_" }
if (-not $onAC) { Say '  The charger seems unplugged. Plug it in and keep it in (results on battery are not comparable).' Yellow }
if ($busy) { Say "  Please close these before the benchmarks: $($busy -join ', ')" Yellow }
if (-not $hasLayer) {
  Say '  Vulkan validation layer not found: the "validation" step will be skipped.' Yellow
  Say '  To include it, install the Vulkan SDK (https://vulkan.lunarg.com/sdk/home), then run this again.' Yellow
}
if ($problems.Count -gt 0) {
  foreach ($p in $problems) { Say "  STOP: $p" Red }
  exit 1
}
Say '  Set Windows power mode to "Best performance" (and Turbo/Performance in Armoury Crate),' Yellow
Say '  then leave the laptop alone until the summary appears.' Yellow
if (-not $NoPause) {
  Write-Host ''
  Read-Host 'Press Enter to start (Ctrl+C to stop)' | Out-Null
}

# ---------------------------------------------------------------- build

if (Want 'build') {
  Title 'Step 1/7: build (first time 10-25 min)'
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $log = Join-Path $Out 'build.txt'
  $ok = Import-VsDevEnv
  if (-not $ok) {
    Say 'Could not find the C++ compiler. Install "Visual Studio Build Tools" with the' Red
    Say '"Desktop development with C++" workload, then run this again.' Red
  } elseif (-not (Get-Command cmake -ErrorAction SilentlyContinue) -or -not (Get-Command ninja -ErrorAction SilentlyContinue)) {
    Say 'CMake or Ninja missing: add "C++ CMake tools for Windows" in the Visual Studio Installer.' Red
    $ok = $false
  } else {
    foreach ($preset in @('debug', 'release')) {
      if ($ok) { $ok = (Invoke-Live $log 'cmake' @('--preset', $preset)) -eq 0 }
      if ($ok) { $ok = (Invoke-Live $log 'cmake' @('--build', '--preset', $preset)) -eq 0 }
    }
    if (-not $ok) { Say 'Build failed. If it mentions an old cache, delete the build folder and run again.' Red }
  }
  Finish-Step 'build' $ok $clock
  if (-not $ok) { exit 1 }
}

# ---------------------------------------------------------------- tests

if ((Want 'tests') -and (Require-Binary $Rel)) {
  Title 'Step 2/7: unit tests and selftest (~2 min)'
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $dir = Join-Path $Out 'checks'; New-Item -ItemType Directory -Force -Path $dir | Out-Null
  Import-VsDevEnv | Out-Null
  $c1 = Invoke-Live (Join-Path $dir 'ctest.txt') 'ctest' @('--preset', 'debug', '--output-on-failure')
  $c2 = Invoke-Logged (Join-Path $dir 'selftest.txt') $Rel @('--selftest', '--adapter', $Adapter)
  if ($c2 -eq 3) { Say "No GPU matched '$Adapter'. Check the name in machine\gpus.txt." Red }
  Finish-Step 'tests' (($c1 -eq 0) -and ($c2 -eq 0)) $clock "(ctest exit $c1, selftest exit $c2)"
}

# ---------------------------------------------------------------- validation

if (Want 'validation') {
  if (-not $hasLayer) {
    Say 'Step 3/7: validation skipped (no Vulkan SDK).' Yellow
    [void]$Summary.Add([pscustomobject]@{ Step = 'validation'; Result = 'SKIPPED (install Vulkan SDK)'; Minutes = '' })
  } elseif (Require-Binary $Dbg) {
    Title 'Step 3/7: Vulkan validation on (~5 min; a window opens and resizes itself)'
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    $dir = Join-Path $Out 'validation'; New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $bad = @()
    $common = @('--require-validation', '--adapter', $Adapter)
    if ((Invoke-Logged (Join-Path $dir 'selftest.txt') $Dbg (@('--selftest') + $common)) -ne 0) { $bad += 'selftest' }
    $env:VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC = '1'
    if ((Invoke-Logged (Join-Path $dir 'selftest-shader-heuristic.txt') $Dbg (@('--selftest') + $common)) -ne 0) { $bad += 'selftest-heuristic' }
    Remove-Item Env:\VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC
    $runStrategies = @('glink', 'gcoop', 'gcser', 'select')
    $viewStrategies = @('glink')
    if (Test-SAtom $Dbg) { $runStrategies += 'satom'; $viewStrategies += 'satom' }
    foreach ($k in @('q', 'ck')) {
      foreach ($s in $runStrategies) {
        $name = "run-clustered-$k-$s"
        Say "  $name"
        $code = Invoke-Logged (Join-Path $dir "$name.txt") $Dbg (@('--run', '--scene', 'clustered', '--cells', '32', '--kernel', $k, '--strategy', $s, '--steps', '64') + $common)
        if ($code -ne 0) { $bad += $name }
      }
      foreach ($s in $viewStrategies) {
        $name = "viewer-$k-$s"
        Say "  $name (window)"
        $code = Invoke-Logged (Join-Path $dir "$name.txt") $Dbg (@('--exercise-window', '--frames', '120', '--scene', 'clustered', '--kernel', $k, '--strategy', $s) + $common) 600
        if ($code -ne 0) { $bad += $name }
      }
    }
    Finish-Step 'validation' ($bad.Count -eq 0) $clock ($(if ($bad) { "failed: $($bad -join ', ')" } else { '' }))
  }
}

# ---------------------------------------------------------------- check

if ((Want 'check') -and (Require-Binary $Rel)) {
  Title 'Step 4/7: GPU vs CPU, 2000 steps (~3 min)'
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $dir = Join-Path $Out 'checks'; New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $bad = @()
  foreach ($k in @('q', 'ck')) {
    $f = Join-Path $dir "check-$k.txt"
    if (Test-Path $f) { Remove-Item $f }
    if ((Invoke-Logged $f $Rel @('--run', '--adapter', $Adapter, '--kernel', $k, '--steps', '2000', '--check-every', '50')) -ne 0) { $bad += $k }
  }
  Finish-Step 'check' ($bad.Count -eq 0) $clock ($(if ($bad) { "failed: $($bad -join ', ')" } else { '' }))
}

# ---------------------------------------------------------------- beam

if ((Want 'beam') -and (Require-Binary $Rel)) {
  Title 'Step 5/7: every-step cantilever check, 8 runs (~10 min)'
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $dir = Join-Path $Out 'beam'; New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $bad = @()
  foreach ($sc in @('cantilever', 'cantilever-small')) {
    foreach ($k in @('q', 'ck')) {
      foreach ($c in @('32', '64')) {
        $name = "beam-$sc-$k-$c"
        Say "  $name"
        $f = Join-Path $dir "$name.txt"
        if (Test-Path $f) { Remove-Item $f }
        $code = Invoke-Logged $f $Rel @('--run', '--adapter', $Adapter, '--scene', $sc, '--kernel', $k, '--cells', $c, '--steps', '500', '--check-every', '1', '--no-pass-timers') 3600
        if ($code -ne 0) { $bad += $name }
      }
    }
  }
  Finish-Step 'beam' ($bad.Count -eq 0) $clock ($(if ($bad) { "failed: $($bad -join ', ')" } else { '' }))
}

# ---------------------------------------------------------------- select

if ((Want 'select') -and (Require-Binary $Rel)) {
  Title 'Step 6/7: selector benchmark (~20-30 min, do not use the laptop)'
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $dir = Join-Path $Out 'select'
  if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
  $env:PYTHONUNBUFFERED = '1'
  # run_bench.py probes S-atom itself and skips it where unsupported.
  $code = Invoke-Live (Join-Path $Out 'select.log') $python @(
    'scripts\bench\run_bench.py', '--binary', $Rel, '--adapter', $Adapter, '--out-dir', $dir,
    '--blocks', '5', '--warmup', '32', '--min-gpu-ms', '500',
    '--cases', 'block:32', 'uniform:32', 'clustered:32', 'jelly:32', 'uniform:64', 'clustered:64',
    '--strategies', 'glink', 'gcoop16', 'gcoop', 'satom', 'select')
  Finish-Step 'select' ($code -eq 0) $clock
}

# ---------------------------------------------------------------- viewer

if ((Want 'viewer') -and (Require-Binary $Rel)) {
  Title 'Step 7/7: fullscreen viewer, up to 14 runs (~10 min; do not touch mouse or keyboard)'
  for ($i = 10; $i -gt 0; $i--) { Write-Host -NoNewline "$i "; Start-Sleep 1 }
  Write-Host ''
  $clock = [System.Diagnostics.Stopwatch]::StartNew()
  $f = Join-Path $Out 'viewer.txt'
  if (Test-Path $f) { Remove-Item $f }
  # 64^3 with S-atom (the RTX 3050's fastest strategy there), 128^3 with both.
  $best = 'glink'; $all128 = @('glink')
  if (Test-SAtom $Rel) { $best = 'satom'; $all128 += 'satom' }
  $runs = @()
  foreach ($s in @('uniform', 'clustered', 'jelly')) { foreach ($k in @('q', 'ck')) { $runs += , @('64', $s, $k, $best) } }
  foreach ($s in @('uniform', 'clustered')) { foreach ($k in @('q', 'ck')) { foreach ($st in $all128) { $runs += , @('128', $s, $k, $st) } } }
  $bad = @()
  foreach ($r in $runs) {
    $name = "$($r[1])@$($r[0]) $($r[2]) $($r[3])"
    Say "  $name"
    Log $f "== $name"
    $code = Invoke-Logged $f $Rel @('--adapter', $Adapter, '--fullscreen', '--frames', '300', '--cells', $r[0], '--scene', $r[1], '--kernel', $r[2], '--strategy', $r[3]) 600
    if ($code -ne 0) { $bad += $name }
  }
  $extents = @(Select-String -Path $f -Pattern 'swapchain extent: 1920x1080').Count
  Finish-Step 'viewer' ($bad.Count -eq 0) $clock "($extents of $($runs.Count) runs at 1920x1080$(if ($bad) { '; failed: ' + ($bad -join ', ') }))"
}

# ---------------------------------------------------------------- summary + zip

Title 'Summary'
$Summary | Format-Table -AutoSize -Wrap | Out-String | Tee-Object -Variable table | Out-Host
Add-Content -Path (Join-Path $Out 'summary.txt') -Encoding UTF8 -Value "--- $(Get-Date -Format o)`r`n$table"

$zip = "$Out.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $Out '*') -DestinationPath $zip
Say "Results zipped to: $zip" Green
Say 'Send that zip back. If a step shows PROBLEM, send it anyway (the logs say why).' Green

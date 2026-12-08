#!/usr/bin/env bash
# Usage: matrix.sh <tag> <reps> <scene> <cells> <kernel> <fixed-strategy args...>
# Runs each config in CONFIGS once per rep, alternating; prints a table.
set -u
cd "$(dirname "$0")/.."
tag=$1 reps=$2 scene=$3 cells=$4 kernel=$5; shift 5
fixed=("$@")
exe=build/release/ckmpm.exe
out=diag-select/$tag
mkdir -p "$out"
base=(--run --adapter "${ADAPTER:-3050}" --scene "$scene" --cells "$cells" --kernel "$kernel"
      --steps "${STEPS:-752}" --warmup 32 --no-pass-timers)
# name|env|strategy-args ("SEL" = --strategy select)
CONFIGS=${CONFIGS:-"fixed||FIX
select||SEL
dummies5_freed|CKMPM_DIAG_DUMMIES=5|FIX
dummies5_kept|CKMPM_DIAG_DUMMIES=5 CKMPM_DIAG_KEEP=1|FIX
dedicated|CKMPM_DIAG_DEDICATED=1|FIX
align256|CKMPM_DIAG_ALIGN=256|FIX
align64k|CKMPM_DIAG_ALIGN=65536|FIX
align2m|CKMPM_DIAG_ALIGN=2097152|FIX
select_dedicated|CKMPM_DIAG_DEDICATED=1|SEL"}
for r in $(seq 1 "$reps"); do
  while IFS='|' read -r name envs strat; do
    [ -z "$name" ] && continue
    if [ "$strat" = SEL ]; then sargs=(--strategy select); else sargs=("${fixed[@]}"); fi
    env $envs "$exe" "${base[@]}" "${sargs[@]}" --bench "$out/${name}_$r.json" \
      > "$out/${name}_$r.log" 2>&1
  done <<< "$CONFIGS"
done
python -I - "$out" <<'EOF'
import json, sys, glob, os, re, statistics
rows = {}
for f in sorted(glob.glob(os.path.join(sys.argv[1], "*.json"))):
    name, rep = re.match(r"(.*)_(\d+)\.json", os.path.basename(f)).groups()
    rows.setdefault(name, []).append(json.load(open(f))["ms_per_substep"])
fx = statistics.median(rows.get("fixed", [float("nan")]))
print(f"| config | runs (ms/substep) | median | / fixed |")
print("|---|---|---|---|")
for name, v in rows.items():
    m = statistics.median(v)
    print(f"| {name} | {', '.join(f'{x:.3f}' for x in v)} | {m:.3f} | {m/fx:.3f} |")
EOF

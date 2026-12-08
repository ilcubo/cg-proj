#!/usr/bin/env bash
set -euo pipefail

video_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_dir="$(cd -- "$video_dir/../.." && pwd)"
out_dir="$video_dir/out"
binary="${CKMPM_BIN:-$repo_dir/build/release/ckmpm}"
if [[ "$binary" != /* ]]; then
  binary="$PWD/$binary"
fi
if [[ ! -x "$binary" || ! -f "$binary" ]]; then
  printf 'ckmpm executable missing: %s\nSet CKMPM_BIN to an existing release binary.\n' "$binary" >&2
  exit 1
fi

for cmd in ffmpeg rsvg-convert fc-match; do
  if ! command -v "$cmd" >/dev/null; then
    printf 'Required command not found: %s\n' "$cmd" >&2
    exit 1
  fi
done
font="$(fc-match -f '%{file}' 'sans-serif:style=Bold')"
if [[ ! -f "$font" || ! -r "$font" ]]; then
  printf 'No readable system sans-serif font found for ffmpeg drawtext.\n' >&2
  exit 1
fi
filters="$(ffmpeg -hide_banner -filters)"
if [[ "$filters" != *" drawtext "* ]]; then
  printf 'This ffmpeg build needs the drawtext filter.\n' >&2
  exit 1
fi

temp_dir="$(mktemp -d /tmp/ckmpm-video.XXXXXXXX)"
trap 'rm -rf -- "$temp_dir"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
cd -- "$temp_dir"
# Relative paths inside the filter graphs keep punctuation in parent paths harmless.
ln -s -- "$font" font
mkdir -p frames/q frames/ck
fps=30
canvas=1920x1080

for kernel in q ck; do
  printf 'Recording jelly (%s)\n' "$kernel"
  "$binary" --run --scene jelly --kernel "$kernel" --strategy glink --cells 64 \
    --steps 5000 --no-pass-timers --record "frames/$kernel" \
    --record-fps "$fps" --record-size 960x540 >"record-$kernel.log" 2>&1 ||
    {
      cat -- "record-$kernel.log" >&2
      exit 1
    }
done

for figure in pipeline time-ratio pass-breakdown cantilever-error; do
  rsvg-convert --keep-aspect-ratio --width 1700 --height 710 \
    "$repo_dir/deliverables/figures/$figure.svg" --output "$figure.png"
done

encode() {
  local id=$1 duration=$2
  shift 2
  printf 'Encoding %s (%ss)\n' "$id" "$duration"
  ffmpeg -hide_banner -loglevel error -nostdin "$@" \
    -t "$duration" -r "$fps" -an -c:v libx264 -preset fast -crf 19 \
    -pix_fmt yuv420p "$id.mp4"
}

card() {
  local id=$1 duration=$2 kicker=$3 headline=$4 context=$5 sources=$6
  printf '%s\n' "$kicker" > kicker.txt
  printf '%s\n' "$headline" > headline.txt
  printf '%s\n' "$context" > context.txt
  printf '%s\n' "$sources" > sources.txt
  local typography="fontfile=font:expansion=none"
  local layout="drawbox=x=112:y=265:w=112:h=8:color=0xffad66:t=fill"
  layout+=",drawtext=$typography:textfile=kicker.txt:fontsize=36:fontcolor=0xaec5dc:x=112:y=305"
  layout+=",drawtext=$typography:textfile=headline.txt:fontsize=76:fontcolor=white:x=112:y=400:line_spacing=14"
  layout+=",drawtext=$typography:textfile=context.txt:fontsize=38:fontcolor=0xe1eaf5:x=112:y=646:line_spacing=10"
  layout+=",drawtext=$typography:textfile=sources.txt:fontsize=25:fontcolor=0xaec5dc:x=112:y=988"
  encode "$id" "$duration" -f lavfi -i "color=c=0x15243a:s=$canvas:r=$fps" -vf "$layout"
}

chart() {
  local id=$1 duration=$2 figure=$3 title=$4 context=$5 sources=$6
  printf '%s\n' "$title" > title.txt
  printf '%s\n' "$context" > context.txt
  printf '%s\n' "$sources" > sources.txt
  local typography="fontfile=font:expansion=none"
  local layout="format=rgb24,pad=1920:1080:(ow-iw)/2:165:color=white"
  layout+=",drawtext=$typography:textfile=title.txt:fontsize=58:fontcolor=0x15243a:x=112:y=58"
  layout+=",drawtext=$typography:textfile=context.txt:fontsize=35:fontcolor=0x22354f:x=112:y=916"
  layout+=",drawtext=$typography:textfile=sources.txt:fontsize=23:fontcolor=0x475569:x=112:y=992"
  encode "$id" "$duration" -loop 1 -framerate "$fps" -i "$figure.png" -vf "$layout"
}

jelly() {
  local id=$1 duration=$2
  local track="scale=896:504,setsar=1,setpts=4*PTS,fps=$fps,tpad=stop_mode=clone:stop_duration=$duration"
  local graph="[0:v]$track[q];[1:v]$track[ck];[q][ck]hstack,format=rgb24"
  graph+=",pad=1920:1080:64:283:color=0x15243a"
  local typography="fontfile=font:expansion=none"
  graph+=",drawtext=$typography:text='A jelly drop under gravity':fontsize=64:fontcolor=white:x=64:y=78"
  graph+=",drawtext=$typography:text='Q  Quadratic MLS-MPM':fontsize=38:fontcolor=0x9bc4ff:x=64:y=217"
  graph+=",drawtext=$typography:text='CK  Compact-kernel MPM':fontsize=38:fontcolor=0xffad66:x=982:y=217"
  graph+=",drawtext=$typography:text='Jelly | 64³ | G-link | slowed playback':fontsize=35:fontcolor=white:x=64:y=854"
  graph+=",drawtext=$typography:text='Claim VIEW-I-GL-JELLY-64-Q-GLINK (setup)':fontsize=24:fontcolor=0xaec5dc:x=64:y=982"
  encode "$id" "$duration" \
    -framerate "$fps" -i 'frames/q/frame_%05d.ppm' \
    -framerate "$fps" -i 'frames/ck/frame_%05d.ppm' \
    -filter_complex_threads 1 -filter_complex "$graph"
}

# Long cut
card long-title 6 'VULKAN COMPUTE' 'CK-MPM on laptop GPUs' \
  'How much time does it save, and what happens to accuracy?' ''
jelly long-jelly 12
chart long-pipeline 10 pipeline 'Particle and grid updates on the GPU' \
  'Q transfers through 27 nodes. CK uses 16 across two grids.' \
  'Claims KERNEL, PIPE, RDC-Q, RDC-CK'
chart long-speed 11 time-ratio 'CK vs Q | Same strategy vs best plain strategy' \
  'G-link: CK faster 15/16 | Best plain: CK wins small/clustered, Q wins uniform & Iris 128³' \
  'Claims T-I-*, T-R-*, BEST-I-*, BEST-R-* (figure IDs in storyboard)'
chart long-profile 10 pass-breakdown 'Lower P2G cost, higher grid cost' \
  'RTX 3050 Laptop Windows, clustered 64³ G-link | P2G 1.9684 to 1.1842 ms/substep' \
  'Claims PASS-R-C64-Q, PASS-R-C64-CK (figure IDs in storyboard)'
chart long-beam 12 cantilever-error 'CK reduces beam tip error under refinement' \
  '64³ | Q +12.4%, CK +3.8% | Iris Xe Linux, cantilever-small, G-link' \
  'Claims ACC-REF, ACC-32, ACC-64, ACC-128'
card long-energy 8 'FIRST IMPACT · JELLY' 'CK loses more energy on impact' \
  $'Q 10.3%   CK 15.4%\nIris Xe Linux | 64³ | G-link' 'Claim ENERGY-IMPACT-JELLY'
card long-limit 8 'WHERE Q OVERTAKES CK' 'Uniform grids & Iris 128³' \
  $'RTX uniform 128³ G-link: CK +6.3% slower\nBest plain: Q/CK 0.63× (Iris uniform 128³), 0.74× (RTX uniform 64³)' \
  'Claims T-R-U128, BEST-I-U128, BEST-R-U64'
card long-select 8 'P2G STRATEGY SELECTOR' 'Within 5% in 10/12 Iris & 12/16 RTX cases' \
  $'Break-even: 2,847–22,881 (Iris Xe) and\n3,904–15,608 (RTX 3050) GPU substeps' \
  'Claims SELECT-I-TTY, SELECT-R, BREAK-I-TTY, BREAK-R'
card long-end 5 'CK-MPM' $'Speed and accuracy depend\non the workload' \
  'Measurements and run commands in the project repository.' ''

# Short cut
jelly short-jelly 5
card short-speed 6 'COMPLETED GPU TIME · 64³' 'G-link: CK 13–34% faster' \
  $'Best plain: CK wins clustered (1.12–1.27×)\nQ wins uniform (0.74–0.93×) | Iris Xe & RTX 3050' \
  'Claims T-I-U64, T-I-C64, T-R-U64, T-R-C64, BEST-I-C64, BEST-R-U64'
card short-beam 6 'CANTILEVER TIP ERROR' 'Q +12.4%   CK +3.8%' \
  'Iris Xe Linux | Cantilever-small | 64³ | G-link' 'Claim ACC-64'
card short-impact 6 'JELLY FIRST-IMPACT ENERGY LOSS' 'Q 10.3%   CK 15.4%' \
  'Iris Xe Linux | Jelly | 64³ | G-link' 'Claim ENERGY-IMPACT-JELLY'
card short-limit 5 'FINE-GRID LIMIT' 'Q overtakes CK on uniform 128³' \
  $'RTX uniform 128³ G-link: CK +6.3% slower\nIris uniform 128³ best plain: Q/CK 0.63×' \
  'Claims T-R-U128, BEST-I-U128'
card short-end 2 'CK-MPM' 'Speed and accuracy by workload' \
  '' ''

concat() {
  local output=$1
  shift
  local shot
  for shot in "$@"; do
    printf "file '%s.mp4'\n" "$shot"
  done > concat.txt
  ffmpeg -hide_banner -loglevel error -nostdin -f concat -safe 1 -i concat.txt \
    -c copy -movflags +faststart "$output"
}

concat ckmpm-90s.mp4 long-title long-jelly long-pipeline long-speed long-profile \
  long-beam long-energy long-limit long-select long-end
concat ckmpm-30s.mp4 short-jelly short-speed short-beam short-impact short-limit short-end
mkdir -p -- "$out_dir"
mv -f -- ckmpm-90s.mp4 ckmpm-30s.mp4 "$out_dir/"
printf 'Wrote %s and %s\n' "$out_dir/ckmpm-90s.mp4" "$out_dir/ckmpm-30s.mp4"

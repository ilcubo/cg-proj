#!/usr/bin/env bash
# Captures one viewer frame with RenderDoc and lists its passes.
#
# Usage: scripts/renderdoc/capture.sh OUT_DIR [ckmpm viewer args...]
#   e.g. scripts/renderdoc/capture.sh captures --cells 32 --scene clustered --kernel ck
# Needs renderdoccmd and qrenderdoc (Arch: renderdoc). RenderDoc has no
# Wayland support, so the viewer runs through XWayland (SDL_VIDEODRIVER=x11).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(mkdir -p "$1" && cd "$1" && pwd)"; shift
BIN="$ROOT/build/release/ckmpm"

SDL_VIDEODRIVER=x11 renderdoccmd capture -w -c "$OUT/ckmpm" "$BIN" --frames 900 "$@" \
  > "$OUT/viewer.log" 2>&1 &
APP=$!
sleep 5
RDC_LOG="$OUT/capture.log" QT_QPA_PLATFORM=xcb \
  timeout 90 qrenderdoc --python "$ROOT/scripts/renderdoc/trigger_capture.py" >/dev/null 2>&1 || true
wait "$APP" || true
RDC="$(awk '/^capture /{print $2}' "$OUT/capture.log")"
if [[ -z "$RDC" ]]; then echo "no capture taken; see $OUT/capture.log" >&2; exit 1; fi
RDC_FILE="$RDC" RDC_OUT="$OUT/actions.txt" QT_QPA_PLATFORM=xcb \
  timeout 120 qrenderdoc --python "$ROOT/scripts/renderdoc/list_actions.py" >/dev/null 2>&1 || true
echo "capture: $RDC"
sed -n '/# per label/,$p' "$OUT/actions.txt"

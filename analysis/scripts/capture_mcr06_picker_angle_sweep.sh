#!/usr/bin/env bash
set -euo pipefail

usage() {
  printf 'Usage: %s MODEL_INDEX VARIANT_INDEX analysis/raw/OUTPUT_DIR [--culling]\n' "$0" >&2
  exit 2
}

fail() {
  printf 'capture_mcr06_picker_angle_sweep: %s\n' "$1" >&2
  exit 1
}

[[ $# -eq 3 || $# -eq 4 ]] || usage
MODEL_INDEX="$1"
VARIANT_INDEX="$2"
OUTPUT_DIR="$3"
CULLING=0
if [[ $# -eq 4 ]]; then
  [[ "$4" == '--culling' ]] || fail 'the only optional argument is --culling'
  CULLING=1
fi
[[ "$MODEL_INDEX" =~ ^[0-7]$ ]] || fail 'model index must be between 0 and 7'
[[ "$VARIANT_INDEX" =~ ^([0-9]|1[0-2])$ ]] || fail 'variant index must be between 0 and 12'

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
REPO_ROOT="$(cd -- "$SCRIPT_DIR/../.." && pwd -P)"
VIEWER="$REPO_ROOT/build/dev/mcr_vehicle_viewer"
DAT="$REPO_ROOT/extracted/asphalt-duell/datfile.dat"
EXE="$REPO_ROOT/original/asphalt-duell/AsphaltDuell.exe"
CAPTURE_SCRIPT="$SCRIPT_DIR/capture_mcr06_picker_angle_sweep.py"

[[ -x "$VIEWER" ]] || fail "build the development viewer first: $VIEWER"
[[ -f "$DAT" && -f "$EXE" ]] || fail 'canonical local DAT and EXE are required'
command -v xvfb-run >/dev/null || fail 'xvfb-run is required'
command -v timeout >/dev/null || fail 'timeout is required'
command -v sha256sum >/dev/null || fail 'sha256sum is required'
command -v python3 >/dev/null || fail 'python3 is required'

EXPECTED_EXE_SHA256=75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af
EXPECTED_DAT_SHA256=0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4
printf '%s  %s\n' "$EXPECTED_EXE_SHA256" "$EXE" | sha256sum --check --status - || \
  fail 'canonical executable hash mismatch'
printf '%s  %s\n' "$EXPECTED_DAT_SHA256" "$DAT" | sha256sum --check --status - || \
  fail 'canonical DAT hash mismatch'

case "$OUTPUT_DIR" in
  /*) ;;
  *) OUTPUT_DIR="$REPO_ROOT/$OUTPUT_DIR" ;;
esac
OUTPUT_DIR="$(realpath -m -- "$OUTPUT_DIR")"
case "$OUTPUT_DIR" in
  "$REPO_ROOT"/analysis/raw/*) ;;
  *) fail 'output must be stored under ignored analysis/raw/' ;;
esac
[[ ! -e "$OUTPUT_DIR" ]] || fail "output directory already exists: $OUTPUT_DIR"
mkdir -p -- "$OUTPUT_DIR"

env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY timeout \
  --signal=TERM --kill-after=3s 180s xvfb-run -a \
  -s '-screen 0 1280x1024x24' bash -c '
    set -euo pipefail
    repo="$1"
    viewer="$2"
    dat="$3"
    exe="$4"
    model="$5"
    variant="$6"
    output="$7"
    capture_script="$8"
    culling="$9"
    cd "$repo"
    export SDL_VIDEODRIVER=x11
    export MCR06_PRIVATE_XVFB=1
    "$viewer" --dat "$dat" --exe "$exe" --native-picker-camera \
      --integer-scanline-preview >"$output/viewer.log" 2>&1 &
    viewer_pid=$!
    cleanup() {
      kill "$viewer_pid" 2>/dev/null || true
      wait "$viewer_pid" 2>/dev/null || true
    }
    trap cleanup EXIT INT TERM
    sleep 2
    culling_args=()
    if [[ "$culling" == '1' ]]; then culling_args+=(--culling); fi
    python3 "$capture_script" --model "$model" --variant "$variant" \
      --output-dir "$output" --exe "$exe" --dat "$dat" \
      "${culling_args[@]}"
  ' _ "$REPO_ROOT" "$VIEWER" "$DAT" "$EXE" "$MODEL_INDEX" \
  "$VARIANT_INDEX" "$OUTPUT_DIR" "$CAPTURE_SCRIPT" "$CULLING"

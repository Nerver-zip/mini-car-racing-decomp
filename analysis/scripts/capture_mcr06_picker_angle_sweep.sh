#!/usr/bin/env bash
set -euo pipefail

usage() {
  printf 'Usage: %s MODEL_INDEX VARIANT_INDEX analysis/raw/OUTPUT_DIR [--culling] [--focus-center EVEN_DEGREES] [--focus-radius EVEN_DEGREES] [--native-picker-angle-offset SIGNED_DEGREES]\n' "$0" >&2
  exit 2
}

fail() {
  printf 'capture_mcr06_picker_angle_sweep: %s\n' "$1" >&2
  exit 1
}

[[ $# -ge 3 ]] || usage
MODEL_INDEX="$1"
VARIANT_INDEX="$2"
OUTPUT_DIR="$3"
CULLING=0
[[ "$MODEL_INDEX" =~ ^[0-7]$ ]] || fail 'model index must be between 0 and 7'
[[ "$VARIANT_INDEX" =~ ^([0-9]|1[0-2])$ ]] || fail 'variant index must be between 0 and 12'
FOCUS_CENTER=
FOCUS_RADIUS=10
NATIVE_PICKER_ANGLE_OFFSET=0
OFFSET_SET=0
shift 3
while [[ $# -gt 0 ]]; do
  case "$1" in
    --culling)
      [[ "$CULLING" == 0 ]] || fail '--culling may be supplied once'
      CULLING=1
      shift
      ;;
    --focus-center)
      [[ $# -ge 2 && -z "$FOCUS_CENTER" ]] || fail '--focus-center requires one value and may be supplied once'
      FOCUS_CENTER="$2"
      [[ "$FOCUS_CENTER" =~ ^(0|[1-9][0-9]{0,2})$ ]] || fail 'focus center must be a nonnegative integer'
      (( FOCUS_CENTER <= 358 && FOCUS_CENTER % 2 == 0 )) || fail 'focus center must be an even angle from 0 through 358'
      shift 2
      ;;
    --focus-radius)
      [[ $# -ge 2 ]] || fail '--focus-radius requires one value'
      FOCUS_RADIUS="$2"
      [[ "$FOCUS_RADIUS" =~ ^([1-9][0-9]{0,2})$ ]] || fail 'focus radius must be a positive integer'
      (( FOCUS_RADIUS <= 120 && FOCUS_RADIUS % 2 == 0 )) || fail 'focus radius must be an even number no greater than 120'
      shift 2
      ;;
    --native-picker-angle-offset)
      [[ $# -ge 2 && "$OFFSET_SET" == 0 ]] || fail '--native-picker-angle-offset requires one value and may be supplied once'
      NATIVE_PICKER_ANGLE_OFFSET="$2"
      [[ "$NATIVE_PICKER_ANGLE_OFFSET" =~ ^-?(0|[1-9][0-9]{0,2})$ ]] || fail 'native picker angle offset must be an integer from -180 through 180'
      (( NATIVE_PICKER_ANGLE_OFFSET >= -180 && NATIVE_PICKER_ANGLE_OFFSET <= 180 )) || fail 'native picker angle offset must be from -180 through 180'
      OFFSET_SET=1
      shift 2
      ;;
    *) usage ;;
  esac
done
if [[ -n "$FOCUS_CENTER" ]]; then
  (( FOCUS_CENTER - FOCUS_RADIUS >= 0 && FOCUS_CENTER + FOCUS_RADIUS < 360 )) || \
    fail 'focused angle window must stay within 0 through 358 degrees'
elif [[ "$FOCUS_RADIUS" != 10 ]]; then
  fail '--focus-radius requires --focus-center'
fi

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
    focus_center="${10}"
    focus_radius="${11}"
    picker_angle_offset="${12}"
    cd "$repo"
    export SDL_VIDEODRIVER=x11
    export MCR06_PRIVATE_XVFB=1
    "$viewer" --dat "$dat" --exe "$exe" --native-picker-camera \
      --integer-scanline-preview --native-picker-angle-offset "$picker_angle_offset" \
      >"$output/viewer.log" 2>&1 &
    viewer_pid=$!
    cleanup() {
      kill "$viewer_pid" 2>/dev/null || true
      wait "$viewer_pid" 2>/dev/null || true
    }
    trap cleanup EXIT INT TERM
    sleep 2
    culling_args=()
    if [[ "$culling" == '1' ]]; then culling_args+=(--culling); fi
    focus_args=()
    if [[ -n "$focus_center" ]]; then
      focus_args+=(--focus-center "$focus_center" --focus-radius "$focus_radius")
    fi
    python3 "$capture_script" --model "$model" --variant "$variant" \
      --output-dir "$output" --exe "$exe" --dat "$dat" \
      --native-picker-angle-offset "$picker_angle_offset" \
      "${culling_args[@]}" "${focus_args[@]}"
  ' _ "$REPO_ROOT" "$VIEWER" "$DAT" "$EXE" "$MODEL_INDEX" \
  "$VARIANT_INDEX" "$OUTPUT_DIR" "$CAPTURE_SCRIPT" "$CULLING" \
  "$FOCUS_CENTER" "$FOCUS_RADIUS" "$NATIVE_PICKER_ANGLE_OFFSET"

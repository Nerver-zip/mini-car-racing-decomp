#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
readonly ISO_IMAGE="$REPO_ROOT/original/asphalt-duell/Asphalt Duell.iso"
readonly EXECUTABLE="$REPO_ROOT/original/asphalt-duell/AsphaltDuell.exe"
readonly EXTRACTED_DAT="$REPO_ROOT/extracted/asphalt-duell/datfile.dat"
readonly EXTRACTED_LAUNCHER="$REPO_ROOT/extracted/asphalt-duell/StartUp.exe"
WINE_PREFIX="$REPO_ROOT/analysis/raw/wine-mcr03"
readonly RUN_ROOT="$REPO_ROOT/analysis/raw/runtime-traces/mcr03/followup"
readonly QA_SHIM_DLL="$REPO_ROOT/analysis/raw/qa-harness/bin/dinput.dll"
readonly EXPECTED_ISO_SHA256="13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee"
readonly EXPECTED_EXE_SHA256="75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
readonly EXPECTED_DAT_SHA256="0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
readonly EXPECTED_LAUNCHER_SHA256="710d228bef1c5e6b2273d5526754fff62986f35fc8a1386695205f6852b3355e"
# --native-directplay only: DirectPlay files shipped on the canonical media,
# installed into a separate ignored prefix. Never committed or downloaded.
readonly NATIVE_DPLAY_PREFIX="$REPO_ROOT/analysis/raw/wine-mcr03-dplay"
readonly -a NATIVE_DPLAY_FILES=(
  "dplayx.dll:230a761372d6974d144aac75f77a01ee4aa970647221e8dd4b2c88d9331f692d"
  "dplay.dll:7f3978149dd401c33ab0cf34bf776d794005dccf8307cce5006710976c6df545"
  "dpwsockx.dll:bb0c9be765fe037874514a2c18b39ae56ada288c09eceafac8fb9bac6d081977"
  "dplaysvr.exe:5b1a5758c65a09ffbb1aa594e56b3e9c72cc904398a4d37cf1147961a3f4154c"
)

usage() {
  printf 'Usage: %s [--display-mode headless|host] [--launcher] [--smoke-only] [--native-directplay] [--drive] [--paired-capture screens|inputs|objectives|delivery] [--paired-seats 11] [--paired-split-displays] [--skip-trailer-after SECONDS] [--qa-shim-config PATH] [--qa-io-dir DIR] [--click-after SECONDS X Y]... [--qa-click-on CHANNEL BYTES DELAY_MS X Y]... [--qa-trace-bpf] [--click-gated SECONDS X Y REFERENCE|@visible TIMEOUT]... [--move-after SECONDS X Y]... [--key-hold-after SECONDS KEY MILLISECONDS]... [--win32-key-hold-after SECONDS KEY MILLISECONDS]... [--key-hold-after-race-start AFTER_SECONDS MAX_WAIT_SECONDS KEY MILLISECONDS]... [--win32-key-hold-after-race-start AFTER_SECONDS MAX_WAIT_SECONDS KEY MILLISECONDS]... [--trace-map-call-after-race-start AFTER_SECONDS MAX_WAIT_SECONDS]... [--trace-map-call-after-active-race AFTER_SECONDS MAX_WAIT_SECONDS]... [--trace-selector-state-after SECONDS ROW SLOT]... [--trace-course-environment-before-race AFTER_SECONDS MAX_WAIT_SECONDS]... [--trace-course-point-query-before-race AFTER_SECONDS MAX_WAIT_SECONDS]... [--trace-course-environment-after-active-race AFTER_SECONDS MAX_WAIT_SECONDS]... [--trace-map-loader-after SECONDS]... [--trace-mcr10-seed-boundary-after SECONDS] [--capture-at SECONDS]... [--capture-burst-after SECONDS COUNT INTERVAL_MS]... /path/to/read-only/ISO/mount\n' "$0" >&2
}

fail() {
  printf 'error: %s\n' "$*" >&2
  exit 1
}

verify_sha256() {
  local label="$1"
  local path="$2"
  local expected="$3"
  local actual

  [[ -r "$path" ]] || fail "$label is not readable: $path"
  read -r actual _ < <(sha256sum -- "$path")
  [[ "$actual" == "$expected" ]] || fail "$label SHA-256 mismatch: $actual"
  printf '%s  %s\n' "$actual" "$label"
}

TRACE_FILE_IO="${MCR03_TRACE_FILE_IO:-0}"
[[ "$TRACE_FILE_IO" == 0 || "$TRACE_FILE_IO" == 1 ]] || fail 'MCR03_TRACE_FILE_IO must be 0 or 1'
GAME_LANGUAGE="${MCR03_GAME_LANGUAGE:-english}"
case "$GAME_LANGUAGE" in
  english) LANGUAGE_ARG='/s:0' ;;
  german) LANGUAGE_ARG='/s:1' ;;
  profile) LANGUAGE_ARG='' ;;
  *) fail 'MCR03_GAME_LANGUAGE must be english, german, or profile' ;;
esac
TRACE_SCENE_OBJECTS="${MCR07_SCENE_OBJECT_TRACE:-0}"
[[ "$TRACE_SCENE_OBJECTS" == 0 || "$TRACE_SCENE_OBJECTS" == 1 ]] || fail 'MCR07_SCENE_OBJECT_TRACE must be 0 or 1'
TRACE_SCENE_ARRAYS="${MCR07_SCENE_ARRAY_TRACE:-0}"
[[ "$TRACE_SCENE_ARRAYS" == 0 || "$TRACE_SCENE_ARRAYS" == 1 ]] || fail 'MCR07_SCENE_ARRAY_TRACE must be 0 or 1'
TRACE_SCENE_COMPOSITION="${MCR08_SCENE_COMPOSITION_TRACE:-0}"
[[ "$TRACE_SCENE_COMPOSITION" == 0 || "$TRACE_SCENE_COMPOSITION" == 1 ]] || fail 'MCR08_SCENE_COMPOSITION_TRACE must be 0 or 1'
[[ "$TRACE_SCENE_COMPOSITION" == 0 || "$TRACE_SCENE_ARRAYS" == 1 ]] || fail 'MCR08_SCENE_COMPOSITION_TRACE requires MCR07_SCENE_ARRAY_TRACE=1'
TRACE_PROJECTED_BODY="${MCR08_PROJECTED_BODY_TRACE:-0}"
[[ "$TRACE_PROJECTED_BODY" == 0 || "$TRACE_PROJECTED_BODY" == 1 ]] || fail 'MCR08_PROJECTED_BODY_TRACE must be 0 or 1'
[[ "$TRACE_PROJECTED_BODY" == 0 || "$TRACE_SCENE_COMPOSITION" == 0 ]] || fail 'MCR08_PROJECTED_BODY_TRACE cannot be combined with MCR08_SCENE_COMPOSITION_TRACE'
TRACE_MCR09_DYNAMICS="${MCR09_DYNAMICS_TRACE:-0}"
[[ "$TRACE_MCR09_DYNAMICS" == 0 || "$TRACE_MCR09_DYNAMICS" == 1 ]] || fail 'MCR09_DYNAMICS_TRACE must be 0 or 1'
INPUT_MCR09_SEQUENCE="${MCR09_INPUT_SEQUENCE:-0}"
[[ "$INPUT_MCR09_SEQUENCE" == 0 || "$INPUT_MCR09_SEQUENCE" == 1 ]] || fail 'MCR09_INPUT_SEQUENCE must be 0 or 1'
AUDIO_RUNTIME_DIR="${MCR03_AUDIO_RUNTIME_DIR:-}"
WINE_DEBUG_CHANNELS="${MCR03_WINEDEBUG:--all}"
[[ "$WINE_DEBUG_CHANNELS" =~ ^[-+][A-Za-z0-9_,+-]+$ ]] || fail 'MCR03_WINEDEBUG must be a comma-separated Wine debug channel list'

for command_name in bwrap env findmnt flock python3 rg sha256sum strace timeout wine wineboot wineserver winepath; do
  command -v "$command_name" >/dev/null 2>&1 || fail "required command not found: $command_name"
done

if [[ -n "$AUDIO_RUNTIME_DIR" ]]; then
  AUDIO_RUNTIME_DIR="$(readlink -m -- "$AUDIO_RUNTIME_DIR")"
  case "$AUDIO_RUNTIME_DIR" in
    "$REPO_ROOT"/analysis/raw/qa-harness/*) ;;
    *) fail 'MCR03_AUDIO_RUNTIME_DIR must be under ignored analysis/raw/qa-harness' ;;
  esac
  [[ -d "$AUDIO_RUNTIME_DIR" && -S "$AUDIO_RUNTIME_DIR/pipewire-0" && \
     -S "$AUDIO_RUNTIME_DIR/pulse/native" && \
     -f "$AUDIO_RUNTIME_DIR/.mcr-private-null-sink" ]] || \
    fail 'MCR03_AUDIO_RUNTIME_DIR is not a marked private PipeWire runtime'
  [[ "$(stat -c '%u' -- "$AUDIO_RUNTIME_DIR")" == "$(id -u)" && \
     "$(stat -c '%a' -- "$AUDIO_RUNTIME_DIR")" == 700 ]] || \
    fail 'private audio runtime must be owned by the current user with mode 700'
  command -v pactl >/dev/null 2>&1 || fail 'pactl is required to verify the private null sink'
  private_pulse="unix:$AUDIO_RUNTIME_DIR/pulse/native"
  private_default_sink="$(PULSE_SERVER="$private_pulse" pactl get-default-sink 2>/dev/null)" || \
    fail 'could not query the private PulseAudio-compatible server'
  [[ "$private_default_sink" == mcr_null ]] || \
    fail 'private audio server default sink must be mcr_null'
  if PULSE_SERVER="$private_pulse" pactl list short sinks | \
      awk -F '\t' '$2 != "mcr_null" && $2 != "auto_null" { found=1 } END { exit !found }'; then
    fail 'private audio server exposes a sink other than its null sinks'
  fi
  PULSE_SERVER="$private_pulse" pactl list short sources | \
    awk -F '\t' '$2 == "mcr_null.monitor" { found=1 } END { exit !found }' || \
    fail 'private audio server has no mcr_null.monitor capture source'
fi

DISPLAY_MODE=headless
ENTRYPOINT=game
SMOKE_ONLY=0
NATIVE_DPLAY=0
PAIRED_CAPTURE=""
PAIRED_SEATS=""
PAIRED_SPLIT=0
SKIP_TRAILER_AFTER=0
QA_SHIM_CONFIG=""
QA_IO_DIR=""
DRIVE_SCRIPT=""
declare -a CLICK_ACTIONS=()
declare -a GATED_CLICK_ACTIONS=()
QA_PROGRESS_CLICKS=0
QA_TRACE_BPF=0
declare -a MOVE_ACTIONS=()
declare -a KEY_HOLD_ACTIONS=()
declare -a WIN32_KEY_HOLD_ACTIONS=()
declare -a RACE_START_KEY_ACTIONS=()
declare -a RACE_START_SENDINPUT_ACTIONS=()
declare -a RACE_START_MAP_CALL_ACTIONS=()
declare -a ACTIVE_RACE_MAP_CALL_ACTIONS=()
declare -a COURSE_ENVIRONMENT_ACTIONS=()
declare -a COURSE_ENVIRONMENT_START_ACTIONS=()
declare -a SELECTOR_STATE_ACTIONS=()
declare -a COURSE_POINT_QUERY_START_ACTIONS=()
declare -a MAP_LOADER_ACTIONS=()
declare -a CAPTURE_ACTIONS=()
declare -a CAPTURE_BURST_ACTIONS=()
declare -a MCR10_SEED_BOUNDARY_ACTIONS=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --help|-h)
      usage
      exit 0
      ;;
    --display-mode)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      DISPLAY_MODE="$2"
      shift 2
      ;;
    --launcher)
      ENTRYPOINT=launcher
      shift
      ;;
    --paired-capture)
      [[ "${2:-}" =~ ^(screens|inputs|objectives|delivery)$ ]] || fail '--paired-capture requires screens, inputs, objectives or delivery'
      PAIRED_CAPTURE="$2"
      shift 2
      ;;
    --paired-seats)
      [[ "${2:-}" =~ ^[1-4]{2}$ ]] || fail '--paired-seats requires one digit per peer (1 through 4)'
      PAIRED_SEATS="$2"
      shift 2
      ;;
    --paired-split-displays)
      # One private Xvfb per peer, so both games stay active at once as on
      # two machines. The original stops its menu loop when deactivated.
      PAIRED_SPLIT=1
      shift
      ;;
    --native-directplay)
      NATIVE_DPLAY=1
      shift
      ;;
    --smoke-only)
      SMOKE_ONLY=1
      shift
      ;;
    --skip-trailer-after)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      SKIP_TRAILER_AFTER="$2"
      shift 2
      ;;
    --qa-shim-config)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      QA_SHIM_CONFIG="$2"
      shift 2
      ;;
    --qa-io-dir)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      QA_IO_DIR="$2"
      shift 2
      ;;
    --drive)
      DRIVE_SCRIPT="$REPO_ROOT/analysis/scripts/mcr-frontend-drive.py"
      shift
      ;;
    --click-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      click_after="$2"
      click_x="$3"
      click_y="$4"
      [[ "$click_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--click-after delay must be a positive integer'
      [[ "$click_x" =~ ^(0|[1-9][0-9]{0,3})$ && "$click_y" =~ ^(0|[1-9][0-9]{0,3})$ ]] || fail '--click-after coordinates must be nonnegative integers'
      (( click_after <= 850 )) || fail '--click-after delay must be at most 850 seconds'
      (( click_x < 1024 && click_y < 768 )) || fail '--click-after coordinates must fit the 1024x768 private display'
      CLICK_ACTIONS+=("$click_after:$click_x:$click_y")
      shift 4
      ;;
    --qa-trace-bpf)
      QA_TRACE_BPF=1
      shift
      ;;
    --qa-click-on)
      # A relative click after a prior gate or a read-only QA publication.
      # The sequencer runs inside the isolated display with the game's timeout.
      [[ $# -ge 6 ]] || { usage; exit 2; }
      [[ "$2" == menu || "$2" == circuit_settlement.bin || "$2" == circuit_rating.bin ||
         "$2" == circuit_pause.bin ]] ||
        fail 'unknown --qa-click-on channel'
      [[ "$3" =~ ^(0|[1-9][0-9]{0,6})$ && "$4" =~ ^[1-9][0-9]{0,4}$ ]] ||
        fail 'invalid --qa-click-on threshold or delay'
      (( $4 <= 20000 )) || fail 'QA click delay exceeds 20 seconds'
      if [[ "$2" == menu ]]; then
        [[ "$3" == 0 ]] || fail 'menu delay has no byte threshold'
      else
        (( $3 > 0 )) || fail 'QA clicks need a positive byte threshold'
      fi
      [[ "$5" =~ ^(0|[1-9][0-9]{0,2})$ && "$6" =~ ^(0|[1-9][0-9]{0,2})$ ]] &&
        (( $5 < 640 && $6 < 480 )) || fail 'QA click outside the private game window'
      GATED_CLICK_ACTIONS+=("0:$5:$6:qa:$2:$3:$4")
      QA_PROGRESS_CLICKS=1
      shift 6
      ;;
    --click-gated)
      # Readiness-gated click (MCR-13 round 11): at or after SECONDS, wait until the root window
      # matches REFERENCE (a 128x96 grayscale thumbnail, see mcr03-gate-wait.py) or TIMEOUT
      # seconds pass, then click either way. REFERENCE @visible waits for a drawn, non-dark frame.
      [[ $# -ge 6 ]] || { usage; exit 2; }
      click_after="$2"
      click_x="$3"
      click_y="$4"
      gate_ref="$5"
      gate_timeout="$6"
      [[ "$click_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--click-gated delay must be a positive integer'
      [[ "$click_x" =~ ^(0|[1-9][0-9]{0,3})$ && "$click_y" =~ ^(0|[1-9][0-9]{0,3})$ ]] || fail '--click-gated coordinates must be nonnegative integers'
      (( click_after <= 850 )) || fail '--click-gated delay must be at most 850 seconds'
      (( click_x < 1024 && click_y < 768 )) || fail '--click-gated coordinates must fit the 1024x768 private display'
      [[ "$gate_timeout" =~ ^[1-9][0-9]?$ ]] && (( gate_timeout <= 90 )) || fail '--click-gated timeout must be 1 through 90 seconds'
      if [[ "$gate_ref" != @visible ]]; then
        [[ "$gate_ref" == /* && "$gate_ref" != *:* && -f "$gate_ref" ]] || fail '--click-gated reference must be @visible or an absolute file path without a colon'
      fi
      GATED_CLICK_ACTIONS+=("$click_after:$click_x:$click_y:$gate_ref:$gate_timeout")
      shift 6
      ;;
    --move-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      move_after="$2"
      move_x="$3"
      move_y="$4"
      [[ "$move_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--move-after delay must be a positive integer'
      [[ "$move_x" =~ ^(0|[1-9][0-9]{0,3})$ && "$move_y" =~ ^(0|[1-9][0-9]{0,3})$ ]] || fail '--move-after coordinates must be nonnegative integers'
      (( move_after <= 180 )) || fail '--move-after delay must be at most 180 seconds'
      (( move_x < 1024 && move_y < 768 )) || fail '--move-after coordinates must fit the 1024x768 private display'
      MOVE_ACTIONS+=("move:$move_after:$move_x:$move_y")
      shift 4
      ;;
    --key-hold-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      key_after="$2"
      key_name="$3"
      key_hold_ms="$4"
      [[ "$key_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--key-hold-after delay must be a positive integer'
      [[ "$key_name" =~ ^[A-Za-z0-9_]+$ ]] || fail '--key-hold-after key must contain only letters, digits, or underscores'
      [[ "$key_hold_ms" =~ ^[1-9][0-9]{0,4}$ ]] || fail '--key-hold-after duration must be a positive integer'
      (( key_after <= 120 )) || fail '--key-hold-after delay must be at most 120 seconds'
      (( key_hold_ms <= 10000 )) || fail '--key-hold-after duration must be at most 10000 milliseconds'
      KEY_HOLD_ACTIONS+=("hold:$key_after:$key_name:$key_hold_ms")
      shift 4
      ;;
    --win32-key-hold-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      key_after="$2"
      key_name="$3"
      key_hold_ms="$4"
      [[ "$key_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--win32-key-hold-after delay must be a positive integer'
      [[ "$key_name" =~ ^[A-Za-z0-9_]+$ ]] || fail '--win32-key-hold-after key must contain only letters, digits, or underscores'
      [[ "$key_hold_ms" =~ ^[1-9][0-9]{0,4}$ ]] || fail '--win32-key-hold-after duration must be a positive integer'
      (( key_after <= 120 )) || fail '--win32-key-hold-after delay must be at most 120 seconds'
      (( key_hold_ms <= 10000 )) || fail '--win32-key-hold-after duration must be at most 10000 milliseconds'
      WIN32_KEY_HOLD_ACTIONS+=("win32-hold:$key_after:$key_name:$key_hold_ms")
      shift 4
      ;;
    --key-hold-after-race-start)
      [[ $# -ge 5 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      key_name="$4"
      key_hold_ms="$5"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--key-hold-after-race-start delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--key-hold-after-race-start wait must be a positive integer'
      [[ "$key_name" =~ ^[A-Za-z0-9_]+$ ]] || fail '--key-hold-after-race-start key must contain only letters, digits, or underscores'
      [[ "$key_hold_ms" =~ ^[1-9][0-9]{0,4}$ ]] || fail '--key-hold-after-race-start duration must be a positive integer'
      (( gate_after <= 170 )) || fail '--key-hold-after-race-start delay must be at most 170 seconds'
      (( gate_timeout <= 60 )) || fail '--key-hold-after-race-start wait must be at most 60 seconds'
      (( key_hold_ms <= 10000 )) || fail '--key-hold-after-race-start duration must be at most 10000 milliseconds'
      RACE_START_KEY_ACTIONS+=("race-start-hold:$gate_after:$gate_timeout:$key_name:$key_hold_ms")
      shift 5
      ;;
    --win32-key-hold-after-race-start)
      [[ $# -ge 5 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      key_name="$4"
      key_hold_ms="$5"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--win32-key-hold-after-race-start delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--win32-key-hold-after-race-start wait must be a positive integer'
      [[ "$key_name" =~ ^[A-Za-z0-9_]+$ ]] || fail '--win32-key-hold-after-race-start key must contain only letters, digits, or underscores'
      [[ "$key_hold_ms" =~ ^[1-9][0-9]{0,4}$ ]] || fail '--win32-key-hold-after-race-start duration must be a positive integer'
      (( gate_after <= 170 )) || fail '--win32-key-hold-after-race-start delay must be at most 170 seconds'
      (( gate_timeout <= 60 )) || fail '--win32-key-hold-after-race-start wait must be at most 60 seconds'
      (( key_hold_ms <= 10000 )) || fail '--win32-key-hold-after-race-start duration must be at most 10000 milliseconds'
      RACE_START_SENDINPUT_ACTIONS+=("race-start-sendinput-hold:$gate_after:$gate_timeout:$key_name:$key_hold_ms")
      shift 5
      ;;
    --trace-map-call-after-race-start)
      [[ $# -ge 3 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-map-call-after-race-start delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-map-call-after-race-start wait must be a positive integer'
      (( gate_after <= 120 )) || fail '--trace-map-call-after-race-start delay must be at most 120 seconds'
      (( gate_timeout <= 60 )) || fail '--trace-map-call-after-race-start wait must be at most 60 seconds'
      RACE_START_MAP_CALL_ACTIONS+=("$gate_after:$gate_timeout")
      shift 3
      ;;
    --trace-map-call-after-active-race)
      [[ $# -ge 3 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-map-call-after-active-race delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-map-call-after-active-race wait must be a positive integer'
      (( gate_after <= 180 )) || fail '--trace-map-call-after-active-race delay must be at most 180 seconds'
      (( gate_timeout <= 60 )) || fail '--trace-map-call-after-active-race wait must be at most 60 seconds'
      ACTIVE_RACE_MAP_CALL_ACTIONS+=("$gate_after:$gate_timeout")
      shift 3
      ;;
    --trace-course-environment-after-active-race)
      [[ $# -ge 3 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-course-environment-after-active-race delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-course-environment-after-active-race wait must be a positive integer'
      (( gate_after <= 180 )) || fail '--trace-course-environment-after-active-race delay must be at most 180 seconds'
      (( gate_timeout <= 60 )) || fail '--trace-course-environment-after-active-race wait must be at most 60 seconds'
      COURSE_ENVIRONMENT_ACTIONS+=("$gate_after:$gate_timeout")
      shift 3
      ;;
    --trace-course-environment-before-race)
      [[ $# -ge 3 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-course-environment-before-race delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]?$ ]] || fail '--trace-course-environment-before-race wait must be from 1 through 60 seconds'
      (( gate_after <= 120 )) || fail '--trace-course-environment-before-race delay must be at most 120 seconds'
      (( gate_timeout <= 60 )) || fail '--trace-course-environment-before-race wait must be at most 60 seconds'
      COURSE_ENVIRONMENT_START_ACTIONS+=("$gate_after:$gate_timeout")
      shift 3
      ;;
    --trace-selector-state-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      trace_after="$2"
      target_row="$3"
      target_slot="$4"
      [[ "$trace_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-selector-state-after delay must be a positive integer'
      [[ "$target_row" =~ ^[0-7]$ ]] || fail '--trace-selector-state-after row must be from 0 through 7'
      [[ "$target_slot" =~ ^[0-9]$ ]] || fail '--trace-selector-state-after slot must be from 0 through 9'
      (( trace_after <= 120 )) || fail '--trace-selector-state-after delay must be at most 120 seconds'
      SELECTOR_STATE_ACTIONS+=("$trace_after:$target_row:$target_slot")
      shift 4
      ;;
    --trace-course-point-query-before-race)
      [[ $# -ge 3 ]] || { usage; exit 2; }
      gate_after="$2"
      gate_timeout="$3"
      [[ "$gate_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-course-point-query-before-race delay must be a positive integer'
      [[ "$gate_timeout" =~ ^[1-9][0-9]?$ ]] || fail '--trace-course-point-query-before-race wait must be from 1 through 60 seconds'
      (( gate_after <= 120 )) || fail '--trace-course-point-query-before-race delay must be at most 120 seconds'
      (( gate_timeout <= 60 )) || fail '--trace-course-point-query-before-race wait must be at most 60 seconds'
      COURSE_POINT_QUERY_START_ACTIONS+=("$gate_after:$gate_timeout")
      shift 3
      ;;
    --trace-map-loader-after)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      trace_after="$2"
      [[ "$trace_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-map-loader-after delay must be a positive integer'
      (( trace_after <= 140 )) || fail '--trace-map-loader-after delay must be at most 140 seconds'
      MAP_LOADER_ACTIONS+=("$trace_after")
      shift 2
      ;;
    --trace-mcr10-seed-boundary-after)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      trace_after="$2"
      [[ "$trace_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--trace-mcr10-seed-boundary-after delay must be a positive integer'
      (( trace_after <= 170 )) || fail '--trace-mcr10-seed-boundary-after delay must be at most 170 seconds'
      MCR10_SEED_BOUNDARY_ACTIONS+=("$trace_after")
      shift 2
      ;;
    --capture-at)
      [[ $# -ge 2 ]] || { usage; exit 2; }
      capture_after="$2"
      [[ "$capture_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--capture-at delay must be a positive integer'
      CAPTURE_ACTIONS+=("$capture_after")
      shift 2
      ;;
    --capture-burst-after)
      [[ $# -ge 4 ]] || { usage; exit 2; }
      burst_after="$2"
      burst_count="$3"
      burst_interval_ms="$4"
      [[ "$burst_after" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--capture-burst-after delay must be a positive integer'
      [[ "$burst_count" =~ ^[1-9][0-9]{0,2}$ ]] || fail '--capture-burst-after count must be a positive integer'
      [[ "$burst_interval_ms" =~ ^[1-9][0-9]{0,3}$ ]] || fail '--capture-burst-after interval must be a positive integer'
      (( burst_after <= 120 )) || fail '--capture-burst-after delay must be at most 120 seconds'
      (( burst_count >= 2 && burst_count <= 20 )) || fail '--capture-burst-after count must be from 2 through 20'
      (( burst_interval_ms >= 25 && burst_interval_ms <= 1000 )) || fail '--capture-burst-after interval must be from 25 through 1000 milliseconds'
      (( (burst_count - 1) * burst_interval_ms <= 2000 )) || fail '--capture-burst-after burst span must be at most 2000 milliseconds'
      CAPTURE_BURST_ACTIONS+=("$burst_after:$burst_count:$burst_interval_ms")
      shift 4
      ;;
    *) break ;;
  esac
done
[[ $# -eq 1 && ( "$DISPLAY_MODE" == headless || "$DISPLAY_MODE" == host ) ]] || { usage; exit 2; }
if [[ "$NATIVE_DPLAY" == 1 ]]; then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--native-directplay is available only in headless mode'
  [[ -z "$QA_SHIM_CONFIG" ]] || fail '--native-directplay cannot be combined with --qa-shim-config'
  [[ "$ENTRYPOINT" == game ]] || fail '--native-directplay is available only for the game entry point'
  WINE_PREFIX="$NATIVE_DPLAY_PREFIX"
fi
if [[ -n "$PAIRED_CAPTURE" ]]; then
  [[ "$NATIVE_DPLAY" == 1 && -n "$DRIVE_SCRIPT" && "$SMOKE_ONLY" == 0 && "$GAME_LANGUAGE" == english ]] ||
    fail '--paired-capture requires --native-directplay --drive and an English game run'
  (( SKIP_TRAILER_AFTER + ${#CLICK_ACTIONS[@]} + ${#GATED_CLICK_ACTIONS[@]} +
     ${#MOVE_ACTIONS[@]} + ${#KEY_HOLD_ACTIONS[@]} + ${#WIN32_KEY_HOLD_ACTIONS[@]} +
     ${#RACE_START_KEY_ACTIONS[@]} + ${#RACE_START_SENDINPUT_ACTIONS[@]} == 0 )) ||
    fail '--paired-capture accepts driver inputs only'
elif [[ -n "$PAIRED_SEATS" ]]; then
  fail '--paired-seats requires --paired-capture'
fi
[[ "$PAIRED_SPLIT" == 0 || -n "$PAIRED_CAPTURE" ]] || fail '--paired-split-displays requires --paired-capture'

readonly WINE_PREFIX
if (( QA_PROGRESS_CLICKS || QA_TRACE_BPF )); then
  [[ -n "$QA_SHIM_CONFIG" ]] || fail 'QA progress clicks and trace filtering require --qa-shim-config'
  if (( QA_TRACE_BPF )); then
    strace --help | grep -- '--seccomp-bpf' >/dev/null || fail 'strace lacks --seccomp-bpf support'
  fi
fi
if [[ -n "$QA_IO_DIR" && -z "$QA_SHIM_CONFIG" ]]; then
  fail '--qa-io-dir requires --qa-shim-config'
fi
if [[ -n "$QA_SHIM_CONFIG" ]]; then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--qa-shim-config is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--qa-shim-config requires a game run'
  [[ -r "$QA_SHIM_CONFIG" ]] || fail "--qa-shim-config file is not readable: $QA_SHIM_CONFIG"
  [[ -r "$QA_SHIM_DLL" ]] || fail "QA shim DLL not found: $QA_SHIM_DLL (build via analysis/qa_harness/build_shim.py)"
  QA_SHIM_CONFIG="$(readlink -m -- "$QA_SHIM_CONFIG")"
  if [[ -n "$QA_IO_DIR" ]]; then
    QA_IO_DIR="$(readlink -m -- "$QA_IO_DIR")"
  fi
fi
[[ "$SKIP_TRAILER_AFTER" == 0 || "$SKIP_TRAILER_AFTER" =~ ^[1-9][0-9]*$ ]] || fail '--skip-trailer-after must be 0 or a positive integer'
[[ ${#SKIP_TRAILER_AFTER} -le 3 ]] || fail '--skip-trailer-after must be at most 120 seconds'
(( SKIP_TRAILER_AFTER <= 120 )) || fail '--skip-trailer-after must be at most 120 seconds'

TIMEOUT_SECONDS="${MCR03_TIMEOUT_SECONDS:-20}"
[[ "$TIMEOUT_SECONDS" =~ ^[1-9][0-9]*$ ]] || fail 'MCR03_TIMEOUT_SECONDS must be a positive integer'
CAPTURE_DELAY="${MCR03_CAPTURE_DELAY_SECONDS:-6}"
[[ "$CAPTURE_DELAY" =~ ^[1-9][0-9]*$ ]] || fail 'MCR03_CAPTURE_DELAY_SECONDS must be a positive integer'
# The unskipped startup media exceeds the earlier 185-second bound in Wine.
# Retain a finite default cap while allowing its natural ending to be observed.
MAX_TIMEOUT_SECONDS=245
if [[ -n "$QA_SHIM_CONFIG" || -n "$DRIVE_SCRIPT" ]]; then
  MAX_TIMEOUT_SECONDS=900
fi
# A paired ten-race network league with driven races exceeds 900 seconds.
if [[ -n "$PAIRED_CAPTURE" ]]; then
  MAX_TIMEOUT_SECONDS=1800
fi
# Only the bounded Championship protocols need longer than a two-race
# observation. A ten-race Moon win has over 206,000 updates before the
# film. The step trace can take longer than real time on a busy disk.
if (( QA_PROGRESS_CLICKS && QA_TRACE_BPF )) && grep -qx 'CIRCUIT_LEDGER=1' "$QA_SHIM_CONFIG"; then
  if grep -qx 'CIRCUIT_RACES=11' "$QA_SHIM_CONFIG"; then
    MAX_TIMEOUT_SECONDS=5400
  elif grep -qx 'CIRCUIT_RACES=81' "$QA_SHIM_CONFIG"; then
    # Eight leagues plus menu actions and the film. Race 81 is a stop condition.
    MAX_TIMEOUT_SECONDS=28800
  fi
fi
[[ ${#TIMEOUT_SECONDS} -le ${#MAX_TIMEOUT_SECONDS} && ${#CAPTURE_DELAY} -le 3 ]] || fail "runtime and capture delay must be at most $MAX_TIMEOUT_SECONDS seconds"
(( TIMEOUT_SECONDS <= MAX_TIMEOUT_SECONDS && CAPTURE_DELAY <= MAX_TIMEOUT_SECONDS )) || fail "runtime and capture delay must be at most $MAX_TIMEOUT_SECONDS seconds"
for capture_after in "${CAPTURE_ACTIONS[@]}"; do
  # A traced eight-car race can reach the results panel after four minutes.
  # Keep ordinary captures at 240s and honor the bounded QA session timeout.
  [[ -n "$QA_SHIM_CONFIG" ]] || (( capture_after <= 240 )) || fail '--capture-at delay must be at most 240 seconds'
  (( capture_after < TIMEOUT_SECONDS )) || fail '--capture-at delay must be before runtime timeout'
done
if [[ "$DISPLAY_MODE" == headless ]]; then
  DISPLAY_BACKEND=headless
  if [[ -n "${XDG_RUNTIME_DIR:-}" ]]; then
    HOST_RUNTIME_PATH="$(readlink -m -- "$XDG_RUNTIME_DIR")"
    [[ "$HOST_RUNTIME_PATH" == /run/user/* || "$HOST_RUNTIME_PATH" == /tmp/* ]] || fail 'cannot safely mask the host runtime directory'
  fi
  if [[ "${WAYLAND_DISPLAY:-}" == /* ]]; then
    HOST_WAYLAND_PATH="$(readlink -m -- "$WAYLAND_DISPLAY")"
  elif [[ -n "${WAYLAND_DISPLAY:-}" && -n "${XDG_RUNTIME_DIR:-}" ]]; then
    HOST_WAYLAND_PATH="$(readlink -m -- "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY")"
  else
    HOST_WAYLAND_PATH=
  fi
  [[ -z "$HOST_WAYLAND_PATH" || "$HOST_WAYLAND_PATH" == /run/user/* || "$HOST_WAYLAND_PATH" == /tmp/* ]] || fail 'cannot safely mask the host Wayland socket'
  HOST_AUTH_PATH="${XAUTHORITY:-${HOME:-}/.Xauthority}"
  if [[ -n "${XAUTHORITY:-}" || -e "$HOST_AUTH_PATH" ]]; then
    HOST_AUTH_PATH="$(readlink -m -- "$HOST_AUTH_PATH")"
    [[ ( "$HOST_AUTH_PATH" == /home/* && "$HOST_AUTH_PATH" != "$REPO_ROOT"/* ) || "$HOST_AUTH_PATH" == /run/user/* || "$HOST_AUTH_PATH" == /tmp/* ]] || fail 'cannot safely mask host Xauthority'
  fi
  for command_name in Xvfb xauth mcookie import date; do
    command -v "$command_name" >/dev/null 2>&1 || fail "headless dependency not found: $command_name"
  done
elif [[ -n "${WAYLAND_DISPLAY:-}" && -n "${XDG_RUNTIME_DIR:-}" && -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]; then
  DISPLAY_BACKEND=wayland
elif [[ -n "${DISPLAY:-}" && -d /tmp/.X11-unix ]]; then
  DISPLAY_BACKEND=x11
else
  fail 'neither a usable Wayland socket nor an X11 display is available'
fi

CD_ROOT="$(readlink -f -- "$1")"
[[ -d "$CD_ROOT" ]] || fail "ISO mount directory not found: $CD_ROOT"

ISO_FSTYPE="$(findmnt -nro FSTYPE -T "$CD_ROOT")"
ISO_OPTIONS="$(findmnt -nro OPTIONS -T "$CD_ROOT")"
case ",$ISO_OPTIONS," in
  *,ro,*) ;;
  *) fail "ISO mount is not read-only (options: $ISO_OPTIONS)" ;;
esac
[[ "$ISO_FSTYPE" == iso9660 ]] || fail "expected an ISO9660 mount, got: $ISO_FSTYPE"

verify_sha256 'repository ISO' "$ISO_IMAGE" "$EXPECTED_ISO_SHA256"
verify_sha256 'repository executable' "$EXECUTABLE" "$EXPECTED_EXE_SHA256"
verify_sha256 'repository DAT' "$EXTRACTED_DAT" "$EXPECTED_DAT_SHA256"
verify_sha256 'repository launcher' "$EXTRACTED_LAUNCHER" "$EXPECTED_LAUNCHER_SHA256"
verify_sha256 'mounted executable' "$CD_ROOT/AsphaltDuell.exe" "$EXPECTED_EXE_SHA256"
verify_sha256 'mounted DAT' "$CD_ROOT/datfile.dat" "$EXPECTED_DAT_SHA256"
verify_sha256 'mounted launcher' "$CD_ROOT/StartUp.exe" "$EXPECTED_LAUNCHER_SHA256"
if [[ "$NATIVE_DPLAY" == 1 ]]; then
  for command_name in unshare ip id install; do
    command -v "$command_name" >/dev/null 2>&1 || fail "--native-directplay dependency not found: $command_name"
  done
  for entry in "${NATIVE_DPLAY_FILES[@]}"; do
    verify_sha256 "mounted DirectX/${entry%%:*}" "$CD_ROOT/DirectX/${entry%%:*}" "${entry#*:}"
  done
fi

CAPTURE_SCREEN="${MCR03_CAPTURE_SCREEN:-0}"
[[ "$CAPTURE_SCREEN" == 0 || "$CAPTURE_SCREEN" == 1 ]] || fail 'MCR03_CAPTURE_SCREEN must be 0 or 1'
if ((${#CAPTURE_ACTIONS[@]} > 0 || ${#CAPTURE_BURST_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--capture-at is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--capture-at requires an interactive run'
  CAPTURE_SCREEN=1
fi
if [[ "$CAPTURE_SCREEN" == 1 ]]; then
  (( CAPTURE_DELAY <= TIMEOUT_SECONDS )) || fail 'capture delay must not exceed runtime'
fi
for action in "${CAPTURE_BURST_ACTIONS[@]}"; do
  IFS=: read -r burst_after burst_count burst_interval_ms <<<"$action"
  (( burst_after * 1000 + (burst_count - 1) * burst_interval_ms < TIMEOUT_SECONDS * 1000 )) || fail '--capture-burst-after burst must finish before runtime timeout'
done
[[ "$DISPLAY_MODE" == headless || "$CAPTURE_SCREEN" == 0 ]] || fail 'screen capture is available only in headless mode'
[[ "$DISPLAY_MODE" == headless || "$SMOKE_ONLY" == 0 ]] || fail 'smoke-only requires headless mode'
if [[ "$ENTRYPOINT" == launcher ]]; then
  [[ "$DISPLAY_MODE" == headless ]] || fail 'launcher experiments require headless mode'
  [[ "$QA_SHIM_CONFIG" == "" && "$TRACE_FILE_IO" == 0 ]] || fail 'the launcher cannot use the game QA shim or file-I/O trace'
fi
if [[ -n "$DRIVE_SCRIPT" ]]; then
  [[ "$DISPLAY_MODE" == headless && "$SMOKE_ONLY" == 0 ]] || fail '--drive requires a headless game run'
fi
if (( SKIP_TRAILER_AFTER > 0 )); then
  [[ "$DISPLAY_MODE" == headless ]] || fail 'trailer input is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail 'trailer input requires an interactive run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail 'trailer input requires MCR03_CAPTURE_SCREEN=1'
  (( SKIP_TRAILER_AFTER < CAPTURE_DELAY )) || fail 'trailer input must occur before screen capture'
fi
if ((${#CLICK_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail 'mouse input is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail 'mouse input requires an interactive run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail 'mouse input requires MCR03_CAPTURE_SCREEN=1'
  for action in "${CLICK_ACTIONS[@]}"; do
    IFS=: read -r click_after _ _ <<<"$action"
    (( click_after < CAPTURE_DELAY )) || fail 'mouse input must occur before screen capture'
    (( click_after < TIMEOUT_SECONDS )) || fail 'mouse input must occur before runtime timeout'
  done
fi
if ((${#GATED_CLICK_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless && "$SMOKE_ONLY" == 0 && "$CAPTURE_SCREEN" == 1 ]] || fail '--click-gated requires a headless game capture'
  for action in "${GATED_CLICK_ACTIONS[@]}"; do
    IFS=: read -r click_after _ _ _ _ <<<"$action"
    (( click_after < CAPTURE_DELAY )) || fail 'gated mouse input must be scheduled before screen capture'
    (( click_after < TIMEOUT_SECONDS )) || fail 'gated mouse input must be scheduled before runtime timeout'
  done
fi
if ((${#MOVE_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless && "$SMOKE_ONLY" == 0 && "$CAPTURE_SCREEN" == 1 ]] || fail '--move-after requires a headless game capture'
  for action in "${MOVE_ACTIONS[@]}"; do
    IFS=: read -r _ move_after _ _ <<<"$action"
    (( move_after < CAPTURE_DELAY && move_after < TIMEOUT_SECONDS )) || fail 'pointer motion must occur before capture and timeout'
  done
fi
if ((${#KEY_HOLD_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--key-hold-after is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--key-hold-after requires an interactive run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--key-hold-after requires MCR03_CAPTURE_SCREEN=1 or --capture-at'
  for action in "${KEY_HOLD_ACTIONS[@]}"; do
    IFS=: read -r _ key_after _ key_hold_ms <<<"$action"
    (( key_after < CAPTURE_DELAY )) || fail 'key hold must start before the main screenshot'
    (( key_after * 1000 + key_hold_ms < TIMEOUT_SECONDS * 1000 )) || fail 'key hold must end before runtime timeout'
  done
fi
if ((${#WIN32_KEY_HOLD_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--win32-key-hold-after is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--win32-key-hold-after requires an interactive run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--win32-key-hold-after requires MCR03_CAPTURE_SCREEN=1 or --capture-at'
  [[ -x "$REPO_ROOT/analysis/raw/mcr03-win32-sendinput.exe" && -s "$REPO_ROOT/analysis/raw/mcr03-win32-sendinput.exe.so" ]] || fail 'build analysis/raw/mcr03-win32-sendinput.exe before using Win32 SendInput'
  for action in "${WIN32_KEY_HOLD_ACTIONS[@]}"; do
    IFS=: read -r _ key_after _ key_hold_ms <<<"$action"
    (( key_after < CAPTURE_DELAY )) || fail 'Win32 key hold must start before the main screenshot'
    (( key_after * 1000 + key_hold_ms < TIMEOUT_SECONDS * 1000 )) || fail 'Win32 key hold must end before runtime timeout'
  done
fi
if ((${#RACE_START_KEY_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--key-hold-after-race-start is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--key-hold-after-race-start requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--key-hold-after-race-start requires a screen capture or --capture-at'
  for action in "${RACE_START_KEY_ACTIONS[@]}"; do
    IFS=: read -r _ gate_after gate_timeout _ key_hold_ms <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'race-start gated key must be scheduled before the main screenshot'
    (( (gate_after + gate_timeout) * 1000 + key_hold_ms < TIMEOUT_SECONDS * 1000 )) || fail 'race-start gated key may exceed the bounded runtime'
  done
fi
if ((${#RACE_START_SENDINPUT_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--win32-key-hold-after-race-start is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--win32-key-hold-after-race-start requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--win32-key-hold-after-race-start requires a screen capture or --capture-at'
  [[ -x "$REPO_ROOT/analysis/raw/mcr03-win32-sendinput.exe" && -s "$REPO_ROOT/analysis/raw/mcr03-win32-sendinput.exe.so" ]] || fail 'build analysis/raw/mcr03-win32-sendinput.exe before using Win32 SendInput'
  for action in "${RACE_START_SENDINPUT_ACTIONS[@]}"; do
    IFS=: read -r _ gate_after gate_timeout _ key_hold_ms <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'race-start gated Win32 key must be scheduled before the main screenshot'
    (( (gate_after + gate_timeout) * 1000 + key_hold_ms < TIMEOUT_SECONDS * 1000 )) || fail 'race-start gated Win32 key may exceed the bounded runtime'
  done
fi
if ((${#RACE_START_MAP_CALL_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-map-call-after-race-start is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-map-call-after-race-start requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-map-call-after-race-start requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the bounded call-entry capture'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the bounded call-entry capture'
  for action in "${RACE_START_MAP_CALL_ACTIONS[@]}"; do
    IFS=: read -r gate_after gate_timeout <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'map-call trace must start before the main screenshot'
    (( gate_after + gate_timeout < TIMEOUT_SECONDS )) || fail 'map-call trace gate may exceed the bounded runtime'
  done
fi
if ((${#ACTIVE_RACE_MAP_CALL_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-map-call-after-active-race is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-map-call-after-active-race requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-map-call-after-active-race requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the bounded call-entry capture'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the bounded call-entry capture'
  for action in "${ACTIVE_RACE_MAP_CALL_ACTIONS[@]}"; do
    IFS=: read -r gate_after gate_timeout <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'active-race map-call trace must start before the main screenshot'
    (( gate_after + gate_timeout < TIMEOUT_SECONDS )) || fail 'active-race map-call trace gate may exceed the bounded runtime'
  done
fi
if ((${#COURSE_ENVIRONMENT_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-course-environment-after-active-race is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-course-environment-after-active-race requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-course-environment-after-active-race requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the bounded course-environment trace'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the bounded course-environment trace'
  for action in "${COURSE_ENVIRONMENT_ACTIONS[@]}"; do
    IFS=: read -r gate_after gate_timeout <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'course-environment trace must start before the main screenshot'
    (( gate_after + gate_timeout < TIMEOUT_SECONDS )) || fail 'course-environment trace gate may exceed the bounded runtime'
  done
fi
if ((${#COURSE_ENVIRONMENT_START_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-course-environment-before-race is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-course-environment-before-race requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-course-environment-before-race requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the bounded course-environment trace'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the bounded course-environment trace'
  for action in "${COURSE_ENVIRONMENT_START_ACTIONS[@]}"; do
    IFS=: read -r gate_after gate_timeout <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'course-environment trace must start before the main screenshot'
    (( gate_after + gate_timeout < TIMEOUT_SECONDS )) || fail 'course-environment trace wait may exceed the bounded runtime'
  done
fi
if ((${#SELECTOR_STATE_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-selector-state-after is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-selector-state-after requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-selector-state-after requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the selector-state trace'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the selector-state trace'
  for action in "${SELECTOR_STATE_ACTIONS[@]}"; do
    IFS=: read -r trace_after _ _ <<<"$action"
    (( trace_after < CAPTURE_DELAY )) || fail 'selector-state trace must start before the main screenshot'
    (( trace_after + 45 < TIMEOUT_SECONDS )) || fail 'selector-state trace window may exceed the bounded runtime'
  done
fi
if ((${#COURSE_POINT_QUERY_START_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-course-point-query-before-race is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-course-point-query-before-race requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-course-point-query-before-race requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the bounded course point-query trace'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the bounded course point-query trace'
  for action in "${COURSE_POINT_QUERY_START_ACTIONS[@]}"; do
    IFS=: read -r gate_after gate_timeout <<<"$action"
    (( gate_after < CAPTURE_DELAY )) || fail 'course point-query trace must start before the main screenshot'
    (( gate_after + gate_timeout < TIMEOUT_SECONDS )) || fail 'course point-query trace wait may exceed the bounded runtime'
  done
fi
if ((${#MAP_LOADER_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-map-loader-after is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-map-loader-after requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-map-loader-after requires a screen capture or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the map-loader entry capture'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the map-loader entry capture'
  for trace_after in "${MAP_LOADER_ACTIONS[@]}"; do
    (( trace_after < CAPTURE_DELAY )) || fail 'map-loader trace must start before the main screenshot'
    (( trace_after + 65 < TIMEOUT_SECONDS )) || fail 'map-loader trace may exceed the bounded runtime'
  done
fi
if ((${#MCR10_SEED_BOUNDARY_ACTIONS[@]} > 0)); then
  [[ "$DISPLAY_MODE" == headless ]] || fail '--trace-mcr10-seed-boundary-after is available only in headless mode'
  [[ "$SMOKE_ONLY" == 0 ]] || fail '--trace-mcr10-seed-boundary-after requires a game run'
  [[ "$CAPTURE_SCREEN" == 1 ]] || fail '--trace-mcr10-seed-boundary-after requires MCR03_CAPTURE_SCREEN=1 or --capture-at'
  command -v gdb >/dev/null 2>&1 || fail 'gdb is required for the MCR-10 seed-boundary trace'
  command -v winedbg >/dev/null 2>&1 || fail 'winedbg is required for the MCR-10 seed-boundary trace'
  for trace_after in "${MCR10_SEED_BOUNDARY_ACTIONS[@]}"; do
    (( trace_after < CAPTURE_DELAY )) || fail 'MCR-10 seed-boundary trace must start before the main screenshot'
    (( trace_after + 25 < TIMEOUT_SECONDS )) || fail 'MCR-10 seed-boundary trace may not arm before runtime timeout'
  done
fi

RUN_ID="$(date -u '+%Y%m%dT%H%M%SZ')-$$"
RUN_DIR="$RUN_ROOT/$RUN_ID"
CD_VIEW="$RUN_DIR/cd"
mkdir -p "$WINE_PREFIX/dosdevices" "$RUN_DIR/home" "$RUN_DIR/tmp/.X11-unix" \
  "$RUN_DIR/x11/.X11-unix" "$CD_VIEW"
mkdir -p "$RUN_DIR/xdg-data" "$RUN_DIR/xdg-config" "$RUN_DIR/xdg-cache"
mkdir -p "$RUN_DIR/tmp/xdg-runtime"
chmod 700 "$RUN_DIR" "$RUN_DIR/tmp/xdg-runtime"
exec {MCR03_LOCK_FD}>"$WINE_PREFIX/.mcr03-runner.lock"
flock -n "$MCR03_LOCK_FD" || fail 'another MCR-03 runner holds the dedicated prefix lock'

# Hide host home directories, then expose this repository read-only. When the
# checkout is under /home, recreate only its path so the read-only bind works.
HOME_ISOLATION_ARGS=(--tmpfs /home)
if [[ "$REPO_ROOT" == /home/* ]]; then
  REPO_RELATIVE="${REPO_ROOT#/home/}"
  REPO_COMPONENTS=()
  IFS=/ read -r -a REPO_COMPONENTS <<<"$REPO_RELATIVE"
  REPO_PATH=/home
  for REPO_COMPONENT in "${REPO_COMPONENTS[@]}"; do
    REPO_PATH="$REPO_PATH/$REPO_COMPONENT"
    HOME_ISOLATION_ARGS+=(--dir "$REPO_PATH")
  done
fi
HOME_ISOLATION_ARGS+=(--ro-bind "$REPO_ROOT" "$REPO_ROOT")

X11_BIND_ARGS=()
ENV_ARGS=()
if [[ "$DISPLAY_MODE" == headless ]]; then
  # Xvfb runs inside this namespace. Neither host X11 nor /run/user sockets
  # are mounted; Xvfb creates its own socket and authority in this namespace.
  X11_BIND_ARGS=(--unshare-pid --unshare-ipc --tmpfs /run/user --bind "$RUN_DIR/tmp" /tmp)
  ENV_ARGS=(--clearenv --setenv PATH /usr/bin:/bin --setenv XDG_RUNTIME_DIR /tmp/xdg-runtime)
elif [[ -d /tmp/.X11-unix ]]; then
  X11_BIND_ARGS=(
    --bind "$RUN_DIR/tmp" /tmp
    --ro-bind /tmp/.X11-unix /tmp/.X11-unix
  )
else
  X11_BIND_ARGS=(--bind "$RUN_DIR/tmp" /tmp)
fi
HOST_AUTHORITY="${XAUTHORITY:-${HOME:-}/.Xauthority}"
if [[ "$DISPLAY_MODE" == host && -r "$HOST_AUTHORITY" ]]; then
  touch "$RUN_DIR/host-xauthority"
  X11_BIND_ARGS+=(--ro-bind "$HOST_AUTHORITY" "$RUN_DIR/host-xauthority" --setenv XAUTHORITY "$RUN_DIR/host-xauthority")
fi

# The only writable host paths exposed inside bubblewrap are this dedicated
# prefix and this ignored per-run directory. The game files remain on the
# caller-supplied, verified read-only ISO9660 mount.
ln -sfn "$CD_VIEW" "$WINE_PREFIX/dosdevices/y:"
# Wine adds C: only when it creates dosdevices itself, so a new prefix needs it.
if [[ ! -e "$WINE_PREFIX/dosdevices/c:" ]]; then
  mkdir -p "$WINE_PREFIX/drive_c"
  ln -sfn ../drive_c "$WINE_PREFIX/dosdevices/c:"
fi

QA_BWRAP_ARGS=()
QA_ENV_ARGS=()
# Native DirectPlay runs also hide the host name, which the game can display or
# send over its (loopback-only) session protocol.
DPLAY_ENV_ARGS=()
DPLAY_BIND_ARGS=()
NET_WRAPPER=()
NET_ARGS=(--unshare-net)
if [[ "$NATIVE_DPLAY" == 1 ]]; then
  # DirectPlay finds sessions by IPv4 broadcast, which a bare loopback cannot
  # route. Create the private network namespace outside bubblewrap, route it to
  # loopback only, then return to the unprivileged user without capabilities.
  NET_WRAPPER=(unshare --user --map-root-user --net --
    bash -c 'ip link set lo up && ip route add default dev lo && exec "$@"' bash)
  NET_ARGS=(--unshare-user --uid "$(id -u)" --gid "$(id -g)"
    --unshare-uts --hostname mcr-sandbox)
  # DirectPlay resolves its own host name before sending. Answer from a private
  # hosts file only and hide the host's resolver service sockets.
  printf '127.0.0.1 localhost mcr-sandbox\n' >"$RUN_DIR/hosts"
  printf 'passwd: files\ngroup: files\nhosts: files\n' >"$RUN_DIR/nsswitch.conf"
  DPLAY_BIND_ARGS=(--ro-bind "$RUN_DIR/hosts" /etc/hosts
    --ro-bind "$RUN_DIR/nsswitch.conf" /etc/nsswitch.conf --tmpfs /run/systemd)
fi
AUDIO_BWRAP_ARGS=()
AUDIO_ENV_ARGS=()
if [[ -n "$AUDIO_RUNTIME_DIR" ]]; then
  mkdir -p "$RUN_DIR/tmp/audio-runtime"
  AUDIO_BWRAP_ARGS=(--bind "$AUDIO_RUNTIME_DIR" /tmp/audio-runtime)
  AUDIO_ENV_ARGS=(--setenv PIPEWIRE_RUNTIME_DIR /tmp/audio-runtime
                  --setenv PULSE_SERVER unix:/tmp/audio-runtime/pulse/native)
fi

run_isolated() {
  "${NET_WRAPPER[@]}" bwrap \
    --die-with-parent \
    --new-session \
    "${NET_ARGS[@]}" \
    --ro-bind / / \
    "${HOME_ISOLATION_ARGS[@]}" \
    "${ENV_ARGS[@]}" \
    --dev /dev \
    --proc /proc \
    --bind "$WINE_PREFIX" "$WINE_PREFIX" \
    --bind "$RUN_DIR" "$RUN_DIR" \
    "${QA_BWRAP_ARGS[@]}" \
    "${X11_BIND_ARGS[@]}" \
    "${AUDIO_BWRAP_ARGS[@]}" \
    "${DPLAY_BIND_ARGS[@]}" \
    --ro-bind "$CD_ROOT" "$CD_VIEW" \
    --chdir "$CD_VIEW" \
    --setenv WINEPREFIX "$WINE_PREFIX" \
    --setenv MCR03_RUN_DIR "$RUN_DIR" \
    --setenv MCR03_CD_ROOT "$CD_ROOT" \
    --setenv WINEDEBUG "$WINE_DEBUG_CHANNELS" \
    --setenv HOME "$RUN_DIR/home" \
    --setenv XDG_DATA_HOME "$RUN_DIR/xdg-data" \
    --setenv XDG_CONFIG_HOME "$RUN_DIR/xdg-config" \
    --setenv XDG_CACHE_HOME "$RUN_DIR/xdg-cache" \
    --setenv TMPDIR /tmp \
    --setenv TEMP /tmp \
    --setenv TMP /tmp \
    --setenv MCR03_TRACE_FILE_IO "$TRACE_FILE_IO" \
    --setenv MCR03_QA_TRACE_BPF "$QA_TRACE_BPF" \
    --setenv MCR03_LANGUAGE_ARG "$LANGUAGE_ARG" \
    --setenv MCR07_SCENE_OBJECT_TRACE "$TRACE_SCENE_OBJECTS" \
    --setenv MCR07_SCENE_ARRAY_TRACE "$TRACE_SCENE_ARRAYS" \
    --setenv MCR08_SCENE_COMPOSITION_TRACE "$TRACE_SCENE_COMPOSITION" \
    --setenv MCR08_PROJECTED_BODY_TRACE "$TRACE_PROJECTED_BODY" \
    --setenv MCR09_DYNAMICS_TRACE "$TRACE_MCR09_DYNAMICS" \
    --setenv MCR09_INPUT_SEQUENCE "$INPUT_MCR09_SEQUENCE" \
    "${QA_ENV_ARGS[@]}" \
    "${AUDIO_ENV_ARGS[@]}" \
    "${DPLAY_ENV_ARGS[@]}" \
    "$@"
}

restore_prefix_qa_shim() {
  local syswow="$WINE_PREFIX/drive_c/windows/syswow64"
  if [[ -f "$syswow/dinput.wine-builtin.dll" ]]; then
    mv -f -- "$syswow/dinput.wine-builtin.dll" "$syswow/dinput.dll"
  fi
  if [[ -d "$WINE_PREFIX/drive_c/qa-io" || -L "$WINE_PREFIX/drive_c/qa-io" ]]; then
    rm -rf -- "$WINE_PREFIX/drive_c/qa-io"
  fi
  QA_BWRAP_ARGS=()
  QA_ENV_ARGS=()
}

cleanup_prefix() {
  # WINE_PREFIX is fixed to this task's ignored prefix; this cannot address
  # Wine processes using the user's ordinary ~/.wine or another prefix.
  run_isolated timeout --signal=TERM --kill-after=2s 10s wineserver -k \
    >/dev/null 2>&1 || true
  restore_prefix_qa_shim
}
cleanup_runner() {
  cleanup_prefix
  if [[ -n "$PAIRED_CAPTURE" ]]; then
    # The bwrap PID namespace has finished, including on interrupted runs.
    rm -rf -- "$RUN_DIR/prefix-guest" "$RUN_DIR/prefix-mcr03"
  fi
}
trap cleanup_runner EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [[ "$DISPLAY_MODE" == headless ]]; then
  # The smoke test must pass before Wine initialization or game execution.
  run_isolated bash "$REPO_ROOT/analysis/scripts/mcr03-xvfb-session.sh" smoke \
    >"$RUN_DIR/smoke.log" 2>&1 || fail "headless isolation smoke test failed; see $RUN_DIR/smoke.log and xvfb-smoke.log"
  cleanup_prefix
  if [[ "$SMOKE_ONLY" == 1 ]]; then
    printf 'Headless smoke passed. Evidence directory: %s\n' "$RUN_DIR"
    exit 0
  fi
elif [[ "$DISPLAY_BACKEND" == x11 ]]; then
  run_isolated timeout --signal=TERM --kill-after=2s 10s \
    python3 "$REPO_ROOT/analysis/scripts/mcr03-host-x11-probe.py" \
    >"$RUN_DIR/host-probe.log" 2>&1 || fail "host X11 connection failed; see $RUN_DIR/host-probe.log"
fi

restore_prefix_qa_shim

if [[ ! -f "$WINE_PREFIX/system.reg" ]]; then
  # Wine's server lives in this runner's private PID namespace. Keep prefix
  # initialization, registry setup and path verification in one namespace so
  # later Wine clients do not connect to a dead server socket left in /tmp.
  run_isolated timeout --signal=TERM --kill-after=2s 120s bash -c '
    set -euo pipefail
    wineboot -u >"$MCR03_RUN_DIR/prefix-init.log" 2>&1
    if [[ -L "$WINEPREFIX/dosdevices/d:" ]] &&
       [[ "$(readlink -f -- "$WINEPREFIX/dosdevices/d:")" == "$MCR03_CD_ROOT" ]]; then
      rm -f -- "$WINEPREFIX/dosdevices/d:"
    fi
    wine reg add '\''HKLM\Software\Wine\Drives'\'' /v '\''y:'\'' /t REG_SZ /d cdrom /f \
      >"$MCR03_RUN_DIR/drive-setup.log" 2>&1
    winepath -w . >"$MCR03_RUN_DIR/current-directory.txt" 2>&1
    wineserver -k >/dev/null 2>&1 || true
  ' || fail 'dedicated Wine prefix initialization or drive setup failed; inspect prefix-init.log, drive-setup.log and current-directory.txt'
else
  # Wine's server lives in this runner's private PID namespace. Keep prefix
  # update, registry setup and path verification in one namespace so later
  # Wine clients do not connect to a dead server socket left in /tmp.
  run_isolated timeout --signal=TERM --kill-after=2s 120s bash -c '
    set -euo pipefail
    wineboot -u >"$MCR03_RUN_DIR/prefix-init.log" 2>&1
    if [[ -L "$WINEPREFIX/dosdevices/d:" ]] &&
       [[ "$(readlink -f -- "$WINEPREFIX/dosdevices/d:")" == "$MCR03_CD_ROOT" ]]; then
      rm -f -- "$WINEPREFIX/dosdevices/d:"
    fi
    wine reg add '\''HKLM\Software\Wine\Drives'\'' /v '\''y:'\'' /t REG_SZ /d cdrom /f \
      >"$MCR03_RUN_DIR/drive-setup.log" 2>&1
    winepath -w . >"$MCR03_RUN_DIR/current-directory.txt" 2>&1
    wineserver -k >/dev/null 2>&1 || true
  ' || fail 'dedicated Wine prefix update or drive setup failed; inspect prefix-init.log, drive-setup.log and current-directory.txt'
fi

find "$RUN_DIR/tmp" -mindepth 1 -maxdepth 1 -name '.wine-*' -exec rm -rf -- {} +
if ! rg -qi '^Y:' "$RUN_DIR/current-directory.txt"; then
  fail 'Wine did not resolve the current directory to Y:; see current-directory.txt'
fi

if [[ "$NATIVE_DPLAY" == 1 ]]; then
  # The sandbox network namespace must expose loopback and nothing else.
  run_isolated bash -c 'awk -F: "NR>2 {gsub(/ /,\"\",\$1); print \$1}" /proc/net/dev' \
    >"$RUN_DIR/network-interfaces.txt" 2>&1 || fail 'could not list sandbox network interfaces'
  [[ "$(<"$RUN_DIR/network-interfaces.txt")" == lo ]] || \
    fail 'sandbox network is not loopback-only; see network-interfaces.txt'
  syswow="$WINE_PREFIX/drive_c/windows/syswow64"
  [[ -d "$syswow" ]] || fail "expected a 32-bit system directory at $syswow"
  for entry in "${NATIVE_DPLAY_FILES[@]}"; do
    name="${entry%%:*}"
    rm -f -- "$syswow/$name"
    install -m 0644 -- "$CD_ROOT/DirectX/$name" "$syswow/$name"
    verify_sha256 "installed $name" "$syswow/$name" "${entry#*:}" >>"$RUN_DIR/hash-checks.txt"
  done
  overrides='dplayx,dplay,dpwsockx,dplaysvr.exe=n'
  if [[ -n "$PAIRED_CAPTURE" ]]; then
    # Keep both profiles, input schedules and any observer in disposable copies.
    # This mode has no general QA config, virtual clock or prepared game state.
    strace --help | grep -- '--seccomp-bpf' >/dev/null || fail 'strace lacks --seccomp-bpf support'
    winegcc -o "$RUN_DIR/paired-keys.exe" "$REPO_ROOT/analysis/scripts/mcr03-win32-sendinput.c" -luser32
    [[ -x "$RUN_DIR/paired-keys.exe.so" ]] || fail 'missing paired Win32 input helper'
    if [[ "$PAIRED_CAPTURE" == inputs || "$PAIRED_CAPTURE" == objectives || "$PAIRED_CAPTURE" == delivery ]]; then
      PAIRED_FLAGS=(--paired)
      if [[ "$PAIRED_CAPTURE" == objectives || "$PAIRED_CAPTURE" == delivery ]]; then
        PAIRED_FLAGS+=(--objectives)
        if [[ "$PAIRED_CAPTURE" == delivery ]]; then
          PAIRED_FLAGS+=(--delivery)
        fi
      fi
      python3 "$REPO_ROOT/analysis/qa_harness/build_shim.py" "${PAIRED_FLAGS[@]}" --out-root "$RUN_DIR/observer"
      overrides+=';dinput=n'
    fi
    DPLAY_ENV_ARGS=(--setenv MCR03_PAIRED "$PAIRED_CAPTURE" --setenv MCR03_SEATS "${PAIRED_SEATS:-11}"
                    --setenv MCR03_PAIRED_SPLIT "$PAIRED_SPLIT")
    run_isolated python3 "$REPO_ROOT/analysis/qa_harness/lan_profiles.py"
    DPLAY_ENV_ARGS+=(--setenv WINEPREFIX "$RUN_DIR/prefix-mcr03")
    printf 'Paired capture directory: %s\n' "$RUN_DIR"
  fi
  DPLAY_ENV_ARGS+=(--setenv WINEDLLOVERRIDES "$overrides")
fi

if [[ -n "$QA_SHIM_CONFIG" ]]; then
  restore_prefix_qa_shim
  QA_IO_DIR="${QA_IO_DIR:-$RUN_DIR/qa-io}"
  mkdir -p "$QA_IO_DIR/frames" "$WINE_PREFIX/drive_c/qa-io"
  cp -- "$QA_SHIM_CONFIG" "$QA_IO_DIR/config.txt"
  rm -f -- "$QA_IO_DIR/step_cmd.txt" "$QA_IO_DIR/step_state.txt" "$QA_IO_DIR/step_state.tmp"
  syswow="$WINE_PREFIX/drive_c/windows/syswow64"
  [[ -f "$syswow/dinput.dll" ]] || fail "expected 32-bit Wine dinput.dll at $syswow/dinput.dll"
  cp -- "$syswow/dinput.dll" "$syswow/dinput.wine-builtin.dll"
  cp -- "$QA_SHIM_DLL" "$syswow/dinput.dll"
  QA_BWRAP_ARGS=(--bind "$QA_IO_DIR" "$WINE_PREFIX/drive_c/qa-io")
  QA_ENV_ARGS=(--setenv MCR_QA_SHIM_ACTIVE 1 --setenv WINEDLLOVERRIDES dinput=n)
fi

set +e
if [[ "$DISPLAY_MODE" == headless ]]; then
  session_actions=("${CLICK_ACTIONS[@]}" "${MOVE_ACTIONS[@]}" "${KEY_HOLD_ACTIONS[@]}" "${WIN32_KEY_HOLD_ACTIONS[@]}" "${RACE_START_KEY_ACTIONS[@]}" "${RACE_START_SENDINPUT_ACTIONS[@]}")
  for gated_action in "${GATED_CLICK_ACTIONS[@]}"; do
    session_actions+=("gated:$gated_action")
  done
  for trace_after in "${MCR10_SEED_BOUNDARY_ACTIONS[@]}"; do
    session_actions+=("mcr10-seed-boundary:$trace_after")
  done
  for action in "${RACE_START_MAP_CALL_ACTIONS[@]}"; do
    session_actions+=("race-start-map-call:$action")
  done
  for action in "${ACTIVE_RACE_MAP_CALL_ACTIONS[@]}"; do
    session_actions+=("active-race-map-call:$action")
  done
  for action in "${COURSE_ENVIRONMENT_ACTIONS[@]}"; do
    session_actions+=("course-environment:$action")
  done
  for action in "${COURSE_ENVIRONMENT_START_ACTIONS[@]}"; do
    session_actions+=("course-environment-before-race:$action")
  done
  for action in "${SELECTOR_STATE_ACTIONS[@]}"; do
    session_actions+=("selector-state:$action")
  done
  for action in "${COURSE_POINT_QUERY_START_ACTIONS[@]}"; do
    session_actions+=("course-point-query-before-race:$action")
  done
  for trace_after in "${MAP_LOADER_ACTIONS[@]}"; do
    session_actions+=("map-loader:$trace_after")
  done
  for capture_after in "${CAPTURE_ACTIONS[@]}"; do
    session_actions+=("capture:$capture_after")
  done
  for action in "${CAPTURE_BURST_ACTIONS[@]}"; do
    session_actions+=("capture-burst:$action")
  done
  if [[ -n "$DRIVE_SCRIPT" ]]; then
    session_actions+=("drive:$DRIVE_SCRIPT")
  fi
  run_isolated bash "$REPO_ROOT/analysis/scripts/mcr03-xvfb-session.sh" "$ENTRYPOINT" "$TIMEOUT_SECONDS" "$CAPTURE_SCREEN" "$CAPTURE_DELAY" "$SKIP_TRAILER_AFTER" "${session_actions[@]}" \
    >"$RUN_DIR/session.log" 2>&1
  RUN_STATUS=$?
else
run_isolated bash "$REPO_ROOT/analysis/scripts/mcr03-host-session.sh" "$TIMEOUT_SECONDS" \
  >"$RUN_DIR/session.log" 2>&1
RUN_STATUS=$?
fi
set -e

cleanup_prefix

verify_sha256 'post-run repository executable' "$EXECUTABLE" "$EXPECTED_EXE_SHA256" \
  >>"$RUN_DIR/hash-checks.txt"
verify_sha256 'post-run repository DAT' "$EXTRACTED_DAT" "$EXPECTED_DAT_SHA256" \
  >>"$RUN_DIR/hash-checks.txt"
verify_sha256 'post-run mounted executable' "$CD_ROOT/AsphaltDuell.exe" "$EXPECTED_EXE_SHA256" \
  >>"$RUN_DIR/hash-checks.txt"
verify_sha256 'post-run mounted DAT' "$CD_ROOT/datfile.dat" "$EXPECTED_DAT_SHA256" \
  >>"$RUN_DIR/hash-checks.txt"

printf 'Wine entrypoint process exit status: %s\n' "$RUN_STATUS" | tee "$RUN_DIR/result.txt"
printf 'Evidence directory: %s\n' "$RUN_DIR"
if [[ "$RUN_STATUS" -eq 124 ]]; then
  printf 'The bounded run reached its timeout; the dedicated Wine prefix was stopped.\n'
elif [[ "$RUN_STATUS" -ne 0 ]]; then
  printf 'Wine returned a nonzero status; inspect wine.log and file-access.log.\n'
  exit "$RUN_STATUS"
fi
if [[ ! -s "$RUN_DIR/wine.log" ]] || rg -q 'err:winediag:nodrv_CreateWindow|err:ddraw:' "$RUN_DIR/wine.log"; then
  fail 'Wine display or DirectDraw failed, or diagnostics are missing; inspect wine.log'
fi
if [[ "$DISPLAY_MODE" == headless && "$ENTRYPOINT" == game ]] && ! rg -q 'trace:ddraw:ddraw4_CreateSurface' "$RUN_DIR/wine.log"; then
  fail 'DirectDraw surface creation was not observed; inspect wine.log'
fi

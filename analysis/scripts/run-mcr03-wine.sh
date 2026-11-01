#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd -P)"
readonly ISO_IMAGE="$REPO_ROOT/original/asphalt-duell/Asphalt Duell.iso"
readonly EXECUTABLE="$REPO_ROOT/original/asphalt-duell/AsphaltDuell.exe"
readonly EXTRACTED_DAT="$REPO_ROOT/extracted/asphalt-duell/datfile.dat"
readonly EXTRACTED_LAUNCHER="$REPO_ROOT/extracted/asphalt-duell/StartUp.exe"
readonly WINE_PREFIX="$REPO_ROOT/analysis/raw/wine-mcr03"
readonly RUN_ROOT="$REPO_ROOT/analysis/raw/runtime-traces/mcr03/followup"
readonly EXPECTED_ISO_SHA256="13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee"
readonly EXPECTED_EXE_SHA256="75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
readonly EXPECTED_DAT_SHA256="0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
readonly EXPECTED_LAUNCHER_SHA256="710d228bef1c5e6b2273d5526754fff62986f35fc8a1386695205f6852b3355e"

usage() {
  printf 'Usage: %s /path/to/read-only/ISO/mount\n' "$0" >&2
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

for command_name in bwrap env findmnt rg sha256sum strace timeout wine wineboot wineserver winepath; do
  command -v "$command_name" >/dev/null 2>&1 || fail "required command not found: $command_name"
done

[[ $# -eq 1 ]] || { usage; exit 2; }
if [[ -n "${WAYLAND_DISPLAY:-}" && -n "${XDG_RUNTIME_DIR:-}" && -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]]; then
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

TIMEOUT_SECONDS="${MCR03_TIMEOUT_SECONDS:-20}"
[[ "$TIMEOUT_SECONDS" =~ ^[1-9][0-9]*$ ]] || fail 'MCR03_TIMEOUT_SECONDS must be a positive integer'
CAPTURE_SCREEN="${MCR03_CAPTURE_SCREEN:-0}"
[[ "$CAPTURE_SCREEN" == 0 || "$CAPTURE_SCREEN" == 1 ]] || fail 'MCR03_CAPTURE_SCREEN must be 0 or 1'

RUN_ID="$(date -u '+%Y%m%dT%H%M%SZ')-$$"
RUN_DIR="$RUN_ROOT/$RUN_ID"
CD_VIEW="$RUN_DIR/cd"
mkdir -p "$WINE_PREFIX" "$RUN_DIR/home" "$RUN_DIR/tmp/.X11-unix" \
  "$RUN_DIR/x11/.X11-unix" "$CD_VIEW"
mkdir -p "$RUN_DIR/xdg-data" "$RUN_DIR/xdg-config" "$RUN_DIR/xdg-cache"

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
if [[ -d /tmp/.X11-unix ]]; then
  X11_BIND_ARGS=(
    --ro-bind /tmp/.X11-unix "$RUN_DIR/x11/.X11-unix"
    --bind "$RUN_DIR/tmp" /tmp
    --ro-bind "$RUN_DIR/x11/.X11-unix" /tmp/.X11-unix
  )
else
  X11_BIND_ARGS=(--bind "$RUN_DIR/tmp" /tmp)
fi

# The only writable host paths exposed inside bubblewrap are this dedicated
# prefix and this ignored per-run directory. The game files remain on the
# caller-supplied, verified read-only ISO9660 mount.
ln -sfn "$CD_VIEW" "$WINE_PREFIX/dosdevices/y:"

run_isolated() {
  bwrap \
    --die-with-parent \
    --new-session \
    --unshare-net \
    --ro-bind / / \
    "${HOME_ISOLATION_ARGS[@]}" \
    --dev /dev \
    --proc /proc \
    --bind "$WINE_PREFIX" "$WINE_PREFIX" \
    --bind "$RUN_DIR" "$RUN_DIR" \
    "${X11_BIND_ARGS[@]}" \
    --ro-bind "$CD_ROOT" "$CD_VIEW" \
    --chdir "$CD_VIEW" \
    --setenv WINEPREFIX "$WINE_PREFIX" \
    --setenv WINEDEBUG -all \
    --setenv HOME "$RUN_DIR/home" \
    --setenv XDG_DATA_HOME "$RUN_DIR/xdg-data" \
    --setenv XDG_CONFIG_HOME "$RUN_DIR/xdg-config" \
    --setenv XDG_CACHE_HOME "$RUN_DIR/xdg-cache" \
    --setenv TMPDIR /tmp \
    --setenv TEMP /tmp \
    --setenv TMP /tmp \
    "$@"
}

cleanup_prefix() {
  # WINE_PREFIX is fixed to this task's ignored prefix; this cannot address
  # Wine processes using the user's ordinary ~/.wine or another prefix.
  run_isolated timeout --signal=TERM --kill-after=2s 10s wineserver -k \
    >/dev/null 2>&1 || true
}
trap cleanup_prefix EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [[ ! -f "$WINE_PREFIX/system.reg" ]]; then
  run_isolated timeout --signal=TERM --kill-after=2s 60s wineboot -u \
    >"$RUN_DIR/prefix-init.log" 2>&1 || fail 'dedicated Wine prefix initialization failed; see prefix-init.log'
else
  run_isolated timeout --signal=TERM --kill-after=2s 60s wineboot -u \
    >"$RUN_DIR/prefix-init.log" 2>&1 || fail 'dedicated Wine prefix update failed; see prefix-init.log'
fi

run_isolated timeout --signal=TERM --kill-after=2s 30s \
  wine reg add 'HKLM\Software\Wine\Drives' /v 'y:' /t REG_SZ /d cdrom /f \
  >"$RUN_DIR/drive-setup.log" 2>&1 || fail 'Wine CD-ROM drive registration failed; see drive-setup.log'

run_isolated timeout --signal=TERM --kill-after=2s 10s winepath -w . \
  >"$RUN_DIR/current-directory.txt" 2>&1 || fail 'Wine current-directory check timed out or failed'
if ! rg -qi '^Y:' "$RUN_DIR/current-directory.txt"; then
  fail 'Wine did not resolve the current directory to Y:; see current-directory.txt'
fi

set +e
run_isolated timeout --signal=TERM --kill-after=3s "$TIMEOUT_SECONDS" \
  strace -f -tt -s 200 -e trace=%file -o "$RUN_DIR/file-access.log" \
  env WINEDEBUG=+file,+process wine ./AsphaltDuell.exe >"$RUN_DIR/wine.log" 2>&1 &
WINE_RUN_PID=$!
sleep 6
if kill -0 "$WINE_RUN_PID" 2>/dev/null; then
  # Screen capture tools need the host graphical session and run outside bwrap.
  # Capture is opt-in, bounded, and saved only in this ignored per-run directory.
  if [[ "$CAPTURE_SCREEN" == 1 && "$DISPLAY_BACKEND" == wayland ]] && command -v grim >/dev/null 2>&1; then
    timeout --signal=TERM --kill-after=1s 5s grim "$RUN_DIR/screen.png" \
      >"$RUN_DIR/screenshot.log" 2>&1 || true
  elif [[ "$CAPTURE_SCREEN" == 1 ]] && command -v import >/dev/null 2>&1; then
    timeout --signal=TERM --kill-after=1s 5s import -window root "$RUN_DIR/screen.png" \
      >"$RUN_DIR/screenshot.log" 2>&1 || true
  fi
fi
wait "$WINE_RUN_PID"
RUN_STATUS=$?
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

printf 'Wine game-process exit status: %s\n' "$RUN_STATUS" | tee "$RUN_DIR/result.txt"
printf 'Evidence directory: %s\n' "$RUN_DIR"
if [[ "$RUN_STATUS" -eq 124 ]]; then
  printf 'The bounded run reached its timeout; the dedicated Wine prefix was stopped.\n'
elif [[ "$RUN_STATUS" -ne 0 ]]; then
  printf 'Wine returned a nonzero status; inspect wine.log and file-access.log.\n'
fi

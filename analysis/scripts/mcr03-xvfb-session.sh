#!/usr/bin/env bash
# Invoked inside the isolated bubblewrap namespace.
set -euo pipefail
: "${MCR03_RUN_DIR:?}"
auth_file=$(mktemp "$MCR03_RUN_DIR/xauthority.XXXXXX")
guest_auth=
xvfb_pid=
guest_pid=
stop_server() {
  [[ -n "$1" ]] || return 0
  kill "$1" 2>/dev/null || true
  for ((j=0; j<30; j++)); do
    kill -0 "$1" 2>/dev/null || break
    sleep 0.1
  done
  kill -KILL "$1" 2>/dev/null || true
  wait "$1" 2>/dev/null || true
}
cleanup() {
  stop_server "$guest_pid"
  stop_server "$xvfb_pid"
  rm -f -- "$auth_file" ${guest_auth:+"$guest_auth"}
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
xauth -f "$auth_file" add :99 MIT-MAGIC-COOKIE-1 "$(mcookie)"
Xvfb :99 -auth "$auth_file" -screen 0 1024x768x24 -nolisten tcp \
  >"$MCR03_RUN_DIR/xvfb-${1}.log" 2>&1 &
xvfb_pid=$!
for ((i=0; i<50; i++)); do
  kill -0 "$xvfb_pid" 2>/dev/null || { echo 'Xvfb exited during startup' >&2; exit 1; }
  [[ -S /tmp/.X11-unix/X99 ]] && break
  sleep 0.1
done
[[ -S /tmp/.X11-unix/X99 ]] || { echo 'Xvfb socket did not appear' >&2; exit 1; }
export DISPLAY=:99 XAUTHORITY="$auth_file"
if [[ "${1:-}" != smoke && "${MCR03_PAIRED_SPLIT:-0}" == 1 ]]; then
  # Paired capture only: the guest gets its own private display, with the
  # same options and its own cookie, so neither game is ever deactivated.
  [[ -n "${MCR03_PAIRED:-}" ]] || { echo 'split displays need paired capture' >&2; exit 1; }
  guest_auth=$(mktemp "$MCR03_RUN_DIR/xauthority-guest.XXXXXX")
  xauth -f "$guest_auth" add :98 MIT-MAGIC-COOKIE-1 "$(mcookie)"
  Xvfb :98 -auth "$guest_auth" -screen 0 1024x768x24 -nolisten tcp \
    >"$MCR03_RUN_DIR/xvfb-guest.log" 2>&1 &
  guest_pid=$!
  for ((i=0; i<50; i++)); do
    kill -0 "$guest_pid" 2>/dev/null || { echo 'guest Xvfb exited during startup' >&2; exit 1; }
    [[ -S /tmp/.X11-unix/X98 ]] && break
    sleep 0.1
  done
  [[ -S /tmp/.X11-unix/X98 ]] || { echo 'guest Xvfb socket did not appear' >&2; exit 1; }
  export MCR03_GUEST_DISPLAY=:98 MCR03_GUEST_XAUTHORITY="$guest_auth"
  # Both games now render all the time through Mesa llvmpipe, which starts
  # one rasterizer thread per CPU by default. Two such pools starved the
  # DirectPlay keepalive ("Server timed out"). Rendering speed only.
  export LP_NUM_THREADS=2
fi
if [[ "${1:-}" == smoke ]]; then
  # A new Wine prefix is created inside the first smoke run.
  smoke_limit=30
  [[ -f "${WINEPREFIX:-}/system.reg" ]] || smoke_limit=150
  timeout --signal=TERM --kill-after=2s "${smoke_limit}s" bash "$(dirname "$0")/mcr03-headless-session.sh" "$@"
else
  timeout --signal=TERM --kill-after=2s "$(( ${2:?} + 40 ))s" \
    bash "$(dirname "$0")/mcr03-headless-session.sh" "$@"
fi

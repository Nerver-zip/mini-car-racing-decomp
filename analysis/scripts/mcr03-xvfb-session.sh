#!/usr/bin/env bash
# Invoked inside the isolated bubblewrap namespace.
set -euo pipefail
: "${MCR03_RUN_DIR:?}"
auth_file=$(mktemp "$MCR03_RUN_DIR/xauthority.XXXXXX")
xvfb_pid=
cleanup() {
  if [[ -n "$xvfb_pid" ]]; then
    kill "$xvfb_pid" 2>/dev/null || true
    for ((j=0; j<30; j++)); do
      kill -0 "$xvfb_pid" 2>/dev/null || break
      sleep 0.1
    done
    kill -KILL "$xvfb_pid" 2>/dev/null || true
    wait "$xvfb_pid" 2>/dev/null || true
  fi
  rm -f -- "$auth_file"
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
if [[ "${1:-}" == smoke ]]; then
  # A new Wine prefix is created inside the first smoke run.
  smoke_limit=30
  [[ -f "${WINEPREFIX:-}/system.reg" ]] || smoke_limit=150
  timeout --signal=TERM --kill-after=2s "${smoke_limit}s" bash "$(dirname "$0")/mcr03-headless-session.sh" "$@"
else
  timeout --signal=TERM --kill-after=2s "$(( ${2:?} + 40 ))s" \
    bash "$(dirname "$0")/mcr03-headless-session.sh" "$@"
fi

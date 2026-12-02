#!/usr/bin/env bash
# Explicit host-display mode, run inside bubblewrap.
set -euo pipefail
: "${MCR03_RUN_DIR:?}" "${1:?}"
seconds="$1"
language_args=()
[[ -z "${MCR03_LANGUAGE_ARG:-}" ]] || language_args+=("$MCR03_LANGUAGE_ARG")
bounded_log() { python3 "$(dirname "$0")/mcr03-bounded-log.py" "$1"; }
exec {trace_fd}> >(bounded_log "$MCR03_RUN_DIR/file-access.log")
trace_logger=$!
exec {wine_fd}> >(bounded_log "$MCR03_RUN_DIR/wine.log")
wine_logger=$!
timeout --signal=TERM --kill-after=3s "$seconds" \
  strace -f -tt -s 200 -e trace=open,openat -o "/proc/self/fd/$trace_fd" \
  env WINEDEBUG=+file,+process wine ./AsphaltDuell.exe "${language_args[@]}" >&"$wine_fd" 2>&1 &
game_pid=$!
( sleep "$seconds"; printf 'deadline reached\n' >"$MCR03_RUN_DIR/timeout-triggered" ) &
watchdog_pid=$!
trap 'kill "$game_pid" "$watchdog_pid" 2>/dev/null || true; wait "$game_pid" "$watchdog_pid" 2>/dev/null || true' EXIT INT TERM
set +e
wait "$game_pid"
status=$?
set -e
kill "$watchdog_pid" 2>/dev/null || true
wait "$watchdog_pid" 2>/dev/null || true
timeout --signal=TERM --kill-after=1s 5s wineserver -k >/dev/null 2>&1 || true
exec {trace_fd}>&- {wine_fd}>&-
for logger in "$trace_logger" "$wine_logger"; do
  for ((i=0; i<50; i++)); do
    kill -0 "$logger" 2>/dev/null || break
    sleep 0.1
  done
  if kill -0 "$logger" 2>/dev/null; then
    kill "$logger" 2>/dev/null || true
    echo 'diagnostic log did not drain' >&2
    status=1
  fi
  wait "$logger" || status=1
done
trap - EXIT INT TERM
if [[ "$status" == 137 && -f "$MCR03_RUN_DIR/timeout-triggered" ]]; then status=124; fi
exit "$status"

#!/usr/bin/env bash
# Run only inside the runner's private bubblewrap/Xvfb session.
set -euo pipefail
: "${MCR03_RUN_DIR:?}" "${DISPLAY:?}" "${XAUTHORITY:?}"
[[ "$DISPLAY" =~ ^:[0-9]+$ && -s "$XAUTHORITY" ]]
[[ -z "${WAYLAND_DISPLAY:-}" && ! -e /dev/input ]]
[[ -z "$(find /run/user -mindepth 1 -print -quit)" ]]
bounded_log() {
  python3 "$(dirname "$0")/mcr03-bounded-log.py" "$1"
}
check_x11() {
  python3 "$(dirname "$0")/mcr03-x11-smoke.py"
  import -window root "$MCR03_RUN_DIR/smoke.png"
  # A client without the Xvfb cookie must not be admitted.
  if XAUTHORITY=/dev/null import -window root "$MCR03_RUN_DIR/unauthorized.png" >/dev/null 2>&1; then
    echo 'Xvfb accepted a client without its authority cookie' >&2
    return 1
  fi
}

case "${1:-}" in
  smoke)
    check_x11
    timeout --signal=TERM --kill-after=2s 15s wine cmd /c 'echo %DISPLAY%' >"$MCR03_RUN_DIR/wine-display.log" 2>&1
    rg -F -q "$DISPLAY" "$MCR03_RUN_DIR/wine-display.log"
    printf 'private Xvfb %s: 1024x768x24, Xauthority enforced, Wine DISPLAY confirmed\n' "$DISPLAY"
    ;;
  game)
    seconds="${2:?}"
    capture="${3:?}"
    delay="${4:?}"
    skip_after="${5:-0}"
    [[ "$skip_after" == 0 || "$skip_after" =~ ^[1-9][0-9]*$ ]]
    trace_filter='open,openat'
    trace_string_limit=200
    trace_path_args=()
    if [[ "${MCR03_TRACE_FILE_IO:-0}" == 1 ]]; then
      trace_filter='open,openat,read,pread64,lseek,_llseek'
      trace_string_limit=0
      trace_path_args=(-P "$WINEPREFIX/dosdevices/y:/datfile.dat")
    elif [[ "${MCR03_TRACE_FILE_IO:-0}" != 0 ]]; then
      echo 'MCR03_TRACE_FILE_IO must be 0 or 1' >&2
      exit 2
    fi
    shift 5
    check_x11 >"$MCR03_RUN_DIR/game-display-check.log" 2>&1
    exec {trace_fd}> >(bounded_log "$MCR03_RUN_DIR/file-access.log")
    trace_logger=$!
    exec {wine_fd}> >(bounded_log "$MCR03_RUN_DIR/wine.log")
    wine_logger=$!
    timeout --verbose --signal=TERM --kill-after=3s "$seconds" \
      strace -f -tt -yy -s "$trace_string_limit" \
      -e "trace=$trace_filter" "${trace_path_args[@]}" \
      -o "/proc/self/fd/$trace_fd" \
      env WINEDEBUG=+file,+process,+ddraw wine explorer /desktop=mcr03,640x480 'Y:\AsphaltDuell.exe' >&"$wine_fd" 2>&1 &
    game_pid=$!
    ( sleep "$seconds"; printf 'deadline reached\n' >"$MCR03_RUN_DIR/timeout-triggered" ) &
    watchdog_pid=$!
    input_pids=()
    if (( skip_after > 0 )); then
      (
        sleep "$skip_after"
        python3 "$(dirname "$0")/mcr03-x11-key.py" Return 320 240
      ) >"$MCR03_RUN_DIR/trailer-input.log" 2>&1 &
      input_pids+=("$!")
    fi
    click_index=0
    for action in "$@"; do
      if [[ "$action" == capture:* ]]; then
        capture_after="${action#capture:}"
        (
          sleep "$capture_after"
          if kill -0 "$game_pid" 2>/dev/null; then
            timeout --signal=TERM --kill-after=1s 5s import -window root \
              "$MCR03_RUN_DIR/picker-${capture_after}s.png"
          else
            echo 'game process exited before scheduled capture' >&2
            exit 1
          fi
        ) >"$MCR03_RUN_DIR/capture-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == hold:* ]]; then
        IFS=: read -r hold_after key_name hold_ms <<<"${action#hold:}"
        (
          sleep "$hold_after"
          python3 "$(dirname "$0")/mcr03-x11-key.py" \
            "$key_name" 320 240 --hold-ms "$hold_ms"
        ) >"$MCR03_RUN_DIR/key-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == race-start-hold:* ]]; then
        IFS=: read -r _ gate_after gate_timeout key_name key_hold_ms <<<"$action"
        (
          sleep "$gate_after"
          python3 "$(dirname "$0")/mcr03-x11-key.py" \
            "$key_name" 320 240 --hold-ms "$key_hold_ms" \
            --wait-for-green-start "$gate_timeout"
        ) >"$MCR03_RUN_DIR/race-start-key-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      else
        IFS=: read -r click_after click_x click_y <<<"$action"
        (
          sleep "$click_after"
          python3 "$(dirname "$0")/mcr03-x11-click.py" "$click_x" "$click_y"
        ) >"$MCR03_RUN_DIR/click-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      fi
      ((click_index += 1))
    done
    trap 'kill "$game_pid" "$watchdog_pid" "${input_pids[@]}" 2>/dev/null || true; wait "$game_pid" "$watchdog_pid" "${input_pids[@]}" 2>/dev/null || true' EXIT INT TERM
    if [[ "$capture" == 1 ]]; then
      sleep "$delay"
      if kill -0 "$game_pid" 2>/dev/null; then
        timeout --signal=TERM --kill-after=1s 5s import -window root "$MCR03_RUN_DIR/screen.png" \
          >"$MCR03_RUN_DIR/screenshot.log" 2>&1 || true
      fi
    fi
    set +e
    wait "$game_pid"
    status=$?
    set -e
    kill "$watchdog_pid" 2>/dev/null || true
    wait "$watchdog_pid" 2>/dev/null || true
    for input_pid in "${input_pids[@]}"; do
      wait "$input_pid" || status=1
    done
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
    if [[ "$status" == 137 && -f "$MCR03_RUN_DIR/timeout-triggered" ]]; then
      status=124
    fi
    exit "$status"
    ;;
  *) echo 'expected smoke or game' >&2; exit 2 ;;
esac

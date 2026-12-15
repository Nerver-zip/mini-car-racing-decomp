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
capture_root_with_timing() {
  local capture_path="$1" limit="${2:-5s}"
  local started_ns finished_ns capture_status
  printf 'capture_path=%s\n' "$capture_path"
  started_ns="$(date +%s%N)"
  printf 'capture_started_wall_clock_ns=%s\n' "$started_ns"
  if timeout --signal=TERM --kill-after=1s "$limit" \
    import -window root -depth 8 "ppm:$capture_path"; then
    capture_status=0
  else
    capture_status=$?
  fi
  finished_ns="$(date +%s%N)"
  printf 'capture_finished_wall_clock_ns=%s\n' "$finished_ns"
  printf 'capture_status=%s\n' "$capture_status"
  return "$capture_status"
}
check_x11() {
  python3 "$(dirname "$0")/mcr03-x11-smoke.py"
  import -window root "$MCR03_RUN_DIR/smoke.png"
  timeout --signal=TERM --kill-after=1s 5s import -window root -depth 8 \
    "ppm:$MCR03_RUN_DIR/smoke.ppm"
  python3 - "$MCR03_RUN_DIR/smoke.ppm" <<'PY'
from PIL import Image
import sys

with Image.open(sys.argv[1]) as image:
    image.load()
    if image.size != (1024, 768):
        raise SystemExit(f"unexpected PPM capture extent: {image.size}")
PY
  # A client without the Xvfb cookie must not be admitted.
  if XAUTHORITY=/dev/null import -window root "$MCR03_RUN_DIR/unauthorized.png" >/dev/null 2>&1; then
    echo 'Xvfb accepted a client without its authority cookie' >&2
    return 1
  fi
}

case "${1:-}" in
  smoke)
    check_x11
    wine_limit=15
    if [[ ! -f "${WINEPREFIX:?}/system.reg" ]]; then
      # Create a new prefix first; its start-up noise would hide the check below.
      WINEDLLOVERRIDES='mscoree,mshtml=' timeout --signal=TERM --kill-after=2s 90s wine cmd /c exit >"$MCR03_RUN_DIR/prefix-create.log" 2>&1 || true
      wine_limit=60
    fi
    timeout --signal=TERM --kill-after=2s "${wine_limit}s" wine cmd /c 'echo %DISPLAY%' >"$MCR03_RUN_DIR/wine-display.log" 2>&1
    rg -F -q "$DISPLAY" "$MCR03_RUN_DIR/wine-display.log"
    printf 'private Xvfb %s: 1024x768x24, Xauthority enforced, Wine DISPLAY confirmed\n' "$DISPLAY"
    ;;
  game|launcher)
    entrypoint="$1"
    seconds="${2:?}"
    capture="${3:?}"
    delay="${4:?}"
    skip_after="${5:-0}"
    [[ "$skip_after" == 0 || "$skip_after" =~ ^[1-9][0-9]*$ ]]
    trace_filter='open,openat'
    trace_string_limit=200
    trace_path_args=()
    trace_options=()
    # Keep exactly the same syscall selection, process following, file path
    # reporting and logs. Ask strace to filter unrelated syscalls in-kernel.
    if [[ "${MCR03_QA_TRACE_BPF:-0}" == 1 ]]; then
      [[ "${MCR_QA_SHIM_ACTIVE:-0}" == 1 ]]
      trace_options=(--seccomp-bpf)
    elif [[ -n "${MCR03_PAIRED:-}" ]]; then
      # Only the host is traced. Avoid stopping it on unrelated syscalls
      # while the guest runs at the ordinary Wine speed.
      trace_options=(--seccomp-bpf)
    fi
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
    if [[ "$entrypoint" == launcher ]]; then
      game_path='Y:\StartUp.exe'
      language_args=()
    else
      game_path='Y:\AsphaltDuell.exe'
      language_args=()
      [[ -z "${MCR03_LANGUAGE_ARG:-}" ]] || language_args+=("$MCR03_LANGUAGE_ARG")
    fi
    timeout --verbose --signal=TERM --kill-after=3s "$seconds" \
      strace -f "${trace_options[@]}" -tt -yy -s "$trace_string_limit" \
      -e "trace=$trace_filter" "${trace_path_args[@]}" \
      -o "/proc/self/fd/$trace_fd" \
      env WINEDEBUG=+file,+process,+ddraw wine explorer /desktop=mcr03,640x480 "$game_path" "${language_args[@]}" >&"$wine_fd" 2>&1 &
    game_pid=$!
    python3 -c 'import time; print(time.monotonic_ns())' \
      >"$MCR03_RUN_DIR/action-clock-start-monotonic-ns"
    (
      exec {trace_fd}>&- {wine_fd}>&-
      sleep_pid=""
      trap '[[ -n "$sleep_pid" ]] && kill "$sleep_pid" 2>/dev/null || true; exit 0' TERM INT
      sleep "$seconds" &
      sleep_pid=$!
      wait "$sleep_pid" && printf 'deadline reached\n' >"$MCR03_RUN_DIR/timeout-triggered"
    ) &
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
    gate_t0_ns=$(date +%s%N)
    gated_entries=()
    for action in "$@"; do
      if [[ "$action" == gated:* ]]; then
        # Readiness-gated clicks run in one sequencer below, so a waiting gate cannot let a
        # later click fire first.
        gated_entries+=("${action#gated:}")
        ((click_index += 1))
        continue
      fi
      if [[ "$action" == capture:* ]]; then
        capture_after="${action#capture:}"
        (
          sleep "$capture_after"
          if kill -0 "$game_pid" 2>/dev/null; then
            capture_root_with_timing \
              "$MCR03_RUN_DIR/picker-${capture_after}s.ppm"
          else
            echo 'game process exited before scheduled capture' >&2
            exit 1
          fi
        ) >"$MCR03_RUN_DIR/capture-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == capture-burst:* ]]; then
        IFS=: read -r _ burst_after burst_count burst_interval_ms <<<"$action"
        printf -v burst_sleep_seconds '%d.%03d' \
          "$((burst_interval_ms / 1000))" "$((burst_interval_ms % 1000))"
        (
          sleep "$burst_after"
          for ((frame_index = 0; frame_index < burst_count; frame_index++)); do
            printf -v frame_label '%02d' "$frame_index"
            if kill -0 "$game_pid" 2>/dev/null; then
              capture_root_with_timing \
                "$MCR03_RUN_DIR/picker-${burst_after}s-burst-${frame_label}.ppm"
            else
              echo 'game process exited before scheduled capture burst completed' >&2
              exit 1
            fi
            if ((frame_index + 1 < burst_count)); then
              sleep "$burst_sleep_seconds"
            fi
          done
        ) >"$MCR03_RUN_DIR/capture-burst-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == hold:* ]]; then
        IFS=: read -r hold_after key_name hold_ms <<<"${action#hold:}"
        (
          sleep "$hold_after"
          python3 "$(dirname "$0")/mcr03-x11-key.py" \
            "$key_name" 320 240 --hold-ms "$hold_ms"
        ) >"$MCR03_RUN_DIR/key-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == win32-hold:* ]]; then
        IFS=: read -r _ hold_after key_name key_hold_ms <<<"$action"
        sendinput_helper="$(dirname "$0")/../raw/mcr03-win32-sendinput.exe.so"
        (
          sleep "$hold_after"
          python3 "$(dirname "$0")/mcr03-x11-key.py" \
            "$key_name" 320 240 --hold-ms "$key_hold_ms" \
            --sendinput-helper "$sendinput_helper"
        ) >"$MCR03_RUN_DIR/win32-key-input-$click_index.log" 2>&1 &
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
      elif [[ "$action" == race-start-sendinput-hold:* ]]; then
        IFS=: read -r _ gate_after gate_timeout key_name key_hold_ms <<<"$action"
        sendinput_helper="$(dirname "$0")/../raw/mcr03-win32-sendinput.exe.so"
        (
          sleep "$gate_after"
          python3 "$(dirname "$0")/mcr03-x11-key.py" \
            "$key_name" 320 240 --hold-ms "$key_hold_ms" \
            --wait-for-green-start "$gate_timeout" \
            --sendinput-helper "$sendinput_helper"
        ) >"$MCR03_RUN_DIR/race-start-key-input-$click_index.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == race-start-map-call:* ]]; then
        IFS=: read -r _ gate_after gate_timeout <<<"$action"
        (
          sleep "$gate_after"
          timeout --signal=TERM --kill-after=2s 75s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" "$gate_timeout"
        ) >"$MCR03_RUN_DIR/map-call-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == active-race-map-call:* ]]; then
        IFS=: read -r _ gate_after gate_timeout <<<"$action"
        (
          sleep "$gate_after"
          timeout --signal=TERM --kill-after=2s 75s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" \
              --active-clock-gate "$gate_timeout"
        ) >"$MCR03_RUN_DIR/map-call-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == course-environment:* ]]; then
        IFS=: read -r _ gate_after gate_timeout <<<"$action"
        (
          sleep "$gate_after"
          MCR07_ENVIRONMENT_TRACE=1 timeout --signal=TERM --kill-after=2s 75s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" \
              --active-clock-gate "$gate_timeout"
        ) >"$MCR03_RUN_DIR/map-call-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == course-environment-before-race:* ]]; then
        IFS=: read -r _ gate_after gate_timeout <<<"$action"
        (
          sleep "$gate_after"
          MCR07_ENVIRONMENT_TRACE=1 timeout --signal=TERM --kill-after=2s 75s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" \
              --environment-before-race "$gate_timeout"
        ) >"$MCR03_RUN_DIR/map-call-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == selector-state:* ]]; then
        IFS=: read -r _ trace_after target_row target_slot <<<"$action"
        (
          sleep "$trace_after"
          timeout --signal=TERM --kill-after=2s 50s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" \
              --selector-state "$target_row" "$target_slot"
        ) >"$MCR03_RUN_DIR/selector-state-trace.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == course-point-query-before-race:* ]]; then
        IFS=: read -r _ gate_after gate_timeout <<<"$action"
        (
          sleep "$gate_after"
          MCR07_ENVIRONMENT_TRACE=1 MCR07_POINT_QUERY_TRACE=1 \
            timeout --signal=TERM --kill-after=2s 75s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-call.py" \
              --environment-before-race "$gate_timeout"
        ) >"$MCR03_RUN_DIR/point-face-query-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == map-loader:* ]]; then
        trace_after="${action#map-loader:}"
        (
          sleep "$trace_after"
          timeout --signal=TERM --kill-after=2s 60s \
            python3 -u "$(dirname "$0")/mcr03-winedbg-map-loader.py" \
              "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
        ) >"$MCR03_RUN_DIR/map-loader-entry.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == mcr10-seed-boundary:* ]]; then
        trace_after="${action#*:}"
        timeout_seconds=$((seconds + 5))
        (
          sleep "$trace_after"
          timeout --signal=TERM --kill-after=2s "${timeout_seconds}s" \
            python3 -u "$(dirname "$0")/mcr10-winedbg-seed-trace.py"
        ) >"$MCR03_RUN_DIR/mcr10-seed-boundary-launch.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == drive:* ]]; then
        (
          python3 "${action#drive:}"
        ) >"$MCR03_RUN_DIR/drive.log" 2>&1 &
        input_pids+=("$!")
      elif [[ "$action" == move:* ]]; then
        IFS=: read -r _ move_after move_x move_y <<<"$action"
        (
          sleep "$move_after"
          python3 "$(dirname "$0")/mcr03-x11-click.py" "$move_x" "$move_y" --move-only
        ) >"$MCR03_RUN_DIR/move-input-$click_index.log" 2>&1 &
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
    if (( ${#gated_entries[@]} > 0 )); then
      (
        qa_index=0
        for entry in "${gated_entries[@]}"; do
          IFS=: read -r g_after g_x g_y g_ref g_timeout min_bytes pause_ms <<<"$entry"
          if [[ "$g_ref" == qa ]]; then
            [[ "${MCR_QA_SHIM_ACTIVE:-0}" == 1 ]]
            channel="$WINEPREFIX/drive_c/qa-io/$g_timeout"
            while (( min_bytes > 0 )); do
              kill -0 "$game_pid" 2>/dev/null || exit 1
              if [[ -f "$channel" ]] && (( $(stat -c %s -- "$channel") >= min_bytes )); then
                break
              fi
              sleep 0.2
            done
            printf -v g_sleep '%d.%03d' $(( pause_ms / 1000 )) $(( pause_ms % 1000 ))
            sleep "$g_sleep"
            kill -0 "$game_pid" 2>/dev/null || exit 1
            ((qa_index += 1))
            # QA menus wait for this screenshot before receiving input. Allow
            # for I/O contention on long traces, keeping the session deadline.
            capture_root_with_timing "$MCR03_RUN_DIR/picker-qa-$qa_index.ppm" 20s
            python3 "$(dirname "$0")/mcr03-x11-click.py" "$g_x" "$g_y"
            echo "$qa_index $g_timeout $min_bytes $pause_ms $g_x $g_y" >>"$MCR03_RUN_DIR/qa-clicks.txt"
            continue
          fi
          now_ms=$(( ($(date +%s%N) - gate_t0_ns) / 1000000 ))
          wait_ms=$(( g_after * 1000 - now_ms ))
          if (( wait_ms > 0 )); then
            printf -v g_sleep '%d.%03d' $(( wait_ms / 1000 )) $(( wait_ms % 1000 ))
            sleep "$g_sleep"
          fi
          python3 "$(dirname "$0")/mcr03-gate-wait.py" "$g_ref" "$g_timeout" \
            "$MCR03_RUN_DIR/gate-log.txt" "t=$g_after x=$g_x y=$g_y" || true
          python3 "$(dirname "$0")/mcr03-x11-click.py" "$g_x" "$g_y"
        done
      ) >"$MCR03_RUN_DIR/gated-click-input.log" 2>&1 &
      input_pids+=("$!")
    fi
    trap 'kill "$game_pid" "$watchdog_pid" "${input_pids[@]}" 2>/dev/null || true; wait "$game_pid" "$watchdog_pid" "${input_pids[@]}" 2>/dev/null || true' EXIT INT TERM
    if [[ "$capture" == 1 ]]; then
      for ((elapsed=0; elapsed<delay; elapsed++)); do
        kill -0 "$game_pid" 2>/dev/null || break
        sleep 1
      done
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

#!/usr/bin/env python3
"""Capture original and native frontend output to files and compare it.

Original: the headless Wine runner against a private PipeWire server whose only
sink is a null sink (no /dev/snd, no host sockets). Native: SDL's disk audio
driver under xvfb-run. Nothing is played to or recorded from a host device.
Raw audio stays under the ignored analysis/raw/qa-harness/fa/.

    mcr_frontend_audio_compare.py original --volume 100
    xvfb-run -a mcr_frontend_audio_compare.py native --volume 100
    mcr_frontend_audio_compare.py analyze --volume 100 [--volume 50]

With --race the three modes drive a Time Trial pause, resume, cancel and
re-entry instead, and analyze prints the sounding stretches of both sides.

With --scripted SCENARIO (a QA scenario such as audio_c0_crash) the race is
driven by its tick-indexed inputs on both sides, and analyze fits the one-shot
effects and compares the mix level in tick windows aligned on the green signal.
"""
import argparse
import contextlib
import dataclasses
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "analysis/raw/qa-harness/fa"
DAT = ROOT / "extracted/asphalt-duell/datfile.dat"
INI = ROOT / "analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini"
DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
RATE = 48000
VOLUME_OFFSET = 0x0A  # 0..100, formats/ASPHALT-DUELL-PROFILE.md

# (seconds after launch, action, label, argument); the same plan drives both.
PLAN = [
    (22, "click", "skip-intro", (320, 240)),
    (30, "move", "hover-single", (82, 112)),
    (34, "move", "hover-options", (82, 241)),
    (38, "key", "key-down", "Down"),
    (42, "click", "open-options", (82, 241)),
    (48, "move", "hover-slider", (60, 316)),
    (52, "click", "slider-left", (60, 316)),
    (56, "move", "hover-done", (92, 393)),
    (60, "move", "hover-slider-2", (60, 316)),
    (64, "click", "slider-right", (130, 316)),
    (68, "move", "hover-done-2", (92, 393)),
]
RUN_SECONDS = 78

# Time Trial pause, resume, cancel and re-entry with an idle car (FE-13).
RACE_PLAN = [
    (22, "click", "skip-intro", (320, 240)),
    (27, "click", "single-player", (82, 110)),
    (30, "click", "picker", (82, 110)),
    (33, "click", "picker-ok", (82, 398)),
    (36, "click", "time-trial", (530, 410)),
    (39, "click", "setup-ok", (443, 449)),
    (42, "click", "next-car", (530, 373)),
    (44, "click", "next-car-2", (530, 373)),
    (46, "click", "buy", (438, 432)),
    (50, "click", "race", (443, 449)),
    (64, "key", "pause", "Escape"),
    (71, "click", "resume", (320, 295)),
    (78, "key", "pause-2", "Escape"),
    (85, "click", "cancel", (320, 261)),
    (92, "click", "re-enter", (443, 449)),
    (105, "key", "pause-3", "Escape"),
    (112, "click", "cancel-2", (320, 261)),
]
RACE_RUN_SECONDS = 119  # the runner bounds inputs at 120 s


def sounding_segments(capture, floor_db=-70.0, window=RATE // 20):
    """[start, end, median dBFS] of the non-silent stretches of a capture."""
    count = len(capture) // window
    mono = capture[:count * window].reshape(count, window, 2)
    level = 10 * np.log10(np.maximum((mono ** 2).mean(axis=(1, 2)), 1e-20))
    segments, start = [], None
    for index, value in enumerate(np.r_[level, floor_db - 1]):
        if value > floor_db and start is None:
            start = index
        elif value <= floor_db and start is not None:
            segments.append([round(start * window / RATE, 2),
                             round(index * window / RATE, 2),
                             round(float(np.median(level[start:index])), 1)])
            start = None
    return segments


def race_report(volumes):
    """Print where each side sounds; short menu effects are left out."""
    for volume in volumes:
        for side in ("original", "native"):
            directory = OUT / f"race-{side}-{volume}"
            capture = load_capture(directory / "capture.raw",
                                   "s16")
            meta = json.loads((directory / "meta.json").read_text())
            print(f"== {side} volume {volume} seconds {len(capture) / RATE:.1f}")
            first = meta["inputs"][0]["wall_ns"]
            print("   inputs", " ".join(
                f"{i['label']}@{(i['wall_ns'] - first) / 1e9:.1f}"
                for i in meta["inputs"] if i["label"] in
                ("race", "pause", "resume", "pause-2", "cancel",
                 "re-enter", "pause-3", "cancel-2")))
            for start, end, level in sounding_segments(capture):
                if end - start >= 1.0:
                    print(f"   sound {start:7.2f}..{end:7.2f} "
                          f"({end - start:5.2f} s) median {level} dBFS")




def law_gain(volume, applications):
    """Amplitude of FUN_004429e0's table; volume is the 0..100 master.

    table[i] = trunc(1000*log2(i/255)) hundredths of dB, table[0] = -10000.
    """
    index = volume * 255 // 100
    if applications == 2:
        index = index * volume // 100
    hundredths = -10000 if index == 0 else math.trunc(1000 * math.log2(index / 255))
    return 10 ** (hundredths / 2000)


# ---- references ---------------------------------------------------------

def resource(index):
    with DAT.open("rb") as stream:
        stream.seek(index * 8)
        offset, size = struct.unpack("<II", stream.read(8))
        stream.seek(offset)
        return stream.read(size)


def resample_sinc(samples, rate, taps=32):
    """Band-limited reference: closer to Wine's DirectSound resampler."""
    positions = np.arange(int(len(samples) * RATE / rate)) * rate / RATE
    base = np.floor(positions).astype(int)
    out = np.zeros((len(positions), samples.shape[1]))
    for k in range(-taps + 1, taps + 1):
        index = base + k
        valid = (index >= 0) & (index < len(samples))
        distance = positions - index
        weight = np.sinc(distance) * (0.5 + 0.5 * np.cos(np.pi * distance / taps))
        out[valid] += samples[index[valid]] * weight[valid, None]
    return out


def resample(samples, rate):
    positions = np.arange(int(len(samples) * RATE / rate)) * rate / RATE
    return np.stack([np.interp(positions, np.arange(len(samples)), samples[:, c])
                     for c in range(samples.shape[1])], axis=1)


def effect(index, method=resample):
    mono = (np.frombuffer(resource(index), np.uint8).astype(float) - 128) / 128
    return method(np.repeat(mono[:, None], 2, axis=1), 22050)


def msd_audio(data):
    """The audio payload of every MSD0 chunk (formats/ASPHALT-DUELL-MSD.md)."""
    if data[:4] != b"MSD0":
        raise ValueError("resource is not an MSD0 container")
    position, chunks = 40, []
    while True:
        first, second = struct.unpack_from("<II", data, position)
        position += 8
        if first == 0 and second == 0:
            return b"".join(chunks)
        chunks.append(data[position:position + second])
        position += second + first


def soundtrack(entry=358):
    pcm = np.frombuffer(msd_audio(resource(entry)), "<i2").astype(float) / 32768
    return resample(pcm.reshape(-1, 2), 22050)


# ---- matching -----------------------------------------------------------

def correlate(signal, template):
    """Normalized correlation of mono template at every start in signal."""
    n = len(template)
    size = 1 << (len(signal) + n - 1).bit_length()
    full = np.fft.irfft(np.fft.rfft(signal, size) *
                        np.fft.rfft(template[::-1], size), size)
    dot = full[n - 1:len(signal)]
    squares = np.r_[0, np.cumsum(signal * signal)]
    energy = np.maximum(squares[n:] - squares[:-n], 1e-12)
    score = dot / np.sqrt(energy * np.dot(template, template))
    score[energy < n * 1e-8] = 0
    return score


def stereo_gains(segment, template):
    return [float(np.dot(segment[:, c], template[:, c]) /
                  np.dot(template[:, c], template[:, c])) for c in range(2)]


def find_effects(capture, templates, threshold=0.8, limit=40):
    """Greedy matching pursuit; returns events and the residual capture."""
    residual = capture.copy()
    events = []
    while len(events) < limit:
        mono = residual.mean(axis=1)
        best = None
        for name, template in templates.items():
            if len(template) > len(mono):
                continue
            score = correlate(mono, template.mean(axis=1))
            start = int(np.argmax(score))
            # Prefer the match that explains the most energy.
            segment = mono[start:start + len(template)]
            explained = float(score[start]) ** 2 * float(np.dot(segment, segment))
            if score[start] >= threshold and (best is None or explained > best[0]):
                best = (explained, name, start, float(score[start]))
        if best is None:
            break
        _, name, start, score = best
        template = templates[name]
        segment = residual[start:start + len(template)]
        gains = stereo_gains(segment, template)
        if max(gains) < 0.003:
            break
        segment -= template * gains
        events.append({"id": name, "time": start / RATE, "score": round(score, 4),
                       "gain_left": round(gains[0], 4), "gain_right": round(gains[1], 4)})
    return sorted(events, key=lambda e: e["time"]), residual


def movie_start(head, mono, window, complete):
    # A stalled movie can break up the loudest half second. Locate the
    # onset with a short probe, then score *every* full window separately.
    if complete:
        window = min(window, RATE // 20)
    anchors = range(0, min(len(mono), 6 * RATE) - window + 1, window)
    def power(at):
        return float(np.mean(mono[at:at + window] ** 2))
    anchor = (next((at for at in anchors if power(at) >= 0.01 ** 2), None)
              if complete else max(anchors, key=power))
    if anchor is None or power(anchor) < 0.01 ** 2:
        raise RuntimeError("no audible movie audio anchor")
    probe = mono[anchor:anchor + window]
    if complete:
        # Prefer the first occurrence when the music repeats. Overlap the
        # search blocks so a probe can straddle their boundary.
        block = 6 * RATE
        for at in range(0, len(head) - window + 1, block):
            score = correlate(head[at:at + block + window - 1], probe)
            candidates = np.flatnonzero(score >= 0.9)
            if len(candidates):
                stop = int(candidates[0]) + RATE // 4
                return at + int(np.argmax(score[:stop])) - anchor
        raise RuntimeError("movie audio onset was not found in the capture")
    return int(np.argmax(correlate(head, probe))) - anchor


def find_soundtrack(capture, reference, window=RATE // 2, *, complete=False):
    """Fit movie audio. Preserve gaps for a complete film and stop at an intro skip."""
    head = capture.mean(axis=1)
    mono = reference.mean(axis=1)
    if window <= 0 or min(len(head), len(mono), 6 * RATE) < window:
        raise ValueError("movie audio requires at least one complete window")
    start = movie_start(head, mono, window, complete)
    pieces, missed, clipped, quiet = [], [], [], []
    previous = start
    next_sample = next_offset = 0
    for offset in range(0, len(reference) - window + 1, window):
        template = reference[offset:offset + window]
        mono_template = template.mean(axis=1)
        if np.sqrt(np.mean(mono_template ** 2)) < 0.01:
            quiet.append(offset / RATE)
            continue
        predicted = previous + offset
        low = max(next_sample, predicted - RATE // 4)
        # After a gap, allow up to one extra second of playback delay.
        # Never reuse captured samples or award credit for a missed window.
        delay = min(RATE, offset - next_offset) if complete else 0
        high = min(len(capture), predicted + window + RATE // 4 + delay)
        if high - low < window:
            clipped.append(offset / RATE)
            continue
        local = correlate(head[low:high], mono_template)
        best = int(np.argmax(local))
        if local[best] < 0.9:
            truncated = predicted < 0 or predicted + window > len(capture)
            (clipped if truncated else missed).append(offset / RATE)
            if pieces and not complete:
                break  # skipped
            continue
        at = low + best
        if complete:
            next_sample, next_offset = at + window, offset + window
        gains = stereo_gains(capture[at:at + window], template)
        previous = at - offset
        pieces.append({"offset": offset / RATE, "lag": (at - offset - start) / RATE,
                       "score": float(local[best]), "gain_left": gains[0],
                       "gain_right": gains[1]})
    if not pieces:
        raise RuntimeError("movie audio was not found in the capture")
    median = lambda key: round(float(np.median([p[key] for p in pieces])), 4)
    result = {"start": start / RATE, "heard_seconds": pieces[-1]["offset"] + window / RATE,
              "pieces": len(pieces), "score": median("score"),
              "gain_left": median("gain_left"), "gain_right": median("gain_right"),
              "lag_drift_seconds": round(pieces[-1]["lag"] - pieces[0]["lag"], 4)}
    if complete:
        result.update(missed=missed, clipped=clipped, quiet=quiet,
                      window_seconds=window / RATE,
                      matched_seconds=len(pieces) * window / RATE,
                      minimum_correlation=round(min(p["score"] for p in pieces), 5))
    return result


def load_capture(path, sample_format="s16"):
    if sample_format == "f32":  # SDL's disk driver keeps the stream's floats
        data = np.fromfile(path, "<f4").astype(float)
    else:
        data = np.fromfile(path, "<i2").astype(float) / 32768
    return data[:len(data) // 2 * 2].reshape(-1, 2)


def stereo_silence(samples):
    """Count runs of exact silence lasting at least 5 ms in a 48 kHz stereo capture."""
    silent = ~np.any(samples, axis=1)
    edges = np.flatnonzero(np.diff(np.r_[False, silent, False])).reshape(-1, 2)
    lengths = edges[:, 1] - edges[:, 0]
    gaps = lengths[lengths >= RATE // 200]
    return dict(frames=len(samples), runs=len(gaps), silent_frames=int(gaps.sum()),
                longest_run_frames=int(gaps.max(initial=0)))


def analyze_capture(path, sample_format, method):
    capture = load_capture(path, sample_format)
    measured = find_soundtrack(capture, soundtrack())
    # Effects are searched after the skip so intro material cannot match them.
    begin = measured["start"] + measured["heard_seconds"]
    events, _ = find_effects(capture[int(begin * RATE):].copy(),
                             {str(i): effect(i, method) for i in (192, 193, 194)})
    # Onsets are relative to the first effect, the menu's slide after the skip.
    origin = events[0]["time"] if events else 0.0
    for event in events:
        event["onset"] = round(event.pop("time") - origin, 3)
    return {"duration": round(len(capture) / RATE, 2), "intro": measured,
            "events": events}


def pair_events(original, native):
    """Pair events in order; None when the heard sequences differ."""
    if [e["id"] for e in original] != [e["id"] for e in native]:
        return None
    return [{"id": a["id"], "onset_original": a["onset"], "onset_native": b["onset"],
             "gain_original": a["gain_left"], "gain_native": b["gain_left"],
             "gain_ratio": round(b["gain_left"] / a["gain_left"], 4),
             "pan_original": round(a["gain_right"] / a["gain_left"], 4),
             "pan_native": round(b["gain_right"] / b["gain_left"], 4)}
            for a, b in zip(original, native)]


# ---- original -----------------------------------------------------------

SERVER = r'''
set -eu
if [ "$1" -gt 0 ]; then
    # HOME is private tmpfs inside bwrap. Only the isolated server reads this.
    mkdir -p "$HOME/.config/pipewire/pipewire.conf.d"
    cat > "$HOME/.config/pipewire/pipewire.conf.d/99-mcr-clock.conf" <<EOF
context.properties = {
    default.clock.quantum = $1
    default.clock.min-quantum = $1
    default.clock.max-quantum = $1
}
EOF
fi
pipewire >"$R/pipewire.log" 2>&1 &
# The session manager can exit if the private core is still starting.
for attempt in $(seq 50); do
    timeout 1 pw-cli info 0 >/dev/null 2>&1 && break
    sleep 0.2
done
timeout 1 pw-cli info 0 >/dev/null
pipewire-pulse >"$R/pulse.log" 2>&1 &
wireplumber >"$R/wireplumber.log" 2>&1 &
export PULSE_SERVER="unix:$R/pulse/native"
for i in $(seq 50); do pactl info >/dev/null 2>&1 && break; sleep 0.2; done
pactl load-module module-null-sink sink_name=mcr_null rate=48000 >/dev/null
# WirePlumber can take several iterations to select the only sink.
for i in $(seq 50); do
    [ "$(pactl get-default-sink)" = mcr_null ] && break
    sleep 0.2
done
[ "$(pactl get-default-sink)" = mcr_null ] || pactl set-default-sink mcr_null
[ "$(pactl get-default-sink)" = mcr_null ]
[ "$(pactl list short sinks | cut -f2)" = mcr_null ]
[ "$(pactl list short sources | cut -f2)" = mcr_null.monitor ]
if [ "$1" -gt 0 ]; then
    pw-metadata -n settings > "$R/clock.log"
    for bound in min max; do
        grep -Fq "key:'clock.$bound-quantum' value:'$1'" "$R/clock.log"
    done
fi
touch "$R/.mcr-private-null-sink"
wait
'''


@contextlib.contextmanager
def private_audio_server(*, timeout=600, quantum=None):
    if quantum is not None and (type(quantum) is not int or quantum <= 0):
        raise ValueError("unsupported private PipeWire graph quantum")
    # A live recording owns its socket. Keep concurrent runs independent
    # and the socket name short enough for Unix domain sockets.
    runtime = OUT.parent / f"s{os.getpid():x}"
    if len(os.fsencode(runtime / "pulse/native")) >= 108:
        raise RuntimeError("private audio socket path too long")
    runtime.mkdir(parents=True, mode=0o700)
    inside = "/tmp/audio-runtime"
    server = subprocess.Popen([
        "bwrap", "--die-with-parent", "--unshare-net", "--unshare-pid", "--unshare-ipc",
        "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp",
        "--tmpfs", "/run/user", "--bind", str(runtime), inside, "--clearenv",
        "--setenv", "PATH", "/usr/bin:/bin", "--setenv", "HOME", "/tmp",
        "--setenv", "R", inside, "--setenv", "XDG_RUNTIME_DIR", inside,
        "--setenv", "PIPEWIRE_RUNTIME_DIR", inside,
        "timeout", str(timeout), "dbus-run-session", "--", "bash", "-c", SERVER,
        "mcr-private-audio", str(quantum or 0)])
    try:
        deadline = time.monotonic() + 20
        while not (runtime / ".mcr-private-null-sink").exists():
            if server.poll() is not None or time.monotonic() > deadline:
                raise RuntimeError("private audio server did not start")
            time.sleep(0.2)
        yield runtime
    finally:
        server.terminate()
        server.wait(timeout=10)
        shutil.rmtree(runtime)


@contextlib.contextmanager
def recording(runtime, path):
    env = {"PATH": "/usr/bin:/bin", "XDG_RUNTIME_DIR": str(runtime),
           "PULSE_SERVER": f"unix:{runtime}/pulse/native", "HOME": str(runtime)}
    recorder = subprocess.Popen(
        ["parec", "--device=mcr_null.monitor", "--raw", f"--rate={RATE}",
         "--format=s16le", "--channels=2", "--latency-msec=50", str(path)], env=env)
    try:
        yield env
    finally:
        recorder.terminate()
        recorder.wait(timeout=10)


def private_audio_environment(runtime, *, driver="pulseaudio"):
    environment = dict(SDL_AUDIODRIVER=driver, SDL_AUDIO_DRIVER=driver,
                       XDG_RUNTIME_DIR=str(runtime), PULSE_SERVER=f"unix:{runtime}/pulse/native")
    if driver == "pipewire":
        if not (runtime / ".mcr-private-null-sink").is_file() or not (runtime / "pipewire-0").is_socket():
            raise RuntimeError("private PipeWire socket is unavailable")
        environment.update(PIPEWIRE_RUNTIME_DIR=str(runtime), PIPEWIRE_REMOTE="pipewire-0")
    elif driver != "pulseaudio":
        raise ValueError("unsupported private SDL audio driver")
    return environment


def calibrate(runtime, directory):
    """Unity check: a half-scale tone through the private sink."""
    tone = (0.5 * 32767 * np.sin(2 * np.pi * 1000 * np.arange(RATE) / RATE)).astype("<i2")
    source = directory / "tone.raw"
    np.repeat(tone, 2).tofile(source)
    target = directory / "tone-capture.raw"
    with recording(runtime, target) as env:
        time.sleep(0.5)
        subprocess.run(["paplay", "--raw", f"--rate={RATE}", "--format=s16le",
                        "--channels=2", str(source)], env=env, check=True, timeout=20)
        time.sleep(0.5)
    return float(np.abs(load_capture(target)).max() / 0.5)


def profile_with_volume(source, volume):
    data = bytearray(source)
    data[VOLUME_OFFSET] = volume
    return bytes(data)


def run_original(volume, mount, race=False):
    plan = RACE_PLAN if race else PLAN
    seconds = RACE_RUN_SECONDS if race else RUN_SECONDS
    directory = OUT / f"{'race-' if race else ''}original-{volume}"
    shutil.rmtree(directory, ignore_errors=True)
    directory.mkdir(parents=True)
    config = directory / "config.txt"
    config.write_text("MODE=interactive\nPAUSE_AT_START=0\nEXIT_ON_DONE=0\n"
                      "FRONTEND_AUDIO_TRACE=1\nAUDIO_TRACE=1\n")
    args = ["--qa-shim-config", str(config), "--qa-io-dir", str(directory / "io")]
    for at, action, _, value in plan:
        if action == "key":
            args += ["--win32-key-hold-after", str(at), value, "150"]
        else:
            args += [f"--{action}-after", str(at), str(value[0]), str(value[1])]
    saved = INI.read_bytes()
    try:
        INI.write_bytes(profile_with_volume(saved, volume))
        with private_audio_server() as runtime:
            unity = calibrate(runtime, directory)
            env = {**os.environ, "MCR03_AUDIO_RUNTIME_DIR": str(runtime),
                   "MCR03_GAME_LANGUAGE": "english", "MCR03_CAPTURE_SCREEN": "1",
                   "MCR03_TIMEOUT_SECONDS": str(seconds),
                   "MCR03_CAPTURE_DELAY_SECONDS": str(seconds - 4)}
            with recording(runtime, directory / "capture.raw"):
                launched = time.time_ns()
                with (directory / "runner.log").open("wb") as log:
                    subprocess.run(["bash", str(ROOT / "analysis/scripts/run-mcr03-wine.sh"),
                                    *args, mount], env=env, stdout=log, stderr=log,
                                   check=True, timeout=400)
    finally:
        INI.write_bytes(saved)
    # Only intervals between inputs are used, so the common offset is free.
    inputs = [{"label": label, "wall_ns": launched + at * 10 ** 9}
              for at, _, label, _ in plan]
    (directory / "meta.json").write_text(json.dumps(
        {"inputs": inputs, "unity_gain": unity, "volume": volume}, indent=2))
    print("captured", directory, "unity gain", round(unity, 4))


# ---- native -------------------------------------------------------------

def run_native(volume, executable, race=False):
    plan = RACE_PLAN if race else PLAN
    spec = importlib.util.spec_from_file_location(
        "mcr_frontend_smoke", ROOT / "analysis/scripts/mcr-native-frontend-smoke.py")
    smoke = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(smoke)
    directory = OUT / f"{'race-' if race else ''}native-{volume}"
    shutil.rmtree(directory, ignore_errors=True)
    directory.mkdir(parents=True)
    profile = directory / "profile.ini"
    # The original's pinned profile, with only the volume byte changed.
    profile.write_bytes(profile_with_volume(INI.read_bytes(), volume))
    env = smoke.private_display_environment()
    env.update({"SDL_AUDIODRIVER": "disk", "SDL_AUDIO_DRIVER": "disk",
                "SDL_AUDIO_DISK_OUTPUT_FILE": str(directory / "capture.raw"),
                "MCR_FRONTEND_SOUND_LOG": str(directory / "sounds.txt")})
    inputs = []
    # The race viewer reopens the audio device and SDL's disk driver truncates
    # its file on each open, so the race plan records the private null sink.
    server = private_audio_server() if race else contextlib.nullcontext()
    with server as runtime, (
            recording(runtime, directory / "capture.raw") if race
            else contextlib.nullcontext()), \
            (directory / "process.log").open("wb") as log:
        if race:
            env.update(private_audio_environment(runtime))
        began = time.monotonic()
        process = subprocess.Popen(
            [str(executable), "--dat", str(DAT), "--font8",
             str(ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"),
             "--profile", str(profile)], cwd=ROOT, env=env, stdout=log, stderr=log)
        try:
            for at, action, label, value in plan:
                # The native intro starts at once; the original needs ~8 s.
                time.sleep(max(0, began + at - 8 - time.monotonic()))
                if process.poll() is not None:
                    raise RuntimeError("native frontend exited early")
                inputs.append({"label": label, "wall_ns": time.time_ns()})
                if action == "key":
                    smoke.key(value, 320, 240, env)
                else:
                    smoke.send_input(smoke.CLICK_HELPER, str(value[0]), str(value[1]),
                                     *(["--move-only"] if action == "move" else []),
                                     environment=env)
            time.sleep(4)
        finally:
            process.terminate()
            process.wait(timeout=5)
    (directory / "meta.json").write_text(json.dumps(
        {"inputs": inputs, "volume": volume,
         "executable_sha256": hashlib.sha256(executable.read_bytes()).hexdigest()},
        indent=2))
    print("captured", directory)


# ---- scripted race ------------------------------------------------------

# Zeitfahren course 0 with model 2, in the native frontend.
SCRIPTED_NATIVE_PLAN = RACE_PLAN[:4] + [
    (36, "click", "time-trial", (530, 410)),
    (39, "click", "mode-ok", (443, 449)),
    (42, "click", "next-car", (530, 373)),
    (45, "click", "next-car", (530, 373)),
    (48, "click", "buy", (438, 432)),
    (51, "click", "start", (443, 449)),
]


def load_qa():
    sys.path.insert(0, str(ROOT / "analysis"))
    from qa_harness import scenario as qa
    return qa


def run_scripted(side, name, executable, mount):
    qa = load_qa()
    sc = qa.resolve_scenario(str(ROOT / f"analysis/qa_harness/scenarios/{name}.json"))
    directory = OUT / f"scripted-{name}-{side}"
    shutil.rmtree(directory, ignore_errors=True)
    directory.mkdir(parents=True)
    saved = INI.read_bytes()
    if side == "original":
        config = directory / "config.txt"
        qa.write_shim_config(config, dataclasses.replace(sc, render_stride=1),
                             mode="batch")
        clicks, start = qa.build_zeitfahren_clicks(sc.course, sc.model)
        args = ["--qa-shim-config", str(config), "--qa-io-dir",
                str(directory / "io"), "--skip-trailer-after", "60"]
        for at, x, y in clicks:
            args += ["--click-after", str(at), str(x), str(y)]
        try:
            INI.write_bytes(profile_with_volume(saved, 100))
            with private_audio_server() as runtime:
                env = {**os.environ, "MCR03_AUDIO_RUNTIME_DIR": str(runtime),
                       "MCR03_GAME_LANGUAGE": "english", "MCR03_CAPTURE_SCREEN": "1",
                       "MCR03_CAPTURE_DELAY_SECONDS": str(start + 8),
                       "MCR03_TIMEOUT_SECONDS": str(max(220, start + 60))}
                with recording(runtime, directory / "capture.raw"), \
                        (directory / "runner.log").open("wb") as log:
                    subprocess.run(
                        ["bash", str(ROOT / "analysis/scripts/run-mcr03-wine.sh"),
                         *args, mount], env=env, stdout=log, stderr=log,
                        check=True, timeout=max(220, start + 60) + 60)
        finally:
            INI.write_bytes(saved)
    else:
        spec = importlib.util.spec_from_file_location(
            "mcr_frontend_smoke", ROOT / "analysis/scripts/mcr-native-frontend-smoke.py")
        smoke = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(smoke)
        profile = directory / "profile.ini"
        profile.write_bytes(profile_with_volume(saved, 100))
        inputs = directory / "input-script.txt"
        # Both sides count ticks from the race load, countdown included.
        inputs.write_text("".join(
            f"{span.start_tick} {span.end_tick} {span.mask}\n" for span in sc.spans))
        env = smoke.private_display_environment()
        with private_audio_server() as runtime, \
                recording(runtime, directory / "capture.raw"), \
                (directory / "process.log").open("wb") as log:
            env.update({**private_audio_environment(runtime),
                        "MCR_QA_INPUT_SCRIPT": str(inputs),
                        "MCR_QA_INPUT_PACED": "1",
                        "MCR_AUDIO_EVENT_LOG": str(directory / "events.csv")})
            process = subprocess.Popen(
                [str(executable), "--dat", str(DAT), "--font8",
                 str(ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"),
                 "--profile", str(profile)], cwd=ROOT, env=env, stdout=log, stderr=log)
            try:
                began = time.monotonic()
                for at, _, _, value in SCRIPTED_NATIVE_PLAN:
                    time.sleep(max(0, began + at - 20 - time.monotonic()))
                    smoke.send_input(smoke.CLICK_HELPER, str(value[0]),
                                     str(value[1]), environment=env)
                time.sleep(sc.max_sim_ticks / 120 + 6)
            finally:
                process.terminate()
                process.wait(timeout=5)
    print("captured", directory)


# Requests of the scripted scenarios' queue traces, equal on both sides
# (analysis/evidence/MCR-11-2-RACE-AUDIO.md): (tick, resource).
SCRIPTED_REQUESTS = {
    "audio_c0_crash": [(119, 360), (239, 360), (359, 361), (795, 368), (867, 368)],
    "audio_c0_destruction": [(36, 364), (119, 360), (239, 360), (359, 361)],
}


def scripted_report(name):
    """One-shot gains, and 250-tick-aligned mix levels, at the traced ticks.

    The batch-mode original runs slower than real time, so time is mapped to
    ticks piecewise linearly through the found one-shot onsets.
    """
    qa = load_qa()
    sc = qa.resolve_scenario(str(ROOT / f"analysis/qa_harness/scenarios/{name}.json"))
    result = {}
    for side, method in (("original", resample_sinc), ("native", resample)):
        capture = load_capture(OUT / f"scripted-{name}-{side}" / "capture.raw")
        mono = capture.mean(axis=1)
        # Locate the green signal first; requests are searched in time order.
        green = effect(361, method)
        green_at = int(np.argmax(correlate(mono, green.mean(axis=1))))
        anchors, one_shots = [(359, green_at)], []
        previous = following = (359, green_at)
        requests = SCRIPTED_REQUESTS[name]
        # Backwards from the green signal first, then forwards.
        for tick, resource_id in (
                sorted((r for r in requests if r[0] < 359), reverse=True)
                + sorted(r for r in requests if r[0] >= 359)):
            template = effect(resource_id, method)
            if tick == 359:
                at = green_at
            else:
                # 0.4 to 1.9 s per 120 ticks backwards, up to 2.5 s forwards.
                if tick < 359:
                    low = following[1] - int((following[0] - tick) / 120 * 1.9 * RATE)
                    high = following[1] - int((following[0] - tick) / 120 * 0.4 * RATE)
                else:
                    low = previous[1] + int((tick - previous[0]) / 120 * 0.4 * RATE)
                    high = previous[1] + int((tick - previous[0]) / 120 * 2.5 * RATE)
                low = max(0, low)
                score = correlate(mono[low:high + len(template)], template.mean(axis=1))
                at = low + int(np.argmax(score))
                anchors.append((tick, at))
            score = float(correlate(mono[at:at + len(template)],
                                    template.mean(axis=1))[0])
            gains = stereo_gains(capture[at:at + len(template)], template)
            one_shots.append({"tick": tick, "id": resource_id,
                              "time": round(at / RATE, 3), "score": round(score, 3),
                              "gain": [round(g, 4) for g in gains]})
            if tick >= 359:
                previous = (tick, at)
            else:
                following = (tick, at)
        anchors.sort()
        one_shots.sort(key=lambda e: e["tick"])
        ticks, samples = zip(*anchors)
        rate_before = (samples[1] - samples[0]) / (ticks[1] - ticks[0])
        rate_after = (samples[-1] - samples[-2]) / (ticks[-1] - ticks[-2])

        def sample_of(tick):
            if tick < ticks[0]:
                return samples[0] - (ticks[0] - tick) * rate_before
            if tick > ticks[-1]:
                return samples[-1] + (tick - ticks[-1]) * rate_after
            return float(np.interp(tick, ticks, samples))

        levels = []
        for tick in range(0, sc.max_sim_ticks - 59, 60):
            window = capture[max(0, int(sample_of(tick))):int(sample_of(tick + 60))]
            power = float((window ** 2).mean()) if len(window) else 0.0
            levels.append([tick, round(10 * math.log10(max(power, 1e-12)), 1)])
        result[side] = {"one_shots": one_shots, "levels": levels}
    (OUT / f"scripted-{name}.json").write_text(json.dumps(result, indent=1))
    for a, b in zip(result["original"]["one_shots"], result["native"]["one_shots"]):
        print("one-shot", a["tick"], a["id"], "original", a["gain"], a["score"],
              "native", b["gain"], b["score"])
    print("ticks original native difference (dBFS RMS, 60-tick windows)")
    for (tick, a), (_, b) in zip(result["original"]["levels"],
                                 result["native"]["levels"]):
        print(tick, a, b, round(b - a, 1))


# ---- report -------------------------------------------------------------

def report(volumes):
    with DAT.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != DAT_SHA256:
            raise SystemExit("DAT SHA-256 mismatch")
    result = {}
    for volume in volumes:
        sides = {}
        for side in ("original", "native"):
            directory = OUT / f"{side}-{volume}"
            meta = json.loads((directory / "meta.json").read_text())
            sides[side] = analyze_capture(
                directory / "capture.raw", "f32" if side == "native" else "s16",
                resample if side == "native" else resample_sinc)
            sides[side]["unity_gain"] = meta.get("unity_gain")
        sides["paired"] = pair_events(sides["original"]["events"],
                                      sides["native"]["events"])
        sides["intro_gain_ratio"] = round(
            sides["native"]["intro"]["gain_left"] /
            sides["original"]["intro"]["gain_left"], 4)
        sides["law"] = {"intro": round(law_gain(volume, 1), 4),
                        "effect": round(law_gain(volume, 2), 4)}
        result[str(volume)] = sides
    (OUT / "report.json").write_text(json.dumps(result, indent=2) + "\n")
    for volume, sides in result.items():
        print(f"== volume {volume}  law {sides['law']}  "
              f"intro native/original {sides['intro_gain_ratio']}")
        for side in ("original", "native"):
            data = sides[side]
            print(f"-- {side} unity={data['unity_gain']} intro={data['intro']}")
            print("   heard:", " ".join(e["id"] for e in data["events"]))
        if sides["paired"] is None:
            print("-- heard sequences DIFFER")
            continue
        print("-- id  onset(orig, native)  gain(orig, native)  ratio  pan(orig, native)")
        for e in sides["paired"]:
            print(f"   {e['id']} {e['onset_original']:7.3f} {e['onset_native']:7.3f}  "
                  f"{e['gain_original']:.4f} {e['gain_native']:.4f}  {e['gain_ratio']:.3f}  "
                  f"{e['pan_original']:.3f} {e['pan_native']:.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("original", "native", "analyze"))
    parser.add_argument("--race", action="store_true",
                        help="use the pause/cancel/re-entry race plan")
    parser.add_argument("--scripted", metavar="SCENARIO",
                        help="drive a race with a QA scenario's inputs")
    parser.add_argument("--volume", type=int, action="append", choices=range(101),
                        metavar="0..100")
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--mount", default="/mnt/asphalt")
    args = parser.parse_args()
    volumes = args.volume or [100]
    if args.scripted:
        if args.mode == "analyze":
            scripted_report(args.scripted)
        else:
            run_scripted(args.mode, args.scripted, args.exe.resolve(), args.mount)
    elif args.mode == "analyze":
        (race_report if args.race else report)(volumes)
    elif args.mode == "original":
        for volume in volumes:
            run_original(volume, args.mount, args.race)
    else:
        for volume in volumes:
            run_native(volume, args.exe.resolve(), args.race)


if __name__ == "__main__":
    main()

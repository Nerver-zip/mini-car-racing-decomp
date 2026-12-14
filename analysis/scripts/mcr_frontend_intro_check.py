#!/usr/bin/env python3
"""Check the native intro's skip inputs and pacing under a private Xvfb.

Run with xvfb-run. Default: which inputs skip the intro. --natural: play the
whole intro (about 183 s) with SDL's disk audio driver and report frame times
against the original rule and the recorded soundtrack. Output stays under the
ignored analysis/raw/qa-harness/intro/; nothing reaches a host device.
"""
import argparse
import ctypes
import ctypes.util
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "analysis/raw/qa-harness/intro"
DAT = ROOT / "extracted/asphalt-duell/datfile.dat"
FONT = ROOT / "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, ROOT / "analysis/scripts" / file)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


smoke = load("mcr_smoke", "mcr-native-frontend-smoke.py")


def button(number, press, env):
    """One XTEST button transition on the private display."""
    x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
    xtst = ctypes.CDLL(ctypes.util.find_library("Xtst"))
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    for function in (x11.XSync, x11.XCloseDisplay, xtst.XTestFakeButtonEvent):
        function.argtypes = None
    display = ctypes.c_void_p(x11.XOpenDisplay(env["DISPLAY"].encode()))
    xtst.XTestFakeButtonEvent(display, number, int(press), ctypes.c_ulong(0))
    x11.XSync(display, 0)
    x11.XCloseDisplay(display)


def read_trace(path):
    if not path.is_file():
        return []
    rows = [line.split() for line in path.read_text().splitlines()]
    return [(r[0], int(r[1]), int(r[2])) for r in rows if len(r) == 3]


class Intro:
    def __init__(self, executable, name, audio="dummy", empty_profile=False):
        self.directory = OUT / name
        shutil.rmtree(self.directory, ignore_errors=True)
        self.directory.mkdir(parents=True)
        self.trace = self.directory / "trace.txt"
        self.states = self.directory / "states.txt"
        self.env = smoke.private_display_environment()
        self.env.update({"SDL_AUDIODRIVER": audio, "SDL_AUDIO_DRIVER": audio,
                         "SDL_AUDIO_DISK_OUTPUT_FILE": str(self.directory / "capture.raw"),
                         "MCR_FRONTEND_INTRO_LOG": str(self.trace),
                         "MCR_FRONTEND_STATE_LOG": str(self.states)})
        profile = (["--profile", str(self.directory / "missing-profile.ini")]
                   if empty_profile else ["--no-profile"])
        if empty_profile:
            captures = self.directory / "captures"
            captures.mkdir()
            self.env["MCR_FRONTEND_CAPTURE_SEQUENCE"] = str(captures)
        self.log = (self.directory / "process.log").open("wb")
        self.process = subprocess.Popen(
            [str(executable), "--frontend", *profile, "--dat", str(DAT),
             "--font8", str(FONT)], cwd=ROOT, env=self.env, stdout=self.log,
            stderr=self.log)
        self.wait(lambda rows: any(r[0] == "present" for r in rows), 15)

    def wait(self, condition, seconds):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if condition(read_trace(self.trace)):
                return True
            if self.process.poll() is not None:
                raise RuntimeError("native frontend exited early")
            time.sleep(0.05)
        return False

    def ended(self, seconds=1.0):
        return self.wait(lambda rows: any(r[0] in ("interrupted", "completed")
                                          for r in rows), seconds)

    def close(self):
        self.process.terminate()
        self.process.wait(timeout=5)
        self.log.close()


def check_inputs(executable):
    intro = Intro(executable, "pointer")
    try:
        for key in ("Alt_L", "F10"):  # system keys; also focuses the window
            smoke.key(key, 320, 240, intro.env)
        assert not intro.ended(), "a system key skipped the intro"
        for number in (3, 2):
            button(number, True, intro.env)
            button(number, False, intro.env)
        assert not intro.ended(), "a right or middle click skipped the intro"
        button(1, True, intro.env)
        assert not intro.ended(), "the left press skipped the intro"
        button(1, False, intro.env)
        assert intro.ended(), "the left release did not skip the intro"
    finally:
        intro.close()
    intro = Intro(executable, "key")
    try:
        smoke.key("a", 320, 240, intro.env)
        assert intro.ended(), "a key did not skip the intro"
    finally:
        intro.close()
    print("PASS: Alt, F10, right, middle and left press ignored; "
          "left release and a key skip")


def check_reactivation(executable):
    """Move focus away and back on the private X server, without key input."""
    intro = Intro(executable, f"reactivation-{time.time_ns()}")
    display = None
    try:
        smoke.key("Alt_L", 320, 240, intro.env)
        assert not intro.ended(0.3), "initial focus skipped the intro"
        x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
        x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        x11.XOpenDisplay.restype = ctypes.c_void_p
        x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        x11.XDefaultRootWindow.restype = ctypes.c_ulong
        x11.XGetInputFocus.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong),
                                      ctypes.POINTER(ctypes.c_int)]
        x11.XSetInputFocus.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int,
                                      ctypes.c_ulong]
        x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
        x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        display = x11.XOpenDisplay(intro.env["DISPLAY"].encode())
        if not display:
            raise RuntimeError("could not open private X display")
        window = ctypes.c_ulong()
        revert = ctypes.c_int()
        x11.XGetInputFocus(display, ctypes.byref(window), ctypes.byref(revert))
        assert window.value > 1, "native window has no input focus"
        root = x11.XDefaultRootWindow(display)
        x11.XSetInputFocus(display, root, 1, 0)
        x11.XSync(display, 0)
        time.sleep(0.3)
        before = sum(kind == "present" for kind, _, _ in read_trace(intro.trace))
        assert not intro.ended(0.3), "focus loss ended the intro"
        after = sum(kind == "present" for kind, _, _ in read_trace(intro.trace))
        assert after == before, "intro kept presenting while deactivated"
        x11.XSetInputFocus(display, window.value, 1, 0)
        x11.XSync(display, 0)
        assert intro.ended(3), "reactivation did not end the intro"
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline and not intro.states.is_file():
            time.sleep(0.05)
        assert intro.states.is_file(), "frontend did not appear after reactivation"
        states = intro.states.read_text().splitlines()
        assert states and states[-1].split()[0] in ("main_menu", "first_run_driver_prompt"), states
        print("PASS: focus loss waits; reactivation ends the intro")
    finally:
        if display:
            x11.XCloseDisplay(display)
        intro.close()


def check_natural(executable):
    intro = Intro(executable, f"natural-{time.time_ns()}", "disk")
    try:
        if not intro.ended(200):
            raise RuntimeError("the intro did not end")
        time.sleep(1)
    finally:
        intro.close()
    rows = read_trace(intro.trace)
    shown = [(n, t) for kind, n, t in rows if kind == "present"]
    late = sorted((t - n * 50_000) / 1000 for n, t in shown)
    audio = load("mcr_audio", "mcr_frontend_audio_compare.py")
    heard = audio.find_soundtrack(audio.load_capture(intro.directory / "capture.raw", "f32"),
                                  audio.soundtrack())
    worst = max(shown, key=lambda item: item[1] - item[0] * 50_000)[0]
    result = {
        "latest_frame": worst,
        "presented": len(shown),
        "dropped": sum(kind == "drop" for kind, _, _ in rows),
        "last_frame": shown[-1][0],
        "late_ms": {"min": late[0], "median": late[len(late) // 2],
                    "p99": late[len(late) * 99 // 100], "max": late[-1]},
        "audio_start_ms": next(t for k, _, t in rows if k == "audio") / 1000,
        "end_s": rows[-1][2] / 1e6,
        "end": rows[-1][0],
        "soundtrack": heard,
    }
    (intro.directory / "report.json").write_text(json.dumps(result, indent=2))
    (intro.directory / "capture.raw").unlink()
    print(json.dumps(result, indent=2))
    # Lateness is measured after SDL's present returns, so a loaded host can
    # delay single frames; none may be early or dropped by the original rule.
    assert result["end"] == "completed" and result["dropped"] == 0
    assert late[0] >= 0 and result["late_ms"]["p99"] < 50
    assert heard["lag_drift_seconds"] == 0
    assert abs(result["end_s"] - 182.45) < 0.1


def check_natural_empty_profile(executable):
    """Verify the arrival state; the separate --natural check measures pacing."""
    intro = Intro(executable, f"natural-empty-{time.time_ns()}", empty_profile=True)
    try:
        if not intro.ended(200):
            raise RuntimeError("the intro did not end")
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline and not intro.states.is_file():
            time.sleep(0.05)
        states = intro.states.read_text().splitlines() if intro.states.is_file() else []
        if not states or states[0].split()[0] != "first_run_driver_prompt":
            raise RuntimeError(f"unexpected empty-profile arrival: {states}")
        rows = read_trace(intro.trace)
        if not any(kind == "completed" for kind, _, _ in rows):
            raise RuntimeError("intro did not finish naturally")
        if not (intro.directory / "captures/frontend-1.bmp").is_file():
            raise RuntimeError("missing first-run capture after natural intro")
        print(f"PASS natural empty-profile arrival: {intro.directory}")
    finally:
        intro.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--natural", action="store_true")
    parser.add_argument("--empty-profile", action="store_true",
                        help="check first-run arrival after the natural intro")
    args = parser.parse_args()
    if not DAT.is_file() or not FONT.is_file():
        print("SKIP: local game data is missing")
        return 0
    if args.empty_profile and not args.natural:
        parser.error("--empty-profile requires --natural")
    if args.natural and args.empty_profile:
        check_natural_empty_profile(args.exe.resolve())
    elif args.natural:
        check_natural(args.exe.resolve())
    else:
        check_inputs(args.exe.resolve())
        check_reactivation(args.exe.resolve())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

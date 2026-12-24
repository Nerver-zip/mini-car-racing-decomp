#!/usr/bin/env python3
"""Drive normal Championship routes inside a private Xvfb display.

The game receives ordinary mouse and keyboard events and a private copy of
each profile. Local runs enable observation-only race logging. Use ``--probe-xvfb``
to check the display isolation and screenshot path without launching the game.
"""

from __future__ import annotations

import argparse
from contextlib import suppress
import ctypes
import ctypes.util
import datetime
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from typing import Iterable


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "analysis/scripts"))
SMOKE_SCRIPT = ROOT / "analysis/scripts/mcr-native-frontend-smoke.py"
SCENARIO_SCRIPT = ROOT / "analysis/scripts/mcr-frontend-scenario.py"
CLICK_HELPER = ROOT / "analysis/scripts/mcr03-x11-click.py"
KEY_HELPER = ROOT / "analysis/scripts/mcr03-x11-key.py"
# A full Moon race can exceed three minutes under software rendering.
RACE_RESULT_TIMEOUT = 330
SNAPSHOT_GENERATOR = ROOT / "build/core/mcr_championship_route_tests"
OUTPUT_ROOT = ROOT / "analysis/raw/mcr15/native-smoke"
DISPLAY_VARS = ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "XAUTHORITY",
                "SDL_VIDEODRIVER", "SDL_VIDEO_DRIVER")


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load helper module: {path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


smoke = load_module("mcr15_native_smoke", SMOKE_SCRIPT)
scenario = load_module("mcr15_scenario", SCENARIO_SCRIPT)


def wine_peer() -> bool:
    """A Windows build under Wine: the input helpers focus its top-level
    window and the monitor ignores Wine's 1x1 helper window."""
    return os.environ.get("MCR_X11_FOCUS_TOPLEVEL") == "1"


class XWindowAttributes(ctypes.Structure):
    """The Xlib XWindowAttributes layout needed for visible root children."""

    _fields_ = [
        ("x", ctypes.c_int),
        ("y", ctypes.c_int),
        ("width", ctypes.c_int),
        ("height", ctypes.c_int),
        ("border_width", ctypes.c_int),
        ("depth", ctypes.c_int),
        ("visual", ctypes.c_void_p),
        ("root", ctypes.c_ulong),
        ("window_class", ctypes.c_int),
        ("bit_gravity", ctypes.c_int),
        ("win_gravity", ctypes.c_int),
        ("backing_store", ctypes.c_int),
        ("backing_planes", ctypes.c_ulong),
        ("backing_pixel", ctypes.c_ulong),
        ("save_under", ctypes.c_int),
        ("colormap", ctypes.c_ulong),
        ("map_installed", ctypes.c_int),
        ("map_state", ctypes.c_int),
        ("all_event_masks", ctypes.c_long),
        ("your_event_mask", ctypes.c_long),
        ("do_not_propagate_mask", ctypes.c_long),
        ("override_redirect", ctypes.c_int),
        ("screen", ctypes.c_void_p),
    ]


# PIL opens a separate X connection while holding the interpreter lock.
# Do not start a grab while the monitor is inspecting the server, or vice versa.
display_lock = threading.Lock()


class X11Windows:
    """Read mapped top-level windows directly from the private X server."""

    def __init__(self) -> None:
        lib = ctypes.util.find_library("X11")
        if not lib:
            raise RuntimeError("libX11 is required to verify native window identity")
        self.x11 = ctypes.CDLL(lib)
        self.x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        self.x11.XOpenDisplay.restype = ctypes.c_void_p
        self.x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        self.x11.XDefaultRootWindow.restype = ctypes.c_ulong
        self.x11.XQueryTree.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong,
            ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_ulong),
            ctypes.POINTER(ctypes.POINTER(ctypes.c_ulong)),
            ctypes.POINTER(ctypes.c_uint),
        ]
        self.x11.XQueryTree.restype = ctypes.c_int
        self.x11.XGetWindowAttributes.argtypes = [
            ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(XWindowAttributes)]
        self.x11.XGetWindowAttributes.restype = ctypes.c_int
        for method in (self.x11.XGrabServer, self.x11.XUngrabServer, self.x11.XFlush):
            method.argtypes = [ctypes.c_void_p]
        self.x11.XFree.argtypes = [ctypes.c_void_p]
        self.x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        self.display = self.x11.XOpenDisplay(None)
        if not self.display:
            raise RuntimeError("cannot connect to the private Xvfb display")
        self.root = self.x11.XDefaultRootWindow(self.display)

    def mapped_root_children(self) -> list[int]:
        # Inspect one consistent snapshot. SDL may otherwise destroy an
        # unmapped helper between XQueryTree and XGetWindowAttributes.
        with display_lock:
            self.x11.XGrabServer(self.display)
            try:
                return self._mapped_snapshot()
            finally:
                self.x11.XUngrabServer(self.display)
                self.x11.XFlush(self.display)

    def _mapped_snapshot(self) -> list[int]:
        root_return = ctypes.c_ulong()
        parent_return = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not self.x11.XQueryTree(
                self.display, self.root, ctypes.byref(root_return),
                ctypes.byref(parent_return), ctypes.byref(children), ctypes.byref(count)):
            raise RuntimeError("XQueryTree failed on the private Xvfb root")
        windows: list[int] = []
        self.geometry: dict[int, tuple[int, int, int, int, int]] = {}
        helpers: list[int] = []
        try:
            # XQueryTree lists the root's children from bottom to top.
            for index in range(count.value):
                window = int(children[index])
                attrs = XWindowAttributes()
                if self.x11.XGetWindowAttributes(self.display, window, ctypes.byref(attrs)) and \
                        attrs.map_state == 2:
                    self.geometry[window] = (attrs.x, attrs.y, attrs.width, attrs.height,
                                             attrs.override_redirect)
                    if wine_peer() and attrs.override_redirect and not self._named(window):
                        # Wine's unnamed override-redirect helpers (a 1x1
                        # window, the GL surface of a hidden SDL window)
                        # stay below the game window and receive no input.
                        # One above the game window could intercept input.
                        if windows:
                            helpers.append(window)
                        continue
                    windows.append(window)
        finally:
            if children:
                self.x11.XFree(children)
        return sorted(windows + helpers)

    def _named(self, window: int) -> bool:
        name = ctypes.c_char_p()
        self.x11.XFetchName.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(ctypes.c_char_p)]
        found = self.x11.XFetchName(self.display, window, ctypes.byref(name))
        named = bool(found and name.value)
        if found and name:
            self.x11.XFree(ctypes.cast(name, ctypes.c_void_p))
        return named

    def close(self) -> None:
        if self.display:
            self.x11.XCloseDisplay(self.display)
            self.display = None


class WindowMonitor:
    """Sample visible XIDs throughout each route and reject any replacement."""

    def __init__(self, windows: X11Windows, expected: int, output: Path) -> None:
        self.windows = windows
        self.expected = expected
        self.started = time.monotonic()
        self.output = output
        self.failures: list[str] = []
        self.stop_event = threading.Event()
        self.thread = threading.Thread(target=self._run, name="mcr15-window-monitor", daemon=True)
        self.thread.start()

    def _run(self) -> None:
        with self.output.open("w", encoding="ascii") as stream:
            stream.write("elapsed_seconds,mapped_root_window_ids\n")
            while not self.stop_event.is_set():
                try:
                    ids = self.windows.mapped_root_children()
                except Exception as error:  # preserve monitor errors for the main thread
                    self.failures.append(f"X11 window query failed: {error}")
                    break
                stream.write(f"{time.monotonic() - self.started:.3f},{' '.join(hex(i) for i in ids)}\n")
                stream.flush()
                if ids != [self.expected]:
                    self.failures.append(
                        f"mapped top-level windows changed: expected {[hex(self.expected)]}, "
                        f"observed {[hex(i) for i in ids]} "
                        f"(x, y, width, height, override): {self.windows.geometry}")
                    break
                self.stop_event.wait(0.05)

    def check(self) -> None:
        if self.failures:
            raise RuntimeError(self.failures[0])

    def close(self) -> None:
        self.stop_event.set()
        self.thread.join(timeout=2)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def clean_environment() -> dict[str, str]:
    return {key: value for key, value in os.environ.items() if key not in DISPLAY_VARS}


def wait_until_window(windows: X11Windows, process: subprocess.Popen,
                      timeout: float = 15.0) -> int:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native game exited before creating its window")
        ids = windows.mapped_root_children()
        if len(ids) == 1:
            return ids[0]
        if len(ids) > 1:
            raise RuntimeError(f"native game created multiple mapped top-level windows: {ids}")
        time.sleep(0.05)
    raise TimeoutError("native game did not map an X11 window")


def private_display() -> dict[str, str]:
    return smoke.private_display_environment()


def assert_xid(output: str, expected: int, monitor: WindowMonitor) -> None:
    match = re.search(r"window (0x[0-9a-fA-F]+) stable", output)
    if not match:
        raise RuntimeError(f"input helper did not report its target XID: {output.strip()}")
    found = int(match.group(1), 16)
    monitor.check()
    if found != expected:
        raise RuntimeError(f"input reached XID {found:#x}; original window is {expected:#x}")


def picture() -> tuple[int, int, int, int]:
    """Where the 640x480 picture is on this private screen (x, y, w, h).

    MCR_QA_SCREEN=WxH describes a borderless game on a larger screen, where
    it draws the largest 4:3 picture in the middle.
    """
    width, height = map(int, os.environ.get("MCR_QA_SCREEN", "640x480").split("x"))
    wide = min(width, height * 4 // 3)
    tall = min(height, width * 3 // 4)
    return (width - wide) // 2, (height - tall) // 2, wide, tall


def on_screen(x: int, y: int) -> tuple[int, int]:
    left, top, width, height = picture()
    return left + (2 * x + 1) * width // 1280, top + (2 * y + 1) * height // 960


def grab(display: str):
    from PIL import Image, ImageGrab
    left, top, width, height = picture()
    image = ImageGrab.grab(bbox=(left, top, left + width, top + height), xdisplay=display)
    return image if image.size == (640, 480) else image.resize((640, 480), Image.Resampling.NEAREST)


def send_click(x: int, y: int, environment: dict[str, str],
               xid: int, monitor: WindowMonitor) -> None:
    x, y = on_screen(x, y)
    result = subprocess.run(
        [sys.executable, str(CLICK_HELPER), str(x), str(y)], cwd=ROOT,
        env=environment, check=True, capture_output=True, text=True, timeout=12)
    assert_xid(result.stdout, xid, monitor)


def send_key(name: str, environment: dict[str, str],
             xid: int, monitor: WindowMonitor, hold_ms: int = 0) -> None:
    command = [sys.executable, str(KEY_HELPER), name, "320", "240"]
    if hold_ms:
        command.extend(("--hold-ms", str(hold_ms)))
    result = subprocess.run(command, cwd=ROOT, env=environment, check=True,
                            capture_output=True, text=True, timeout=hold_ms / 1000 + 12)
    assert_xid(result.stdout, xid, monitor)


def record_action(path: Path, action: str, xid: int, extra: dict | None = None) -> None:
    row = {"wall_time": datetime.datetime.now(datetime.timezone.utc).isoformat(),
           "action": action, "window_xid": hex(xid)}
    if extra:
        row.update(extra)
    with path.open("a", encoding="utf-8") as stream:
        stream.write(json.dumps(row, sort_keys=True) + "\n")


def latest_state_lines(path: Path) -> list[str]:
    return path.read_text(errors="replace").splitlines() if path.exists() else []


def wait_state(path: Path, expected: Iterable[str], after: int,
               process: subprocess.Popen, monitor: WindowMonitor,
               timeout: float = 20.0, *, slot: int | None = None) -> tuple[str, int]:
    expected = set(expected)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native process exited before state " + "/".join(sorted(expected)))
        monitor.check()
        lines = latest_state_lines(path)
        for index in range(after, len(lines)):
            fields = lines[index].split()
            if fields and fields[0] in expected and (slot is None or fields[1:2] == [str(slot)]):
                return fields[0], len(lines)
        time.sleep(0.05)
    raise TimeoutError("native frontend did not reach state " + "/".join(sorted(expected)))


def wait_race_started(path: Path, after_size: int, process: subprocess.Popen,
                      monitor: WindowMonitor, timeout: float = 45.0) -> str:
    """Return the startup log for the race launched after the recorded offset."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native game exited before its race view started")
        monitor.check()
        if path.is_file() and path.stat().st_size > after_size:
            with path.open("rb") as stream:
                stream.seek(after_size)
                appended = stream.read().decode("utf-8", errors="replace")
            if "original_drive_controls=" in appended:
                return appended
        time.sleep(0.05)
    raise TimeoutError("native game did not log entry to the race view")


def wait_for_startup(process: subprocess.Popen, environment: dict[str, str],
                        state_path: Path, monitor: WindowMonitor, initial="main_menu") -> int:
    # The first native intro screen is present before ordinary menu input.
    time.sleep(1.0)
    if process.poll() is not None:
        raise RuntimeError(f"native process exited during startup with code {process.returncode}")
    monitor.check()
    send_key("Escape", environment, monitor.expected, monitor)
    state, count = wait_state(state_path, (initial,), 0, process, monitor)
    return count


def capture_screen(environment: dict[str, str], path: Path) -> None:
    with display_lock:
        image = grab(environment["DISPLAY"])
    image.convert("RGB").save(path)


def wait_visible(seconds: float, monitor: WindowMonitor, process: subprocess.Popen) -> None:
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError("native process exited during gameplay")
        monitor.check()
        time.sleep(min(0.1, deadline - time.monotonic()))


def screenshot_checkpoint(name: str, out: Path, environment: dict[str, str],
                          process: subprocess.Popen, monitor: WindowMonitor) -> Path:
    wait_visible(0.35, monitor, process)
    path = out / f"{name}.png"
    capture_screen(environment, path)
    return path


def wait_race_frame(menu: str, frame: str, out: Path, environment: dict[str, str],
                    process: subprocess.Popen, monitor: WindowMonitor) -> None:
    """Reject a stale game menu or blank buffer on a slow software GL launch."""
    from PIL import Image, ImageChops

    with Image.open(out / f"{menu}.png") as image:
        baseline = image.convert("RGB")
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        candidate = screenshot_checkpoint(frame, out, environment, process, monitor)
        with Image.open(candidate) as image:
            pixels = image.convert("RGB")
        diff = ImageChops.difference(baseline, pixels).convert("L").histogram()
        if sum(diff[24:]) > baseline.width * baseline.height // 4 and pixels.entropy() > 4:
            return
    raise TimeoutError(f"no visible race after {menu}")


def wait_pause_frame(name, expected, out, environment, process, monitor):
    """Wait for the Pause heading and dark title band on the 640x480 display."""
    from PIL import Image

    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        path = screenshot_checkpoint(name, out, environment, process, monitor)
        with Image.open(path) as image:
            title = image.crop((294, 176, 342, 192))
            band = image.crop((200, 172, 435, 196))
            paused = (sum(min(c) > 210 for c in title.get_flattened_data()) > 90 and
                      sum(max(c) < 60 for c in band.get_flattened_data()) > 4900)
            if paused == expected:
                return
    raise TimeoutError(f"did not see {name}")


def wait_for_start(out, process, xid, monitor):
    # Wait for the coordinator, which runs even when a car is stationary.
    deadline = time.monotonic() + 210
    while time.monotonic() < deadline:
        wait_visible(0.25, monitor, process)
        if "versus_state tick=360 id=0 " in (out / "process.log").read_text():
            record_action(out / "actions.jsonl", "start", xid)
            return
    raise TimeoutError("no race tick after start signal")


LOCAL_LOGS = ("MCR_QA_VERSUS_LOG", "MCR_QA_VERSUS_MOTION")


def startup(executable: Path, dat: Path, font8: Path, profile: Path,
            out: Path, environment: dict[str, str], *,
            enhanced: bool = False,
            replay: dict[str, str] | None = None) -> tuple[subprocess.Popen, X11Windows,
                                                           WindowMonitor, int]:
    environment = environment.copy()
    environment["SDL_AUDIODRIVER"] = "dummy"
    environment["SDL_AUDIO_DRIVER"] = "dummy"  # SDL3 name; the line above is SDL2's
    # A test must never reach the host sound server, whatever the driver.
    environment["PULSE_SERVER"] = "unix:/nonexistent/mcr-no-audio"
    environment["PIPEWIRE_REMOTE"] = "/nonexistent/mcr-no-audio"
    environment["LIBGL_ALWAYS_SOFTWARE"] = "1"
    # Some versions of Xvfb offer RandR modes larger than their screen. SDL would
    # center the window on one of those, partly outside the picture.
    environment["SDL_VIDEO_X11_XRANDR"] = "0"
    environment["MCR_FRONTEND_STATE_LOG"] = str(out / "states.txt")
    # Discard inherited overrides. Only an explicit comparison may supply inputs.
    for key in tuple(environment):
        if key.startswith("MCR_QA_"):
            environment.pop(key)
    if out.name.startswith("local-") and not (replay and "MCR_QA_CHAMPIONSHIP_LOG" in replay):
        environment.update(dict.fromkeys(LOCAL_LOGS, "1"))
    if replay:
        environment.update(replay)
    environment["MCR_WINDOW_TRACE"] = "1"
    log = (out / "process.log").open("wb")
    shown = ["--display-mode", "borderless"] if "MCR_QA_SCREEN" in os.environ else []
    progress = ["--profile", str(profile)]
    if enhanced:
        # Use the game's own Enhanced path selection inside this run only.
        environment["XDG_DATA_HOME"] = str(out)
        target = out / "mini-car-racing/enhanced/AsphaltDuell.ini"
        target.parent.mkdir(parents=True)
        target.write_bytes(profile.read_bytes())
        progress = ["--experience", "enhanced"]
    process = subprocess.Popen(
        ["stdbuf", "-oL", str(executable), "--frontend", "--dat", str(dat), "--font8", str(font8),
         *progress, *shown], cwd=ROOT, env=environment, stdout=log, stderr=log)
    # Keep the process log open until the child is reaped.
    process._mcr15_log = log  # type: ignore[attr-defined]
    windows = X11Windows()
    try:
        xid = wait_until_window(windows, process)
        monitor = WindowMonitor(windows, xid, out / "window-ids.csv")
        return process, windows, monitor, xid
    except Exception:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=4)
        windows.close()
        log.close()
        raise


def finish_process(process: subprocess.Popen, monitor: WindowMonitor | None,
                   windows: X11Windows | None) -> None:
    if monitor:
        if process.poll() is None and not monitor.failures:
            monitor.check()
        monitor.close()
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=3)
    if windows:
        windows.close()
    log = getattr(process, "_mcr15_log", None)
    if log:
        log.close()


def run_probe(out: Path) -> None:
    environment = private_display()
    windows = X11Windows()
    try:
        before = windows.mapped_root_children()
        if before:
            raise RuntimeError(f"Xvfb began with mapped application windows: {before}")
        from PIL import ImageGrab

        image = ImageGrab.grab(bbox=(0, 0, 640, 480), xdisplay=environment["DISPLAY"])
        if image.size != (640, 480):
            raise RuntimeError(f"private Xvfb capture returned {image.size}")
        image.convert("RGB").save(out / "xvfb-probe.png")
        (out / "probe.json").write_text(json.dumps({
            "status": "pass", "display": environment["DISPLAY"],
            "xauthority_private": str(Path(environment["XAUTHORITY"]).resolve()).startswith(
                "/tmp/xvfb-run."), "image_size": image.size,
            "mapped_windows_before_capture": before,
        }, indent=2) + "\n")
    finally:
        windows.close()


def cancel_and_rate(prefix, states, count, out, environment, process, xid, monitor):
    send_key("Escape", environment, xid, monitor)
    wait_pause_frame(f"{prefix}_pause2", True, out, environment, process, monitor)
    send_key("Up", environment, xid, monitor)  # initial focus is Ok; Up selects Cancel race.
    send_key("Return", environment, xid, monitor)
    return rate_race(prefix, states, count, out, environment, process, xid, monitor)


def rate_race(prefix, states, count, out, environment, process, xid, monitor, timeout=45):
    _, count = wait_state(states, ("race_results",), count, process, monitor, timeout=timeout)
    screenshot_checkpoint(f"{prefix}_race_results", out, environment, process, monitor)
    send_click(320, 389, environment, xid, monitor)
    _, count = wait_state(states, ("overall_rating",), count, process, monitor)
    screenshot_checkpoint(f"{prefix}_overall_rating", out, environment, process, monitor)
    send_click(320, 388, environment, xid, monitor)
    next_state, count = wait_state(
        states, ("championship_menu", "new_league", "not_qualified", "main_menu"),
        count, process, monitor, timeout=30)
    if next_state == "new_league":
        screenshot_checkpoint(f"{prefix}_new_league", out, environment, process, monitor)
        send_click(320, 450, environment, xid, monitor)
        next_state, count = wait_state(states, ("championship_menu",), count,
                                       process, monitor)
    if next_state != "championship_menu":
        raise RuntimeError(f"post-rating route did not return to a Championship game menu: {next_state}")
    screenshot_checkpoint(f"{prefix}_game_menu_race2", out, environment, process, monitor)
    return count


def wait_for_capture(path, monitor, process):
    deadline = time.monotonic() + 60
    while not path.is_file() or path.stat().st_size < 640 * 480 * 3:
        if time.monotonic() > deadline:
            raise TimeoutError(f"missing race capture at {path}")
        wait_visible(0.1, monitor, process)
    wait_visible(0.25, monitor, process)


def finish_ledger(prefix, states, count, out, environment, process, xid, monitor, report,
                  executable, dat):
    from analysis.qa_harness import championship_frames
    count = rate_race(prefix, states, count, out, environment, process, xid, monitor,
                      timeout=RACE_RESULT_TIMEOUT)
    # The desktop opens a fresh log and starts attempt numbering at 1
    # for each race. Save the first set before starting the next one.
    for log in ("audio.csv", "loops.csv"):
        (out / log).rename(out / f"race1_{log}")
    early = [t for t in report["samples"] if t <= report["second_end"]]
    # Race two can pass the last requested tick while the comparisons
    # run. Keep all first-race captures out of its output namespace.
    first_dir = out / "first"
    first_dir.mkdir()
    for t in report["samples"]:
        frame = out / f"race1_{t}.ppm"
        frame.rename(first_dir / frame.name)
    race_log = out / "process.log"
    offset = race_log.stat().st_size
    for seat in range(report["seats"]):
        send_click(55, 440, environment, xid, monitor)
        if seat + 1 < report["seats"]:
            _, count = wait_state(states, ("championship_menu",), count, process, monitor)
    wait_race_started(race_log, offset, process, monitor)
    wait_for_capture(out / f"race1_{max(early)}.ppm", monitor, process)
    for t in early:
        (out / f"race1_{t}.ppm").rename(out / f"race2_{t}.ppm")
    championship_frames.compare_ledger(
        out, report, preview=executable.with_name("mcr_frontend_preview_states"), dat=dat)


def verify_ending(trace):
    lines = [line.split() for line in trace.read_text().splitlines()]
    frames = [int(n) for kind, n, _ in lines if kind in ("drop", "present")]
    if (not lines or lines[-1][0] != "completed" or frames != list(range(2079))
            or not any(row[0] == "present" for row in lines)):
        raise RuntimeError("incomplete Championship playback")
    return dict(frames=len(frames), dropped=sum(row[0] == "drop" for row in lines))


def finish_season(season, before, count, out, environment, process, xid, monitor):
    """Begin at the first race, entered through the same setup as the short runs."""
    from analysis.qa_harness import championship_ledger, championship_season
    states = out / "states.txt"
    timing = out / "timing.log"
    # Starting the film replaces the intro log, even if the film is interrupted.
    intro = timing.read_bytes() if season.races[-1].outcome == "out" else None

    def visit(name, slot=None, timeout=30):
        nonlocal count
        _, count = wait_state(states, (name,), count, process, monitor, timeout, slot=slot)

    def click(x, y):
        send_click(x, y, environment, xid, monitor)

    for number, race in enumerate(season.races, 1):
        if number > 1:
            seat = 0
            for xy, name, slot in race.menu():
                if xy == championship_season.START and not season.promoted:
                    seat += 1
                    screenshot_checkpoint(season.menu_name(number, seat), out, environment,
                                          process, monitor)
                click(*xy)
                if name:
                    visit(name, slot)
        if season.promoted and number == len(season.races):
            # The reference ends at the first start after qualification.
            # Leave through Pause so the window lifecycle is checked too.
            wait_for_capture(out / "race1_480.ppm", monitor, process)
            cancel_and_rate("promoted", states, count, out, environment, process, xid, monitor)
            season.verify_promotion(before)
            break
        visit("race_results", timeout=RACE_RESULT_TIMEOUT)
        screenshot_checkpoint(f"results{number:02}", out, environment, process, monitor)
        click(320, 389)
        visit("overall_rating")
        screenshot_checkpoint(f"rating{number:02}", out, environment, process, monitor)
        click(320, 388)
        for driver in race.eliminated:
            visit("not_qualified")
            screenshot_checkpoint(f"out{number:02}-{driver}", out, environment, process, monitor)
            click(320, 457)
        if race.outcome == "promotion":
            visit("new_league")
            screenshot_checkpoint(f"promotion{number:02}", out, environment, process, monitor)
            click(*championship_ledger.PROMOTION[-2:])
        if race.outcome in ("winner", "out"):
            visit("main_menu", timeout=240)
            screenshot_checkpoint("returned_to_menu", out, environment, process, monitor)
        else:
            visit("championship_menu", season.races[number].owners[0][1])
        season.verify(number, before)
    if intro is not None:
        if not intro or timing.read_bytes() != intro:
            raise RuntimeError("unexpected playback after elimination")
        season.playback = dict(frames=0, dropped=0)
    elif not season.promoted:
        season.playback = verify_ending(timing)
    season.xid = xid


def single_new_route(executable: Path, dat: Path, font8: Path, out: Path,
                     environment: dict[str, str], profile_bytes: bytes,
                     difficulty: str, compare_ledger: str | None = None, season=None) -> None:
    replay = season.start() if season else None
    if compare_ledger:
        from analysis.qa_harness import championship_frames
        replay, report = championship_frames.ledger_setup(
            out, difficulty, 0, profile_bytes, executable.parent / "mcr_versus_tracks", dat,
            control=compare_ledger)
    profile = out / "profile.ini"
    profile.write_bytes(profile_bytes)
    original_profile_hash = sha256_bytes(profile_bytes)
    process = windows = monitor = None
    try:
        process, windows, monitor, xid = startup(executable, dat, font8, profile, out, environment, replay=replay)
        states = out / "states.txt"
        count = wait_for_startup(process, environment, states, monitor)
        record_action(out / "actions.jsonl", "skip_intro", xid)

        send_click(82, 111, environment, xid, monitor)
        _, count = wait_state(states, ("driver_picker",), count, process, monitor)
        screenshot_checkpoint("driver_picker", out, environment, process, monitor)
        send_click(90, 398, environment, xid, monitor)
        _, count = wait_state(states, ("single_player_setup",), count, process, monitor)
        screenshot_checkpoint("single_player_setup", out, environment, process, monitor)
        send_click(444, 449, environment, xid, monitor)
        _, count = wait_state(states, ("championship_options",), count, process, monitor)
        screenshot_checkpoint("new_championship_options", out, environment, process, monitor)
        send_click(320, {"easy": 190, "medium": 220, "hard": 250}[difficulty],
                   environment, xid, monitor)
        send_click(245, 300, environment, xid, monitor)
        _, count = wait_state(states, ("vehicle_selector",), count, process, monitor)
        send_click(439, 432, environment, xid, monitor)  # Match the original solo purchase.
        _, count = wait_state(states, ("championship_menu",), count, process, monitor)
        menu = season.menu_name(1, 1) if season else "single_game_menu_race1"
        screenshot_checkpoint(menu, out, environment, process, monitor)
        race_log = out / "process.log"
        race_log_offset = race_log.stat().st_size if race_log.exists() else 0
        send_click(55, 440, environment, xid, monitor)
        wait_race_started(race_log, race_log_offset, process, monitor)
        if season:
            finish_season(season, profile_bytes, count, out, environment, process, xid, monitor)
            return
        if compare_ledger:
            finish_ledger("single", states, count, out, environment, process, xid, monitor,
                          report, executable, dat)
            return
        wait_race_frame("single_game_menu_race1", "single_race1", out, environment, process, monitor)

        # Pause -> resume -> pause -> cancel, through normal keyboard input.
        send_key("Escape", environment, xid, monitor)
        wait_pause_frame("single_pause1", True, out, environment, process, monitor)
        send_key("Return", environment, xid, monitor)
        wait_pause_frame("single_resumed", False, out, environment, process, monitor)
        count = cancel_and_rate("single", states, count, out, environment, process, xid, monitor)
        race_log_offset = race_log.stat().st_size if race_log.exists() else 0
        send_click(55, 440, environment, xid, monitor)
        wait_race_started(race_log, race_log_offset, process, monitor)
        wait_race_frame("single_game_menu_race2", "single_race2", out, environment, process, monitor)
        record_action(out / "actions.jsonl", "single_race2_started", xid)
        if process.poll() is not None:
            raise RuntimeError("native game exited after the second Championship launch")
        (out / "profile-hashes.json").write_text(json.dumps({
            "isolated_profile_before_sha256": original_profile_hash,
            "isolated_profile_after_sha256": hashlib.sha256(profile.read_bytes()).hexdigest(),
            "source_profile_touched": False,
        }, indent=2) + "\n")
    finally:
        finish_process(process, monitor, windows)


def ending_route(executable, dat, font8, out, environment, profile_bytes, *, audio=None):
    """Prepare one winner, then exercise the production acknowledgement and movie."""
    profile = out / "profile.ini"
    profile.write_bytes(profile_bytes)
    trace = out / "timing.log"
    environment = dict(environment, MCR_FRONTEND_INTRO_LOG=str(trace),
                       MCR_FRONTEND_POST_RACE="screen=overall_rating;race=10;qualifying=1;"
                                              "outcome=winner;rows=Alpha,0,0,0,0,0,6000,0")
    process = windows = monitor = None
    try:
        process, windows, monitor, xid = startup(executable, dat, font8, profile, out, environment,
                                                 replay=audio)
        states = out / "states.txt"
        count = wait_for_startup(process, environment, states, monitor, "overall_rating")
        screenshot_checkpoint("prepared_rating", out, environment, process, monitor)
        send_click(320, 388, environment, xid, monitor)
        wait_state(states, ("main_menu",), count, process, monitor, timeout=180)
        verify_ending(trace)
        screenshot_checkpoint("returned_to_menu", out, environment, process, monitor)
    finally:
        finish_process(process, monitor, windows)


def moon_load_route(executable: Path, dat: Path, font8: Path, out: Path,
                    environment: dict[str, str], moon_bytes: bytes, source: str) -> None:
    profile = out / "profile.ini"
    profile.write_bytes(moon_bytes)
    source_hash = sha256_bytes(moon_bytes)
    process = windows = monitor = None
    try:
        process, windows, monitor, xid = startup(executable, dat, font8, profile, out, environment)
        states = out / "states.txt"
        count = wait_for_startup(process, environment, states, monitor)
        send_click(82, 111, environment, xid, monitor)
        _, count = wait_state(states, ("driver_picker",), count, process, monitor)
        send_click(90, 398, environment, xid, monitor)
        _, count = wait_state(states, ("single_player_setup",), count, process, monitor)
        lines = latest_state_lines(states)
        setup_line = next(line for line in reversed(lines) if line.startswith("single_player_setup "))
        if int(setup_line.split()[4]) != 3:
            raise RuntimeError("Moon profile did not select Load Championship in the UI")
        screenshot_checkpoint("moon_load_setup", out, environment, process, monitor)
        send_click(444, 449, environment, xid, monitor)
        _, count = wait_state(states, ("championship_menu",), count, process, monitor)
        screenshot_checkpoint("moon_game_menu", out, environment, process, monitor)
        race_log = out / "process.log"
        race_log_offset = race_log.stat().st_size if race_log.exists() else 0
        send_click(55, 440, environment, xid, monitor)
        startup_log = wait_race_started(race_log, race_log_offset, process, monitor)
        if not re.search(r"^drive_start=course_resource=35(?: |$)", startup_log, re.MULTILINE):
            raise RuntimeError("loading the final league did not launch its first course")
        wait_race_frame("moon_game_menu", "moon_race", out, environment, process, monitor)
        (out / "profile-hashes.json").write_text(json.dumps({
            "source_sha256": source_hash,
            "isolated_copy_before_sha256": source_hash,
            "isolated_copy_after_sha256": hashlib.sha256(profile.read_bytes()).hexdigest(),
            "source": source,
        }, indent=2) + "\n")
    finally:
        finish_process(process, monitor, windows)


def exercise_local_motion(out, environment, process, xid, monitor, throttles):
    """Use the private X server and coordinate releases with observed game ticks."""
    from ctypes import c_char_p, c_int, c_uint, c_ulong, c_void_p

    private_display()
    connection = X11Windows()
    display, x11 = connection.display, connection.x11
    xtest = ctypes.CDLL(ctypes.util.find_library("Xtst"))
    x11.XGetInputFocus.argtypes = [c_void_p, ctypes.POINTER(c_ulong), ctypes.POINTER(c_int)]
    x11.XStringToKeysym.argtypes = [c_char_p]
    x11.XStringToKeysym.restype = c_ulong
    x11.XKeysymToKeycode.argtypes = [c_void_p, c_ulong]
    xtest.XTestFakeKeyEvent.argtypes = [c_void_p, c_uint, c_int, c_ulong]
    held = []
    prefix = f"local{len(throttles)}"

    def release(keep):
        while len(held) > keep:
            if not xtest.XTestFakeKeyEvent(display, held.pop(), 0, 0):
                raise RuntimeError("XTEST rejected key release")
        x11.XFlush(display)

    def wait_for_inputs(active, after_tick):
        deadline = time.monotonic() + 70
        while time.monotonic() < deadline:
            wait_visible(0.15, monitor, process)
            rows = {}
            for line in (out / "process.log").read_text().splitlines():
                if not line.startswith("versus_motion ") or " hp=" not in line:
                    continue
                row = dict(field.split("=", 1) for field in line.split()[1:])
                tick, driver = int(row["tick"]), int(row["id"])
                if tick > after_tick and driver < len(throttles):
                    rows.setdefault(tick, {})[driver] = (float(row["speed"]), float(row["throttle"]))
            for tick, samples in rows.items():
                if len(samples) == len(throttles) and all(
                        (speed > 0 and throttle > 0) if i < active else throttle == 0
                        for i, (speed, throttle) in samples.items()):
                    return {"tick": tick, "samples": samples}
        raise TimeoutError(f"no simultaneous motion sample for {active} active drivers")

    try:
        focused, revert = c_ulong(), c_int()
        x11.XGetInputFocus(display, ctypes.byref(focused), ctypes.byref(revert))
        if focused.value != xid or connection.mapped_root_children() != [xid]:
            raise RuntimeError("private game lost keyboard focus")
        for name, _ in throttles:
            code = x11.XKeysymToKeycode(display, x11.XStringToKeysym(name.encode("ascii")))
            if not code or not xtest.XTestFakeKeyEvent(display, code, 1, 0):
                raise RuntimeError(f"XTEST rejected throttle {name}")
            held.append(code)
        x11.XFlush(display)
        together = wait_for_inputs(len(throttles), after_tick=360)
        screenshot_checkpoint(f"{prefix}_held", out, environment, process, monitor)
        release(1)
        separate = wait_for_inputs(1, after_tick=together["tick"]) if len(throttles) > 1 else None
        release(0)
        idle = wait_for_inputs(0, after_tick=(separate or together)["tick"])
        (out / "motion.json").write_text(json.dumps({
            "simultaneous": together, "first_only": separate, "all_released": idle,
        }, indent=2) + "\n")
    finally:
        release(0)
        connection.close()


def local_route(count_players: int, executable: Path, dat: Path, font8: Path,
                out: Path, environment: dict[str, str], difficulty: str,
                compare_local: bool = False, compare_ledger: str | None = None, season=None) -> None:
    drivers = [[name, emblem] for name, emblem in zip(
        ("Alpha", "Bravo", "Charlie", "Delta"), (0, 1, 2, 3))]
    players = list(range(count_players)) + [-1] * (4 - count_players)
    # File binding 1 is throttle. Exercise simultaneous keyboard events with
    # four distinct DirectInput codes and staggered releases.
    throttles = (("Up", 0xc8), ("w", 0x11), ("i", 0x17), ("t", 0x14))[:count_players]
    profile_bytes = scenario.seeded_profile({
        "drivers": drivers, "players": players,
        "bindings": [[i, 1, code] for i, (_, code) in enumerate(throttles)]})
    replay = None
    if compare_ledger or compare_local or season:
        from analysis.qa_harness import championship_frames, championship_local
        profile_bytes = scenario.seeded_profile(championship_local.profile(count_players))
        if season:
            replay = season.start()
        elif compare_ledger:
            replay, report = championship_frames.ledger_setup(
                out, difficulty, count_players, profile_bytes, executable.parent / "mcr_versus_tracks", dat,
                control=compare_ledger)
        else:
            replay, report = championship_frames.setup(out, difficulty, count_players, profile_bytes)
    profile = out / "profile.ini"
    profile.write_bytes(profile_bytes)
    process = windows = monitor = None
    try:
        process, windows, monitor, xid = startup(
            executable, dat, font8, profile, out, environment, replay=replay)
        states = out / "states.txt"
        count = wait_for_startup(process, environment, states, monitor)
        send_click(82, 155, environment, xid, monitor)
        _, count = wait_state(states, ("multiplayer_entry",), count, process, monitor)
        screenshot_checkpoint(f"local{count_players}_player_setup", out,
                              environment, process, monitor)
        send_click(78, 399, environment, xid, monitor)
        _, count = wait_state(states, ("split_screen",), count, process, monitor)
        # Select Championship from the visible mode row, then confirm.
        send_click(90, 410, environment, xid, monitor)
        send_click(444, 449, environment, xid, monitor)
        _, count = wait_state(states, ("championship_options",), count, process, monitor)
        send_click(320, {"easy": 190, "medium": 220, "hard": 250}[difficulty],
                   environment, xid, monitor)
        send_click(245, 300, environment, xid, monitor)
        _, count = wait_state(states, ("vehicle_selector",), count, process, monitor)
        for player in range(count_players):
            send_click(440, 432, environment, xid, monitor)  # buy the player's initial car
            _, count = wait_state(states, ("championship_menu",), count, process, monitor)
            if season and not season.promoted:
                screenshot_checkpoint(season.menu_name(1, player + 1), out, environment,
                                      process, monitor)
            elif player + 1 == count_players:
                screenshot_checkpoint(f"local{count_players}_game_menu", out,
                                      environment, process, monitor)
            if player + 1 < count_players:
                send_click(55, 440, environment, xid, monitor)
                _, count = wait_state(states, ("vehicle_selector",), count, process, monitor)
            else:
                race_log = out / "process.log"
                race_log_offset = race_log.stat().st_size if race_log.exists() else 0
                send_click(55, 440, environment, xid, monitor)
                wait_race_started(race_log, race_log_offset, process, monitor)
        if season:
            finish_season(season, profile_bytes, count, out, environment, process, xid, monitor)
            return
        if compare_ledger:
            finish_ledger(f"local{count_players}", states, count, out, environment, process, xid,
                          monitor, report, executable, dat)
            return
        if compare_local:
            end = championship_frames.ticks(report["case"])[-1]
            wait_for_capture(out / f"race1_{end}.ppm", monitor, process)
            championship_frames.compare_frames(out, report)
            return
        wait_race_frame(f"local{count_players}_game_menu", f"local{count_players}_race",
                        out, environment, process, monitor)
        prefix = f"local{count_players}"
        wait_for_start(out, process, xid, monitor)
        screenshot_checkpoint(f"{prefix}_ready", out, environment, process, monitor)
        exercise_local_motion(out, environment, process, xid, monitor, throttles)
        screenshot_checkpoint(f"{prefix}_released", out, environment, process, monitor)
        cancel_and_rate(prefix, states, count, out, environment, process, xid, monitor)
        (out / "profile-hashes.json").write_text(json.dumps({
            "isolated_profile_before_sha256": sha256_bytes(profile_bytes),
            "isolated_profile_after_sha256": hashlib.sha256(profile.read_bytes()).hexdigest(),
            "local_player_slots": players,
            "source_profile_touched": False,
        }, indent=2) + "\n")
    finally:
        finish_process(process, monitor, windows)


def worker(args: argparse.Namespace) -> None:
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=True)
    environment = private_display()
    executable, dat, font8 = args.exe.resolve(), args.dat.resolve(), args.font8.resolve()
    for path, label in ((executable, "native executable"), (dat, "canonical local DAT"),
                        (font8, "system font")):
        if args.route != "probe" and not path.is_file():
            raise RuntimeError(f"missing {label}: {path}")
    season = None
    if args.season_journal or args.league_journal:
        from analysis.qa_harness import championship_season
        players = int(args.route[-1]) if args.route.startswith("local-") else 0
        season = championship_season.Desktop(args.season_journal or args.league_journal, players, out,
                                            promotion=bool(args.league_journal), difficulty=args.difficulty)
    (out / "metadata.json").write_text(json.dumps({
        "route": args.route, "difficulty": "easy" if args.route == "moon-load" else args.difficulty,
        "backend": "private xvfb-run X11",
        "display": environment["DISPLAY"], "xauthority": "xvfb-run private temp",
        "qa_flags": (list(season.environment()) if season else LOCAL_LOGS if args.route.startswith("local-") else
                     ["MCR_FRONTEND_POST_RACE", "MCR_FRONTEND_INTRO_LOG"] if args.route == "ending" else []),
        "capture_size": [640, 480],
        "native_executable": str(executable) if args.route != "probe" else None,
        "native_executable_sha256": sha256_file(executable) if args.route != "probe" else None,
        "dat_sha256": sha256_file(dat) if args.route != "probe" else None,
        "font8_sha256": sha256_file(font8) if args.route != "probe" else None,
    }, indent=2) + "\n")
    if args.route == "probe":
        run_probe(out)
        print(f"PASS: isolated Xvfb probe; captures {out}")
        return
    if args.route in ("single-new", "ending"):
        profile_bytes = scenario.seeded_profile(
            {"drivers": [["Alpha", 0]], "players": [0]})
        if args.ending_audio:
            from analysis.scripts import mcr_frontend_audio_compare as sound
            with sound.private_audio_server(quantum=args.audio_quantum) as runtime:
                driver = args.audio_driver or "pulseaudio"
                audio = sound.private_audio_environment(runtime, driver=driver)
                if args.audio_quantum:
                    shutil.copyfile(runtime / "clock.log", out / "clock.log")
                unity = sound.calibrate(runtime, out)
                (out / "calibration.json").write_text(json.dumps(
                    dict(unity=unity, quantum=args.audio_quantum, driver=driver)))
                with sound.recording(runtime, out / "ending.s16"):
                    ending_route(executable, dat, font8, out, environment, profile_bytes,
                                 audio=audio)
            if (out / "ending.s16").stat().st_size < 100 * sound.RATE * 2 * 2:
                raise RuntimeError("incomplete recording of the Championship ending")
        elif args.route == "ending":
            ending_route(executable, dat, font8, out, environment, profile_bytes)
        else:
            single_new_route(executable, dat, font8, out, environment, profile_bytes,
                             args.difficulty, args.compare_ledger, season)
    elif args.route == "moon-load":
        if args.moon_profile:
            prepared = args.moon_profile.read_bytes()
            source = "external profile copy"
        else:
            prepared = subprocess.check_output([SNAPSHOT_GENERATOR, "--snapshot", "7"], timeout=60)
            source = "route test --snapshot 7"
        if len(prepared) != 0x1a54 or prepared[0x3ae:0x3b0] != bytes((7, 0)):
            raise RuntimeError("expected an Easy Moon checkpoint")
        moon_load_route(executable, dat, font8, out, environment, prepared, source)
    elif args.route.startswith("local-"):
        local_route(int(args.route.removeprefix("local-")), executable, dat, font8,
                    out, environment, args.difficulty, args.compare_local, args.compare_ledger, season)
    else:
        raise RuntimeError(f"unsupported route: {args.route}")
    if season:
        season.finish()
    print(f"PASS: {args.route}; native window XID unchanged; captures {out}")


def run_xvfb_route(command, log, timeout: float) -> int:
    # Give the wrapper, server and worker their own process group. Killing
    # just xvfb-run skips its cleanup and can leave the worker and X server up.
    # Keep both the outer directory and xvfb-run's nested authority under
    # the private /tmp/xvfb-run.* namespace checked by the worker.
    with tempfile.TemporaryDirectory(prefix="xvfb-run.mcr-", dir="/tmp") as tmp:
        env = clean_environment()
        env["TMPDIR"] = tmp
        with subprocess.Popen(command, cwd=ROOT, env=env, stdout=log, stderr=log,
                              start_new_session=True) as route:
            try:
                return route.wait(timeout=timeout)
            except (subprocess.TimeoutExpired, KeyboardInterrupt):
                with suppress(ProcessLookupError):
                    os.killpg(route.pid, signal.SIGTERM)
                    # Let Xvfb remove its socket before forcing stuck children
                    # down. Keep the group leader unreaped between signals.
                    try:
                        time.sleep(0.5)
                    finally:
                        os.killpg(route.pid, signal.SIGKILL)
                raise


def run_xvfb(args: argparse.Namespace) -> int:
    xvfb_run = shutil.which("xvfb-run")
    if xvfb_run is None:
        raise RuntimeError("xvfb-run was not found")
    if args.route == "all":
        routes = ("single-new", "moon-load", "local-1", "local-2", "local-3", "local-4")
    elif args.probe_xvfb:
        routes = ("probe",)
    else:
        routes = (args.route,)
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    root = args.output.resolve() if args.output else OUTPUT_ROOT / stamp
    root.mkdir(parents=True, exist_ok=False)
    # -n after -a silently overwrites xvfb-run's free display number. Let
    # Xvfb allocate atomically when supported. Older wrappers parse options
    # in order, so set a starting number before asking them to search.
    help_text = subprocess.run([xvfb_run, "--help"], capture_output=True,
                               env=clean_environment(), text=True, check=True).stdout
    for index, route in enumerate(routes):
        out = root / route
        out.mkdir()
        display = ["--auto-display"] if "--auto-display" in help_text else [
            "-n", str(140 + index * 4 + os.getpid() % 1000), "-a"]
        command = [xvfb_run, *display,
                   "-e", str(out / "xvfb.log"), "-s", "-screen 0 640x480x24",
                   sys.executable, str(Path(__file__).resolve()), "--worker",
                   "--route", route, "--output", str(out),
                   "--exe", str(args.exe.resolve()), "--dat", str(args.dat.resolve()),
                   "--font8", str(args.font8.resolve()), "--difficulty", args.difficulty]
        if args.compare_local:
            command.append("--compare-local")
        if args.ending_audio:
            command.append("--ending-audio")
            if args.audio_driver:
                command.extend(["--audio-driver", args.audio_driver])
            if args.audio_quantum:
                command.extend(["--audio-quantum", str(args.audio_quantum)])
        if args.compare_ledger:
            command.extend(["--compare-ledger", args.compare_ledger])
        if args.season_journal:
            command.extend(["--season-journal", str(args.season_journal.resolve())])
        if args.league_journal:
            command.extend(["--league-journal", str(args.league_journal.resolve())])
        if route == "moon-load" and args.moon_profile:
            command.extend(["--moon-profile", str(args.moon_profile.resolve())])
        if args.timeout:
            timeout = args.timeout
        elif args.season_journal or args.league_journal:
            timeout = 7200
        else:
            timeout = 900 if route == "single-new" else 420
        log_path = out / "runner.log"
        with log_path.open("wb") as log:
            try:
                exit_code = run_xvfb_route(command, log, timeout)
            except subprocess.TimeoutExpired:
                log.write(f"\nFAIL: route exceeded {timeout}s timeout\n".encode())
                exit_code = 124
        if exit_code:
            lines = log_path.read_text(errors="replace").splitlines()
            excerpt = "\n".join(lines[-30:])
            process_log = out / "process.log"
            if process_log.is_file() and process_log.stat().st_size:
                process_lines = process_log.read_text(errors="replace").splitlines()
                excerpt += "\nNative process log:\n" + "\n".join(process_lines[-25:])
            raise RuntimeError(f"{route} failed with exit {exit_code}:\n{excerpt}")
        print(log_path.read_text(errors="replace").strip())
    print(f"captures and isolated profile copies: {root}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--route", choices=("all", "probe", "single-new", "moon-load", "ending",
                                               "local-1", "local-2", "local-3", "local-4"),
                        default="all")
    parser.add_argument("--difficulty", choices=("easy", "medium", "hard"), default="medium",
                        help="difficulty selected through the Championship options screen")
    parser.add_argument("--probe-xvfb", action="store_true",
                        help="test the private Xvfb and screenshot infrastructure only")
    parser.add_argument("--exe", type=Path, default=ROOT / "build/dev/mini-car-racing")
    parser.add_argument("--dat", type=Path,
                        default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--font8", type=Path, default=ROOT /
                        "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin")
    parser.add_argument("--moon-profile", type=Path,
                        help="use a copy of an existing Easy H promotion for the Moon route")
    parser.add_argument("--output", type=Path,
                        help="fresh output directory under analysis/raw/mcr15/native-smoke")
    parser.add_argument("--timeout", type=int,
                        help="override the per-route process timeout in seconds")
    parser.add_argument("--compare-ledger", nargs="?", const="standard",
                        choices=("standard", "events", "contention", "holdout"),
                        help="replay a paired first-race ledger through Results and Overall Rating")
    parser.add_argument("--compare-local", action="store_true",
                        help="replay the registered private opening and measure RGB565 differences")
    parser.add_argument("--season-journal", type=Path, help="complete pinned Championship keyboard season")
    parser.add_argument("--league-journal", type=Path, help="local promotion and surviving seats in league B")
    parser.add_argument("--ending-audio", action="store_true",
                        help="record the prepared ending through an isolated null sink")
    parser.add_argument("--audio-driver", choices=("pulseaudio", "pipewire"),
                        help="select the SDL driver for the isolated ending recording (default: pulseaudio)")
    parser.add_argument("--audio-quantum", type=int, choices=(256, 512, 1024, 2048),
                        help="fix the private PipeWire graph cycle in frames during --ending-audio")
    parser.add_argument("--worker", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.ending_audio and args.route != "ending":
        parser.error("--ending-audio requires --route ending")
    if args.audio_driver and not args.ending_audio:
        parser.error("--audio-driver requires --ending-audio")
    if args.audio_quantum and not args.ending_audio:
        parser.error("--audio-quantum requires --ending-audio")
    if args.league_journal and ((args.route, args.difficulty) not in (("local-2", "easy"), ("local-4", "hard"))
                                or args.season_journal or args.compare_ledger or args.compare_local or args.probe_xvfb):
        parser.error("--league-journal needs local-2 easy or local-4 hard without other comparisons")
    if args.season_journal:
        from analysis.qa_harness.championship_season import SCENARIOS
        supported = {("single-new" if not c.players else f"local-{c.players}", c.difficulty) for c in SCENARIOS}
        if ((args.route, args.difficulty) not in supported or args.compare_ledger
                or args.compare_local or args.probe_xvfb):
            parser.error("--season-journal requires a pinned route and difficulty without other comparisons")
    if args.compare_ledger and (args.compare_local or not (args.route.startswith("local-") or args.route == "single-new")):
        parser.error("--compare-ledger needs a single-new or local-N route without --compare-local")
    if args.compare_ledger == "events" and (args.route != "local-4" or args.difficulty != "easy"):
        parser.error("--compare-ledger events requires --route local-4 --difficulty easy")
    if args.compare_ledger in ("contention", "holdout") and (
            args.route != "single-new" or args.difficulty != "easy"):
        parser.error(f"--compare-ledger {args.compare_ledger} requires --route single-new --difficulty easy")
    if args.compare_local and not args.route.startswith("local-"):
        parser.error("--compare-local needs a local-N route")
    if args.worker:
        worker(args)
        return 0
    if args.probe_xvfb:
        args.route = "probe"
    if args.output:
        output = args.output.resolve()
        if not output.is_relative_to(ROOT / "analysis/raw"):
            parser.error("store evidence under analysis/raw")
        args.output = output
    try:
        return run_xvfb(args)
    except (OSError, RuntimeError, TimeoutError, subprocess.SubprocessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

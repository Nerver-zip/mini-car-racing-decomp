#!/usr/bin/env python3
"""Focus one isolated X11 window and send a key after optional race-start gating."""
import ctypes
import ctypes.util
from io import BytesIO
import os
import re
import shutil
import subprocess
import sys
import time

from PIL import Image, ImageChops
from mcr03_x11_window import toplevel_ancestor, verify_desktop, wait_for_stable_pointer_window


RACE_START_LAMP_REGION = (294, 108, 365, 143)
RACE_START_MIN_GREEN_PIXELS = 40
RACE_START_MAX_OFF_PIXELS = 9
RACE_CLOCK_REGION = (500, 39, 610, 65)
RACE_CLOCK_MIN_CHANGED_PIXELS = 8
RACE_CLOCK_SAMPLE_INTERVAL_SECONDS = 1.1
RACE_CLOCK_ADVANCES_REQUIRED = 2
RACE_CLOCK_TIMEOUT_SECONDS = 8
_race_start_clock_baseline: Image.Image | None = None


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit(
            "usage: mcr03-x11-key.py KEY [X Y] [--hold-ms MILLISECONDS] "
            "[--wait-for-green-start SECONDS]"
        )
    key_name = sys.argv[1]
    if not re.fullmatch(r"[A-Za-z0-9_]+", key_name):
        raise SystemExit("key name must contain only letters, digits, or underscores")
    arguments = sys.argv[2:]
    hold_ms = 0
    wait_for_green_start_seconds = 0
    sendinput_helper = None
    if "--hold-ms" in arguments:
        hold_index = arguments.index("--hold-ms")
        if hold_index + 1 >= len(arguments):
            raise SystemExit("--hold-ms requires milliseconds")
        hold_text = arguments[hold_index + 1]
        if not re.fullmatch(r"[0-9]+", hold_text):
            raise SystemExit("--hold-ms must be an integer")
        hold_ms = int(hold_text)
        if hold_ms > 10000:
            raise SystemExit("--hold-ms must be at most 10000 milliseconds")
        arguments = arguments[:hold_index] + arguments[hold_index + 2 :]
    if "--wait-for-green-start" in arguments:
        gate_index = arguments.index("--wait-for-green-start")
        if gate_index + 1 >= len(arguments):
            raise SystemExit("--wait-for-green-start requires a timeout in seconds")
        gate_text = arguments[gate_index + 1]
        if not re.fullmatch(r"[0-9]+", gate_text):
            raise SystemExit("--wait-for-green-start must be an integer")
        wait_for_green_start_seconds = int(gate_text)
        if not 1 <= wait_for_green_start_seconds <= 60:
            raise SystemExit("--wait-for-green-start must be from 1 through 60 seconds")
        arguments = arguments[:gate_index] + arguments[gate_index + 2 :]
    if "--sendinput-helper" in arguments:
        helper_index = arguments.index("--sendinput-helper")
        if helper_index + 1 >= len(arguments):
            raise SystemExit("--sendinput-helper requires a path")
        sendinput_helper = os.path.abspath(arguments[helper_index + 1])
        arguments = arguments[:helper_index] + arguments[helper_index + 2 :]
    if len(arguments) == 0:
        x, y = 320, 240
    elif len(arguments) == 2 and all(re.fullmatch(r"[0-9]+", part) for part in arguments):
        x, y = map(int, arguments)
    else:
        raise SystemExit("usage: mcr03-x11-key.py KEY [X Y] [--hold-ms MILLISECONDS]")
    paired = os.environ.get("MCR03_PAIRED") and os.environ.get("MCR03_EXPECT_WINDOW")
    if paired:
        # XTest reached X11 but did not deliver the game's Escape callback.
        sendinput_helper = os.path.join(os.environ["MCR03_RUN_DIR"], "paired-keys.exe.so")
    if sendinput_helper and (
        not hold_ms
        or not os.path.isfile(sendinput_helper)
        or not os.access(sendinput_helper, os.X_OK)
    ):
        raise SystemExit(
            "--sendinput-helper requires a bounded hold and an executable Wine helper"
        )
    if not re.fullmatch(r":[0-9]+", os.environ.get("DISPLAY", "")):
        raise SystemExit("expected a private numbered X11 display")
    authority = os.environ.get("XAUTHORITY", "")
    if not authority or not os.path.isfile(authority):
        raise SystemExit("expected the isolated Xauthority file")

    x11_path = ctypes.util.find_library("X11")
    xtst_path = ctypes.util.find_library("Xtst")
    if not x11_path or not xtst_path:
        raise SystemExit("libX11 and libXtst are required")
    x11 = ctypes.CDLL(x11_path)
    xtst = ctypes.CDLL(xtst_path)
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
    x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XDefaultScreen.argtypes = [ctypes.c_void_p]
    x11.XDefaultScreen.restype = ctypes.c_int
    x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x11.XDefaultRootWindow.restype = ctypes.c_ulong
    x11.XDisplayWidth.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XDisplayWidth.restype = ctypes.c_int
    x11.XDisplayHeight.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XDisplayHeight.restype = ctypes.c_int
    x11.XStringToKeysym.argtypes = [ctypes.c_char_p]
    x11.XStringToKeysym.restype = ctypes.c_ulong
    x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x11.XKeysymToKeycode.restype = ctypes.c_ubyte
    x11.XQueryPointer.argtypes = [
        ctypes.c_void_p,
        ctypes.c_ulong,
        ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_uint),
    ]
    x11.XQueryPointer.restype = ctypes.c_int
    x11.XSetInputFocus.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_ulong]
    x11.XGetInputFocus.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_int)]
    x11.XGetInputFocus.restype = ctypes.c_int
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
    xtst.XTestFakeMotionEvent.restype = ctypes.c_int
    xtst.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
    xtst.XTestFakeKeyEvent.restype = ctypes.c_int

    display = x11.XOpenDisplay(None)
    if not display:
        raise SystemExit("cannot connect to the isolated X server")
    try:
        screen = x11.XDefaultScreen(display)
        width = x11.XDisplayWidth(display, screen)
        height = x11.XDisplayHeight(display, screen)
        if x < 0 or y < 0 or x >= width or y >= height:
            raise SystemExit(f"focus coordinate is outside the {width}x{height} display")
        keycode = 0
        if not sendinput_helper:
            keysym = x11.XStringToKeysym(key_name.encode("ascii"))
            keycode = x11.XKeysymToKeycode(display, keysym) if keysym else 0
            if not keycode:
                raise SystemExit(f"unknown or unavailable X11 key: {key_name}")
        if not xtst.XTestFakeMotionEvent(display, screen, x, y, 0):
            raise SystemExit("XTEST rejected pointer motion")
        x11.XSync(display, 0)

        root = x11.XDefaultRootWindow(display)
        try:
            target, stable_seconds = wait_for_stable_pointer_window(
                x11, display, root
            )
        except TimeoutError as error:
            raise SystemExit(str(error)) from error
        expected = os.environ.get("MCR03_EXPECT_WINDOW")
        if expected:
            verify_desktop(x11, display, target, int(expected, 16))
        if os.environ.get("MCR_X11_FOCUS_TOPLEVEL") == "1":
            # Wine delivers keys only when its top-level window holds the X
            # focus; the window under the pointer is its OpenGL child.
            target = toplevel_ancestor(x11, display, target, root)
        x11.XSetInputFocus(display, target, 2, 0)
        x11.XSync(display, 0)
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
            raise SystemExit("cannot verify focus on the selected X11 window")
        if focus.value in (0, 1) or (expected and focus.value != target):
            raise SystemExit("selected X11 window did not receive input focus")
        gate_detail = ""
        if wait_for_green_start_seconds:
            gate_seconds, green_pixels, clock_seconds, clock_changes = wait_for_race_start(
                wait_for_green_start_seconds
            )
            gate_detail = (
                f"race-start gate saw {green_pixels} green lamp pixels then two "
                f"dark frames and verified HUD clock advances from the "
                f"pre-countdown frame and during active play "
                f"({clock_changes[0]}, {clock_changes[1]} changed pixels) "
                f"after {gate_seconds:.2f}s; clock check took {clock_seconds:.2f}s"
            )
            x11.XSync(display, 0)
            if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
                raise SystemExit("cannot re-verify focus after the race-start gate")
            if focus.value in (0, 1) or (expected and focus.value != target):
                raise SystemExit("selected X11 window lost input focus before key press")
        if sendinput_helper:
            run_dir = os.environ.get("MCR03_RUN_DIR")
            desktop = "mcr03"
            env = os.environ.copy()
            if paired:
                title = ctypes.c_char_p()
                if not x11.XFetchName(ctypes.c_void_p(display), ctypes.c_ulong(int(expected, 16)),
                                      ctypes.byref(title)) or not title.value:
                    raise SystemExit("missing paired desktop title")
                desktop = title.value.split(b" ")[0].decode("ascii")
                x11.XFree(title)
                if desktop not in ("guest", "mcr03") or not run_dir:
                    raise SystemExit("unexpected paired desktop")
                env["WINEPREFIX"] = os.path.join(run_dir, "prefix-" + desktop)
                if not os.path.isfile(os.path.join(env["WINEPREFIX"], "system.reg")):
                    raise SystemExit("missing paired prefix")
            sendinput_log_path = (
                os.path.join(run_dir, "tmp", "mcr03-sendinput-result.txt")
                if run_dir
                else None
            )
            if sendinput_log_path:
                try:
                    os.unlink(sendinput_log_path)
                except FileNotFoundError:
                    pass
            wine = shutil.which("wine")
            if wine is None:
                raise SystemExit("Wine is required to launch the SendInput helper")
            try:
                helper_result = subprocess.run(
                    [
                        wine,
                        "explorer",
                        f"/desktop={desktop},640x480",
                        sendinput_helper,
                        key_name,
                        str(hold_ms),
                    ],
                    check=False,
                    capture_output=True,
                    text=True,
                    env=env, timeout=hold_ms / 1000 + 20,
                )
            except subprocess.TimeoutExpired as error:
                raise SystemExit(
                    "Wine SendInput helper exceeded its bounded hold timeout"
                ) from error
            helper_log = ""
            if sendinput_log_path and os.path.isfile(sendinput_log_path):
                with open(sendinput_log_path, encoding="utf-8", errors="replace") as f:
                    helper_log = f.read().strip()
            if helper_result.returncode != 0:
                detail = (
                    helper_log
                    or helper_result.stdout.strip()
                    or helper_result.stderr.strip()
                    or "helper emitted no result log or process output"
                )
                raise SystemExit(
                    f"{gate_detail}; Wine SendInput helper failed "
                    f"({helper_result.returncode}): {detail}"
                )
            if paired and ("key-down=1 key-up=1 key-up-error=0" not in helper_log
                           or "class=AsphaltDuell " not in helper_log):
                raise SystemExit("missing SendInput delivery to the selected game window")
            print(
                f"window 0x{target:x} stable for {stable_seconds:.2f}s; "
                f"{gate_detail}; focused X11 window 0x{focus.value:x}; "
                f"Wine SendInput helper completed for {key_name} held {hold_ms} ms; "
                f"{helper_log or 'helper returned success without a result log'}"
            )
            return 0
        if not xtst.XTestFakeKeyEvent(display, keycode, 1, 0):
            raise SystemExit("XTEST rejected key press")
        x11.XSync(display, 0)
        try:
            if hold_ms:
                time.sleep(hold_ms / 1000)
        finally:
            if not xtst.XTestFakeKeyEvent(display, keycode, 0, 0):
                raise SystemExit("XTEST rejected key release")
        x11.XSync(display, 0)
        detail = f"held {key_name} for {hold_ms} ms" if hold_ms else f"sent {key_name}"
        print(
            f"window 0x{target:x} stable for {stable_seconds:.2f}s; "
            f"{gate_detail + '; ' if gate_detail else ''}focused X11 window "
            f"0x{focus.value:x}; {detail} at ({x},{y}) "
            f"on private display {os.environ['DISPLAY']}"
        )
    finally:
        x11.XCloseDisplay(display)
    return 0


def wait_for_race_start(timeout_seconds: int) -> tuple[float, int, float, list[int]]:
    """Wait for the start lamps to clear and the active race clock to advance."""
    global _race_start_clock_baseline
    started = time.monotonic()
    deadline = started + timeout_seconds
    _race_start_clock_baseline = capture_root_window()
    green_observations = 0
    dark_observations = 0
    green_signal_seen = False
    last_green_pixels = 0
    while time.monotonic() < deadline:
        captured = capture_root_window()
        red_pixels, green_pixels = race_start_lamp_pixel_counts(captured)
        signal_phase = race_start_signal_phase(red_pixels, green_pixels)
        if signal_phase == "green":
            green_observations += 1
            last_green_pixels = green_pixels
            dark_observations = 0
            if green_observations >= 2:
                green_signal_seen = True
        elif signal_phase == "dark" and green_signal_seen:
            dark_observations += 1
            if dark_observations >= 2:
                remaining_seconds = deadline - time.monotonic()
                if remaining_seconds <= 0:
                    raise SystemExit(
                        "start lamps cleared but the active race clock did not "
                        "advance before the overall gate timeout"
                    )
                clock_seconds, clock_changes = wait_for_active_race_clock(
                    min(RACE_CLOCK_TIMEOUT_SECONDS, remaining_seconds)
                )
                return (
                    time.monotonic() - started,
                    last_green_pixels,
                    clock_seconds,
                    clock_changes,
                )
        else:
            if not green_signal_seen:
                green_observations = 0
            dark_observations = 0
        time.sleep(0.2)
    raise SystemExit(
        "race-start gate timed out before green lamps were followed by two dark frames"
    )


def wait_for_active_race_clock(timeout_seconds: float) -> tuple[float, list[int]]:
    """Require two clock changes, including any change since the pre-start frame."""
    started = time.monotonic()
    deadline = started + timeout_seconds
    previous = capture_root_window()
    advancing_intervals = []
    if _race_start_clock_baseline is not None:
        baseline_change = race_clock_changed_pixels(
            _race_start_clock_baseline, previous
        )
        if baseline_change >= RACE_CLOCK_MIN_CHANGED_PIXELS:
            advancing_intervals.append(baseline_change)
    while True:
        remaining_seconds = deadline - time.monotonic()
        if remaining_seconds <= 0:
            break
        time.sleep(min(RACE_CLOCK_SAMPLE_INTERVAL_SECONDS, remaining_seconds))
        if time.monotonic() >= deadline:
            break
        current = capture_root_window()
        if time.monotonic() >= deadline:
            break
        changed_pixels = race_clock_changed_pixels(previous, current)
        if changed_pixels >= RACE_CLOCK_MIN_CHANGED_PIXELS:
            advancing_intervals.append(changed_pixels)
            if len(advancing_intervals) >= RACE_CLOCK_ADVANCES_REQUIRED:
                return time.monotonic() - started, advancing_intervals[-2:]
        else:
            advancing_intervals.clear()
        previous = current
    raise SystemExit(
        "start lamps went dark but the HUD race clock did not advance "
        "in two consecutive observation intervals"
    )


def capture_root_window() -> Image.Image:
    result = subprocess.run(
        ["import", "-window", "root", "png:-"],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=4,
    )
    with Image.open(BytesIO(result.stdout)) as captured:
        return captured.convert("RGB").copy()


def race_clock_changed_pixels(before: Image.Image, after: Image.Image) -> int:
    """Count changed RGB pixels only within the current race-time digits."""
    if before.size != after.size:
        return 0
    if before.width < RACE_CLOCK_REGION[2] or before.height < RACE_CLOCK_REGION[3]:
        return 0
    difference = ImageChops.difference(
        before.convert("RGB").crop(RACE_CLOCK_REGION),
        after.convert("RGB").crop(RACE_CLOCK_REGION),
    )
    return sum(
        pixel != (0, 0, 0)
        for pixel in difference.get_flattened_data()
    )


def race_start_lamp_pixel_counts(image: Image.Image) -> tuple[int, int]:
    if image.width < RACE_START_LAMP_REGION[2] or image.height < RACE_START_LAMP_REGION[3]:
        return 0, 0
    pixels = image.convert("RGB").crop(RACE_START_LAMP_REGION).get_flattened_data()
    red_pixels = sum(r > 180 and g < 110 and b < 110 for r, g, b in pixels)
    green_pixels = sum(g > 150 and r < 120 and b < 130 for r, g, b in pixels)
    return red_pixels, green_pixels


def race_start_signal_phase(_red_pixels: int, green_pixels: int) -> str:
    # Course scenery can place red curbs or a checkerboard gantry behind the
    # lamps. Only the isolated green-lamp count distinguishes these phases.
    if green_pixels >= RACE_START_MIN_GREEN_PIXELS:
        return "green"
    if green_pixels <= RACE_START_MAX_OFF_PIXELS:
        return "dark"
    return "other"


if __name__ == "__main__":
    raise SystemExit(main())

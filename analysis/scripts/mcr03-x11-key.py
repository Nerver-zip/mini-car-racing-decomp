#!/usr/bin/env python3
"""Focus one isolated X11 window and send a key after optional race-start gating."""
import ctypes
import ctypes.util
from io import BytesIO
import os
import re
import subprocess
import sys
import time

from PIL import Image


RACE_START_LAMP_REGION = (270, 80, 360, 155)
RACE_START_MIN_GREEN_PIXELS = 40
RACE_START_MAX_RED_PIXELS = 9
RACE_START_MAX_OFF_PIXELS = 9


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
    if len(arguments) == 0:
        x, y = 320, 240
    elif len(arguments) == 2 and all(re.fullmatch(r"[0-9]+", part) for part in arguments):
        x, y = map(int, arguments)
    else:
        raise SystemExit("usage: mcr03-x11-key.py KEY [X Y] [--hold-ms MILLISECONDS]")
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
        keysym = x11.XStringToKeysym(key_name.encode("ascii"))
        keycode = x11.XKeysymToKeycode(display, keysym) if keysym else 0
        if not keycode:
            raise SystemExit(f"unknown or unavailable X11 key: {key_name}")
        if not xtst.XTestFakeMotionEvent(display, screen, x, y, 0):
            raise SystemExit("XTEST rejected pointer motion")
        x11.XSync(display, 0)

        root = x11.XDefaultRootWindow(display)
        target = root
        for _ in range(32):
            root_return = ctypes.c_ulong()
            child_return = ctypes.c_ulong()
            root_x = ctypes.c_int()
            root_y = ctypes.c_int()
            window_x = ctypes.c_int()
            window_y = ctypes.c_int()
            mask = ctypes.c_uint()
            if not x11.XQueryPointer(
                display, target, ctypes.byref(root_return), ctypes.byref(child_return),
                ctypes.byref(root_x), ctypes.byref(root_y), ctypes.byref(window_x),
                ctypes.byref(window_y), ctypes.byref(mask),
            ):
                break
            if child_return.value in (0, target):
                break
            target = child_return.value
        if target == root:
            raise SystemExit("no application window is under the focus coordinate")
        x11.XSetInputFocus(display, target, 2, 0)
        x11.XSync(display, 0)
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
            raise SystemExit("cannot verify focus on the selected X11 window")
        if focus.value in (0, 1):
            raise SystemExit("selected X11 window did not receive input focus")
        gate_detail = ""
        if wait_for_green_start_seconds:
            gate_seconds, green_pixels = wait_for_race_start(
                wait_for_green_start_seconds
            )
            gate_detail = (
                f"race-start gate saw {green_pixels} green lamp pixels then two "
                f"dark frames after {gate_seconds:.2f}s"
            )
            x11.XSync(display, 0)
            if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
                raise SystemExit("cannot re-verify focus after the race-start gate")
            if focus.value in (0, 1):
                raise SystemExit("selected X11 window lost input focus before key press")
        if not xtst.XTestFakeKeyEvent(display, keycode, 1, 0):
            raise SystemExit("XTEST rejected key press")
        try:
            if hold_ms:
                time.sleep(hold_ms / 1000)
        finally:
            if not xtst.XTestFakeKeyEvent(display, keycode, 0, 0):
                raise SystemExit("XTEST rejected key release")
        x11.XSync(display, 0)
        detail = f"held {key_name} for {hold_ms} ms" if hold_ms else f"sent {key_name}"
        print(
            f"{gate_detail + '; ' if gate_detail else ''}focused X11 window "
            f"0x{focus.value:x}; {detail} at ({x},{y}) "
            f"on private display {os.environ['DISPLAY']}"
        )
    finally:
        x11.XCloseDisplay(display)
    return 0


def wait_for_race_start(timeout_seconds: int) -> tuple[float, int]:
    """Wait for green lamps, followed by two captures with the lights extinguished."""
    started = time.monotonic()
    green_observations = 0
    dark_observations = 0
    green_signal_seen = False
    last_green_pixels = 0
    while time.monotonic() - started < timeout_seconds:
        result = subprocess.run(
            ["import", "-window", "root", "png:-"],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=4,
        )
        with Image.open(BytesIO(result.stdout)) as captured:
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
                return time.monotonic() - started, last_green_pixels
        else:
            if not green_signal_seen:
                green_observations = 0
            dark_observations = 0
        time.sleep(0.2)
    raise SystemExit(
        "race-start gate timed out before green lamps were followed by two dark frames"
    )


def race_start_lamp_pixel_counts(image: Image.Image) -> tuple[int, int]:
    if image.width < RACE_START_LAMP_REGION[2] or image.height < RACE_START_LAMP_REGION[3]:
        return 0, 0
    pixels = image.convert("RGB").crop(RACE_START_LAMP_REGION).get_flattened_data()
    red_pixels = sum(r > 180 and g < 110 and b < 110 for r, g, b in pixels)
    green_pixels = sum(g > 150 and r < 120 and b < 130 for r, g, b in pixels)
    return red_pixels, green_pixels


def race_start_signal_phase(red_pixels: int, green_pixels: int) -> str:
    if (
        green_pixels >= RACE_START_MIN_GREEN_PIXELS
        and red_pixels <= RACE_START_MAX_RED_PIXELS
    ):
        return "green"
    if (
        red_pixels <= RACE_START_MAX_RED_PIXELS
        and green_pixels <= RACE_START_MAX_OFF_PIXELS
    ):
        return "dark"
    return "other"


if __name__ == "__main__":
    raise SystemExit(main())

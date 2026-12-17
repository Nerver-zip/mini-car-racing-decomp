#!/usr/bin/env python3
"""Send one left-click to a coordinate on the isolated X11 display."""
import ctypes
import ctypes.util
import os
import re
import sys
import time
from mcr03_x11_window import toplevel_ancestor, verify_desktop, wait_for_stable_pointer_window


def main() -> int:
    option = sys.argv[3] if len(sys.argv) == 4 else None
    move_only = option == "--move-only"
    # Button held or released alone, for pressed-state captures.
    press = option != "--release-only"
    release = option != "--press-only"
    if len(sys.argv) not in (3, 4) or option not in (
            None, "--move-only", "--press-only", "--release-only", "--held-click") or any(
        not re.fullmatch(r"\d{1,4}", value) for value in sys.argv[1:3]
    ):
        raise SystemExit("usage: mcr03-x11-click.py X Y [--move-only|--press-only|--release-only|--held-click]")
    if not re.fullmatch(r":[0-9]+", os.environ.get("DISPLAY", "")):
        raise SystemExit("expected a private numbered X11 display")
    authority = os.environ.get("XAUTHORITY", "")
    if not authority or not os.path.isfile(authority):
        raise SystemExit("expected the isolated Xauthority file")

    x, y = map(int, sys.argv[1:3])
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
    for name in ("XDisplayWidth", "XDisplayHeight"):
        function = getattr(x11, name)
        function.argtypes = [ctypes.c_void_p, ctypes.c_int]
        function.restype = ctypes.c_int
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
    x11.XSetInputFocus.argtypes = [
        ctypes.c_void_p,
        ctypes.c_ulong,
        ctypes.c_int,
        ctypes.c_ulong,
    ]
    x11.XGetInputFocus.argtypes = [
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_int),
    ]
    x11.XGetInputFocus.restype = ctypes.c_int
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    xtst.XTestFakeMotionEvent.argtypes = [
        ctypes.c_void_p,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_ulong,
    ]
    xtst.XTestFakeMotionEvent.restype = ctypes.c_int
    xtst.XTestFakeButtonEvent.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint,
        ctypes.c_int,
        ctypes.c_ulong,
    ]
    xtst.XTestFakeButtonEvent.restype = ctypes.c_int

    display = x11.XOpenDisplay(None)
    if not display:
        raise SystemExit("cannot connect to the isolated X server")
    try:
        screen = x11.XDefaultScreen(display)
        width = x11.XDisplayWidth(display, screen)
        height = x11.XDisplayHeight(display, screen)
        if x >= width or y >= height:
            raise SystemExit(f"click coordinate is outside the {width}x{height} display")
        motion_started_wall_ns = time.time_ns()
        if not xtst.XTestFakeMotionEvent(display, screen, x, y, 0):
            raise SystemExit("XTEST rejected the pointer motion")
        x11.XSync(display, 0)
        motion_finished_wall_ns = time.time_ns()
        if move_only:
            print(f"moved pointer to ({x},{y}) on private display {os.environ['DISPLAY']}; "
                  f"started_wall_ns={motion_started_wall_ns} finished_wall_ns={motion_finished_wall_ns}")
            return 0
        root = x11.XDefaultRootWindow(display)
        try:
            target, stable_seconds = wait_for_stable_pointer_window(
                x11, display, root
            )
        except TimeoutError as error:
            raise SystemExit(str(error)) from error
        # Xvfb runs without a window manager; set focus inside the private X
        # server before sending the synthetic click.
        expected = os.environ.get("MCR03_EXPECT_WINDOW")
        if expected:
            verify_desktop(x11, display, target, int(expected, 16))
        if os.environ.get("MCR_X11_FOCUS_TOPLEVEL") == "1":
            # See mcr03-x11-key.py: focus Wine's top-level window.
            target = toplevel_ancestor(x11, display, target, root)
        x11.XSetInputFocus(display, target, 2, 0)
        x11.XSync(display, 0)
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
            raise SystemExit("cannot verify focus on the selected X11 window")
        if focus.value in (0, 1) or (expected and focus.value != target):
            raise SystemExit("selected X11 window did not receive input focus")
        click_started_wall_ns = time.time_ns()
        if press and not xtst.XTestFakeButtonEvent(display, 1, 1, 0):
            raise SystemExit("XTEST rejected the left-button press")
        # Queue both events together so that interruption of the caller
        # cannot strand the button in the down state. The paired runner
        # may need the press to span a slow split-screen frame.
        delay = 180 if option == "--held-click" else 0
        if release and not xtst.XTestFakeButtonEvent(display, 1, 0, delay):
            raise SystemExit("XTEST rejected the left-button release")
        x11.XSync(display, 0)
        click_finished_wall_ns = time.time_ns()
        print(
            f"window 0x{target:x} stable for {stable_seconds:.2f}s; "
            f"focused X11 window 0x{focus.value:x}; sent XTEST left "
            f"{option or 'click'} at "
            f"({x},{y}) on private display {os.environ['DISPLAY']}; "
            f"started_wall_ns={click_started_wall_ns} finished_wall_ns={click_finished_wall_ns}"
        )
    finally:
        x11.XCloseDisplay(display)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

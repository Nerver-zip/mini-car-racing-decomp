#!/usr/bin/env python3
"""Send one left-click to a coordinate on the isolated X11 display."""
import ctypes
import ctypes.util
import os
import re
import sys


def main() -> int:
    if len(sys.argv) != 3 or any(not re.fullmatch(r"\d{1,4}", value) for value in sys.argv[1:]):
        raise SystemExit("usage: mcr03-x11-click.py X Y")
    if not re.fullmatch(r":[0-9]+", os.environ.get("DISPLAY", "")):
        raise SystemExit("expected a private numbered X11 display")
    authority = os.environ.get("XAUTHORITY", "")
    if not authority or not os.path.isfile(authority):
        raise SystemExit("expected the isolated Xauthority file")

    x, y = map(int, sys.argv[1:])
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
        if not xtst.XTestFakeMotionEvent(display, screen, x, y, 0):
            raise SystemExit("XTEST rejected the pointer motion")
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
                display,
                target,
                ctypes.byref(root_return),
                ctypes.byref(child_return),
                ctypes.byref(root_x),
                ctypes.byref(root_y),
                ctypes.byref(window_x),
                ctypes.byref(window_y),
                ctypes.byref(mask),
            ):
                break
            if child_return.value in (0, target):
                break
            target = child_return.value
        if target == root:
            raise SystemExit("no application window is under the click coordinate")
        # Xvfb runs without a window manager; set focus inside the private X
        # server before sending the synthetic click.
        x11.XSetInputFocus(display, target, 2, 0)
        x11.XSync(display, 0)
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
            raise SystemExit("cannot verify focus on the selected X11 window")
        if focus.value in (0, 1):
            raise SystemExit("selected X11 window did not receive input focus")
        if not xtst.XTestFakeButtonEvent(display, 1, 1, 0):
            raise SystemExit("XTEST rejected the left-button press")
        if not xtst.XTestFakeButtonEvent(display, 1, 0, 0):
            raise SystemExit("XTEST rejected the left-button release")
        x11.XSync(display, 0)
        print(
            f"focused X11 window 0x{focus.value:x}; sent XTEST left click at "
            f"({x},{y}) on private display {os.environ['DISPLAY']}"
        )
    finally:
        x11.XCloseDisplay(display)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

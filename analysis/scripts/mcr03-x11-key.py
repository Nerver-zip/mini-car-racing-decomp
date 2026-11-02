#!/usr/bin/env python3
"""Focus the X11 window under a coordinate and send one XTEST key press."""
import ctypes
import ctypes.util
import os
import re
import sys
import time


def main() -> int:
    if len(sys.argv) < 2:
        raise SystemExit("usage: mcr03-x11-key.py KEY [X Y] [--hold-ms MILLISECONDS]")
    key_name = sys.argv[1]
    if not re.fullmatch(r"[A-Za-z0-9_]+", key_name):
        raise SystemExit("key name must contain only letters, digits, or underscores")
    arguments = sys.argv[2:]
    hold_ms = 0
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
            f"focused X11 window 0x{focus.value:x}; {detail} at ({x},{y}) "
            f"on private display {os.environ['DISPLAY']}"
        )
    finally:
        x11.XCloseDisplay(display)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

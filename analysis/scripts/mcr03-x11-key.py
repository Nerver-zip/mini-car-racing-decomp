#!/usr/bin/env python3
"""Send one explicitly selected XTEST key to the focused window."""
import ctypes
import ctypes.util
import os
import re
import sys

KEYSYMS = {"Return": 0xFF0D}


def main() -> int:
    if len(sys.argv) != 2 or sys.argv[1] not in KEYSYMS:
        raise SystemExit("usage: mcr03-x11-key.py Return")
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
    x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x11.XKeysymToKeycode.restype = ctypes.c_ubyte
    x11.XGetInputFocus.argtypes = [
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_ulong),
        ctypes.POINTER(ctypes.c_int),
    ]
    x11.XGetInputFocus.restype = ctypes.c_int
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    xtst.XTestFakeKeyEvent.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint,
        ctypes.c_int,
        ctypes.c_ulong,
    ]
    xtst.XTestFakeKeyEvent.restype = ctypes.c_int

    display = x11.XOpenDisplay(None)
    if not display:
        raise SystemExit("cannot connect to the isolated X server")
    try:
        focus = ctypes.c_ulong()
        revert = ctypes.c_int()
        if not x11.XGetInputFocus(display, ctypes.byref(focus), ctypes.byref(revert)):
            raise SystemExit("cannot inspect the focused X11 window")
        if focus.value in (0, 1):
            raise SystemExit("no application window owns the X11 input focus")
        keycode = x11.XKeysymToKeycode(display, KEYSYMS[sys.argv[1]])
        if not keycode:
            raise SystemExit("Return has no keycode on this X server")
        if not xtst.XTestFakeKeyEvent(display, keycode, 1, 0):
            raise SystemExit("XTEST rejected the Return press")
        if not xtst.XTestFakeKeyEvent(display, keycode, 0, 0):
            raise SystemExit("XTEST rejected the Return release")
        x11.XSync(display, 0)
        print(f"sent Return to focused X11 window 0x{focus.value:x}")
    finally:
        x11.XCloseDisplay(display)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

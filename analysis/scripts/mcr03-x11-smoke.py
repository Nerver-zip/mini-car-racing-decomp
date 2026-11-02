#!/usr/bin/env python3
"""Check the private X server; exercise XTEST only when Tk and libXtst exist."""
import ctypes
import ctypes.util
import os
import subprocess
import sys
import time

x11_path = ctypes.util.find_library("X11")
if not x11_path:
    raise SystemExit("libX11 unavailable")
x11 = ctypes.CDLL(x11_path)
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XDefaultScreen.argtypes = [ctypes.c_void_p]
x11.XDefaultScreen.restype = ctypes.c_int
for name in ("XDisplayWidth", "XDisplayHeight", "XDefaultDepth"):
    fn = getattr(x11, name)
    fn.argtypes = [ctypes.c_void_p, ctypes.c_int]
    fn.restype = ctypes.c_int
x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
x11.XFlush.argtypes = [ctypes.c_void_p]
x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
x11.XKeysymToKeycode.restype = ctypes.c_ubyte
connection = x11.XOpenDisplay(None)
if not connection:
    raise SystemExit("XOpenDisplay failed")
screen = x11.XDefaultScreen(connection)
geometry = (x11.XDisplayWidth(connection, screen), x11.XDisplayHeight(connection, screen), x11.XDefaultDepth(connection, screen))
if geometry != (1024, 768, 24):
    raise SystemExit(f"unexpected virtual display geometry: {geometry}")
print(f"{os.environ['DISPLAY']}: {geometry[0]}x{geometry[1]}x{geometry[2]}")
try:
    import tkinter as tk
except ImportError:
    tk = None
xtst_path = ctypes.util.find_library("Xtst")
if tk and xtst_path:
    xtst = ctypes.CDLL(xtst_path)
    for name in ("XTestFakeMotionEvent", "XTestFakeButtonEvent", "XTestFakeKeyEvent"):
        getattr(xtst, name).restype = ctypes.c_int
    xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
    for name in ("XTestFakeButtonEvent", "XTestFakeKeyEvent"):
        getattr(xtst, name).argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
    root = tk.Tk()
    root.geometry("200x100+10+10")
    events = []
    root.bind("<ButtonPress-1>", lambda event: events.append("button"))
    root.bind("<KeyPress-a>", lambda event: events.append("key"))
    root.bind("<KeyPress-Return>", lambda event: events.append("return"))
    root.bind("<KeyPress-Up>", lambda event: events.append("up-press"))
    root.bind("<KeyRelease-Up>", lambda event: events.append("up-release"))
    root.update()
    root.focus_force()
    root.update()
    keycode = x11.XKeysymToKeycode(connection, ord("a"))
    assert keycode
    assert xtst.XTestFakeKeyEvent(connection, keycode, 1, 0)
    assert xtst.XTestFakeKeyEvent(connection, keycode, 0, 0)
    x11.XFlush(connection)
    subprocess.run(
        [sys.executable, os.path.join(os.path.dirname(__file__), "mcr03-x11-click.py"), "50", "50"],
        check=True,
        timeout=5,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    subprocess.run(
        [sys.executable, os.path.join(os.path.dirname(__file__), "mcr03-x11-key.py"), "Return", "50", "50"],
        check=True,
        timeout=5,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    subprocess.run(
        [
            sys.executable,
            os.path.join(os.path.dirname(__file__), "mcr03-x11-key.py"),
            "Up",
            "50",
            "50",
            "--hold-ms",
            "100",
        ],
        check=True,
        timeout=5,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    deadline = time.monotonic() + 2
    required = {"button", "key", "return", "up-press", "up-release"}
    while time.monotonic() < deadline and not required.issubset(events):
        root.update()
        time.sleep(0.01)
    root.destroy()
    if not required.issubset(events):
        raise SystemExit(f"virtual XTEST events not received: {events}")
    print("virtual keyboard hold, mouse and Return-helper events received by test window")
else:
    print("virtual input smoke skipped: Tk or libXtst unavailable")
x11.XCloseDisplay(connection)

#!/usr/bin/env python3
"""Open and close the explicitly selected host X11 display without input."""
import ctypes
import ctypes.util

path = ctypes.util.find_library("X11")
if not path:
    raise SystemExit("libX11 unavailable")
x11 = ctypes.CDLL(path)
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
connection = x11.XOpenDisplay(None)
if not connection:
    raise SystemExit("cannot connect to selected host X11 display")
x11.XCloseDisplay(connection)
print("selected X11 display accepted the connection")

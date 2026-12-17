"""Helpers for selecting a stable window on the isolated MCR-03 X11 display."""
import ctypes
import time


def _window_under_pointer(x11, display, root):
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
            return None
        if child_return.value in (0, target):
            break
        target = child_return.value
    return None if target == root else target


def wait_for_stable_pointer_window(
    x11,
    display,
    root,
    *,
    timeout_seconds=8.0,
    sample_interval_seconds=0.1,
    consecutive_samples=3,
):
    """Return the window under the pointer after repeated stable observations."""
    started = time.monotonic()
    deadline = started + timeout_seconds
    previous = None
    stable_samples = 0
    while time.monotonic() < deadline:
        current = _window_under_pointer(x11, display, root)
        if current is None:
            previous = None
            stable_samples = 0
        elif current == previous:
            stable_samples += 1
        else:
            previous = current
            stable_samples = 1
        if stable_samples >= consecutive_samples:
            return current, time.monotonic() - started
        remaining = deadline - time.monotonic()
        if remaining > 0:
            time.sleep(min(sample_interval_seconds, remaining))
    raise TimeoutError(
        "no X11 window remained under the pointer for "
        f"{consecutive_samples} consecutive observations within "
        f"{timeout_seconds:.1f}s"
    )


def verify_desktop(x11, display, target, desktop):
    """The stable child under the pointer must belong to the selected desktop."""
    for _ in range(32):
        if target == desktop:
            return
        parent = ctypes.c_ulong()
        root = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not x11.XQueryTree(ctypes.c_void_p(display), ctypes.c_ulong(target), ctypes.byref(root),
                              ctypes.byref(parent), ctypes.byref(children), ctypes.byref(count)):
            break
        if children:
            x11.XFree(children)
        if parent.value in (0, root.value):
            break
        target = parent.value
    raise RuntimeError("pointer left the requested private desktop")


def toplevel_ancestor(x11, display, target, root):
    """The child of the root window that contains target."""
    for _ in range(32):
        parent = ctypes.c_ulong()
        root_return = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        count = ctypes.c_uint()
        if not x11.XQueryTree(ctypes.c_void_p(display), ctypes.c_ulong(target),
                              ctypes.byref(root_return), ctypes.byref(parent),
                              ctypes.byref(children), ctypes.byref(count)):
            break
        if children:
            x11.XFree(children)
        if parent.value in (0, root):
            return target
        target = parent.value
    raise RuntimeError("no top-level ancestor for the window under the pointer")

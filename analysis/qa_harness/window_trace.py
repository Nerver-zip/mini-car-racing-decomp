"""Validate the lifecycle of the one visible SDL window across race handoffs."""
import re

from .fun_capture import require

SHOWN, HIDDEN, DESTROYED = 0x202, 0x203, 0x219


def verify_handoffs(log, launches, *, xid=None):
    """Also check the independently sampled XID and placement on a stationary X11 run."""
    lifecycle, handoffs = [], []
    identity = context = placement = None
    renderer_instance = None
    for line in log.splitlines():
        if line.startswith("window_trace "):
            fields = dict(item.split("=", 1) for item in line.split()[1:])
            native = tuple(fields[k] for k in ("sdl_id", "x11_window", "wayland_surface",
                                               "wayland_toplevel", "driver", "renderer"))
            if identity is None:
                identity = native
                renderer_instance = fields.get("renderer_instance")
                if renderer_instance is not None:
                    require(int(renderer_instance, 16) != 0, "missing renderer instance")
                if xid is None:
                    require(native[4] == "wayland" and native[1] == "0" and
                            all(int(pointer, 16) for pointer in native[2:4]), "missing Wayland identity")
                else:
                    require(native[4] == "x11" and int(native[1]) == xid != 0, "wrong X11 identity")
            require(native == identity, "window or renderer changed across handoff")
            require(fields.get("renderer_instance") == renderer_instance,
                    "renderer instance changed across handoff")
            if xid is not None:
                geometry = tuple(fields[k] for k in ("display", "pos", "size", "flags"))
                placement = placement or geometry
                require(geometry == placement, "unexpected X11 placement or flag change")
            handoffs.append(fields["phase"])
            lifecycle.append(fields["phase"])
        elif line.startswith("window_gl "):
            row = re.fullmatch(r"window_gl (create|destroy)=(0x[0-9a-f]+) sdl_id=(\d+)", line)
            require(row and identity and row[3] == identity[0] and int(row[2], 16),
                    "missing or misdirected GL context")
            if row[1] == "create":
                require(context is None, "overlapping GL contexts")
                context = row[2]
            else:
                require(context == row[2], "unbalanced GL context")
                context = None
            handoffs.append(row[1])
        elif line.startswith("window_event "):
            row = re.match(r"window_event sdl_id=(\d+) type=(\d+)", line)
            require(row, "malformed window event")
            event = int(row[2])
            if event in (SHOWN, HIDDEN, DESTROYED):
                lifecycle.append((row[1], event))
    expected = ["renderer-created"] + ["enter-race", "create", "destroy", "return-from-race"] * launches
    require(handoffs == expected, f"unexpected handoffs {handoffs}")
    # SDL may create and destroy hidden GL helper windows before recording the
    # main window's identity. Keep any show event and the main window's events.
    lifecycle = [entry for entry in lifecycle if isinstance(entry, str) or
                 entry[1] == SHOWN or entry[0] == identity[0]]
    visible = [(identity[0], SHOWN), *[e for e in expected if e not in ("create", "destroy")]]
    end = (identity[0], DESTROYED)
    require(lifecycle in (visible + [end], visible + [(identity[0], HIDDEN), end]),
            f"unexpected SDL window events {lifecycle}")
    return (identity[0], *identity[2:4]) if xid is None else identity[:2]

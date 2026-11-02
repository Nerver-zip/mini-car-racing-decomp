#!/usr/bin/env python3
"""Capture a full 10-degree sweep or a focused 2-degree angle refinement.

Run only under capture_mcr06_picker_angle_sweep.sh. That wrapper clears host
display variables and creates a private Xvfb display before launching the
viewer. This script sends keyboard events only to the matched viewer window.
"""

from __future__ import annotations

import argparse
import ctypes
import ctypes.util
import hashlib
import json
import os
import re
import shutil
import subprocess
import time
from pathlib import Path


FIRST_DAT_IDS = (266, 279, 253, 292, 305, 344, 318, 331)
EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
ANGLE_RE = re.compile(r"picker angle (\d+) deg")
ANGLE_OFFSET_RE = re.compile(r"picker transform offset ([+-]?\d+) deg")


class X11Input:
    """Minimal X11/XTest access, scoped to one titled viewer window."""

    def __init__(self) -> None:
        x11_name = ctypes.util.find_library("X11")
        xtst_name = ctypes.util.find_library("Xtst")
        if not x11_name or not xtst_name:
            raise RuntimeError("libX11 and libXtst are required for viewer capture")
        self.x11 = ctypes.CDLL(x11_name)
        self.xtst = ctypes.CDLL(xtst_name)
        self._declare_functions()
        self.display = self.x11.XOpenDisplay(None)
        if not self.display:
            raise RuntimeError("cannot open the caller's X display")
        self.window = self._find_viewer_window()
        self.x11.XMapRaised(self.display, self.window)
        self.x11.XSetInputFocus(self.display, self.window, 1, 0)
        self.x11.XFlush(self.display)

    def _declare_functions(self) -> None:
        display = ctypes.c_void_p
        window = ctypes.c_ulong
        self.x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        self.x11.XOpenDisplay.restype = display
        self.x11.XDefaultRootWindow.argtypes = [display]
        self.x11.XDefaultRootWindow.restype = window
        self.x11.XQueryTree.argtypes = [
            display,
            window,
            ctypes.POINTER(window),
            ctypes.POINTER(window),
            ctypes.POINTER(ctypes.POINTER(window)),
            ctypes.POINTER(ctypes.c_uint),
        ]
        self.x11.XQueryTree.restype = ctypes.c_int
        self.x11.XFetchName.argtypes = [
            display,
            window,
            ctypes.POINTER(ctypes.c_char_p),
        ]
        self.x11.XFetchName.restype = ctypes.c_int
        self.x11.XFree.argtypes = [ctypes.c_void_p]
        self.x11.XMapRaised.argtypes = [display, window]
        self.x11.XSetInputFocus.argtypes = [
            display,
            window,
            ctypes.c_int,
            ctypes.c_ulong,
        ]
        self.x11.XKeysymToKeycode.argtypes = [display, ctypes.c_ulong]
        self.x11.XKeysymToKeycode.restype = ctypes.c_uint
        self.x11.XFlush.argtypes = [display]
        self.x11.XSync.argtypes = [display, ctypes.c_int]
        self.x11.XSync.restype = ctypes.c_int
        self.xtst.XTestFakeKeyEvent.argtypes = [
            display,
            ctypes.c_uint,
            ctypes.c_int,
            ctypes.c_ulong,
        ]
        self.xtst.XTestFakeKeyEvent.restype = ctypes.c_int

    def _window_title(self, window: int) -> str:
        name = ctypes.c_char_p()
        if not self.x11.XFetchName(self.display, window, ctypes.byref(name)):
            return ""
        if not name.value:
            return ""
        title = name.value.decode("utf-8", "replace")
        self.x11.XFree(name)
        return title

    def _find_viewer_window(self) -> int:
        root = self.x11.XDefaultRootWindow(self.display)
        root_return = ctypes.c_ulong()
        parent_return = ctypes.c_ulong()
        children = ctypes.POINTER(ctypes.c_ulong)()
        child_count = ctypes.c_uint()
        if not self.x11.XQueryTree(
            self.display,
            root,
            ctypes.byref(root_return),
            ctypes.byref(parent_return),
            ctypes.byref(children),
            ctypes.byref(child_count),
        ):
            raise RuntimeError("XQueryTree failed while looking for the viewer")
        matches = []
        for index in range(child_count.value):
            window = children[index]
            title = self._window_title(window)
            if "Native Vehicle Viewer" in title:
                matches.append(window)
        self.x11.XFree(children)
        if len(matches) != 1:
            raise RuntimeError(
                f"expected one Native Vehicle Viewer window, found {len(matches)}"
            )
        return matches[0]

    def title(self) -> str:
        return self._window_title(self.window)

    def angle(self) -> int:
        match = ANGLE_RE.search(self.title())
        if match is None:
            raise RuntimeError("viewer title does not report its picker angle")
        return int(match.group(1))

    def key(self, keysym: int, delay: float = 0.12) -> None:
        keycode = self.x11.XKeysymToKeycode(self.display, keysym)
        if not keycode:
            raise RuntimeError(f"no X keycode for keysym {keysym:#x}")
        pressed = self.xtst.XTestFakeKeyEvent(self.display, keycode, 1, 0)
        released = self.xtst.XTestFakeKeyEvent(self.display, keycode, 0, 0)
        if not pressed or not released:
            raise RuntimeError("XTest rejected a viewer keyboard event")
        self.x11.XFlush(self.display)
        time.sleep(delay)

    def turn_to(self, target_angle: int) -> None:
        for _ in range(220):
            current = self.angle()
            if current == target_angle:
                time.sleep(0.15)
                return
            forward_distance = (target_angle - current) % 360
            # L increments and J decrements the traced picker-camera angle by 2°.
            self.key(0x4C if forward_distance <= 180 else 0x4A)
            # Do not enqueue another angle key until SDL has processed this one
            # and updated the observable window title. A fixed delay alone can
            # outpace the viewer under software rendering and skip a target.
            deadline = time.monotonic() + 1.5
            while time.monotonic() < deadline:
                self.x11.XSync(self.display, 0)
                if self.angle() != current:
                    break
                time.sleep(0.01)
            else:
                raise RuntimeError(
                    f"picker angle did not change after a key event: {self.title()!r}"
                )
        raise RuntimeError(
            f"could not reach {target_angle}°; viewer title is {self.title()!r}"
        )

    def select_variants(self, first_dat_id: int, variant_count: int) -> None:
        for variant in range(variant_count):
            expected_dat_id = first_dat_id + variant + 1
            self.key(0xFF53, delay=0.15)  # XK_Right.
            deadline = time.monotonic() + 1.5
            while time.monotonic() < deadline:
                self.x11.XSync(self.display, 0)
                if f"DAT {expected_dat_id} " in self.title():
                    break
                time.sleep(0.01)
            else:
                raise RuntimeError(
                    "variant selection did not reach "
                    f"DAT {expected_dat_id}: {self.title()!r}"
                )


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for block in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def capture(root: Path, angle: int, suffix: str) -> str:
    name = f"angle-{angle:03d}{suffix}.png"
    path = root / name
    if path.exists():
        raise RuntimeError(f"refusing to overwrite an existing capture: {path}")
    subprocess.run(["import", "-window", "root", str(path)], check=True)
    if not path.is_file() or path.stat().st_size == 0:
        raise RuntimeError(f"screenshot capture is missing or empty: {path}")
    return name


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--model", type=int, required=True, choices=range(8))
    parser.add_argument("--variant", type=int, required=True, choices=range(13))
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--dat", type=Path, required=True)
    parser.add_argument(
        "--native-picker-angle-offset", type=int, default=0,
        help="empirical viewer-only transform offset in degrees",
    )
    parser.add_argument(
        "--focus-center", type=int,
        help="capture an 11-angle, 2-degree window centered on this even yaw",
    )
    parser.add_argument(
        "--focus-radius", type=int, default=10,
        help="half-width in degrees for --focus-center (default: 10)",
    )
    parser.add_argument(
        "--culling", action="store_true",
        help="enable the viewer's back-face culling diagnostic during capture",
    )
    args = parser.parse_args()

    if os.environ.get("MCR06_PRIVATE_XVFB") != "1":
        parser.error("invoke through capture_mcr06_picker_angle_sweep.sh")
    if not os.environ.get("DISPLAY"):
        parser.error("run inside the wrapper's private Xvfb display")
    if os.environ.get("WAYLAND_DISPLAY"):
        parser.error("WAYLAND_DISPLAY must be unset; use the private Xvfb wrapper")
    if not -180 <= args.native_picker_angle_offset <= 180:
        parser.error("--native-picker-angle-offset must be from -180 through 180")
    if shutil.which("import") is None:
        parser.error("ImageMagick import is required for screenshots")
    if sha256(args.exe) != EXPECTED_EXE_SHA256:
        parser.error("executable SHA-256 does not match the pinned Asphalt Duell build")
    if sha256(args.dat) != EXPECTED_DAT_SHA256:
        parser.error("DAT SHA-256 does not match the pinned Asphalt Duell build")
    if args.focus_center is not None:
        if args.focus_center < 0 or args.focus_center >= 360 or args.focus_center % 2:
            parser.error("--focus-center must be an even angle from 0 through 358")
        if args.focus_radius < 2 or args.focus_radius % 2:
            parser.error("--focus-radius must be a positive even number")
        if (args.focus_center - args.focus_radius < 0
                or args.focus_center + args.focus_radius >= 360):
            parser.error("focused angle window must stay within 0 through 358 degrees")

    input_api = X11Input()
    expected_dat_id = FIRST_DAT_IDS[args.model]
    for _ in range(8):
        input_api.key(ord("0") + args.model, delay=0.25)
        if f"DAT {expected_dat_id} " in input_api.title():
            break
        time.sleep(0.25)
    else:
        raise RuntimeError(
            f"could not select model {args.model} / DAT {expected_dat_id}: "
            f"{input_api.title()}"
        )
    input_api.select_variants(expected_dat_id, args.variant)
    if args.culling:
        input_api.key(ord("c"), delay=0.3)
        if "culling on" not in input_api.title():
            raise RuntimeError(
                f"viewer did not enable back-face culling: {input_api.title()!r}"
            )
    time.sleep(0.3)

    dat_id = FIRST_DAT_IDS[args.model] + args.variant
    title = input_api.title()
    if f"DAT {dat_id} " not in title:
        raise RuntimeError(f"selected DAT mismatch (expected {dat_id}): {title}")
    if input_api.angle() != 90:
        raise RuntimeError(f"expected initial picker angle 90°: {title}")
    offset_match = ANGLE_OFFSET_RE.search(title)
    if offset_match is None or int(offset_match.group(1)) != args.native_picker_angle_offset:
        raise RuntimeError(
            "viewer calibration offset does not match the requested value: "
            f"{title}"
        )

    args.output_dir.mkdir(parents=True, exist_ok=True)
    if args.focus_center is None:
        captures = [capture(args.output_dir, 90, "")]
        targets = list(range(100, 360, 10)) + [0] + list(range(10, 100, 10))
    else:
        captures = []
        targets = list(range(
            args.focus_center - args.focus_radius,
            args.focus_center + args.focus_radius + 1,
            2,
        ))
    for step, angle in enumerate(targets, start=1):
        input_api.turn_to(angle)
        captures.append(capture(args.output_dir, angle, f"-step-{step:02d}"))

    limitations = [
        "This is the local viewer's qualitative picker-camera sweep.",
        "It does not establish the game's selected runtime DAT variant.",
        "Projection, scale, lighting, row-run visibility, and pixel parity remain unmatched.",
    ]
    if args.native_picker_angle_offset != 0:
        limitations.append(
            "The nonzero picker-angle transform offset is an empirical viewer calibration, not a recovered executable constant."
        )
    if args.focus_center is not None:
        limitations.append(
            "The 2-degree window is centered on the prior 10-degree silhouette candidate and is not a full-yaw search."
        )
    if args.culling:
        limitations.append(
            "Viewer back-face culling is a diagnostic candidate and is not proven equivalent to native face preprocessing."
        )
    manifest = {
        "schema_version": 2,
        "capture_type": "viewer_picker_angle_sweep",
        "model_index": args.model,
        "variant_index": args.variant,
        "dat_resource_id": dat_id,
        "backface_culling": args.culling,
        "executable_sha256": EXPECTED_EXE_SHA256,
        "dat_sha256": EXPECTED_DAT_SHA256,
        "viewer_mode": "integer_scanline_preview",
        "native_picker_angle_offset_degrees": args.native_picker_angle_offset,
        "initial_angle_degrees": 90,
        "capture_scope": "focused_window" if args.focus_center is not None else "full_sweep",
        "focus_center_degrees": args.focus_center,
        "focus_radius_degrees": args.focus_radius if args.focus_center is not None else None,
        "angle_step_degrees": 2 if args.focus_center is not None else 10,
        "angles_degrees": [*targets] if args.focus_center is not None else [90, *targets],
        "captures": captures,
        "limitations": limitations,
    }
    manifest_path = args.output_dir / "sweep.json"
    if manifest_path.exists():
        raise RuntimeError(f"refusing to overwrite an existing manifest: {manifest_path}")
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(
        f"captured {len(captures)} frames: model {args.model}, variant {args.variant}, "
        f"DAT {dat_id}; viewer window: {title}"
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        raise SystemExit(f"angle sweep failed: {error}") from error

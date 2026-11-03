#!/usr/bin/env python3
"""Capture a zero and nonzero viewer wheel pose on an isolated Xvfb display."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont
from Xlib import X, XK, display
from Xlib.ext import xtest


def byte_step(value: str) -> int:
    try:
        number = int(value)
    except ValueError as error:
        raise argparse.ArgumentTypeError("must be an integer from 0 to 255") from error
    if not 0 <= number <= 255:
        raise argparse.ArgumentTypeError("must be an integer from 0 to 255")
    return number


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--viewer", type=Path, required=True)
    parser.add_argument("--dat", type=Path, required=True)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--model", type=int, choices=range(8), default=0)
    parser.add_argument("--variant", type=int, choices=range(13), default=0)
    parser.add_argument("--steering-steps", type=byte_step, default=20)
    parser.add_argument("--spin-steps", type=byte_step, default=32)
    parser.add_argument("--window-timeout", type=float, default=25.0)
    return parser.parse_args()


def find_viewer_window(connection: display.Display, process: subprocess.Popen[bytes],
                       timeout: float):
    root = connection.screen().root
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline and process.poll() is None:
        connection.sync()
        for window in root.query_tree().children:
            try:
                title = str(window.get_wm_name() or "")
                if "Native Vehicle Viewer" in title and window.get_attributes().map_state == X.IsViewable:
                    return window
            except Exception:
                continue
        time.sleep(0.2)
    return None


def send_key(connection: display.Display, key_name: str, count: int = 1) -> None:
    keycode = connection.keysym_to_keycode(XK.string_to_keysym(key_name))
    if keycode == 0:
        raise RuntimeError(f"X11 has no keycode for {key_name!r}")
    for _ in range(count):
        xtest.fake_input(connection, X.KeyPress, keycode)
        xtest.fake_input(connection, X.KeyRelease, keycode)
        connection.sync()
        time.sleep(0.035)


def capture_window(window_id: int, path: Path, environment: dict[str, str]) -> None:
    result = subprocess.run(
        ["magick", "import", "-window", hex(window_id), str(path)],
        env=environment,
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise RuntimeError(f"ImageMagick window capture failed: {result.stderr[-1000:]}")


def compose_comparison(zero_path: Path, pose_path: Path, output: Path,
                       model: int, variant: int, steering: int, spin: int) -> None:
    images = [Image.open(path).convert("RGB") for path in (zero_path, pose_path)]
    if images[0].size != images[1].size:
        raise RuntimeError("zero-pose and diagnostic-pose capture sizes differ")
    width, height = images[0].size
    pad, gap, header, footer = 18, 18, 48, 42
    canvas = Image.new(
        "RGB", (pad * 2 + width * 2 + gap, pad * 2 + header + height + footer), "#111827"
    )
    draw = ImageDraw.Draw(canvas)
    font_path = Path("/usr/share/fonts/noto/NotoSans-Regular.ttf")
    try:
        heading = ImageFont.truetype(str(font_path), 22)
        caption_font = ImageFont.truetype(str(font_path), 16)
    except OSError:
        heading = ImageFont.load_default()
        caption_font = ImageFont.load_default()
    labels = [
        "ZERO  |  steering 0  |  spin 0",
        f"POSE DIAGNOSTIC  |  steering {steering}  |  spin {spin}",
    ]
    for index, image in enumerate(images):
        x = pad + index * (width + gap)
        y = pad
        draw.rounded_rectangle(
            (x, y, x + width, y + header - 4),
            radius=8,
            fill="#263449",
            outline="#64748b",
            width=2,
        )
        draw.text((x + 18, y + 10), labels[index], font=heading, fill="#f8fafc")
        canvas.paste(image, (x, y + header))
        draw.rectangle((x, y + header, x + width, y + header + height), outline="#64748b", width=2)
    caption = (
        f"Model {model}, variant {variant}. Viewer render in isolated Linux Xvfb; "
        "pose inputs are diagnostic, not live game angles."
    )
    bounds = draw.textbbox((0, 0), caption, font=caption_font)
    text_width = bounds[2] - bounds[0]
    draw.text(
        ((canvas.width - text_width) / 2, canvas.height - footer + 10),
        caption,
        font=caption_font,
        fill="#cbd5e1",
    )
    output.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(output, optimize=True)


def main() -> int:
    args = parse_args()
    if os.environ.get("MCR_CAPTURE_ISOLATED_XVFB") != "1":
        print(
            "Set MCR_CAPTURE_ISOLATED_XVFB=1 inside xvfb-run; host display capture is refused.",
            file=sys.stderr,
        )
        return 2
    if not os.environ.get("DISPLAY"):
        print("DISPLAY is unset; run this script under xvfb-run.", file=sys.stderr)
        return 2
    for path in (args.viewer, args.dat, args.exe):
        if not path.is_file():
            print(f"required input is missing: {path}", file=sys.stderr)
            return 2

    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    zero_path = output.with_name(f"{output.stem}-zero.png")
    pose_path = output.with_name(f"{output.stem}-pose.png")
    log_path = output.with_name(f"{output.stem}-viewer.log")
    environment = os.environ.copy()
    environment.setdefault("SDL_VIDEODRIVER", "x11")
    environment.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")
    environment.setdefault("SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER", "skip")

    with log_path.open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [str(args.viewer.resolve()), "--dat", str(args.dat.resolve()), "--exe", str(args.exe.resolve())],
            stdout=log,
            stderr=subprocess.STDOUT,
            env=environment,
        )
        connection = None
        try:
            connection = display.Display()
            window = find_viewer_window(connection, process, args.window_timeout)
            if window is None:
                raise RuntimeError(f"viewer window was not found; see {log_path}")
            if not connection.has_extension("XTEST"):
                raise RuntimeError("the isolated Xvfb server does not expose the XTest extension")
            window.set_input_focus(X.RevertToParent, X.CurrentTime)
            connection.sync()

            send_key(connection, str(args.model))
            send_key(connection, "Right", args.variant)
            title = str(window.get_wm_name() or "")
            if "texture atlas hidden" not in title:
                send_key(connection, "t")
            time.sleep(0.6)
            capture_window(window.id, zero_path, environment)

            send_key(connection, "o", args.steering_steps)
            send_key(connection, "k", args.spin_steps)
            time.sleep(0.8)
            title = str(window.get_wm_name() or "")
            expected = (
                f"steer={args.steering_steps} spin={args.spin_steps}"
                if args.steering_steps < 256 and args.spin_steps < 256
                else "wheel pose diagnostic"
            )
            if expected not in title:
                raise RuntimeError(f"wheel-pose controls were not reflected in the window title: {title}")
            capture_window(window.id, pose_path, environment)
            send_key(connection, "Escape")
            process.wait(timeout=5)
        finally:
            if connection is not None:
                connection.close()
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)

    compose_comparison(
        zero_path, pose_path, output, args.model, args.variant,
        args.steering_steps, args.spin_steps,
    )
    print(f"comparison: {output}")
    print(f"zero pose: {zero_path}")
    print(f"diagnostic pose: {pose_path}")
    print(f"viewer log: {log_path}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        print(f"capture_mcr06_wheel_pose_diagnostic: {error}", file=sys.stderr)
        raise SystemExit(1) from error

#!/usr/bin/env python3
"""Exercise the native English Time Trial menu/race/cancel/re-entry path."""

import argparse
import datetime
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time


REPOSITORY = Path(__file__).resolve().parents[2]
CLICK_HELPER = Path(__file__).with_name("mcr03-x11-click.py")
KEY_HELPER = Path(__file__).with_name("mcr03-x11-key.py")


def private_display_environment() -> dict[str, str]:
    environment = os.environ.copy()
    if not re.fullmatch(r":[0-9]+", environment.get("DISPLAY", "")):
        raise RuntimeError("run this smoke test under a private numbered Xvfb display")
    authority = environment.get("XAUTHORITY", "")
    if not authority or not Path(authority).is_file():
        raise RuntimeError("the private Xvfb XAUTHORITY file is required")
    if not str(Path(authority)).startswith("/tmp/xvfb-run."):
        raise RuntimeError("XAUTHORITY must come from xvfb-run's private temporary directory")
    environment.pop("WAYLAND_DISPLAY", None)
    environment["SDL_VIDEODRIVER"] = "x11"
    environment["SDL_AUDIODRIVER"] = "dummy"
    environment["SDL_AUDIO_DRIVER"] = "dummy"  # SDL3 name; the line above is SDL2's
    # A test must never reach the host sound server, whatever the driver.
    environment["PULSE_SERVER"] = "unix:/nonexistent/mcr-no-audio"
    environment["PIPEWIRE_REMOTE"] = "/nonexistent/mcr-no-audio"
    # Nor a controller in the owner's hands: Enhanced would make it vibrate, and
    # a killed game leaves the motors on. Only the tests' virtual pad is seen.
    environment["SDL_JOYSTICK_HIDAPI"] = "0"
    environment["SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT"] = "0x1209/0x4d43"
    return environment


def latest_capture(directory: Path) -> tuple[int, Path] | None:
    captures = list(directory.glob("frontend-*.bmp"))
    if not captures:
        return None
    newest = max(captures, key=lambda path: path.stat().st_mtime_ns)
    return newest.stat().st_mtime_ns, newest


def wait_for_capture_after(directory: Path, timestamp_ns: int,
                           timeout_seconds: float = 5.0) -> Path:
    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        capture = latest_capture(directory)
        if capture is not None and capture[0] > timestamp_ns:
            return capture[1]
        time.sleep(0.05)
    raise TimeoutError("native frontend did not redraw after the input")


def send_input(helper: Path, *arguments: str,
               environment: dict[str, str]) -> None:
    subprocess.run(
        [sys.executable, str(helper), *arguments],
        cwd=REPOSITORY,
        env=environment,
        check=True,
        timeout=12,
        stdout=subprocess.DEVNULL,
    )


def click(x: int, y: int, directory: Path,
          environment: dict[str, str]) -> Path:
    before = time.time_ns()
    send_input(CLICK_HELPER, str(x), str(y), environment=environment)
    return wait_for_capture_after(directory, before)


def key(name: str, x: int, y: int, environment: dict[str, str]) -> None:
    send_input(KEY_HELPER, name, str(x), str(y), environment=environment)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path,
                        default=Path("build/dev/mini-car-racing"))
    parser.add_argument("--dat", type=Path,
                        default=Path("extracted/asphalt-duell/datfile.dat"))
    parser.add_argument("--font8", type=Path,
                        default=Path("extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT8.bin"))
    parser.add_argument("--capture-dir", type=Path)
    parser.add_argument("--natural-intro-only", action="store_true",
                        help="wait for the full intro to reach Main without input")
    args = parser.parse_args()

    executable = args.exe if args.exe.is_absolute() else REPOSITORY / args.exe
    dat_path = args.dat if args.dat.is_absolute() else REPOSITORY / args.dat
    font_path = args.font8 if args.font8.is_absolute() else REPOSITORY / args.font8
    for path, label in ((executable, "native executable"),
                        (dat_path, "canonical local DAT"),
                        (font_path, "system font")):
        if not path.is_file():
            raise RuntimeError(f"missing {label}: {path}")

    environment = private_display_environment()
    if args.capture_dir is None:
        run_id = datetime.datetime.now(datetime.timezone.utc).strftime(
            "%Y%m%dT%H%M%S.%fZ")
        capture_dir = REPOSITORY / "analysis/raw/qa-harness/frontend-native" / run_id
    else:
        capture_dir = args.capture_dir
        if not capture_dir.is_absolute():
            capture_dir = REPOSITORY / capture_dir
    capture_dir.mkdir(parents=True, exist_ok=True)
    if any(capture_dir.glob("frontend-*.bmp")):
        raise RuntimeError(f"capture directory already contains frontend frames: {capture_dir}")
    environment["MCR_FRONTEND_CAPTURE_SEQUENCE"] = str(capture_dir)

    with tempfile.TemporaryFile() as log:
        started_ns = time.time_ns()
        process = subprocess.Popen(
            [str(executable), "--frontend", "--no-profile", "--dat", str(dat_path),
             "--font8", str(font_path)],
            cwd=REPOSITORY,
            env=environment,
            stdout=log,
            stderr=log,
        )
        test_passed = False
        try:
            intro_capture = wait_for_capture_after(
                capture_dir, started_ns, timeout_seconds=12)
            pid = process.pid
            if args.natural_intro_only:
                main_capture = capture_dir / "frontend-1.bmp"
                deadline = time.monotonic() + 190.0
                while time.monotonic() < deadline and not main_capture.is_file():
                    if process.poll() is not None:
                        raise RuntimeError(
                            "native process exited before the intro reached Main")
                    time.sleep(0.1)
                if not main_capture.is_file():
                    raise TimeoutError("English intro did not naturally reach Main")
                if process.poll() is not None or process.pid != pid:
                    raise RuntimeError("native process did not remain active after the intro")
                print(f"PASS: English intro reached Main naturally in PID {pid}")
                print(f"frontend captures: {capture_dir}")
                test_passed = True
                return 0

            # Entry 358 is the English native intro. Exercise its input-to-menu
            # route before driving the frontend navigation and race lifecycle.
            key("Escape", 320, 240, environment)
            wait_for_capture_after(capture_dir, intro_capture.stat().st_mtime_ns)

            # Main -> Player -> Single Player -> Time Trial -> Micro -> course.
            click(80, 110, capture_dir, environment)
            click(95, 400, capture_dir, environment)
            click(530, 410, capture_dir, environment)
            click(440, 449, capture_dir, environment)
            click(440, 430, capture_dir, environment)

            # Enter the first native race, pause it, and cancel to its selector.
            click(440, 449, capture_dir, environment)
            time.sleep(3.0)
            if process.poll() is not None:
                raise RuntimeError("native process exited while entering the first race")
            key("Escape", 320, 240, environment)
            time.sleep(0.4)
            click(320, 260, capture_dir, environment)

            # Select the next displayed course and launch a second race in this PID.
            click(515, 238, capture_dir, environment)
            click(440, 449, capture_dir, environment)
            time.sleep(3.0)
            if process.poll() is not None or process.pid != pid:
                raise RuntimeError("native process did not survive Time Trial re-entry")
            key("Escape", 320, 240, environment)
            time.sleep(0.4)
            click(320, 260, capture_dir, environment)
            if process.poll() is not None:
                raise RuntimeError("native process exited after the second race cancel")

            print(f"PASS: Time Trial cancel/re-entry stayed in native PID {pid}")
            print(f"frontend captures: {capture_dir}")
            test_passed = True
            return 0
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=2)
            log.seek(0)
            error_text = log.read().decode("utf-8", errors="replace")
            if error_text and not test_passed:
                print(error_text[-2000:], file=sys.stderr)


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.SubprocessError, TimeoutError) as error:
        raise SystemExit(f"FAIL: {error}") from error

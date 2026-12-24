"""The setup program's window on a private screen, without any game data.

Builds a setup program from this build's own programs, then uses it with
pointer and keyboard. Skips when Xvfb or python-xlib is missing.
"""

import fcntl
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

BUILD = Path(sys.argv[1])
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "analysis" / "qa_harness"))

if not shutil.which("Xvfb") or not importlib.util.find_spec("Xlib"):
    print("SKIP: needs Xvfb and python-xlib")
    sys.exit(77)

from launcher_desktop import Desktop, Launcher  # noqa: E402


def make_setup(work: Path) -> Path:
    tool = BUILD / "mcr_release"
    packages = []
    for part, programs in (("launcher", ["mini-car-racing-launcher", "MiniCarRacing"]),
                           ("game", ["mini-car-racing"])):
        folder = work / part
        folder.mkdir()
        for program in programs:
            shutil.copy(BUILD / program, folder)
            subprocess.run(["strip", folder / program], check=False)
        packages.append(work / f"{part}.zip")
        info = subprocess.run([BUILD / programs[0], "--build-info"], check=True,
                              capture_output=True, text=True).stdout
        subprocess.run([tool, "package", "--component", part, "--version",
                        json.loads(info)["version"], "--out", packages[-1], folder],
                       check=True, stdout=subprocess.DEVNULL)
    setup = work / "setup"
    # The setup program holds the asset packages that the game reads.
    for manifest in sorted((ROOT / "assets").glob("*/manifest.json")):
        packages.append(work / f"assets-{manifest.parent.name}.zip")
        subprocess.run([tool, "package", "--component", "assets", "--out", packages[-1],
                        manifest.parent], check=True, stdout=subprocess.DEVNULL)
    subprocess.run([tool, "setup", "--start", BUILD / "MiniCarRacing", "--out", setup, *packages],
                   check=True, stdout=subprocess.DEVNULL)
    setup.chmod(0o755)
    return setup


def main() -> None:
    work = Path(tempfile.mkdtemp(prefix="mcr-window-"))
    desktop = Desktop("1280x800")
    launcher = None
    try:
        home = work / "home"
        launcher = Launcher(desktop, make_setup(work), home, work / "trace")
        trace = launcher.trace
        trace.page("setup-1", 60)

        def enabled(label: str) -> bool:
            return any(c.label == label and c.enabled for c in trace.read()[2])

        empty = work / "empty"
        empty.mkdir()
        launcher.press("##source")
        desktop.type(str(empty))
        desktop.key("Return")
        trace.says("was not found here")
        assert not enabled("Next: where to install"), "an empty folder was accepted"
        # Right names, wrong size: refused before anything is copied.
        (empty / "DATFILE.DAT").write_bytes(b"x" * 100)
        (empty / "asphaltduell.EXE").write_bytes(b"x" * 100)
        launcher.press("##source")
        desktop.type(str(empty))
        desktop.key("Return")
        trace.wait(lambda _, c: not any("not found here" in x.label for x in c), "a new answer")
        assert not enabled("Next: where to install"), "two wrong files were accepted"

        # A file that is not an image is named as such. Without a file chooser
        # on this private screen, the launcher asks for the path.
        image = empty / "Asphalt.iso"
        image.write_bytes(b"not a disc" * 10000)
        launcher.press("##source")
        desktop.type(str(image))
        desktop.key("Return")
        trace.says("not an ISO disc image")
        assert not enabled("Next: where to install"), "a file that is no image was accepted"
        assert enabled("Choose ISO image...") and enabled("Choose folder...")

        # The keyboard alone reaches the buttons.
        assert launcher.process.poll() is None
        desktop.key("Tab")
        desktop.key("Tab")
        desktop.close_window(Launcher.title)
        launcher.process.wait(15)
        assert launcher.process.returncode == 0, launcher.process.stderr.read().decode()
        assert not list(home.rglob("installation.json")), "closing the window installed something"
        assert not [p for p in home.iterdir() if p.name.startswith("mcr-")], "left files behind"

        # A launcher that is still closing holds the lock and does not answer.
        user = home / ".local/share/mini-car-racing"
        with open(user / "launcher.lock", "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            launcher = Launcher(desktop, work / "setup", home, work / "trace")
            end = time.monotonic() + 20
            while not (user / "launcher.raise").exists():
                assert time.monotonic() < end, "the second start did not ask"
                time.sleep(0.05)
            time.sleep(1)
            assert launcher.process.poll() is None, "the second start gave up silently"
        launcher.trace.page("setup-1", 30)
        # One that answers keeps its window, and the second start ends.
        second = subprocess.run([work / "setup"], env=launcher.env, timeout=30)
        assert second.returncode == 0 and launcher.process.poll() is None
    finally:
        if launcher and launcher.process.poll() is None:
            launcher.process.kill()
        desktop.close()
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()

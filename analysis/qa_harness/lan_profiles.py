"""Prepare disposable profiles inside the isolated DirectPlay runner."""
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"


def prepare(prefix: Path, peer: str) -> None:
    run = Path(os.environ["MCR03_RUN_DIR"])
    if peer not in ("mcr03", "guest") or prefix != run / ("prefix-" + peer):
        raise ValueError("expected a disposable paired prefix")
    host = peer == "mcr03"
    count = int(os.environ["MCR03_SEATS"][0 if host else 1])
    if not 1 <= count <= 4:
        raise ValueError("invalid seat count")
    sys.path.insert(0, str(SCRIPTS))
    spec = importlib.util.spec_from_file_location("scenario", SCRIPTS / "mcr-frontend-scenario.py")
    scenario = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(scenario)
    out = run / peer
    out.mkdir()
    names = ["Alpha", "Bravo", "Charlie", "Delta"] if host else ["Echo", "Foxtrot", "Golf", "Hotel"]
    # Right, accelerate, left, brake, three front, rear, special.
    # Seat zero keeps the ordinary arrow layout. No binding is shared.
    layouts = ((0x20, 0x11, 0x1e, 0x1f, 0x10, 0x12, 0x13, 0x21, 0x2e),
               (0x26, 0x17, 0x24, 0x25, 0x16, 0x18, 0x19, 0x27, 0x32),
               (0x4d, 0x48, 0x4b, 0x50, 0x47, 0x49, 0x4f, 0x51, 0x52))
    seed = {"drivers": [[name, i] for i, name in enumerate(names[:count])],
            "players": list(range(count)),
            "bindings": [(i, j, key) for i in range(1, count)
                         for j, key in enumerate(layouts[i-1])]}
    profile = out / "initial.ini"
    profile.write_bytes(scenario.seeded_profile(seed))
    windows = prefix / "drive_c/windows"
    ini = windows / "AsphaltDuell.ini"
    ini.unlink(missing_ok=True)
    shutil.copyfile(profile, ini)
    if os.environ["MCR03_PAIRED"] in ("inputs", "objectives", "delivery"):
        drive = prefix / "dosdevices/o:"
        drive.unlink(missing_ok=True)
        drive.symlink_to(out)
        dll = windows / "syswow64/dinput.dll"
        dll.unlink(missing_ok=True)
        shutil.copyfile(run / "observer/bin/dinput.dll", dll)
        # Four-tick command windows, opposite steering. No clock changes.
        (out / "keys.bin").write_bytes(bytes([0] * 48 + [1] * 120 +
                                             [5 if host else 9] * 48 + [1] * 96))


if __name__ == "__main__":
    source = Path(os.environ["WINEPREFIX"])
    if source.name != "wine-mcr03-dplay":
        raise SystemExit("expected a fresh run and dedicated DirectPlay prefix")
    # Copy both before starting Wine. Cloning a live server can race with
    # registry replacement and can also carry lobby state into the guest.
    for name in ("mcr03", "guest"):
        target = Path(os.environ["MCR03_RUN_DIR"]) / ("prefix-" + name)
        if target.exists():
            raise RuntimeError("expected fresh temporary prefixes")
        subprocess.run(["cp", "-a", "--reflink=auto", source, target], check=True, timeout=90)
        prepare(target, name)

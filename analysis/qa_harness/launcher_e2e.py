#!/usr/bin/env python3
"""End-to-end check of the packaged launcher and game.

Host side: start the checks in a clean desktop container that has no network,
no compiler and no view of the checkout.

    packaging/make-test-releases.sh build/launcher-e2e/releases
    python3 analysis/qa_harness/launcher_e2e.py build/launcher-e2e/releases \
        --dat extracted/asphalt-duell/datfile.dat \
        --exe original/asphalt-duell/AsphaltDuell.exe \
        --image mcr-desktop:24.04 --display x11 --out build/launcher-e2e/x11

Inside, a private screen, real pointer and key events, the shipped setup
program and a release host on 127.0.0.1 are used. The player's files are
disposable copies that the check deletes after the import. --iso adds a copy
of the disc image, which the `image` suite needs. Screenshots that may show
game pictures are named PRIVATE-*; never publish those.
"""

from __future__ import annotations

import argparse
import collections
import hashlib
import importlib.util
import json
import os
import random
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
DAT_SHA = "0ee5d9ef"
WINDOWS = os.environ.get("MCR_E2E_WINDOWS") == "1"
TARGET = "windows-x86_64" if WINDOWS else "linux-x86_64"
EXE = ".exe" if WINDOWS else ""


def seeded_profile(values: dict) -> bytes:
    """Use the frontend scenario runner's synthetic profile format on the host."""
    path = HERE.parent / "scripts/mcr-frontend-scenario.py"
    sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location("scenario", path)
    scenario = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(scenario)
    return scenario.seeded_profile(values)


def old_profile() -> bytes:
    """Synthetic saves: two drivers, one with a Championship in progress."""
    saved = {"league": 2, "difficulty": 1, "credits": 45200, "car": [1, 0, 0, -1, 0, 0] + [-1, 0] * 5}
    return seeded_profile({"drivers": [["Ada", 1], ["Grace", 2]], "players": [0],
                           "championships": {"0": saved}})


def host(arguments) -> int:
    out = Path(arguments.out).resolve()
    shutil.rmtree(out, ignore_errors=True)
    disc = out / "disc"
    disc.mkdir(parents=True)

    def insert_disc() -> None:
        for source, to in ((arguments.dat, "DATFILE.DAT"), (arguments.exe, "AsphaltDuell.exe")):
            subprocess.run(["cp", "--reflink=auto", source, disc / f".{to}"], check=True)
            (disc / f".{to}").chmod(0o444)
            (disc / f".{to}").rename(disc / to)

    insert_disc()
    # Never the owner's image itself: the check deletes its copy.
    image = out / "image"
    image.mkdir()
    if arguments.iso:
        subprocess.run(["cp", "--reflink=auto", arguments.iso, image / "Asphalt Duell.iso"],
                       check=True)
        (image / "Asphalt Duell.iso").chmod(0o444)
    (out / "results").mkdir()
    (out / "results/old-profile.ini").write_bytes(old_profile())
    if arguments.suite in ("main", "hard", "storm", "paired-setup"):
        (out / "results/enhanced-profile.ini").write_bytes(
            seeded_profile({"drivers": [["Ayrton", 3]], "players": [0]}))
    name = f"mcr-e2e-{os.getpid()}"
    command = [
        "docker", "run", "--rm", "--name", name, "--network", "none", "--user", "1000:1000",
        "--cap-drop", "ALL", "--security-opt", "no-new-privileges", "--shm-size", "512m",
        "-e", "HOME=/home/player", "-e", "LANG=C.UTF-8", "-e", "PYTHONDONTWRITEBYTECODE=1",
        "-e", "LP_NUM_THREADS=2",  # bound software rendering on the private desktop
        "-v", f"{HERE}:/harness:ro", "-v", f"{Path(arguments.releases).resolve()}:/releases:ro",
        "-v", f"{disc}:/disc", "-v", f"{image}:/image", "-v", f"{out / 'results'}:/results",
        "--tmpfs", "/home/player/small:size=200m,uid=1000",
        "-e", f"MCR_E2E_WINDOWS={int(arguments.windows)}",
        arguments.image, "python3", "/harness/launcher_e2e.py", "--inside",
        "--suite", arguments.suite, *(["--keep"] if arguments.keep else []),
        "--display", arguments.display]
    try:
        run = subprocess.Popen(command)
        end = time.monotonic() + arguments.timeout
        wish = out / "results" / "insert-disc"
        while run.poll() is None and time.monotonic() < end:
            time.sleep(0.5)
            if wish.exists():  # the check deleted its copy and now needs one for a repair
                insert_disc()
                wish.unlink()
        return 1 if run.poll() is None else run.returncode
    finally:
        subprocess.run(["docker", "kill", name], capture_output=True)
        shutil.rmtree(disc, ignore_errors=True)
        shutil.rmtree(image, ignore_errors=True)


# ---- inside the container

def sha256(path: Path) -> str:
    with open(path, "rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def check(condition, what: str) -> None:
    print(("ok   " if condition else "FAIL ") + what, flush=True)
    if not condition:
        raise AssertionError(what)


class Publisher:
    """The producer's side, with the disposable keys."""

    def __init__(self, work: Path):
        self.work = work
        self.folder = work / "site"
        self.version = 0
        self.feed_key = "/releases/keys/feed"

    def package(self, release: str, part: str) -> Path:
        return next(Path(f"/releases/{release}").glob(f"{part}-*-{TARGET}.zip"))

    def publish(self, packages: list[Path], notes: str = "", days: int = 30,
                revoked: dict[str, str] | None = None, version: int | None = None,
                channel: str = "stable", page: str = "") -> None:
        self.version = version or self.version + 1
        listing = self.work / "releases.json"
        listing.write_text(json.dumps({"releases": [
            {"package": str(p), "channel": "stable", "date": "2026-12-18", "notes": notes,
             "revoked": (revoked or {}).get(p.name, ""),
             **({"notes_url": page} if page else {})} for p in packages]}))
        (self.folder / f"{channel}.json").unlink(missing_ok=True)
        subprocess.run(["/releases/mcr_release", "feed", "--releases", listing, "--channel",
                        channel, "--version", str(self.version), "--days", str(days), "--sign",
                        self.feed_key, "--out", self.folder], check=True, capture_output=True)

    def variant(self, source: Path, version: str, program: str, answers: bool,
                min_launcher: str | None = None) -> Path:
        """A genuine, correctly signed release whose program does not work.

        It either cannot run at all or describes itself and then fails.
        """
        out = self.work / f"{source.name.split('-')[0]}-{version}.zip"
        with zipfile.ZipFile(source) as old, zipfile.ZipFile(out, "w") as new:
            manifest = json.loads(old.read("manifest.json"))
            manifest["version"] = version
            if min_launcher:
                manifest["min_launcher"] = min_launcher
            for entry in manifest["files"]:
                data = old.read(entry["path"])
                if entry["path"] == program + EXE:
                    info = {"component": manifest["component"], "version": version,
                            "revision": manifest["revision"], "target": manifest["target"]}
                    if manifest["component"] == "game":
                        info |= {"profile_schema": 1,
                                 "lan": manifest["lan"] | {"arithmetic": "0123456789abcdef"}}
                        if "features" in manifest:
                            info["features"] = manifest["features"]
                    told = json.dumps(info)
                    if not answers:
                        data = b"not a program" if WINDOWS else b"#!/bin/sh\nexit 9\n"
                    elif WINDOWS:
                        data = Path("/releases/broken-start.exe").read_bytes() + b"\1" + told.encode()
                    else:
                        data = (f"#!/bin/sh\n[ \"$1\" = --build-info ] && "
                                f"{{ echo '{told}'; exit 0; }}\nexit 7\n").encode()
                    entry["size"] = len(data)
                    entry["sha256"] = hashlib.sha256(data).hexdigest()
                name = zipfile.ZipInfo(entry["path"])
                name.external_attr = (0o755 if entry.get("executable") else 0o644) << 16
                name.create_system = 3
                new.writestr(name, data)
            name = zipfile.ZipInfo("manifest.json")
            name.external_attr = 0o644 << 16
            name.create_system = 3
            new.writestr(name, json.dumps(manifest))
        return out


class Player:
    """One account on one computer."""

    def __init__(self, desktop, out: Path):
        from launcher_desktop import Launcher
        self.make = Launcher
        self.desktop = desktop
        self.home = Path("/home/player")
        self.data = self.home / ".local/share"
        self.menu = self.data / "applications"
        self.drive = self.home
        self.prefix: tuple[str, ...] = ()
        if WINDOWS:
            self._make_windows()
        self.user = self.data / "mini-car-racing"
        self.root = self.drive / "Jogos é" / "Mini Car Racing"
        self.out = out
        self.launcher = None
        self.setup: Path | None = None
        desktop.env["MCR_FRONTEND_STATE_LOG"] = f"{'Z:' if WINDOWS else ''}{self.home}/states.txt"

    def _make_windows(self) -> None:
        """A fresh Wine prefix: C: for the player, D: for the disc."""
        self.desktop.env.update(WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=",
                                WINEPREFIX=str(self.home / ".wine"))
        subprocess.run(["wineboot", "-i"], env=self.desktop.env, check=True, capture_output=True)
        subprocess.run(["wine", "reg", "add", "HKCU\\Environment", "/v", "SDL_AUDIO_DRIVER", "/d",
                        "dummy", "/f"], env=self.desktop.env, check=True, capture_output=True)
        subprocess.run(["wineserver", "-w"], env=self.desktop.env, check=True)
        devices = self.home / ".wine/dosdevices"
        (devices / "d:").symlink_to("/disc")
        (devices / "e:").symlink_to("/home/player/small")
        (devices / "f:").symlink_to("/image")
        self.drive = self.home / ".wine/drive_c"
        account = next(p for p in (self.drive / "users").iterdir() if p.name != "Public")
        self.data = account / "AppData/Roaming"
        self.menu = self.data / "Microsoft/Windows/Start Menu/Programs"
        self.prefix = ("wine",)

    def named(self, path: Path) -> str:
        """The path as this system's player writes it."""
        if not WINDOWS:
            return str(path)
        for place, letter in ((self.drive, "C:"), (Path("/disc"), "D:"),
                              (self.home / "small", "E:"), (Path("/image"), "F:")):
            if path.is_relative_to(place):
                rest = str(path.relative_to(place)).replace("/", "\\")
                return f"{letter}\\{'' if rest == '.' else rest}"
        raise ValueError(path)

    def unpack_setup(self, release: str) -> Path:
        download = self.drive / "Downloads"
        download.mkdir()
        if WINDOWS:
            self.setup = Path(shutil.copy(next(Path(f"/releases/{release}").glob("*.exe")),
                                          download))
        else:
            archive = next(Path(f"/releases/{release}").glob("*-linux-x86_64.tar.gz"))
            subprocess.run(["tar", "-xzf", archive, "-C", download], check=True)
            self.setup = next(download.glob("*/MiniCarRacing-Setup"))
        return download

    def start(self, program: Path | None = None, *words: str):
        self.launcher = self.make(self.desktop, program or self.root / f"MiniCarRacing{EXE}",
                                  self.home, Path("/dev/shm/ui.trace"), *words, prefix=self.prefix)
        return self.launcher

    @property
    def record(self) -> dict:
        return json.loads((self.root / "installation.json").read_text())

    def close(self) -> None:
        self.launcher.origin()  # waits for the window
        self.desktop.close_window("Mini Car Racing")
        end = time.monotonic() + 15
        programs = ("MiniCarRacing", "mini-car-racing-launcher", "mini-car-racing")
        while any(map(self.running, programs)) and time.monotonic() < end:
            time.sleep(0.1)
        check(not any(map(self.running, programs)), "everything closed")

    @staticmethod
    def running(name: str) -> list[int]:
        from launcher_desktop import program_of
        found = []
        for entry in Path("/proc").iterdir():
            if entry.name.isdigit():
                program = program_of(int(entry.name)).name
                if program == name:
                    found.append(int(entry.name))
        return found

    def game(self) -> list[int]:
        return self.running("mini-car-racing")

    def quit_game(self) -> None:
        end = time.monotonic() + 30
        while self.game():
            check(time.monotonic() < end, "the game closes when asked")
            try:
                self.desktop.close_window("Asphalt Duell", program="mini-car-racing")
            except (AssertionError, subprocess.CalledProcessError):
                pass  # already going
            time.sleep(1.0)

    def play(self, shot: str) -> None:
        self.launcher.press("PLAY", kind="button")
        self.launcher.trace.page("racing", 90)
        time.sleep(1.5)
        self.launcher.shot(self.out / f"PRIVATE-{shot}.png")
        opened = {os.readlink(f) for p in self.game() + self.running("wineserver")
                  for f in Path(f"/proc/{p}/fd").iterdir() if f.exists()}
        check(not any(str(f).startswith(("/disc", "/image", "/releases")) for f in opened),
              "the game has no file open outside the installation")
        self.quit_game()
        self.launcher.trace.page("play", 30)

    def shot(self, name: str) -> None:
        self.launcher.shot(self.out / f"{name}.png")


def originals_intact(player: Player) -> bool:
    stored = player.root / "data" / "original"
    return (sha256(stored / "datfile.dat").startswith(DAT_SHA) and
            sha256(stored / "AsphaltDuell.exe").startswith("75df2508"))


def take_disc_out() -> None:
    for file in Path("/disc").iterdir():
        file.chmod(0o644)
        file.unlink()


def put_disc_in(player: Player) -> None:
    (player.out / "insert-disc").touch()
    while (player.out / "insert-disc").exists():
        time.sleep(0.2)


def first_install(player: Player, publisher: Publisher) -> None:
    download = player.unpack_setup("a")
    launcher = player.start(player.setup)
    trace = launcher.trace
    trace.page("setup-1", 60)

    # Folders that do not qualify are explained.
    wrong = player.drive / "wrong"
    wrong.mkdir()
    launcher.press("##source")
    player.desktop.type(player.named(wrong))
    player.desktop.key("Return")
    trace.says("was not found here")
    (wrong / "AsphaltDuell.exe").write_bytes(Path("/disc/AsphaltDuell.exe").read_bytes()[:-1] + b"x")
    shutil.copy("/disc/DATFILE.DAT", wrong / "datfile.dat")
    (wrong / "datfile.dat").chmod(0o644)
    launcher.press("##source")
    player.desktop.type(player.named(wrong))
    player.desktop.key("Return")
    trace.says("Both files are here")
    player.shot("01-source")

    target = player.root.parent
    target.mkdir()
    (target / "unrelated.txt").write_text("keep me")
    launcher.press("Next: where to install")
    trace.page("setup-2")
    launcher.press("##destination")
    player.desktop.type(player.named(player.home / "small"))
    player.desktop.key("Return")
    trace.says("not enough free space")
    player.shot("02-too-small")
    check(True, "a drive that is too small is refused")
    if WINDOWS:
        launcher.press("##destination")
        player.desktop.type("Q:\\Games")
        player.desktop.key("Return")
        trace.says("does not exist")
        check(True, "a missing drive is explained")
    launcher.press("##destination")
    player.desktop.type(player.named(target))
    player.desktop.key("Return")
    trace.says(f"To: {player.named(player.root)}")
    check(True, "a folder with other files gets a folder inside")
    launcher.press("Install")
    trace.says("different contents", 120)
    check(not (player.root / "data/original/datfile.dat").exists(),
          "a modified original is refused and nothing is kept")
    shutil.rmtree(wrong)

    # The real disc. Cancel once while copying.
    launcher.press("Back")
    launcher.press("##source")
    player.desktop.type(player.named(Path("/disc")))
    player.desktop.key("Return")
    trace.says("Both files are here")
    launcher.press("Next: where to install")
    trace.page("setup-2")
    # Changing the source rechecks the chosen destination. Retyping it
    # lets the previous "To" line satisfy the wait during keyboard input.
    expected = {"From: " + player.named(Path("/disc")), "To: " + player.named(player.root)}
    trace.wait(lambda _, controls: expected <= {c.label for c in controls if c.kind == "fact"},
               "the original disc and the retained destination together")
    player.shot("03-destination")
    launcher.press("Install")
    trace.wait(lambda _, c: any(x.kind == "progress" and "Copying" in x.label for x in c), "copying")
    launcher.press("Cancel")
    trace.page("setup-2", 60)
    trace.says("Cancelled")
    check(not any(f.name == "datfile.dat" for f in player.root.rglob("*")),
          "cancelling leaves no partial copy")
    launcher.press("Install")
    trace.page("installing")
    time.sleep(1.0)
    player.shot("04-installing")
    trace.page("installed", 180)
    player.shot("05-installed")
    check((target / "unrelated.txt").read_text() == "keep me", "unrelated files are untouched")
    stored = player.root / "data" / "original"
    check(originals_intact(player), "the stored copies have the canonical hashes")
    check(all(f.stat().st_nlink == 1 and not f.is_symlink() for f in stored.iterdir()),
          "the stored copies are independent files")
    check(Path("/disc/DATFILE.DAT").stat().st_size == 475009693, "the source is untouched")
    launcher.press("Start Mini Car Racing")
    trace.page("play", 60)
    take_disc_out()
    shutil.rmtree(download)
    check(not any(Path("/disc").iterdir()), "the source and the download are gone")
    version = publisher.package("a", "game").name.split("-")[1]
    trace.says(f"Version: {version}")
    player.shot("06-ready")
    check(any(p.suffix in (".desktop", ".lnk") for p in player.menu.iterdir()), "there is a menu entry")


def plays_offline(player: Player, publisher: Publisher) -> None:
    profile = player.user / "AsphaltDuell.ini"
    player.play("first-run")
    player.close()
    game = player.root / "game" / player.record["game"]["active"] / f"mini-car-racing{EXE}"
    shutil.rmtree(player.user / "cache", ignore_errors=True)
    result = subprocess.run([*player.prefix, game, "--check-data"], cwd="/", capture_output=True,
                            text=True, env=player.launcher.env)
    (player.out / "check-data.txt").write_text(result.stdout + result.stderr)
    check(result.returncode == 0, "the game opens every original resource by itself")
    used = json.loads(result.stdout)
    check(all(used[k].startswith(player.named(player.root)) for k in ("dat", "executable")),
          "all of them come from the installation")
    print("     profile present:", profile.exists())


def saved_progress(player: Player) -> dict[Path, bytes]:
    """Both profiles and markers must survive each launcher operation byte for byte."""
    return {base / name: (base / name).read_bytes()
            for base in (player.user, player.user / "enhanced")
            for name in ("AsphaltDuell.ini", "AsphaltDuell.ini.schema")}


def seed_progress(player: Player) -> dict[Path, bytes]:
    """Use distinct drivers and distinguish the two valid schema 1 markers."""
    for root, fixture, marker in ((player.user, "old-profile.ini", b"1\n"),
                                  (player.user / "enhanced", "enhanced-profile.ini", b"1\r\n")):
        root.mkdir(parents=True, exist_ok=True)
        shutil.copy(player.out / fixture, root / "AsphaltDuell.ini")
        (root / "AsphaltDuell.ini.schema").write_bytes(marker)
    return saved_progress(player)


def check_first_backups(player: Player, progress: dict[Path, bytes]) -> None:
    for root in (player.user, player.user / "enhanced"):
        backups = list((root / "backups").glob("*/backup.json"))
        check(len(backups) == 1 and json.loads(backups[0].read_text())["version"] == "0.2.0" and
              all((backups[0].parent / path.name).read_bytes() == data
                  for path, data in progress.items() if path.parent == root),
              f"the update backed up the save and marker in {root.name}")


def select_choice(launcher: Launcher, name: str) -> None:
    launcher.press(name)
    launcher.trace.wait(lambda _, items: any(
        item.label == name and item.kind == "choice-on" for item in items),
        f"selected {name}")


def disable_feature(launcher: Launcher, name: str) -> None:
    # The click can return before the next frame on a software-rendered
    # desktop. Wait for that frame, then check the file independently.
    launcher.press(name, kind="toggle-on")
    launcher.trace.wait(lambda _, items: any(
        item.label == name and item.kind == "toggle-off" for item in items),
        f"{name} switched off")


def update(player: Player, publisher: Publisher) -> None:
    # Both disposable releases are built from the current source. Install
    # different saves before starting the signed update with Enhanced active.
    progress = seed_progress(player)
    a = [publisher.package("a", "launcher"), publisher.package("a", "game")]
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    publisher.publish(a)
    site = publisher.site.start()
    launcher = player.start()
    trace = launcher.trace
    trace.page("play", 60)
    trace.says("Updates: Up to date")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    disable_feature(launcher, "Analog steering")
    settings = player.user / "enhancements.json"
    choices = json.loads(settings.read_text())
    check(choices["experience"] == "enhanced" and not choices["features"]["steering"],
          "Enhanced is selected with custom settings before updating")

    page = "https://example.invalid/releases/tag/v0.2.0"
    publisher.publish(a + b, notes="Second test release. Nothing about the races changed.",
                      page=page)
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.wait(lambda _, c: any(x.label == "What's new" for x in c), "the offer with its page")
    player.shot("07-update-offered")
    # The signed release page opens in the browser; a traced launcher only
    # records the address, so no browser starts here.
    launcher.press("What's new")
    trace.wait(lambda _, c: any(x.kind == "opened" and x.label == page for x in c),
               "the release page to open")
    launcher.press("Later")
    trace.wait(lambda _, c: not any(x.label == "Later" for x in c), "the offer to rest")
    check(player.record["game"]["active"] == "0.2.0", "Later changes nothing")

    # The connection breaks, then the download continues where it stopped.
    site.cuts = [700_000] + [0] * 20
    site.requests.clear()
    launcher.press("Update now")
    trace.says("Try again", 60)
    player.shot("08-connection-lost")
    check(player.record["game"]["active"] == "0.2.0", "a broken download changes nothing")
    site.cuts = []
    site.bytes_per_second = 4_000_000
    launcher.press("Try again")
    trace.page("updating")
    time.sleep(0.6)
    player.shot("09-updating")
    trace.wait(lambda page, _: page == "play" and player.record["game"]["active"] == "0.3.0",
               "both parts to switch", 120)
    site.bytes_per_second = None
    check(any(r and r.startswith("bytes=") and r != "bytes=0-" for _, r in site.requests),
          "the download was resumed")
    trace.says("Version: 0.3.0")
    record = player.record
    check(record["launcher"]["active"] == "0.2.0" and record["launcher"]["previous"] == "0.1.0",
          "the launcher replaced itself first")
    check(sha256(player.root / f"MiniCarRacing{EXE}") ==
          sha256(player.root / f"launcher/0.2.0/MiniCarRacing{EXE}"), "the start program is current")
    if not WINDOWS:
        check(os.access(player.root / "game/0.3.0/mini-car-racing", os.X_OK),
              "execute bits are set")
    player.shot("10-updated")
    check(saved_progress(player) == progress and json.loads(settings.read_text()) == choices,
          "both saves, markers and controller settings survived the update")
    check_first_backups(player, progress)
    player.play("after-update")
    classic = player.user / "AsphaltDuell.ini"
    check(classic.read_bytes() == progress[classic], "playing after the update preserves Classic")
    check(originals_intact(player), "the originals are unchanged after an update")


def roll_back(player: Player, publisher: Publisher) -> None:
    launcher, trace = player.launcher, player.launcher.trace
    progress = saved_progress(player)
    publisher.site.stop()
    launcher.press("VERSIONS")
    launcher.press("Use 0.2.0")
    trace.says("Version 0.2.0 is selected")
    check(saved_progress(player) == progress, "offline version rollback preserved both saves")
    player.shot("11-rolled-back")
    launcher.press("PLAY", kind="tab")
    player.play("older-version")
    player.close()
    launcher = player.start()
    trace = launcher.trace
    trace.says("Version: 0.2.0", 60)
    trace.says("could not be reached")
    check(True, "the choice survives a restart without internet")
    launcher.press("VERSIONS")
    launcher.press("Use 0.3.0")
    trace.says("Version 0.3.0 is selected")
    launcher.press("SAVES")
    player.shot("12-saves")
    launcher.press("PLAY", kind="tab")
    publisher.site.start()


def bad_feeds(player: Player, publisher: Publisher) -> None:
    launcher, trace = player.launcher, player.launcher.trace
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    broken = publisher.variant(b[1], "0.3.9", "mini-car-racing", answers=False)
    launcher.press("VERSIONS")

    def refused(text: str, what: str) -> None:
        launcher.press("Check for updates")
        trace.says(text, 30)
        check(player.record["game"]["active"] == "0.3.0", what)

    file = publisher.folder / "stable.json"
    good = file.read_text()
    envelope = json.loads(good)
    envelope["payload"] = envelope["payload"][:-8] + "AAAA" + envelope["payload"][-4:]
    file.write_text(json.dumps(envelope))
    refused("could not be verified", "an altered feed is refused")
    player.shot("13-feed-refused")
    publisher.publish(b, version=1)
    refused("could not be verified", "an older feed is refused")
    publisher.version = 10
    key, publisher.feed_key = publisher.feed_key, "/releases/keys/feed2"
    publisher.publish(b)
    refused("could not be verified", "a feed signed by an unknown key is refused")
    # ... until the owner publishes the next root.
    (publisher.folder / "root").mkdir()
    shutil.copy("/releases/root-2.json", publisher.folder / "root" / "2.json")
    launcher.press("Check for updates")
    trace.says("You have the newest version")
    check(True, "a key change signed by the old root is followed")
    publisher.publish(b, days=0)
    refused("out of date", "an expired feed installs nothing")

    # Right signature, wrong bytes.
    publisher.publish([*b, broken])
    published = next((publisher.folder / "packages").glob("game-0.3.9-*"))
    data = bytearray(published.read_bytes())
    data[len(data) // 2] ^= 1
    published.write_bytes(data)
    launcher.press("Check for updates")
    trace.says("Game: 0.3.9")
    launcher.press("Update now")
    trace.says("Try again", 60)
    check(player.record["game"]["active"] == "0.3.0" and
          not (player.root / "game/0.3.9").exists(), "a package with altered bytes is refused")
    player.shot("14-package-refused")
    published.unlink()
    # The right bytes, but the program cannot run here: it never becomes active.
    publisher.publish([*b, broken])
    launcher.press("Try again")
    trace.says("does not run on this computer", 60)
    check(player.record["game"]["active"] == "0.3.0" and
          not (player.root / "game/0.3.9").exists(), "a program that cannot run is refused")


def failed_game(player: Player, publisher: Publisher) -> None:
    launcher, trace = player.launcher, player.launcher.trace
    progress = saved_progress(player)
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    crashing = publisher.variant(b[1], "0.4.0", "mini-car-racing", answers=True)
    publisher.publish([*b, crashing])
    launcher.press("Check for updates")
    trace.says("Game: 0.4.0")
    launcher.press("Update now")
    trace.says("Version 0.4.0 is ready", 60)
    launcher.press("PLAY", kind="tab")
    launcher.press("PLAY", kind="button")
    trace.says("You are back on version 0.3.0", 60)
    player.shot("15-back-on-working-version")
    check(player.record["game"]["active"] == "0.3.0", "a game that fails its first start is undone")
    check(saved_progress(player) == progress, "recovery before the first picture preserved both saves")
    player.play("after-failed-version")


def failed_launcher(player: Player, publisher: Publisher) -> None:
    """A staged game must stay unavailable after its required launcher fails."""
    launcher, trace = player.launcher, player.launcher.trace
    progress = saved_progress(player)
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    dead = publisher.variant(b[0], "0.5.0", "mini-car-racing-launcher", answers=True)
    dependent = publisher.variant(b[1], "0.5.0", "mini-car-racing", answers=True,
                                  min_launcher="0.5.0")
    publisher.publish([*b, dead, dependent])
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("Launcher: 0.5.0")
    launcher.press("Update now")
    trace.wait(lambda page, _: page == "play" and any(
        v["component"] == "launcher" and v["version"] == "0.5.0" and v["health"] == "failed"
        for v in player.record["versions"]),
               "the start program to return to the working launcher", 60)
    trace.says("Version: 0.3.0")
    record = player.record
    check(record["launcher"]["active"] == "0.2.0" and record["game"]["active"] == "0.3.0"
          and not record.get("pending_game"),
          "the launcher returned to the previous version and cancelled the pending game")
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("You can keep playing or run a newer setup program.")
    trace.says("Version 0.5.0 needs launcher 0.5.0 or later.")
    controls = trace.read()[2]
    use = [item.enabled for item in controls if item.label == "Use 0.5.0"]
    check(use == [False] and not any(item.label == "Update now" for item in controls),
          "the downloaded game needs its launcher, including for manual selection")
    check(saved_progress(player) == progress, "launcher rollback preserved both saves and markers")
    launcher.press("PLAY", kind="tab")
    player.play("after-failed-launcher")


def repairs(player: Player, publisher: Publisher) -> None:
    trace = player.launcher.trace
    before = saved_progress(player)
    publisher.site.stop()
    shutil.rmtree(player.user / "cache", ignore_errors=True)
    program = player.root / f"game/0.3.0/mini-car-racing{EXE}"
    program.chmod(0o755)
    with open(program, "r+b") as file:
        file.seek(5000)
        file.write(b"damage")
    player.launcher.press("PLAY", kind="button")
    trace.page("play-damaged")
    player.shot("16-damaged")
    player.launcher.press("Repair now")
    trace.says("Repair finished", 120)
    check(saved_progress(player) == before, "offline program repair preserved both saves")
    player.play("after-repair")

    before = saved_progress(player)
    stored = player.root / "data/original/datfile.dat"
    stored.chmod(0o644)
    with open(stored, "r+b") as file:
        file.seek(300_000_000)
        file.write(b"damage")
    player.launcher.press("REPAIR")
    player.launcher.press("Check everything")
    trace.says("the disc", 120)
    player.launcher.press("Repair now")
    trace.says("needed once more", 120)
    player.shot("17-needs-the-disc")
    put_disc_in(player)
    player.launcher.press("##path")
    player.desktop.type(player.named(Path("/disc")))
    player.desktop.key("Return")
    trace.says("Repair finished", 180)
    check(originals_intact(player), "the damaged copy was replaced from the disc")
    check(saved_progress(player) == before, "repair from the disc preserved both saves")
    player.launcher.press("PLAY", kind="tab")
    player.play("after-data-repair")


def shared_use(player: Player, publisher: Publisher) -> None:
    """A second launcher, a game started directly, a folder that moved and returned."""
    player.close()
    player.start().trace.page("play", 60)
    first = player.running("mini-car-racing-launcher")
    second = subprocess.run([*player.prefix, player.root / f"MiniCarRacing{EXE}"],
                            env=player.launcher.env, timeout=60)
    check(second.returncode == 0 and player.running("mini-car-racing-launcher") == first,
          "a second start raises the first window instead")

    game = subprocess.Popen([*player.prefix, player.root / f"game/0.3.0/mini-car-racing{EXE}"], cwd="/",
                            env=player.launcher.env, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)
    time.sleep(4)
    check(game.poll() is None, "the game runs when started directly")
    player.desktop.raise_window("Mini Car Racing (TEST BUILD)")
    time.sleep(0.5)
    player.launcher.press("VERSIONS")
    player.launcher.press("Use 0.2.0")
    player.launcher.trace.says("running")
    check(player.record["game"]["active"] == "0.3.0", "a running game is never switched")
    player.quit_game()
    game.wait(15)
    player.close()

    # Moved to another place: the start program still finds its own folder.
    moved = player.drive / "elsewhere"
    player.root.rename(moved)
    launcher = player.start(moved / f"MiniCarRacing{EXE}")
    launcher.trace.page("play", 60)
    check(True, "a moved installation opens from its new place")
    player.close()
    log = (player.user / "logs/launcher.log").read_text()
    (player.out / "launcher.log").write_text(log)
    moved.rename(player.root)
    player.start().trace.page("play", 60)
    check(str(player.home) not in log and "users" not in log and "Jogos" not in log, "the log names no personal folder")


# ---- second suite: an older package, hard stops and the picture options

def kill_everything(player: Player) -> None:
    """What a power cut or the task manager does."""
    names = ("MiniCarRacing", player.setup.stem if player.setup else "", "mini-car-racing-launcher",
             "mini-car-racing")
    # A restart or a build-info probe can spawn between listing and killing
    # its parent. Include those children in the same simulated power cut.
    end = time.monotonic() + 20
    while live := [pid for name in names if name for pid in player.running(name)]:
        if time.monotonic() >= end:
            raise AssertionError(f"programs survived the interruption: {live}")
        for pid in live:
            try:
                os.kill(pid, 9)
            except ProcessLookupError:
                pass
        time.sleep(0.05)
    player.launcher.process.wait(timeout=20)


def installs_over_kills(player: Player, publisher: Publisher) -> None:
    """Stop setup while importing an older installation with both saves present."""
    old = player.drive / "mini-car-racing-0.1.0"
    (old / "data").mkdir(parents=True)
    for file in Path("/disc").iterdir():
        shutil.copy(file, old / "data" / file.name)
    (old / "notes.txt").write_text("mine")
    before = seed_progress(player)

    player.unpack_setup("a")
    target = player.root.parent
    target.mkdir()
    for delay in (0.4, 1.2, 2.5, 4.0, None):
        launcher = player.start(player.setup)
        launcher.trace.page("setup-1", 60)
        launcher.press("##source")
        player.desktop.type(player.named(old))
        player.desktop.key("Return")
        launcher.trace.says("Both files are here")
        launcher.press("Next: where to install")
        launcher.trace.page("setup-2")
        launcher.press("##destination")
        player.desktop.type(player.named(player.root))
        player.desktop.key("Return")
        launcher.trace.says(f"To: {player.named(player.root)}")
        launcher.press("Install")
        if delay is None:
            break
        launcher.trace.page("installing")
        time.sleep(delay)
        kill_everything(player)
        check(not (player.root / "installation.json").exists() or player.record is not None,
              f"killed after {delay} s: no broken record")
        check(saved_progress(player) == before, "interrupted setup preserved both saves")
    launcher.trace.page("installed", 240)
    check(originals_intact(player), "the interrupted installation completed")
    check(not any((player.root / "staging").iterdir()), "nothing is left in staging")
    check((old / "notes.txt").read_text() == "mine" and
          (old / "data/DATFILE.DAT").stat().st_size == 475009693, "the old package is untouched")
    launcher.press("Start Mini Car Racing")
    launcher.trace.page("play", 60)
    shutil.rmtree(old)
    take_disc_out()
    check(saved_progress(player) == before, "installation preserved both saves and markers")
    launcher.press("SAVES")
    player.shot("20-migrated-saves")
    launcher.press("PLAY", kind="tab")


def states(player: Player) -> list[str]:
    log = player.home / "states.txt"
    return [line.split()[0] for line in log.read_text().splitlines()] if log.exists() else []


def in_game(player: Player, shot: str, width: int, height: int, scale: str, bars: bool) -> None:
    """Start, skip the intro, check the pointer across the picture, use Quit."""
    (player.home / "states.txt").unlink(missing_ok=True)
    player.launcher.press("PLAY", kind="button")
    player.launcher.trace.page("racing", 90)
    time.sleep(1.5)
    from launcher_desktop import settled_origin
    left, top = settled_origin(player.desktop, "Asphalt Duell")
    ready = [line for line in (player.user / "logs/launcher.log").read_text().splitlines()
             if "ready: " in line][-1]
    x, y, wide, tall = map(int, ready.split("picture=")[1].split()[0].split(","))
    density = player.desktop.scale  # the picture is reported in pixels, the pointer moves in points

    def click(at_x: float, at_y: float) -> None:
        player.desktop.click(left + (x + (at_x + 0.5) * wide / 640) / density,
                             top + (y + (at_y + 0.5) * tall / 480) / density)
        time.sleep(0.4)

    # A click skips the intro, and in the middle of the menu it does nothing.
    # A key could count twice: the original also skips when its window is
    # activated again, which some compositors do for a new keyboard.
    end = time.monotonic() + 30
    while "main_menu" not in states(player):
        check(time.monotonic() < end, "the main menu opens")
        click(400, 300)
        time.sleep(0.5)
    time.sleep(0.5)
    player.desktop.screenshot(player.out / f"PRIVATE-{shot}.png")
    check((wide, tall) == (width, height), f"{shot}: the picture is {wide}x{tall}, {scale}")

    for corner in ((0, 0), (639, 0), (0, 479), (639, 479)):
        click(*corner)
    if bars:
        player.desktop.click(left + max(x // 2, 1) / density, top + max(y // 2, 1) / density)
        time.sleep(0.4)
    check(bool(player.game()) and states(player)[-1] == "main_menu",
          f"{shot}: corners and bars press nothing")
    click(80, 411)  # Quit
    end = time.monotonic() + 20
    while player.game():
        check(time.monotonic() < end, "Quit ends the game")
        time.sleep(0.1)
    player.launcher.trace.page("play", 30)


def pictures(player: Player, publisher: Publisher) -> None:
    launcher = player.launcher
    density = player.desktop.scale
    standard = 640 * density, 480 * density
    monitor = round(800 * density * 4 / 3), 800 * density

    def choose(*labels: str) -> None:
        launcher.press("PICTURE")
        # Switching to the whole monitor removes the size row. Wait for
        # the new selection before locating the next control.
        for label in labels:
            select_choice(launcher, label)

    in_game(player, "picture-standard", *standard, f"{density}:1", False)
    choose("960 x 720")
    launcher.shot(player.out / "21-picture-window.png")
    launcher.press("PLAY", kind="tab")
    in_game(player, "picture-960", 960, 720, "1.5 times", False)
    choose("Whole steps only")
    launcher.press("PLAY", kind="tab")
    in_game(player, "picture-960-steps", 640, 480, "1:1 in a larger window", True)
    choose("On the whole monitor", "As large as possible", "Smooth")
    launcher.shot(player.out / "22-picture-monitor.png")
    launcher.press("PLAY", kind="tab")
    in_game(player, "picture-monitor", *monitor, "as tall as the monitor", True)

    # A damaged file, and a monitor that was unplugged.
    player.close()
    config = player.user / "display.cfg"
    good = config.read_text()
    config.write_bytes(b"\xff\xfe not a setting\nresolution=99999x1\nmode=sideways\n")
    player.start().trace.page("play", 60)
    launcher = player.launcher
    launcher.press("PLAY", kind="tab")
    in_game(player, "picture-damaged-settings", *standard, "the safe standard", False)
    player.close()
    config.write_text(good + "monitor=Nowhere 3000\nmonitor_index=7\n")
    player.start().trace.page("play", 60)
    launcher = player.launcher
    launcher.press("PICTURE")
    launcher.trace.says("is not connected")
    player.shot("23-monitor-gone")
    launcher.press("PLAY", kind="tab")
    in_game(player, "picture-monitor-gone", *monitor, "on the remaining monitor", True)
    launcher.press("PICTURE")
    launcher.press("Use the standard picture")
    launcher.press("PLAY", kind="tab")


def check_interrupted_pair(record: dict) -> tuple[str, str]:
    """The signed fixtures allow A/A, B/A while the launcher starts, then B/B."""
    chosen = (record["launcher"]["active"], record["game"]["active"])
    pending = record.get("pending_game")
    valid = {("0.1.0", "0.2.0"), ("0.2.0", "0.2.0"), ("0.2.0", "0.3.0")}
    check(chosen in valid and
          (not pending or (chosen == ("0.2.0", "0.2.0") and pending == "0.3.0")) and
          (chosen[1] != "0.3.0" or "trial" not in record["launcher"]),
          f"compatible selection after interruption: {chosen}, pending {pending}")
    return chosen


def updates_over_kills(player: Player, publisher: Publisher) -> None:
    before = saved_progress(player)
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    publisher.publish(b)
    publisher.site.start()
    game = lambda: (player.root / "game" / player.record["game"]["active"] /
                    f"mini-car-racing{EXE}")
    moments = [0.1, 0.6, 1.1, 1.4, 1.7, 2.0, 2.3, 0.1, 0.4, 0.8, 1.2]
    launcher = player.launcher
    for delay in [*moments, None]:
        publisher.site.bytes_per_second = 4_000_000 if delay else None
        # A launcher that was replaced continues with the game by itself.
        launcher.trace.wait(lambda page, _: page in ("play", "updating"), "a page", 90)
        if player.record["launcher"]["active"] != "0.2.0":
            launcher.press("VERSIONS")
            launcher.press("Check for updates")
            launcher.press("Update now")
        else:
            # Another stop before the new launcher's first picture can
            # deliberately reject the trial. Exercise that case separately
            # in failed_launcher. Here we want the game update to resume.
            launcher.trace.wait(lambda *_: "trial" not in player.record["launcher"],
                                "the new launcher's first picture", 90)
            check(player.record["launcher"]["active"] == "0.2.0",
                  "the new launcher confirmed its first picture")
        if delay is None or player.record["game"]["active"] == "0.3.0":
            break
        time.sleep(delay)
        kill_everything(player)
        check(saved_progress(player) == before, "interrupted update preserved both saves")
        record = player.record
        check_interrupted_pair(record)
        result = subprocess.run([*player.prefix, game(), "--check-data"], cwd="/",
                                capture_output=True, env=launcher.env)
        check(result.returncode == 0,
              f"killed after {delay} s: launcher {record['launcher']['active']}, "
              f"game {record['game']['active']} still works" +
              (f": {result}" if result.returncode else ""))
        # Start from the installed shortcut and a fresh trace. A process
        # named like the launcher need not have a window.
        launcher = player.start()
    player.launcher.trace.wait(lambda page, _: page != "updating" and
                               player.record["game"]["active"] == "0.3.0", "the update", 120)
    check(player.record["launcher"]["active"] == "0.2.0", "the interrupted update completed")
    check(saved_progress(player) == before, "the resumed update preserved both saves and markers")
    player.launcher.press("PLAY", kind="tab")
    player.play("after-interrupted-updates")
    check(originals_intact(player), "originals survived the interrupted update")


def update_storm(player: Player, publisher: Publisher) -> None:
    """Kill the same combined update at many random moments."""
    before = saved_progress(player)
    publisher.publish([publisher.package("b", "launcher"), publisher.package("b", "game")])
    publisher.site.start()
    player.close()
    saved = player.home / "before-update"
    shutil.copytree(player.root, saved, symlinks=True,
                    ignore=shutil.ignore_patterns("original"))
    seed = time.time_ns() % 100000
    print(f"     seed {seed}", flush=True)
    random.seed(seed)
    reached = collections.Counter()
    span = 0.0  # what the first turn needs until the new launcher is chosen
    for turn in range(40):
        publisher.site.bytes_per_second = random.choice((4_000_000, 20_000_000, None))
        launcher = player.start()
        launcher.trace.page("play", 90)
        launcher.press("VERSIONS")
        launcher.press("Check for updates")
        launcher.press("Update now")
        pressed = time.monotonic()
        if span:
            time.sleep(random.uniform(0.05, 1.5 * span))
        else:
            while player.record["launcher"]["active"] == "0.1.0":
                check(time.monotonic() - pressed < 60, "the update switches")
                time.sleep(0.02)
            span = time.monotonic() - pressed
        delay = time.monotonic() - pressed
        kill_everything(player)
        check(saved_progress(player) == before, f"turn {turn}: both saves and markers survived")
        record = player.record
        chosen = check_interrupted_pair(record)
        reached[chosen] += 1
        for name, version in zip(("launcher", "game"), chosen):
            program = (f"mini-car-racing{EXE}" if name == "game"
                       else f"mini-car-racing-launcher{EXE}")
            word = "--check-data" if name == "game" else "--build-info"
            result = subprocess.run([*player.prefix, player.root / name / version / program, word],
                                    cwd="/", capture_output=True, env=launcher.env)
            check(result.returncode == 0,
                  f"turn {turn}, killed after {delay:.2f} s: {name} {version} works" +
                  (f": {result}" if result.returncode else ""))
        # Back to the first state, by hand.
        for entry in player.root.iterdir():
            if entry.name != "data":
                shutil.rmtree(entry) if entry.is_dir() else entry.unlink()
        shutil.copytree(saved, player.root, symlinks=True, dirs_exist_ok=True)
    print(f"     reached {dict(reached)}", flush=True)
    check(len(reached) > 1, "the storm hit different stages")


def setup_again(player: Player, publisher: Publisher) -> None:
    """The setup program over an existing installation, with the disc long gone."""
    player.close()
    before = saved_progress(player)
    launcher = player.start(player.setup)
    launcher.trace.page("setup-2", 60)
    launcher.trace.says("you do not need the disc")
    player.shot("24-setup-again")
    launcher.press("Install")
    launcher.trace.page("installed", 240)
    launcher.trace.says("was checked and is complete")
    check(originals_intact(player), "setup without the disc kept the copy of the originals")
    check(saved_progress(player) == before, "setup without the disc preserved both saves")
    check(player.record["game"]["active"] == "0.3.0" and
          {"0.2.0", "0.3.0"} <= {v["version"] for v in player.record["versions"]
                                 if v["component"] == "game"},
          "no version was lost and none went back")

    # The same with a damaged copy: the disc is needed, once.
    player.close()
    stored = player.root / "data/original/datfile.dat"
    stored.chmod(0o644)
    with stored.open("r+b") as file:
        file.seek(123456789)
        file.write(b"damage")
    launcher = player.start(player.setup)
    launcher.trace.page("setup-2", 60)
    launcher.press("Install")
    launcher.trace.says("is damaged", 60)
    player.shot("25-setup-needs-the-disc")
    put_disc_in(player)
    launcher.press("Next: your disc")
    launcher.trace.page("setup-1")
    launcher.press("##source")
    player.desktop.type(player.named(Path("/disc")))
    player.desktop.key("Return")
    launcher.trace.says("Both files are here")
    launcher.press("Next: where to install")
    launcher.press("Install")
    launcher.trace.page("installed", 240)
    check(originals_intact(player), "the damaged copy was replaced from the disc")
    check(saved_progress(player) == before, "setup from the disc preserved both saves")
    launcher.press("Start Mini Car Racing")
    player.launcher.trace.page("play", 60)
    player.play("after-setup-again")


def paired_setup(player: Player, publisher: Publisher) -> None:
    """The B game needs the B launcher. Lose it before its first window, then retry."""
    player.play("before-paired-setup")
    player.close()
    progress = seed_progress(player)
    player.unpack_setup("b")
    for interrupt in (True, False):
        launcher = player.start(player.setup)
        trace = launcher.trace
        trace.page("setup-2", 60)
        launcher.press("Install")
        trace.page("installed", 240)
        record = player.record
        check(record["launcher"]["active"] == "0.2.0" and "trial" in record["launcher"]
              and record["game"]["active"] == "0.2.0" and record.get("pending_game") == "0.3.0",
              "setup left the working game selected until the new launcher opens")
        check(saved_progress(player) == progress and not list(player.user.rglob("backup.json")),
              "no save was changed or backed up before the launcher trial")
        if interrupt:
            # Damage only the disposable installation inside this desktop.
            (player.root / f"launcher/0.2.0/mini-car-racing-launcher{EXE}").unlink()
        launcher.press("Start Mini Car Racing")
        trace.page("play", 90)
        trace.wait(lambda *_: not player.record.get("pending_game"), "the launcher trial to finish")
        record = player.record
        check("trial" not in record["launcher"] and saved_progress(player) == progress,
              "the launcher trial ended with both profiles and markers intact")
        if interrupt:
            check(record["launcher"]["active"] == "0.1.0" and record["game"]["active"] == "0.2.0"
                  and not list(player.user.rglob("backup.json")),
                  "losing the launcher cancelled the game switch without touching backups")
            trace.says("Version: 0.2.0")
            player.close()
        else:
            check(record["launcher"]["active"] == "0.2.0" and record["game"]["active"] == "0.3.0",
                  "rerunning setup repaired the launcher and finished the game switch")
            trace.says("Version: 0.3.0")
            check_first_backups(player, progress)
            player.play("after-paired-setup")

    # Opening the old launcher directly must not suggest a switch to
    # Classic when neither experience can run the selected version.
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    player.close()
    settings = (player.user / "enhancements.json").read_bytes()
    progress = saved_progress(player)
    old = player.start(player.root / f"launcher/0.1.0/mini-car-racing-launcher{EXE}")
    old.trace.page("play", 60)
    requirement = "Version 0.3.0 needs launcher 0.2.0 or later."
    old.trace.says(requirement)
    check([item.enabled for item in old.trace.read()[2]
           if item.kind == "button" and item.label == "PLAY"] == [False],
          "the previous launcher cannot start the new game")
    old.press("EXPERIENCE")
    old.trace.says(requirement)
    check(not any(label in ("Available profile: Classic", "Use Classic")
                  for label in old.trace.texts()),
          "the previous launcher explains why neither profile is available")
    check(saved_progress(player) == progress and
          (player.user / "enhancements.json").read_bytes() == settings,
          "opening the previous launcher preserved the experience and both saves")


def enhanced_upgrade(player: Player, publisher: Publisher) -> None:
    """Run setup B over a genuine pre-Enhanced installation A without the disc."""
    legacy = publisher.package("a", "game").name.split("-")[1]
    current = publisher.package("b", "game").name.split("-")[1]
    player.close()
    classic = player.user / "AsphaltDuell.ini"
    enhanced = player.user / "enhanced/AsphaltDuell.ini"
    original = (player.out / "old-profile.ini").read_bytes()
    classic.write_bytes(original)
    player.unpack_setup("b")
    launcher = player.start(player.setup)
    trace = launcher.trace
    trace.page("setup-2", 60)
    launcher.press("Install")
    trace.page("installed", 240)
    launcher.press("Start Mini Car Racing")
    trace.page("play", 90)
    trace.says(f"Version: {current}")
    check(classic.read_bytes() == original and not enhanced.exists(),
          "setup keeps the original drivers without creating an Enhanced copy")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    disable_feature(launcher, "Analog steering")
    disable_feature(launcher, "Gamepad support")
    settings = player.user / "enhancements.json"
    choices = json.loads(settings.read_text())
    check(choices["experience"] == "enhanced" and not choices["features"]["gamepad"] and
          not choices["features"]["steering"] and choices["features"]["vibration"],
          "the launcher saves the parent and individual child preferences independently")
    launcher.press("PLAY", kind="tab")
    launcher.press("PLAY", kind="button")
    trace.page("racing", 90)
    time.sleep(1.5)
    for key, screen in (("Escape", "first_run_driver_prompt"), ("Return", "first_run_name_editor"),
                        ("Return", "first_run_driver_configuration"), ("Escape", "main_menu")):
        player.desktop.key(key)
        trace.wait(lambda *_: states(player)[-1:] == [screen], screen)
    player.quit_game()
    trace.page("play", 40)
    progress = enhanced.read_bytes()
    check(progress != original and b"Player" in progress and classic.read_bytes() == original,
          "Enhanced with disabled controls starts a fresh driver and preserves Classic")
    launcher.press("VERSIONS")
    launcher.press(f"Use {legacy}")
    trace.says(f"Version {legacy} is selected")
    launcher.press("EXPERIENCE")
    trace.says("Available profile: Classic")
    check(not any(label.startswith("LAN races use digital") for label in trace.texts()) and
          not any(item.enabled and item.label == "Configure controllers"
                  for item in trace.read()[2]),
          "the old game offers Classic without advertising Enhanced controller support")
    launcher.press("PLAY", kind="tab")
    trace.says("Use Classic")
    player.shot("30-classic-only")
    launcher.press("Use Classic")
    player.play("legacy-classic")
    check(enhanced.read_bytes() == progress, "the old game launches with Classic only")
    launcher.press("VERSIONS")
    launcher.press(f"Use {current}")
    trace.says(f"Version {current} is selected")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    check(json.loads(settings.read_text()) == choices, "rollback preserves controller choices")
    launcher.press("SAVES")
    trace.says("Selected profile: Enhanced")
    classic_after = classic.read_bytes()
    # Exercise the real restore dialog with a missing profile in this temporary account.
    enhanced.unlink()
    launcher.press("Restore backup 1")
    launcher.press("Replace current saves")
    trace.wait(lambda *_: enhanced.is_file() and enhanced.read_bytes() == progress, "restored save")
    check(classic.read_bytes() == classic_after, "restoring Enhanced leaves Classic unchanged")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Classic")
    launcher.press("SAVES")
    trace.says("Selected profile: Classic")
    classic.unlink()
    launcher.press("Restore backup 1")
    launcher.press("Replace current saves")
    trace.wait(lambda *_: classic.is_file() and classic.read_bytes() == classic_after, "restored save")
    check(enhanced.read_bytes() == progress, "restoring Classic leaves Enhanced unchanged")
    check(originals_intact(player), "the game data remained intact throughout the upgrade")


def seed_classic(player: Player) -> dict[Path, bytes]:
    """A 0.3.0 player: Classic drivers with a Championship, no Enhanced save."""
    player.user.mkdir(parents=True, exist_ok=True)
    shutil.copy(player.out / "old-profile.ini", player.user / "AsphaltDuell.ini")
    (player.user / "AsphaltDuell.ini.schema").write_bytes(b"1\n")
    return {path: path.read_bytes() for path in
            (player.user / "AsphaltDuell.ini", player.user / "AsphaltDuell.ini.schema")}


def standalone_failures(player: Player, publisher: Publisher) -> None:
    """The released 0.3.0 updater refuses or undoes broken 0.4.0 updates by itself."""
    legacy = publisher.package("a", "game").name.split("-")[1]
    a = [publisher.package("a", "launcher"), publisher.package("a", "game")]
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    current = b[1].name.split("-")[1]
    player.close()
    progress = seed_classic(player)
    publisher.publish(a)
    publisher.site.start()
    launcher = player.start()
    trace = launcher.trace
    trace.page("play", 60)
    trace.says(f"Version: {legacy}")
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("You have the newest version")

    # Right signature, wrong bytes: nothing is installed or switched.
    publisher.publish(a + b)
    published = next((publisher.folder / "packages").glob(f"game-{current}-*"))
    good = published.read_bytes()
    data = bytearray(good)
    data[len(data) // 2] ^= 1
    published.write_bytes(data)
    launcher.press("Check for updates")
    trace.says(f"Game: {current}")
    launcher.press("Update now")
    trace.says("Try again", 120)
    record = player.record
    check(record["game"]["active"] == legacy and record["launcher"]["active"] == legacy and
          not (player.root / f"game/{current}").exists(),
          "0.3.0 refuses a correctly signed feed whose package bytes differ")
    player.shot("s1-altered-package")
    published.write_bytes(good)

    # A launcher that cannot start: the 0.3.0 start program returns to 0.3.0
    # and the game that needed it never becomes active.
    major, minor, patch = map(int, current.split("."))
    broken = f"{major}.{minor}.{patch + 1}"  # newer than B, then withdrawn
    dead = publisher.variant(b[0], broken, "mini-car-racing-launcher", answers=True)
    dependent = publisher.variant(b[1], broken, "mini-car-racing", answers=True,
                                  min_launcher=broken)
    publisher.publish([*a, dead, dependent])
    launcher.press("Check for updates")
    trace.says(f"Launcher: {broken}")
    launcher.press("Update now")
    trace.wait(lambda page, _: page == "play" and any(
        v["component"] == "launcher" and v["version"] == broken and
        v["health"] == "failed" for v in player.record["versions"]),
               "the 0.3.0 start program to return to its launcher", 120)
    record = player.record
    check(record["launcher"]["active"] == legacy and record["game"]["active"] == legacy and
          not record.get("pending_game"),
          "a failed 0.4.0 launcher returns to 0.3.0 and cancels the pending game")
    check(all(path.read_bytes() == data for path, data in progress.items()) and
          not (player.user / "enhanced").exists(), "failed updates leave the Classic save alone")
    player.shot("s2-launcher-returned")


def standalone_update(player: Player, publisher: Publisher) -> None:
    """The installed 0.3.0 launcher finds and installs 0.4.0 without a setup program."""
    legacy = publisher.package("a", "game").name.split("-")[1]
    a = [publisher.package("a", "launcher"), publisher.package("a", "game")]
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    current = b[1].name.split("-")[1]
    launcher, trace = player.launcher, player.launcher.trace
    classic = player.user / "AsphaltDuell.ini"
    enhanced = player.user / "enhanced/AsphaltDuell.ini"
    settings = player.user / "enhancements.json"
    progress = {path: path.read_bytes()
                for path in (classic, player.user / "AsphaltDuell.ini.schema")}
    check(not settings.exists() and not enhanced.exists(),
          "a 0.3.0 player has no Enhanced save or preference")
    # The 0.3.0 launcher predates release pages: the signed address must not
    # stop it from offering the update.
    publisher.publish(a + b, notes="Enhanced controls, analog LAN and shared progress.",
                      page=f"https://example.invalid/releases/tag/v{current}")
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("Enhanced controls, analog LAN")
    player.shot("s3-update-offered")
    launcher.press("Update now")
    trace.wait(lambda page, _: page == "play" and player.record["game"]["active"] == current,
               "both parts to switch", 240)
    trace.says(f"Version: {current}")
    record = player.record
    check(record["launcher"]["active"] == current and record["launcher"]["previous"] == legacy and
          not record.get("pending_game"), "the 0.3.0 launcher handed over to the new one")
    game = next(v for v in record["versions"]
                if v["component"] == "game" and v["version"] == current)
    manifest = json.loads((player.root / f"game/{current}/manifest.json").read_text())
    check("classic-progress" in game.get("features", []) and
          "classic-progress" in manifest.get("features", []),
          "the feature list dropped by the 0.3.0 installer is restored from the package")
    check(all(path.read_bytes() == data for path, data in progress.items()),
          "the Classic save and marker survived the update byte for byte")
    backups = list((player.user / "backups").glob("*/backup.json"))
    check(any(json.loads(b.read_text())["version"] == legacy for b in backups),
          "the update backed up the Classic save")
    check(not enhanced.exists() and not settings.exists(), "no Enhanced save was created or copied")
    trace.says("Progress: Classic")
    player.shot("s4-updated")
    launcher.press("SAVES")
    trace.says("Save in use: Classic progress")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    trace.wait(lambda _, items: any(item.label == "Separate" and item.kind == "choice-on"
                                    for item in items), "separate progress by default")
    check(json.loads(settings.read_text()).get("progress", "separate") == "separate",
          "an updated player keeps separate Enhanced progress")
    launcher.press("PLAY", kind="tab")
    trace.says("Progress: Enhanced (separate)")
    player.play("standalone-enhanced-separate")
    check(enhanced.exists() and classic.read_bytes() == progress[classic],
          "separate Enhanced starts its own save and leaves Classic alone")
    separate = enhanced.read_bytes()

    launcher.press("EXPERIENCE")
    select_choice(launcher, "Share Classic")
    check(json.loads(settings.read_text())["progress"] == "classic", "the shared choice is saved")
    launcher.press("SAVES")
    trace.says("Save in use: Classic progress (shared)")
    player.shot("s5-shared-saves")
    launcher.press("PLAY", kind="tab")
    trace.says("Progress: Classic (shared with Enhanced)")
    player.play("standalone-enhanced-shared")
    check(enhanced.read_bytes() == separate, "sharing Classic progress leaves the Enhanced save")
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Separate")
    check(enhanced.read_bytes() == separate and
          json.loads(settings.read_text())["progress"] == "separate",
          "returning to separate progress reopens the untouched Enhanced save")

    # The 0.4.0 launcher links its offers to the signed release page. Only
    # the offer is shown: nothing is installed, and no browser starts.
    major, minor, patch = map(int, current.split("."))
    later = f"{major}.{minor}.{patch + 2}"
    offered = [publisher.variant(b[0], later, "mini-car-racing-launcher", answers=True),
               publisher.variant(b[1], later, "mini-car-racing", answers=True,
                                 min_launcher=later)]
    page = f"https://example.invalid/releases/tag/v{later}"
    publisher.publish([*a, *b, *offered], notes="A later test release.", page=page)
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.wait(lambda _, c: any(x.label == "What's new" for x in c), "the offer with its page")
    launcher.press("What's new")
    trace.wait(lambda _, c: any(x.kind == "opened" and x.label == page for x in c),
               "the release page to open")
    player.shot("s6-whats-new")
    launcher.press("Later")
    check(player.record["game"]["active"] == current, "looking at the notes installs nothing")
    publisher.publish(a + b)  # withdraw the offer, so the page is as before
    launcher.press("Check for updates")
    trace.wait(lambda _, c: not any(x.label == "What's new" for x in c), "the offer to go")

    # Back to 0.3.0 and forward again, offline.
    publisher.site.stop()
    launcher.press("VERSIONS")
    launcher.press(f"Use {legacy}")
    trace.says(f"Version {legacy} is selected")
    launcher.press("PLAY", kind="tab")
    trace.says("Use Classic")
    launcher.press("Use Classic")
    player.play("standalone-legacy-classic")
    launcher.press("VERSIONS")
    launcher.press(f"Use {current}")
    trace.says(f"Version {current} is selected")
    check(enhanced.read_bytes() == separate, "rollback and return keep the Enhanced save")
    check(originals_intact(player), "the original files are unchanged after the update")


def enhanced_controls(player: Player, publisher: Publisher) -> None:
    """Remap and tune two virtual controllers on a real installation (Linux X11)."""
    player.close()
    launcher_pipe = player.home / "launcher-pad"
    game_pipe = player.home / "game-pad"
    for pipe in (launcher_pipe, game_pipe):
        os.mkfifo(pipe)
    log = player.out / "gamepads.txt"
    player.desktop.env.update(LD_PRELOAD="/releases/virtual-gamepad.so",
                              MCR_VIRTUAL_GAMEPAD=str(launcher_pipe),
                              MCR_VIRTUAL_GAMEPAD_GAME=str(game_pipe),
                              MCR_VIRTUAL_GAMEPAD_LOG=str(log))
    launcher = player.start()
    trace = launcher.trace
    trace.page("play", 60)
    settings = player.user / "enhancements.json"
    desktop = player.desktop

    def config():
        return json.loads(settings.read_text())

    def send(*words, pipe=launcher_pipe):
        with os.fdopen(os.open(pipe, os.O_WRONLY | os.O_NONBLOCK), "w") as dest:
            dest.write("\n".join(words) + "\n")
        time.sleep(0.25)

    def press(label):
        # Scroll with the real pointer. The desktop is 1280x800 and the
        # launcher opens at its normal 1080x720 with default text size.
        for _ in range(42):
            control, _ = trace.wait(
                lambda _, entries: next((c for c in entries if c.enabled and c.label == label), None),
                label, timeout=6)
            y = (control.box[1] + control.box[3]) / 2
            if 38 < y < 652:
                launcher.press(label, timeout=6)
                expected = {"toggle-on": "toggle-off", "toggle-off": "toggle-on",
                            "choice": "choice-on"}.get(control.kind)
                if expected and not label.startswith("Virtual gamepad"):
                    trace.wait(lambda _, entries: any(
                        c.label == label and c.kind == expected for c in entries), label)
                return
            left, top = launcher.origin()
            desktop._tool("mousemove", str(left+245), str(top+360),
                          "click", "5" if y > 652 else "4")
            time.sleep(0.15)
        raise AssertionError(f"Could not scroll to {label!r}")

    def shot(stem):
        # Only this launcher's client area. Exclude the virtual desktop and
        # avoid including any game media or host-specific paths.
        desktop._tool("mousemove", "3", "3")
        time.sleep(0.4)
        window = desktop._window("Mini Car Racing", "mini-car-racing-launcher")
        subprocess.run(["import", "-window", window, str(player.out / (stem + ".png"))],
                       env=desktop.env, check=True)

    def adjust(label, fraction):
        entry, _ = trace.wait(lambda _, controls: next((
            c for c in controls if c.kind == "slider" and c.enabled and c.label == label
        ), None), label)
        left, top = launcher.origin()
        x0, y0, x1, y1 = entry.box
        desktop.click(left + x0 + (x1 - x0) * fraction, top + (y0 + y1) / 2)

    def shown(*labels):
        return [any(c.label == label and c.kind.startswith(("toggle", "button")) for c in trace.read()[2])
                for label in labels]

    launcher.press("EXPERIENCE")
    trace.page("experience")
    select_choice(launcher, "Classic")
    trace.says("640x480, the size of the original")
    categories = "Custom modes", "Enhanced graphics", "Gamepad support"
    check(not any(shown(*categories, "Configure controllers")),
          "Classic explains itself and offers no Enhanced options")
    select_choice(launcher, "Enhanced")
    trace.wait(lambda *_: all(shown(*categories)), "the categories")
    check(config()["experience"] == "enhanced", "the launcher persisted Enhanced")
    shot("31-experience")
    press("Gamepad support")
    choices = config()["features"]
    check(not choices["gamepad"] and all(choices[name] for name in ("steering", "pedals", "vibration")),
          "disabling the parent keeps the three preferences")
    trace.wait(lambda *_: not any(shown("Analog steering", "Controller vibration",
                                        "Configure controllers")),
               "a category that is off hides its options")
    press("Gamepad support")
    press("Controller vibration")
    adjust("Vibration strength", 0.6)
    trace.wait(lambda *_: 57 <= config()["vibration_strength"] <= 63, "vibration strength")
    press("Configure controllers")
    trace.page("controllers")
    trace.says("Virtual gamepad")
    send("+ 1")
    trace.wait(lambda _, controls: len([c for c in controls if c.kind.startswith("choice") and
                                       "Virtual gamepad" in c.label]) == 2, "both pads")
    pads = [c.label for c in trace.read()[2] if c.kind.startswith("choice") and
            "Virtual gamepad" in c.label]
    trace.says("identify a controller")
    send("A 1 5 24000")
    second_number = pads[1].split(" · ")[-1]
    trace.says(f"Input from {second_number} (unassigned)")
    send("A 1 5 -32768")
    trace.says("identify a controller")
    press(pads[0])
    press("PLAYER 2")
    press(pads[0])
    trace.says("already assigned")
    press(pads[1])
    first, second = [row["device_id"] for row in config()["players"][:2]]
    check(first and second and first != second, "two identical pads have distinct assignments")
    send("A 1 0 16384", "A 1 5 6000", "B 1 2 1")
    trace.says(f"Input from {second_number} (Player 2)")
    trace.says("Steering preview: +0.43")
    trace.says("Front weapon 2")
    shot("32-controllers")
    send("A 1 0 0", "A 1 5 -32768", "B 1 2 0")
    press("Calibrate this controller")
    adjust("Stick deadzone", 0.25)
    trace.wait(lambda *_: 0.16 <= config()["players"][1]["calibration"]["stick_deadzone"] <= 0.22,
               "player 2 deadzone")
    send("A 1 0 1700")
    press("Center sticks at rest")
    calibration = [row["calibration"] for row in config()["players"][:2]]
    check(0.05 < calibration[1]["stick_center"][0] < 0.06 and
          calibration[0]["stick_center"][0] == 0 and calibration[0]["stick_deadzone"] < 0.13,
          "centering and deadzones apply to Player 2 only")
    trace.says("Steering preview: +0.00")
    send("A 1 0 24576", "A 1 5 9000")
    center = calibration[1]["stick_center"][0]
    deadzone = calibration[1]["stick_deadzone"]
    adjusted = ((24576 / 32767 - center) / (1 - center) - deadzone) / (1 - deadzone)
    trace.says(f"Steering preview: +{adjusted:.2f}")
    press("Invert steering")
    trace.says(f"Steering preview: -{adjusted:.2f}")
    press("Test vibration")
    shot("33-calibration")
    send("A 1 0 1700", "A 1 5 -32768")
    trace.wait(lambda *_: "launcher rumble 1 0 0" in log.read_text(), "vibration stop")
    pulses = [line.split() for line in log.read_text().splitlines() if " rumble " in line]
    check(any(int(row[3]) == 655 * config()["vibration_strength"] and int(row[4]) for row in pulses)
          and all(row[2] == "1" for row in pulses)
          and not config()["features"]["vibration"],
          "the preview only vibrates the chosen pad while gameplay vibration is off")
    press("BINDINGS")
    press("1 · Right trigger")
    press("Cancel capture")
    check(config()["players"][1]["bindings"]["accelerate"][0]["index"] == 5,
          "cancelling capture keeps the right trigger")
    press("1 · Right trigger")
    send("A 1 4 32767")
    trace.says("Move and replace all")
    send("A 1 4 -32768")
    press("Cancel")
    press("1 · Right trigger")
    send("A 1 3 -30000")
    trace.wait(lambda *_: config()["players"][1]["bindings"]["accelerate"][0]["index"] == 3,
               "negative axis binding")
    send("A 1 3 0")
    check(config()["players"][1]["bindings"]["accelerate"][0]["mode"] == "negative" and
          config()["players"][0]["bindings"]["accelerate"][0]["index"] == 5,
          "axis direction and player ownership survive binding capture")
    shot("34-bindings")
    # Open capture while holding a button. Releasing it must not count as
    # input, and the next press of that very button must be eligible.
    send("B 1 2 1")
    press("1 · Right stick Y −")
    send("B 1 2 0")
    trace.says("Cancel capture")
    send("B 1 2 1")
    trace.says("Move and replace all")
    send("B 1 2 0")
    press("Keep both")
    bindings = config()["players"][1]["bindings"]
    check(bindings["accelerate"][0] == bindings["front_weapon_2"][0] and
          bindings["accelerate"][0]["type"] == "button", "a released button can be rebound and shared")
    press("1 · Left trigger")
    send("B 1 2 1")
    trace.says("Move and replace all")
    send("B 1 2 0")
    press("Move and replace all")
    bindings = config()["players"][1]["bindings"]
    check(bindings["brake"][0]["index"] == 2 and bindings["accelerate"][0] is None and
          bindings["front_weapon_2"][0] is None, "moving a binding removes both conflicts")
    send("- 1")
    trace.says("disconnected")
    send("+ 1")
    trace.wait(lambda *_: "disconnected" not in " ".join(trace.texts()), "reconnected controller")
    press("CALIBRATION")
    press("Reset this controller")
    press("Restore defaults")
    check(config()["players"][1]["bindings"] == config()["players"][0]["bindings"] and
          config()["players"][1]["calibration"] == config()["players"][0]["calibration"] and
          config()["players"][1]["device_id"] == second, "defaults retain assignment")
    launcher.press("EXPERIENCE")
    press("Controller vibration")
    select_choice(launcher, "Classic")
    before = config()
    player.close()
    launcher = player.start()
    trace = launcher.trace
    trace.page("play", 60)
    launcher.press("EXPERIENCE")
    select_choice(launcher, "Enhanced")
    check(config() == before | {"experience": "enhanced"}, "preferences survive a launcher restart")
    classic = player.user / "AsphaltDuell.ini"
    original = (player.out / "old-profile.ini").read_bytes()
    classic.write_bytes(original)
    launcher.press("PLAY", kind="tab")
    launcher.press("PLAY", kind="button")
    trace.page("racing", 90)
    trace.wait(lambda *_: "game connected 0" in log.read_text(), "gamepad in installed game")
    time.sleep(1)
    for button, screen in ((1, "first_run_driver_prompt"), (0, "first_run_name_editor"),
                           (0, "first_run_driver_configuration"), (1, "main_menu")):
        send(f"B 0 {button} 1", pipe=game_pipe)
        send(f"B 0 {button} 0", pipe=game_pipe)
        trace.wait(lambda *_: states(player)[-1:] == [screen], screen, 10)
    send("B 0 1 1", pipe=game_pipe)
    trace.page("play", 30)
    check(not player.game() and classic.read_bytes() == original and
          (player.user / "enhanced/AsphaltDuell.ini").is_file(),
          "the installed game created an Enhanced driver and returned to the launcher on gamepad")


def large_text(player: Player, publisher: Publisher) -> None:
    """Check the compact launcher at maximum text scale on a private X11 desktop."""
    launcher = player.launcher
    trace = launcher.trace
    desktop = player.desktop
    window = desktop._window("Mini Car Racing", "mini-car-racing-launcher")
    launcher.press("SETTINGS")
    launcher.press("High contrast")
    launcher.press("Reduce motion")
    launcher.press("200%")
    trace.wait(lambda _, controls: sum(c.kind == "toggle-on" and
               c.label in ("High contrast", "Reduce motion") for c in controls) == 2 and
               any(c.label == "200%" and c.kind == "choice-on" for c in controls), "accessibility")
    time.sleep(0.5)
    launcher.press("EXPERIENCE")
    trace.page("experience")
    select_choice(launcher, "Enhanced")
    player.shot("35-large-text")
    desktop._tool("windowsize", "--sync", window, "560", "420")
    time.sleep(0.8)
    player.shot("36-compact")

    def layout():
        items = trace.read()[2]
        controls = [c for c in items if c.kind.startswith(("toggle", "choice", "slider", "button"))]
        clipped = [c.label for c in controls if c.box[0] < 0 or c.box[2] > 560]
        check(controls and not clipped, f"compact controls fit horizontally (clipped {clipped})")

    layout()
    left, top = launcher.origin()
    # Scroll all the way to the last control with a real mouse wheel.
    desktop._tool("mousemove", str(left + 290), str(top + 380),
                  "click", "--repeat", "16", "--delay", "80", "5")
    time.sleep(0.6)
    player.shot("37-compact-features")
    launcher.press("Configure controllers")
    trace.page("controllers", 10)
    time.sleep(0.5)
    player.shot("38-compact-controllers")
    layout()
    launcher.press("Back to experience")
    trace.page("experience", 10)
    check(True, "controller setup is reachable at 200% text and the minimum window size")


def controller(player: Player, publisher: Publisher) -> None:
    """From the start page to a race and back with a (virtual) gamepad only."""
    from gamepad_driver import BUTTONS, GamepadDriver

    player.close()
    pipe = player.home / "gamepad"
    game_pipe = player.home / "gamepad-race"
    os.mkfifo(pipe)
    os.mkfifo(game_pipe)
    commands = os.open(pipe, os.O_RDWR)
    log = player.out / "controller.txt"
    player.desktop.env |= {"LD_PRELOAD": "/releases/virtual-gamepad.so",
                           "MCR_VIRTUAL_GAMEPAD": str(pipe),
                           "MCR_VIRTUAL_GAMEPAD_GAME": str(game_pipe),
                           "MCR_VIRTUAL_GAMEPAD_LOG": str(log),
                           "MCR_QA_GAMEPAD_LOG": "1", "MCR_QA_RACE_BOX_LOG": "1"}
    trace = player.start().trace
    trace.page("play", 60)
    time.sleep(1.0)

    def press(*names: str) -> None:
        for name in names:
            for state in (1, 0):
                os.write(commands, b"%03d%d\n" % (BUTTONS[name], state))
                time.sleep(0.15)
            time.sleep(0.25)

    press("LEFT", "DOWN", "A")  # leave the large button, next tab
    trace.page("experience")
    press("RIGHT", "RIGHT", "A")
    settings = player.user / "enhancements.json"
    trace.wait(lambda *_: settings.is_file() and
               json.loads(settings.read_text())["experience"] == "enhanced", "Enhanced via gamepad")
    press("LEFT", "A")
    check(json.loads(settings.read_text())["experience"] == "classic",
          "a gamepad can select and leave Enhanced")
    press("LEFT", "DOWN", "A")
    trace.page("picture")
    press("RIGHT", "RIGHT", "A")
    time.sleep(0.5)
    check("mode = borderless" in (player.user / "display.cfg").read_text(),
          "the controller changes a setting")
    player.shot("25-controller")
    press("LEFT", "LEFT", "A")
    check(trace.read()[0] == "picture", "two steps to the left are the tabs again")
    press("UP", "UP", "A")
    trace.page("play")
    press("RIGHT", "A")
    trace.page("racing", 90)
    check(bool(player.game()), "the controller starts the game")
    # A binding used to leave gameplay may be the launcher's confirm button.
    os.write(commands, b"B 0 0 1\n")
    time.sleep(0.5)
    player.quit_game()
    trace.page("play", 30)
    trace.wait(lambda *_: log.read_text().count("launcher connected 0 ") >= 2,
               "virtual controller restored after the game")
    time.sleep(1.0)
    os.write(commands, b"B 0 0 0\n")
    time.sleep(0.5)
    check(not player.game() and trace.read()[0] == "play",
          "a button held across the transition cannot start another game")
    press("A")
    trace.page("racing", 90)
    # Change hardware while the launcher is hidden and its UI is asleep.
    connections = log.read_text().count("launcher connected 0 ")
    os.write(commands, b"- 0\n+ 0\n")
    trace.wait(lambda *_: log.read_text().count("launcher connected 0 ") > connections,
               "replacement controller while playing")
    time.sleep(0.5)
    player.quit_game()
    trace.page("play", 30)
    time.sleep(0.8)
    press("LEFT", "DOWN", "A")
    trace.page("experience", 10)
    check(True, "the replacement controller navigates the launcher after the game exits")

    # From here through the return to Play, send only virtual pad input.
    press("RIGHT", "RIGHT", "A")
    trace.wait(lambda *_: json.loads(settings.read_text())["experience"] == "enhanced",
               "selected Enhanced after reconnect")
    press("LEFT", "LEFT", "UP", "A")
    trace.page("play")
    classic = player.user / "AsphaltDuell.ini"
    before = classic.read_bytes() if classic.exists() else None
    states_file = player.home / "states.txt"
    states_file.unlink(missing_ok=True)
    press("RIGHT", "A")
    trace.page("racing", 90)
    with os.fdopen(os.open(game_pipe, os.O_RDWR), "wb", buffering=0) as game_commands:
        # The bootstrap process exits as soon as it hands off to the launcher.
        game = GamepadDriver(game_commands.fileno(), states_file, player.user / "logs/game.log",
                             log, lambda: bool(player.game()))
        game.assume_first_run()
        game.time_trial()
        game.send("A 0 0 16384")
        game.send("A 0 5 0")
        game.sample(lambda s: 0.4 < s.steer < 0.46 and 0.45 < s.throttle < 0.51 and s.speed > 0)
        game.send("A 0 0 0")
        game.send("A 0 5 -32768")
        game.cancel_race()
        game.screen("course_selector")
        game.screen("exit_confirmation", "B")
        game.screen("main_menu", "UP", "A")
        game.press("B")
    trace.page("play", 30)
    check(not player.game() and (player.user / "enhanced/AsphaltDuell.ini").is_file() and
          (classic.read_bytes() if classic.exists() else None) == before,
          "gamepad-only launch, new driver, Time Trial, pause, exit and return preserve Classic")
    os.close(commands)


def pick_image(player: Player, image: Path) -> None:
    """Choose the image in the system's own file dialog (X11 only)."""
    def tool(*words: str) -> list[str]:
        return subprocess.run(["xdotool", *words], env=player.desktop.env, capture_output=True,
                              text=True).stdout.split()

    def windows() -> set[str]:
        return set(tool("search", "--onlyvisible", "--name", "."))

    def wait(done, what: str) -> None:
        end = time.monotonic() + 60
        while not done() and time.monotonic() < end:
            time.sleep(0.2)
        check(done(), what)

    before = windows()
    player.launcher.press("Choose ISO image...")
    wait(lambda: windows() - before, "the system's file dialog opens")
    time.sleep(1.5)  # it takes the focus and lists the folder
    player.desktop.screenshot(player.out / "30-file-dialog.png")
    if WINDOWS:
        player.desktop.type(player.named(image))
        player.desktop.key("Return")
    else:
        # GTK completes a typed path while it is typed. Take the first file of
        # the list instead: the folder holds one image, and the filter is on.
        for _ in range(10):
            dialog = windows() - before
            if not dialog:
                break
            place = subprocess.run(["xwininfo", "-id", max(dialog)], env=player.desktop.env,
                                   capture_output=True, text=True).stdout.splitlines()
            left, top = (int(line.split(":")[1]) for line in place if "Absolute upper-left" in line)
            player.desktop.screenshot(player.out / "30-file-dialog.png")
            tool("mousemove", str(left + 240), str(top + 92))
            tool("click", "--repeat", "2", "--delay", "120", "1")
            time.sleep(2)
    wait(lambda: not windows() - before, "the system's file dialog closes")


def image_install(player: Player, publisher: Publisher) -> None:
    """The player has only the .iso file: no disc, no mount, no unpacking."""
    take_disc_out()
    image = Path("/image/Asphalt Duell.iso")
    check(image.is_file(), "the host gave a copy of the image (--iso)")
    before = sha256(image), image.stat().st_mtime_ns
    download = player.unpack_setup("a")
    launcher = player.start(player.setup)
    trace = launcher.trace
    trace.page("setup-1", 60)

    def type_source(path: Path) -> None:
        launcher.press("##source")
        player.desktop.type(player.named(path))
        player.desktop.key("Return")

    # Files that look like it but are not.
    broken = player.drive / "broken"
    broken.mkdir()
    (broken / "text.iso").write_bytes(b"not a disc" * 50000)
    with image.open("rb") as file:
        (broken / "half.iso").write_bytes(file.read(120_000_000))
    type_source(broken / "text.iso")
    trace.says("not an ISO disc image")
    type_source(broken / "half.iso")
    trace.says("ends before the files on it do")
    player.shot("31-incomplete-image")
    # One changed byte inside datfile.dat: only reading everything finds it.
    altered = broken / "altered.iso"
    shutil.copyfile(image, altered)
    with altered.open("r+b") as file:
        file.seek(300_000_000)
        byte = file.read(1)
        file.seek(300_000_000)
        file.write(bytes([byte[0] ^ 1]))
    type_source(altered)
    trace.says("Both files are here")
    launcher.press("Next: where to install")
    trace.page("setup-2")
    launcher.press("##destination")
    player.desktop.type(player.named(player.root))
    player.desktop.key("Return")
    trace.says(f"To: {player.named(player.root)}")
    launcher.press("Install")
    trace.says("different contents", 120)
    check(not (player.root / "data/original/datfile.dat").exists(),
          "an altered image is refused and nothing is kept")
    shutil.rmtree(broken)

    launcher.press("Back")
    trace.page("setup-1")
    type_source(image.with_name("gone.iso"))
    trace.says("That place is not available")
    pick_image(player, image)
    trace.says("Both files are here")
    check(True, "the image was chosen in the system's file dialog")
    player.shot("32-image-chosen")
    launcher.press("Next: where to install")
    trace.page("setup-2")
    trace.says(f"From: {player.named(image)}")
    launcher.press("Install")
    trace.page("installed", 240)
    player.shot("33-installed-from-image")
    check(originals_intact(player), "the files from the image have the canonical hashes")
    check((sha256(image), image.stat().st_mtime_ns) == before, "the image is untouched")
    launcher.press("Start Mini Car Racing")
    trace.page("play", 60)

    # A repair takes the image too.
    stored = player.root / "data/original/datfile.dat"
    stored.chmod(0o644)
    with stored.open("r+b") as file:
        file.seek(300_000_000)
        file.write(b"damage")
    launcher.press("REPAIR")
    launcher.press("Check everything")
    trace.says("the disc", 120)
    launcher.press("Repair now")
    trace.says("needed once more", 120)
    launcher.press("##path")
    player.desktop.type(player.named(image))
    player.desktop.key("Return")
    trace.says("Repair finished", 240)
    check(originals_intact(player), "the damaged copy was replaced from the image")
    image.unlink()
    shutil.rmtree(download)
    launcher.press("PLAY", kind="tab")


STEPS = {
    "main": [first_install, plays_offline, update, roll_back, bad_feeds, failed_game,
             shared_use, failed_launcher, repairs],
    "production": [first_install, plays_offline],  # player downloads, in RELEASES/a
    "image": [image_install, plays_offline],  # needs --iso
    "enhanced": [first_install, enhanced_controls],  # Linux X11 with virtual-gamepad.so
    "large-text": [first_install, large_text],  # Linux X11
    "controller": [first_install, controller],  # Linux packages only
    "upgrade": [first_install, enhanced_upgrade],  # A is v0.3.0 and B supports Enhanced
    # packaging/make-upgrade-releases.sh: A from the v0.3.0 tag, B this source.
    "standalone-update": [first_install, standalone_failures, standalone_update],
    "paired-setup": [first_install, paired_setup],  # B needs the launcher in B
    "storm": [installs_over_kills, update_storm],
    "hard": [installs_over_kills, pictures, updates_over_kills, setup_again],
}


def inside(arguments) -> int:
    sys.path.insert(0, str(HERE))
    from launcher_desktop import Desktop, SwayDesktop
    from launcher_site import Site
    out = Path("/results")
    work = Path("/home/player/publisher")
    work.mkdir()
    publisher = Publisher(work)
    publisher.site = Site(publisher.folder)
    desktop = (SwayDesktop(scale=2 if arguments.display == "wayland-hidpi" else 1)
               if arguments.display.startswith("wayland") else
               Desktop("1280x800", window_manager=True))
    player = Player(desktop, out)
    try:
        for step in STEPS[arguments.suite]:
            print(f"== {step.__name__}", flush=True)
            step(player, publisher)
        if arguments.keep:
            player.close()
            shutil.copytree(player.root, player.out / "installation", symlinks=True)
    except Exception as error:  # report, then keep what explains it
        print(f"FAILED: {error}", flush=True)
        desktop.screenshot(out / "PRIVATE-failure.png")
        for file in (player.user / "logs").glob("*.log"):
            shutil.copy(file, out / file.name)
        raise
    finally:
        desktop.close()
    print("ALL PASSED")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("releases", nargs="?")
    parser.add_argument("--dat")
    parser.add_argument("--exe")
    parser.add_argument("--iso", help="disc image for the image suite; only copied")
    parser.add_argument("--image", default="mcr-desktop:24.04")
    parser.add_argument("--keep", action="store_true",
                        help="leave the resulting installation in the output folder")
    parser.add_argument("--suite", choices=list(STEPS), default="main")
    parser.add_argument("--display", choices=["x11", "wayland", "wayland-hidpi"], default="x11")
    parser.add_argument("--windows", action="store_true",
                        help="the Windows packages under Wine (image mcr-desktop:wine)")
    parser.add_argument("--out", default="build/launcher-e2e/run")
    parser.add_argument("--timeout", type=int, default=1500)
    parser.add_argument("--inside", action="store_true")
    arguments = parser.parse_args()
    return inside(arguments) if arguments.inside else host(arguments)


if __name__ == "__main__":
    sys.exit(main())

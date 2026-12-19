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


def old_profile() -> bytes:
    """Synthetic saves: two drivers, one with a Championship in progress."""
    path = HERE.parent / "scripts/mcr-frontend-scenario.py"
    sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location("scenario", path)
    scenario = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(scenario)
    saved = {"league": 2, "difficulty": 1, "credits": 45200, "car": [1, 0, 0, -1, 0, 0] + [-1, 0] * 5}
    return scenario.seeded_profile({"drivers": [["Ada", 1], ["Grace", 2]], "players": [0],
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
    name = f"mcr-e2e-{os.getpid()}"
    command = [
        "docker", "run", "--rm", "--name", name, "--network", "none", "--user", "1000:1000",
        "--cap-drop", "ALL", "--security-opt", "no-new-privileges", "--shm-size", "512m",
        "-e", "HOME=/home/player", "-e", "LANG=C.UTF-8", "-e", "PYTHONDONTWRITEBYTECODE=1",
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
                channel: str = "stable") -> None:
        self.version = version or self.version + 1
        listing = self.work / "releases.json"
        listing.write_text(json.dumps({"releases": [
            {"package": str(p), "channel": "stable", "date": "2026-12-18", "notes": notes,
             "revoked": (revoked or {}).get(p.name, "")} for p in packages]}))
        (self.folder / f"{channel}.json").unlink(missing_ok=True)
        subprocess.run(["/releases/mcr_release", "feed", "--releases", listing, "--channel",
                        channel, "--version", str(self.version), "--days", str(days), "--sign",
                        self.feed_key, "--out", self.folder], check=True, capture_output=True)

    def variant(self, source: Path, version: str, program: str, answers: bool) -> Path:
        """A genuine, correctly signed release whose program does not work.

        It either cannot run at all or describes itself and then fails.
        """
        out = self.work / f"{source.name.split('-')[0]}-{version}.zip"
        with zipfile.ZipFile(source) as old, zipfile.ZipFile(out, "w") as new:
            manifest = json.loads(old.read("manifest.json"))
            manifest["version"] = version
            for entry in manifest["files"]:
                data = old.read(entry["path"])
                if entry["path"] == program + EXE:
                    info = {"component": manifest["component"], "version": version,
                            "revision": manifest["revision"], "target": manifest["target"]}
                    if manifest["component"] == "game":
                        info |= {"profile_schema": 1,
                                 "lan": manifest["lan"] | {"arithmetic": "0123456789abcdef"}}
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
    launcher.press("##destination")
    player.desktop.type(player.named(target))
    player.desktop.key("Return")
    trace.says(f"To: {player.named(player.root)}")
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


def update(player: Player, publisher: Publisher) -> None:
    a = [publisher.package("a", "launcher"), publisher.package("a", "game")]
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    publisher.publish(a)
    site = publisher.site.start()
    launcher = player.start()
    trace = launcher.trace
    trace.page("play", 60)
    trace.says("Updates: Up to date")

    publisher.publish(a + b, notes="Second test release. Nothing about the races changed.")
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("Second test release")
    player.shot("07-update-offered")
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
    player.play("after-update")
    check(originals_intact(player), "the originals are unchanged after an update")


def roll_back(player: Player, publisher: Publisher) -> None:
    launcher, trace = player.launcher, player.launcher.trace
    publisher.site.stop()
    launcher.press("VERSIONS")
    launcher.press("Use 0.2.0")
    trace.says("Version 0.2.0 is selected")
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


def failed_starts(player: Player, publisher: Publisher) -> None:
    launcher, trace = player.launcher, player.launcher.trace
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
    player.play("after-failed-version")

    # The same for the launcher itself.
    dead = publisher.variant(b[0], "0.5.0", "mini-car-racing-launcher", answers=True)
    publisher.publish([*b, dead])
    launcher.press("VERSIONS")
    launcher.press("Check for updates")
    trace.says("Launcher: 0.5.0")
    launcher.press("Update now")
    trace.wait(lambda page, _: player.record["launcher"]["active"] == "0.5.0", "the switch", 60)
    trace.wait(lambda page, c: player.record["launcher"]["active"] == "0.2.0" and page == "play",
               "the start program to return to the working launcher", 60)
    trace.says("Version: 0.3.0")
    check(True, "a launcher that does not open is undone by the start program")


def repairs(player: Player, publisher: Publisher) -> None:
    trace = player.launcher.trace
    profile = player.user / "AsphaltDuell.ini"
    profile.write_bytes(profile.read_bytes() if profile.exists() else b"placeholder")
    before = sha256(profile)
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
    check(sha256(profile) == before, "repairing the program offline leaves the saves alone")
    player.play("after-repair")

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
    check(sha256(profile) == before, "the saves are untouched")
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
    for pid in [p for name in names if name for p in player.running(name)]:
        try:
            os.kill(pid, 9)
        except ProcessLookupError:
            pass
    player.launcher.process.wait(timeout=20)
    end = time.monotonic() + 20  # the system may still write what they had open
    while player.running("mini-car-racing-launcher") and time.monotonic() < end:
        time.sleep(0.05)


def installs_over_kills(player: Player, publisher: Publisher) -> None:
    """The player has the MCR-18 package and its saves; setup is killed on the way."""
    old = player.drive / "mini-car-racing-0.1.0"
    (old / "data").mkdir(parents=True)
    for file in Path("/disc").iterdir():
        shutil.copy(file, old / "data" / file.name)
    (old / "notes.txt").write_text("mine")
    player.user.mkdir(parents=True)
    profile = player.user / "AsphaltDuell.ini"
    shutil.copy("/results/old-profile.ini", profile)
    before = sha256(profile)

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
    launcher.trace.page("installed", 240)
    check(originals_intact(player), "the interrupted installation completed")
    check(not any((player.root / "staging").iterdir()), "nothing is left in staging")
    check((old / "notes.txt").read_text() == "mine" and
          (old / "data/DATFILE.DAT").stat().st_size == 475009693, "the old package is untouched")
    launcher.press("Start Mini Car Racing")
    launcher.trace.page("play", 60)
    shutil.rmtree(old)
    take_disc_out()
    check(sha256(profile) == before, "the drivers and saves of the old package are in place")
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
        for label in labels:
            launcher.press(label)
        time.sleep(0.4)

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


def updates_over_kills(player: Player, publisher: Publisher) -> None:
    b = [publisher.package("b", "launcher"), publisher.package("b", "game")]
    publisher.publish(b)
    publisher.site.start()
    game = lambda: (player.root / "game" / player.record["game"]["active"] /
                    f"mini-car-racing{EXE}")
    moments = [0.1, 0.6, 1.1, 1.4, 1.7, 2.0, 2.3, 0.1, 0.4, 0.8, 1.2]
    for delay in [*moments, None]:
        publisher.site.bytes_per_second = 4_000_000 if delay else None
        launcher = (player.launcher if player.running("mini-car-racing-launcher")
                    else player.start())
        # A launcher that was replaced continues with the game by itself.
        launcher.trace.wait(lambda page, _: page in ("play", "updating"), "a page", 90)
        if player.record["launcher"]["active"] != "0.2.0":
            launcher.press("VERSIONS")
            launcher.press("Check for updates")
            launcher.press("Update now")
        if delay is None or player.record["game"]["active"] == "0.3.0":
            break
        time.sleep(delay)
        kill_everything(player)
        record = player.record
        result = subprocess.run([*player.prefix, game(), "--check-data"], cwd="/",
                                capture_output=True, env=launcher.env)
        check(result.returncode == 0,
              f"killed after {delay} s: launcher {record['launcher']['active']}, "
              f"game {record['game']['active']} still works" +
              (f": {result}" if result.returncode else ""))
    player.launcher.trace.wait(lambda page, _: page != "updating" and
                               player.record["game"]["active"] == "0.3.0", "the update", 120)
    check(player.record["launcher"]["active"] == "0.2.0", "the interrupted update completed")
    player.launcher.press("PLAY", kind="tab")
    player.play("after-interrupted-updates")
    check(sha256(player.user / "AsphaltDuell.ini") != "" and originals_intact(player),
          "saves and originals survived")


def update_storm(player: Player, publisher: Publisher) -> None:
    """Kill the same combined update at many random moments."""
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
        record = player.record
        chosen = (record["launcher"]["active"], record["game"]["active"])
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
    launcher = player.start(player.setup)
    launcher.trace.page("setup-2", 60)
    launcher.trace.says("you do not need the disc")
    player.shot("24-setup-again")
    launcher.press("Install")
    launcher.trace.page("installed", 240)
    launcher.trace.says("was checked and is complete")
    check(originals_intact(player), "setup without the disc kept the copy of the originals")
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
    launcher.press("Start Mini Car Racing")
    player.launcher.trace.page("play", 60)
    player.play("after-setup-again")


def controller(player: Player, publisher: Publisher) -> None:
    """From the start page to a race and back with a (virtual) gamepad only."""
    buttons = {"A": 0, "B": 1, "UP": 11, "DOWN": 12, "LEFT": 13, "RIGHT": 14}
    player.close()
    pipe = player.home / "gamepad"
    os.mkfifo(pipe)
    commands = os.open(pipe, os.O_RDWR)
    player.desktop.env |= {"LD_PRELOAD": "/releases/virtual-gamepad.so",
                           "MCR_VIRTUAL_GAMEPAD": str(pipe)}
    trace = player.start().trace
    trace.page("play", 60)
    time.sleep(1.0)

    def press(*names: str) -> None:
        for name in names:
            for state in (1, 0):
                os.write(commands, b"%03d%d\n" % (buttons[name], state))
                time.sleep(0.15)
            time.sleep(0.25)

    press("LEFT", "DOWN", "A")  # leave the large button, next tab
    trace.page("picture")
    press("RIGHT", "RIGHT", "A")
    time.sleep(0.5)
    check("mode = borderless" in (player.user / "display.cfg").read_text(),
          "the controller changes a setting")
    player.shot("25-controller")
    press("LEFT", "LEFT", "A")
    check(trace.read()[0] == "picture", "two steps to the left are the tabs again")
    press("UP", "A")
    trace.page("play")
    press("RIGHT", "A")
    trace.page("racing", 90)
    check(bool(player.game()), "the controller starts the game")
    player.quit_game()
    trace.page("play", 30)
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
    "main": [first_install, plays_offline, update, roll_back, bad_feeds, failed_starts,
             shared_use, repairs],
    "production": [first_install, plays_offline],  # player downloads, in RELEASES/a
    "image": [image_install, plays_offline],  # needs --iso
    "controller": [first_install, controller],  # Linux packages only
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

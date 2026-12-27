"""packaging/update-feed.py, with disposable keys and a stand-in for GitHub."""
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import types
import unittest
import unittest.mock

ROOT = Path(__file__).resolve().parents[1]
TOOL = Path(sys.argv.pop(1)) if len(sys.argv) > 1 else ROOT / "build/core/mcr_release"
SPEC = importlib.util.spec_from_file_location("update_feed", ROOT / "packaging/update-feed.py")
feed = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(feed)


class Notes(unittest.TestCase):
    LOG = "# Changelog\n\n## 1.2.0\n\nNew *things*.\n\n- a\n\n## 1.2.0-beta.1\n\nTry it.\n\n## 1.1.0\n"

    def test_section(self):
        self.assertEqual(feed.notes("1.2.0", self.LOG), "New *things*.\n\n- a\n")
        self.assertEqual(feed.notes("1.2.0-beta.1", self.LOG), "Try it.\n")
        for missing in ("1.1.0", "1.2", "9.9.9"):
            with self.assertRaises(SystemExit):
                feed.notes(missing, self.LOG)

    def test_current_version_has_notes(self):
        line = next(text for text in (ROOT / "CMakeLists.txt").read_text().splitlines()
                    if text.startswith("project("))
        version = line.split("VERSION ")[1].split()[0]
        self.assertTrue(feed.summary(version))
        self.assertNotRegex(feed.summary(version), r"[*`\[\]\n]")

    def test_release_page(self):
        self.addCleanup(setattr, feed, "notes", feed.notes)
        feed.notes = lambda version: "Notes.\n"
        pages = {e["notes_url"] for e in feed.entries("1.0.0", "2027-01-01")}
        self.assertEqual(pages, {f"https://github.com/{feed.release_notes.REPOSITORY}"
                                 "/releases/tag/v1.0.0"})

    def test_summary_without_changelog(self):
        """Without a CHANGELOG.md section the launcher gets the generated list."""
        self.addCleanup(setattr, feed.release_notes, "summary", feed.release_notes.summary)
        original = feed.notes
        self.addCleanup(setattr, feed, "notes", original)
        feed.notes = lambda version: original(version, "# Changelog\n")
        feed.release_notes.summary = lambda version, ref: "**lan:** faster; saves."
        self.assertEqual(feed.summary("9.0.0"), "lan: faster; saves.")
        feed.release_notes.summary = lambda version, ref: ""
        with self.assertRaises(SystemExit):
            feed.summary("9.0.0")

    def test_channel(self):
        self.addCleanup(setattr, feed, "notes", feed.notes)
        feed.notes = lambda version: "Notes.\n"
        self.assertEqual({e["channel"] for e in feed.entries("1.0.0", "2027-01-01")}, {"stable"})
        self.assertEqual({e["channel"] for e in feed.entries("1.0.0-rc.1", "2027-01-01")},
                         {"experimental"})


class Site(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        work = Path(self.folder.name)
        self.work, self.released = work, work / "released"
        feed.UPDATE = work / "update"
        feed.UPDATE.mkdir()
        self.released.mkdir()
        for key in ("root", "feed", "other"):
            self.tool("keygen", work / key)
        self.tool("root", "--version", "1", "--purpose", "fixture", "--days", "400",
                  "--root-key", work / "root.pub", "--feed-key", work / "feed.pub",
                  "--sign", work / "root", "--out", feed.UPDATE / "root-1.json")
        line = next(text for text in (ROOT / "CMakeLists.txt").read_text().splitlines()
                    if text.startswith("project("))
        self.version = line.split("VERSION ")[1].split()[0]
        for component in ("game", "launcher"):
            for target in feed.TARGETS:
                suffix = ".exe" if target.startswith("windows") else ""
                content = work / f"{component}-{target}"
                content.mkdir()
                for name in (["mini-car-racing"] if component == "game" else
                             ["mini-car-racing-launcher", "MiniCarRacing"]):
                    (content / (name + suffix)).write_text(component + target)
                self.tool("package", "--component", component, "--version", self.version,
                          "--target", target, "--out",
                          self.released / f"{component}-{self.version}-{target}.zip", content)
        # The asset packages that this version of the game reads.
        self.assets = []
        for manifest in (ROOT / "assets").glob("*/manifest.json"):
            about = json.loads(manifest.read_text())
            self.assets.append(f"assets-{about['name']}-{about['version']}")
            self.tool("package", "--component", "assets", "--out",
                      self.released / f"{self.assets[-1]}.zip", manifest.parent)
        # The large ones are not in the repository, only the hashes of their files.
        feed.COMPUTED = work / "computed"
        feed.COMPUTED.mkdir()
        for name in ("experimental-league", "experimental-league-hd"):
            about = {"component": "assets", "files": [], "format": 1, "layout": 1, "name": name,
                     "title": name, "version": "1.0.0"}
            folder = work / name
            folder.mkdir()
            (folder / "track.course").write_text(name)
            (folder / "manifest.json").write_text(json.dumps(about))
            self.tool("refresh", folder)
            shutil.copyfile(folder / "manifest.json", feed.COMPUTED / f"{name}.json")
            self.assets.append(f"assets-{name}-1.0.0")
            self.tool("package", "--component", "assets", "--out",
                      self.released / f"{self.assets[-1]}.zip", folder)
        feed.download = self.download

    def tool(self, *arguments):
        subprocess.run([TOOL, *arguments], check=True, stdout=subprocess.DEVNULL)

    def download(self, names, folder):
        folder.mkdir(parents=True, exist_ok=True)
        for name in names:
            shutil.copyfile(self.released / name, folder / name)

    def sign(self, **changes):
        feed.sign(types.SimpleNamespace(**{"tool": TOOL, "key": self.work / "feed", "add": [],
                                           "days": 30, **changes}))

    def test_sign_then_serve(self):
        self.sign(add=[self.version, *self.assets])
        feed.make_site(types.SimpleNamespace(tool=TOOL, out=self.work / "site"))
        # Players get asset packages from their releases, not from the small site.
        self.assertEqual(len(list((self.work / "site/packages").iterdir())), 4)
        self.assertEqual({a["url"] for a in feed.payload(self.work / "site/stable.json")["assets"]},
                         {feed.release_file(name, f"{name}.zip") for name in self.assets})
        self.assertEqual(feed.payload(self.work / "site/stable.json")["version"], 1)
        page = feed.release_page(f"v{self.version}")
        self.assertEqual({r["notes_url"] for r in feed.payload(feed.UPDATE / "stable.json")
                          ["releases"]}, {page})
        feed.expiry(types.SimpleNamespace(days=14))
        with self.assertRaises(SystemExit):
            feed.expiry(types.SimpleNamespace(days=60))
        with self.assertRaises(SystemExit):
            self.sign(add=[self.version, *self.assets])  # a version is listed once
        # A version listed before release pages existed gains its address.
        listing = feed.UPDATE / "releases.json"
        known = json.loads(listing.read_text())
        for entry in known["releases"]:
            del entry["notes_url"]
        listing.write_text(json.dumps(known))
        self.sign()
        self.assertEqual(feed.payload(feed.UPDATE / "stable.json")["version"], 2)
        self.assertEqual({e["notes_url"] for e in json.loads(listing.read_text())["releases"]},
                         {page, *map(feed.release_page, self.assets)})
        self.assertEqual(len(json.loads((feed.UPDATE / "releases.json").read_text())["releases"]),
                         4 + len(self.assets))

    def test_asset_package_of_a_game_is_needed(self):
        with self.assertRaisesRegex(SystemExit, "reads assets-championship-tour-1"):
            self.sign(add=[self.version])
        self.assertFalse((feed.UPDATE / "stable.json").exists())
        self.sign(add=[self.version, *self.assets])
        published = feed.payload(feed.UPDATE / "stable.json")
        self.assertEqual({r["component"] for r in published["releases"]}, {"game", "launcher"})
        self.assertCountEqual([f"assets-{a['name']}-{a['version']}" for a in published["assets"]],
                              self.assets)
        with self.assertRaisesRegex(SystemExit, "already listed"):
            self.sign(add=self.assets)

    def test_optional_package_of_a_game_is_needed_too(self):
        large = "assets-experimental-league-hd-1.0.0"
        with self.assertRaisesRegex(SystemExit, "reads assets-experimental-league-hd-1"):
            self.sign(add=[self.version, *(name for name in self.assets if name != large)])

    def test_computed_package_must_be_the_committed_one(self):
        record = feed.COMPUTED / "experimental-league.json"
        about = json.loads(record.read_text())
        about["files"][0]["sha256"] = "0" * 64
        record.write_text(json.dumps(about))
        with self.assertRaisesRegex(SystemExit, "is not the package that experimental-league.json"):
            self.sign(add=[self.version, *self.assets])
        self.assertFalse((feed.UPDATE / "stable.json").exists())

    def test_package_stays_at_a_safe_address_only(self):
        listing = feed.UPDATE / "releases.json"
        self.sign(add=[self.version, *self.assets])
        known = json.loads(listing.read_text())
        for wrong in ("http://github.com/a/assets.zip", "https://github.com/a/another.zip"):
            next(e for e in known["releases"] if "url" in e)["url"] = wrong
            listing.write_text(json.dumps(known))
            with self.assertRaises(subprocess.CalledProcessError):
                self.sign()

    def test_wrong_key_changes_nothing(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.sign(add=[self.version, *self.assets], key=self.work / "other")
        self.assertFalse((feed.UPDATE / "stable.json").exists())
        self.assertFalse((feed.UPDATE / "releases.json").exists())

    def test_changed_package_is_not_served(self):
        self.sign(add=[self.version, *self.assets])
        with (self.released / f"game-{self.version}-linux-x86_64.zip").open("ab") as package:
            package.write(b"x")
        with self.assertRaises(subprocess.CalledProcessError):
            feed.make_site(types.SimpleNamespace(tool=TOOL, out=self.work / "site"))


class Download(unittest.TestCase):
    """sign needs the published release: a missing one or a draft is named, not a traceback."""

    def attempt(self, view):
        calls = []

        def run(command, **_):
            calls.append(command[:3])
            if command[:3] == ["gh", "release", "view"]:
                return subprocess.CompletedProcess(command, view[0], stdout=view[1], stderr="")
            return subprocess.CompletedProcess(command, 0)

        with unittest.mock.patch.object(feed.subprocess, "run", run), \
                tempfile.TemporaryDirectory() as folder:
            feed.download(["game-1.0.0-linux-x86_64.zip"], Path(folder))
        return calls

    def test_missing_release(self):
        with self.assertRaisesRegex(SystemExit, "no GitHub release v1.0.0: push the tag"):
            self.attempt((1, ""))

    def test_draft_release(self):
        with self.assertRaisesRegex(SystemExit, "v1.0.0 is still a draft"):
            self.attempt((0, "true\n"))

    def test_asset_packages_have_their_own_release(self):
        self.assertEqual(feed.package_tag("assets-new-maps-1.2.0-beta.1.zip"),
                         "assets-new-maps-1.2.0-beta.1")
        self.assertEqual(feed.asset_package("assets-new-maps-1.2.0-beta.1"),
                         ("new-maps", "1.2.0-beta.1"))
        self.assertEqual(feed.package_tag("game-1.0.0-linux-x86_64.zip"), "v1.0.0")
        for wrong in ("assets-1.0.0.zip", "assets-maps.zip", "maps-1.0.0.zip"):
            with self.assertRaises(SystemExit):
                feed.package_tag(wrong)

    def test_published_release(self):
        self.assertEqual(self.attempt((0, "false\n"))[-1], ["gh", "release", "download"])


if __name__ == "__main__":
    unittest.main()

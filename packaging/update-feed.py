#!/usr/bin/env python3
"""The signed update feed in packaging/update, from release notes to the site.

  update-feed.py notes VERSION
      Print the release notes of a version (packaging/release-notes.py): the
      CHANGELOG.md section, if any, and every change since the last release.
  update-feed.py sign --tool MCR_RELEASE --key PRIVATE [--add VERSION] [--days 180]
      Owner, on a trusted computer: list VERSION in releases.json, download the
      published packages of every listed version and sign both channels again.
  update-feed.py site --tool MCR_RELEASE --out FOLDER
      Make the folder that GitHub Pages serves, and check it as a launcher would.
  update-feed.py expiry --days N
      Fail when a channel or the trusted root expires within N days.

Packages come from this repository's GitHub releases through `gh`. A version
with a suffix, such as 0.4.0-beta.1, belongs to the experimental channel.
"""
import argparse
import base64
import datetime
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import importlib.util
import tempfile

ROOT = Path(__file__).resolve().parents[1]
_SPEC = importlib.util.spec_from_file_location("release_notes", ROOT / "packaging/release-notes.py")
release_notes = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(release_notes)
UPDATE = ROOT / "packaging/update"
CHANNELS = ("stable", "experimental")
TARGETS = ("windows-x86_64", "linux-x86_64")
PAGE = """<!doctype html><html lang="en"><meta charset="utf-8"><title>Mini Car Racing updates</title>
<p>This address serves updates to the Mini Car Racing launcher.
<a href="https://github.com/Nerver-zip/mini-car-racing-decomp">Project and downloads</a></p></html>
"""


def notes(version, changelog=None):
    """The CHANGELOG.md section of a version, which the launcher summarizes."""
    text = (ROOT / "CHANGELOG.md").read_text() if changelog is None else changelog
    found = re.search(rf"^## {re.escape(version)}(?: .*)?\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    if not found or not found[1].strip():
        raise SystemExit(f"CHANGELOG.md has no notes for {version}")
    return found[1].strip() + "\n"


def plain(text):
    return re.sub(r"\[([^\]]+)\]\([^)]+\)|[*`]", lambda m: m[1] or "", " ".join(text.split()))


def summary(version, ref=None):
    """Plain text for the launcher: the first CHANGELOG.md paragraph or,
    without one, the generated list of features and fixes since the last
    release. The launcher shows no Markdown; its What's new button opens
    the release page for the rest."""
    try:
        return plain(notes(version).split("\n\n")[0])
    except SystemExit:
        pass
    generated = release_notes.summary(version, ref or f"v{version}")
    if not generated:
        raise SystemExit(f"no notes for {version}: add a CHANGELOG.md section")
    return plain(generated)


def notes_url(version):
    """The GitHub release page, which release.yml fills with the full notes."""
    return f"https://github.com/{release_notes.REPOSITORY}/releases/tag/v{version}"


def entries(version, date):
    channel = "experimental" if "-" in version else "stable"
    return [{"package": f"{part}-{version}-{target}.zip", "channel": channel, "date": date,
             "notes": summary(version), "notes_url": notes_url(version)}
            for part in ("launcher", "game") for target in TARGETS]


def payload(path):
    return json.loads(base64.b64decode(json.loads(path.read_text())["payload"]))


def package_version(name):
    found = re.fullmatch(r"(?:game|launcher)-(.+)-(?:windows|linux)-x86_64\.zip", name)
    if not found:
        raise SystemExit(f"not a package name: {name}")
    return found[1]


def download(names, folder):
    folder.mkdir(parents=True, exist_ok=True)
    for version in sorted({package_version(name) for name in names}):
        patterns = [part for name in names if package_version(name) == version
                    for part in ("--pattern", name)]
        shown = subprocess.run(["gh", "release", "view", f"v{version}", "--json", "isDraft",
                                "--jq", ".isDraft"], cwd=ROOT, capture_output=True, text=True)
        if shown.returncode != 0:
            raise SystemExit(f"no GitHub release v{version}: push the tag v{version}, wait for "
                             "the Release workflow to draft it, then publish the draft "
                             "(docs/RELEASING.md)")
        if shown.stdout.strip() == "true":
            raise SystemExit(f"the release v{version} is still a draft: check and publish it "
                             "first, players download its packages from the release page")
        subprocess.run(["gh", "release", "download", f"v{version}", "--dir", str(folder), *patterns],
                       cwd=ROOT, check=True)


def verify(tool, site):
    subprocess.run([tool, "verify", "--root", UPDATE / "root-1.json", site], check=True)


def sign(args):
    listing = UPDATE / "releases.json"
    known = json.loads(listing.read_text()) if listing.exists() else {"releases": []}
    if args.add:
        names = {entry["package"] for entry in known["releases"]}
        today = datetime.datetime.now(datetime.timezone.utc).date().isoformat()
        new = entries(args.add, today)
        if names & {entry["package"] for entry in new}:
            raise SystemExit(f"{args.add} is already listed")
        known["releases"] = new + known["releases"]
    for entry in known["releases"]:  # earlier versions gain their page too
        entry.setdefault("notes_url", notes_url(package_version(entry["package"])))
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        (work / "releases.json").write_text(json.dumps(known))
        download([entry["package"] for entry in known["releases"]], work)
        site = work / "site"
        site.mkdir()
        if (UPDATE / "root").is_dir():
            shutil.copytree(UPDATE / "root", site / "root")
        before = [payload(UPDATE / f"{channel}.json")["version"] for channel in CHANNELS
                  if (UPDATE / f"{channel}.json").exists()]
        number = max(before, default=0) + 1
        for channel in CHANNELS:
            subprocess.run([args.tool, "feed", "--releases", work / "releases.json",
                            "--channel", channel, "--version", str(number), "--days", str(args.days),
                            "--sign", args.key, "--out", site], check=True)
        verify(args.tool, site)
        for channel in CHANNELS:
            shutil.copyfile(site / f"{channel}.json", UPDATE / f"{channel}.json")
    listing.write_text(json.dumps(known, indent=2, ensure_ascii=False) + "\n")
    print(f"signed feed {number}; commit packaging/update to publish it")


def make_site(args):
    site = args.out
    site.mkdir(parents=True)
    names = set()
    for channel in CHANNELS:
        shutil.copyfile(UPDATE / f"{channel}.json", site / f"{channel}.json")
        names |= {Path(release["url"]).name for release in payload(site / f"{channel}.json")["releases"]}
    if (UPDATE / "root").is_dir():
        shutil.copytree(UPDATE / "root", site / "root")
    download(sorted(names), site / "packages")
    verify(args.tool, site)
    (site / "index.html").write_text(PAGE)


def expiry(args):
    late = False
    roots = sorted((UPDATE / "root").glob("*.json"), key=lambda path: int(path.stem))
    for path in (*(UPDATE / f"{channel}.json" for channel in CHANNELS),
                 (roots or [UPDATE / "root-1.json"])[-1]):
        expires = datetime.datetime.fromisoformat(payload(path)["expires"])
        left = (expires - datetime.datetime.now(datetime.timezone.utc)).days
        print(f"{path.stem}: {left} days left, until {expires:%Y-%m-%d}")
        late |= left < args.days
    if late:
        raise SystemExit("sign it again (docs/RELEASING.md)")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)
    command = commands.add_parser("notes")
    command.add_argument("version")
    command.add_argument("--to", default="HEAD", help="the release commit or tag")
    command.set_defaults(run=lambda args: sys.stdout.write(
        release_notes.render(args.version, args.to)))
    command = commands.add_parser("sign")
    command.add_argument("--tool", type=Path, required=True)
    command.add_argument("--key", type=Path, required=True)
    command.add_argument("--add", metavar="VERSION")
    command.add_argument("--days", type=int, default=180)
    command.set_defaults(run=sign)
    command = commands.add_parser("site")
    command.add_argument("--tool", type=Path, required=True)
    command.add_argument("--out", type=Path, required=True)
    command.set_defaults(run=make_site)
    command = commands.add_parser("expiry")
    command.add_argument("--days", type=int, required=True)
    command.set_defaults(run=expiry)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()

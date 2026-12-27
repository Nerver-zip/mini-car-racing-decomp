#!/usr/bin/env python3
"""The signed update feed in packaging/update, from release notes to the site.

  update-feed.py notes VERSION
      Print the release notes of a version (packaging/release-notes.py): the
      CHANGELOG.md section, if any, and every change since the last release.
      For an asset package, assets-NAME-VERSION, only its section.
  update-feed.py sign --tool MCR_RELEASE --key PRIVATE [--add VERSION]...
                      [--add assets-NAME-VERSION]... [--days 180]
      Owner, on a trusted computer: list each VERSION and each asset package in
      releases.json, download the published packages of everything listed and
      sign both channels again.
  update-feed.py site --tool MCR_RELEASE --out FOLDER
      Make the folder that GitHub Pages serves, and check it as a launcher would.
  update-feed.py expiry --days N
      Fail when a channel or the trusted root expires within N days.

Packages come from this repository's GitHub releases through `gh`: the tag
v0.4.0 holds that version of the game and the launcher, and an asset package
has a release of its own, whose tag is its name, for example
assets-championship-tour-1.0.0. A version with a suffix, such as 0.4.0-beta.1,
belongs to the experimental channel.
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
import zipfile

ROOT = Path(__file__).resolve().parents[1]
_SPEC = importlib.util.spec_from_file_location("release_notes", ROOT / "packaging/release-notes.py")
release_notes = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(release_notes)
UPDATE = ROOT / "packaging/update"
COMPUTED = ROOT / "packaging/computed"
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


def release_page(tag):
    """The GitHub release page, which release.yml fills with the full notes."""
    return f"https://github.com/{release_notes.REPOSITORY}/releases/tag/{tag}"


def release_file(tag, package):
    """Where GitHub serves a file of a published release."""
    return f"https://github.com/{release_notes.REPOSITORY}/releases/download/{tag}/{package}"


def asset_package(name):
    """('championship-tour', '1.0.0') of assets-championship-tour-1.0.0, or None."""
    found = re.fullmatch(r"assets-([a-z0-9-]+?)-(\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?)", name)
    return found and found.groups()


def entries(version, date):
    if version.startswith("assets-"):
        if not asset_package(version):
            raise SystemExit(f"not an asset package: {version}")
        channel = "experimental" if "-" in asset_package(version)[1] else "stable"
        # Players get it from its release: the site has room for 1 GB in all.
        return [{"package": f"{version}.zip", "channel": channel, "date": date,
                 "url": release_file(version, f"{version}.zip"),
                 "notes": plain(notes(version).split("\n\n")[0]), "notes_url": release_page(version)}]
    channel = "experimental" if "-" in version else "stable"
    return [{"package": f"{part}-{version}-{target}.zip", "channel": channel, "date": date,
             "notes": summary(version), "notes_url": release_page(f"v{version}")}
            for part in ("launcher", "game") for target in TARGETS]


def payload(path):
    return json.loads(base64.b64decode(json.loads(path.read_text())["payload"]))


def package_tag(name):
    """The tag of the GitHub release that holds a package."""
    found = re.fullmatch(r"(?:game|launcher)-(.+)-(?:windows|linux)-x86_64\.zip", name)
    if found:
        return f"v{found[1]}"
    if name.endswith(".zip") and asset_package(name[:-4]):
        return name[:-4]
    raise SystemExit(f"not a package name: {name}")


def download(names, folder):
    folder.mkdir(parents=True, exist_ok=True)
    for tag in sorted({package_tag(name) for name in names}):
        patterns = [part for name in names if package_tag(name) == tag
                    for part in ("--pattern", name)]
        shown = subprocess.run(["gh", "release", "view", tag, "--json", "isDraft",
                                "--jq", ".isDraft"], cwd=ROOT, capture_output=True, text=True)
        if shown.returncode != 0:
            raise SystemExit(f"no GitHub release {tag}: push the tag {tag}, wait for "
                             "the Release workflow to draft it, then publish the draft "
                             "(docs/RELEASING.md)")
        if shown.stdout.strip() == "true":
            raise SystemExit(f"the release {tag} is still a draft: check and publish it "
                             "first, players download its packages from the release page")
        subprocess.run(["gh", "release", "download", tag, "--dir", str(folder), *patterns],
                       cwd=ROOT, check=True)


def verify(tool, site):
    subprocess.run([tool, "verify", "--root", UPDATE / "root-1.json", site], check=True)


def check_assets(path):
    """Every game that is offered finds the asset packages that it reads, also those
    that players only get when they ask for them."""
    feed = payload(path)
    offered = {f"assets-{entry['name']}-{entry['layout']}" for entry in feed.get("assets", [])
               if not entry.get("revoked")}
    for release in feed["releases"]:
        needs = {key.removeprefix("optional-") for key in release.get("features", [])
                 if key.startswith(("assets-", "optional-assets-"))}
        if needs - offered and not release.get("revoked"):
            raise SystemExit(f"{path.stem}: the game {release['version']} reads "
                             f"{', '.join(sorted(needs - offered))}, but no such asset package is "
                             "listed: publish it and add it (docs/RELEASING.md)")


def check_computed(folder, packages):
    """A package that is too large for this repository holds exactly the files whose
    hashes are committed in packaging/computed."""
    for package in packages:
        about = asset_package(package.removesuffix(".zip"))
        record = COMPUTED / f"{about[0]}.json" if about else None
        if not record or not record.exists():
            continue
        wanted = json.loads(record.read_text())
        if wanted["version"] != about[1]:
            continue  # an older one, checked when it was new
        with zipfile.ZipFile(folder / package) as archive:
            if json.loads(archive.read("manifest.json")) != wanted:
                raise SystemExit(f"{package} is not the package that {record.name} describes "
                                 "(docs/RELEASING.md)")


def sign(args):
    listing = UPDATE / "releases.json"
    known = json.loads(listing.read_text()) if listing.exists() else {"releases": []}
    for version in args.add or []:
        names = {entry["package"] for entry in known["releases"]}
        today = datetime.datetime.now(datetime.timezone.utc).date().isoformat()
        new = entries(version, today)
        if names & {entry["package"] for entry in new}:
            raise SystemExit(f"{version} is already listed")
        known["releases"] = new + known["releases"]
    for entry in known["releases"]:  # earlier versions gain their page too
        entry.setdefault("notes_url", release_page(package_tag(entry["package"])))
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        (work / "releases.json").write_text(json.dumps(known))
        download([entry["package"] for entry in known["releases"]], work)
        check_computed(work, [entry["package"] for entry in known["releases"]])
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
            check_assets(site / f"{channel}.json")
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
        feed = payload(site / f"{channel}.json")
        names |= {Path(entry["url"]).name for entry in feed["releases"] + feed.get("assets", [])
                  if "://" not in entry["url"]}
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
        notes(args.version) if asset_package(args.version) else
        release_notes.render(args.version, args.to)))
    command = commands.add_parser("sign")
    command.add_argument("--tool", type=Path, required=True)
    command.add_argument("--key", type=Path, required=True)
    command.add_argument("--add", metavar="VERSION", action="append")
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

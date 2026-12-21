#!/usr/bin/env python3
"""Release notes for a version, from CHANGELOG.md and the Git history.

  release-notes.py VERSION [--to REF] [--repository OWNER/NAME]
      Print Markdown for the GitHub release of vVERSION: the CHANGELOG.md
      section when there is one (the words for players), then every change
      since the previous release, grouped by its Conventional Commit type.

`main` takes pull requests as merge commits, whose body is the pull request
title, so each change is a merged pull request (linked) or a commit made
directly on `main` (linked). The previous release is the newest earlier tag;
a stable version skips prerelease tags, so 0.4.0 lists everything since
0.3.0, including what 0.4.0-beta.1 already had. Same idea as the Go
projects' GoReleaser groups and drive-tui's generate_release_notes.py.
"""
import argparse
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY = "Nerver-zip/mini-car-racing-decomp"
GROUPS = (
    ("Breaking changes", None),
    ("Features", {"feat"}),
    ("Fixes", {"fix", "perf", "security"}),
    ("Documentation", {"docs"}),
    ("Tests and tooling", {"test", "build", "ci", "chore", "refactor", "style", "revert"}),
)
OTHER = "Other changes"
# Headings as in the owner's other projects (drive-tui, breathe, pomo).
ICONS = {"Breaking changes": "💥", "Features": "🚀", "Fixes": "🐛", "Documentation": "📝",
         "Tests and tooling": "🧰", OTHER: "🧹"}
CONVENTIONAL = re.compile(r"^(?P<type>[a-z]+)(?:\((?P<scope>[^)]*)\))?(?P<bang>!)?:\s*(?P<text>.+)$")
MERGE = re.compile(r"^Merge pull request #(?P<number>\d+) from \S+$")
TAG = re.compile(r"^v(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?$")


def git(*arguments, cwd=ROOT):
    return subprocess.run(["git", *arguments], cwd=cwd, check=True, text=True,
                          capture_output=True).stdout


def order(tag):
    """SemVer precedence, enough for this project's tags."""
    found = TAG.match(tag)
    major, minor, patch, pre = found.groups()
    parts = tuple((0, int(p)) if p.isdigit() else (1, p) for p in (pre or "").split(".") if p)
    return (int(major), int(minor), int(patch), 0 if pre else 1, parts)


def previous_release(version, ref, cwd=ROOT):
    """The newest release tag before VERSION that REF contains."""
    current = order("v" + version)
    stable = "-" not in version
    tags = [t for t in git("tag", "--merged", ref, "--list", "v*", cwd=cwd).split()
            if TAG.match(t) and order(t) < current and (not stable or "-" not in t)]
    return max(tags, key=order, default=None)


def changes(since, ref, cwd=ROOT):
    """(group, text, link) for each change on the first-parent line."""
    span = f"{since}..{ref}" if since else ref
    log = git("log", "--first-parent", "--format=%H%x1f%s%x1f%b%x1e", span, cwd=cwd)
    found = []
    for record in filter(str.strip, log.split("\x1e")):
        sha, subject, body = (record.strip("\n").split("\x1f") + [""])[:3]
        merge = MERGE.match(subject)
        title = subject
        if merge:
            lines = [line.strip() for line in body.splitlines() if line.strip()]
            title = lines[0] if lines else subject
            link = (f"#{merge['number']}",
                    f"https://github.com/{REPOSITORY}/pull/{merge['number']}")
        else:
            link = (sha[:7], f"https://github.com/{REPOSITORY}/commit/{sha}")
        match = CONVENTIONAL.match(title)
        kind = match["type"] if match else ""
        text = match["text"] if match else title
        if match and match["scope"]:
            text = f"**{match['scope']}:** {text}"
        breaking = bool(match and match["bang"]) or "BREAKING CHANGE:" in body
        group = "Breaking changes" if breaking else next(
            (name for name, kinds in GROUPS if kinds and kind in kinds), OTHER)
        found.append((group, text, link))
    return list(reversed(found))  # oldest first


def changelog(version, text=None):
    text = (ROOT / "CHANGELOG.md").read_text() if text is None else text
    found = re.search(rf"^## {re.escape(version)}(?: .*)?\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    return found[1].strip() if found and found[1].strip() else ""


def render(version, ref="HEAD", cwd=ROOT, log=None):
    since = previous_release(version, ref, cwd)
    found = changes(since, ref, cwd)
    parts = []
    intro = changelog(version, log)
    if intro:
        parts.append(intro)
    heading = "## What changed"
    if since:
        compare = f"https://github.com/{REPOSITORY}/compare/{since}...v{version}"
        heading += f"\n\nEverything since [{since}]({compare})."
    parts.append(heading)
    for name in [g for g, _ in GROUPS] + [OTHER]:
        items = [f"- {text} ([{label}]({url}))" for group, text, (label, url) in found
                 if group == name]
        if items:
            parts.append(f"### {ICONS[name]} {name}\n\n" + "\n".join(items))
    if not found:
        parts.append("No changes since the previous release.")
    return "\n\n".join(parts) + "\n"


def summary(version, ref="HEAD", cwd=ROOT, limit=400):
    """Plain text for the launcher when CHANGELOG.md says nothing."""
    titles = [re.sub(r"\*\*([^*]+):\*\* ", r"\1: ", text)
              for group, text, _ in changes(previous_release(version, ref, cwd), ref, cwd)
              if group in ("Breaking changes", "Features", "Fixes")]
    text = "; ".join(titles)
    if len(text) > limit:
        text = text[:limit].rsplit("; ", 1)[0] + "; and more"
    return (text + ".") if text else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("version")
    parser.add_argument("--to", default="HEAD", help="the release commit or tag")
    args = parser.parse_args()
    if not TAG.match("v" + args.version):
        parser.error(f"not a release version: {args.version}")
    sys.stdout.write(render(args.version, args.to))


if __name__ == "__main__":
    main()

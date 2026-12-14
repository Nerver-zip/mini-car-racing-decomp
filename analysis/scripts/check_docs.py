#!/usr/bin/env python3
"""Validate tracked Markdown documents (standard library only).

Checks, for every tracked ``*.md`` file:

* the file stem is uppercase (``[A-Z0-9_-]+``) with a lowercase ``.md`` suffix;
* documents in subdirectories start with a YAML frontmatter block using the
  small project schema (title, summary, category, status, tags) and the
  controlled vocabulary documented in docs/INDEX.md, while repository-root
  documents (README.md, AGENTS.md, CONTRIBUTING.md) must have none;
* relative Markdown links resolve to tracked files/directories with exact
  case, and ``#anchor`` fragments match a heading in the target document;
* every tracked document other than docs/INDEX.md is linked from it.

Usage: ``check_docs.py [--root DIR]``. Exit status 0 means no errors.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote

CATEGORIES = {
    "agent-instructions", "overview", "index", "handoff", "plan", "workflow",
    "architecture", "tracking", "methodology", "evidence", "specification",
    "decision", "guide", "policy", "template", "directory-guide",
}
STATUSES = {"current", "historical", "superseded", "in-progress"}
REQUIRED = ("title", "summary", "category", "status", "tags")
SKILL_REQUIRED = ("name", "description")
SKILL_ALLOWED = {"name", "description", "license", "compatibility", "metadata", "allowed-tools"}
INDEX = "docs/INDEX.md"
_STEM = re.compile(r"[A-Z0-9_-]+")
_SKILL_MD = re.compile(r"^\.(?:agents|claude)/skills/([a-z0-9-]+)/SKILL\.md$")
_SKILL_REF = re.compile(r"^\.(?:agents|claude)/skills/([a-z0-9-]+)/references/[A-Z0-9_-]+\.md$")
_SKILL_NAME = re.compile(r"[a-z0-9-]+")
_LINK = re.compile(r"(?<!!)\[[^\]]*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
_SCHEME = re.compile(r"^[A-Za-z][A-Za-z0-9+.-]*:")


def tracked_files(root: Path) -> list[str]:
    """Tracked files via git, falling back to a directory walk."""
    try:
        # A standalone source tree under an ignored scratch directory must
        # not inherit the enclosing checkout's index or ignore rules.
        out = subprocess.run(
            ["git", "-C", str(root), "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
            env={**os.environ, "GIT_CEILING_DIRECTORIES": str(root.resolve().parent)},
            check=True, capture_output=True,
        ).stdout.decode("utf-8")
        files = [f for f in out.split("\0") if f]
        # Skip entries deleted from the working tree but still in the index.
        return [f for f in files if (root / f).exists()]
    except (OSError, subprocess.CalledProcessError):
        skip = {".git", "build", "original", "extracted", "private"}
        found = []
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames[:] = [d for d in dirnames if d not in skip]
            for name in filenames:
                found.append(os.path.relpath(os.path.join(dirpath, name), root))
        return sorted(found)


def split_frontmatter(text: str) -> tuple[list[str] | None, str]:
    lines = text.split("\n")
    if not lines or lines[0].rstrip() != "---":
        return None, text
    for i in range(1, len(lines)):
        if lines[i].rstrip() == "---":
            return lines[1:i], "\n".join(lines[i + 1:])
    return None, text


def parse_frontmatter(
    block: list[str],
    allow_block_scalars: bool = False,
    allow_mappings: set[str] | None = None,
) -> tuple[dict, list[str]]:
    """Parse the restricted schema: scalar keys plus a ``tags`` list."""
    data: dict = {}
    errors: list[str] = []
    key = None
    mapping_key: str | None = None
    block_key: str | None = None
    block_style = ""
    block_lines: list[str] = []

    def flush_block() -> None:
        nonlocal block_key, block_style, block_lines
        if block_key is None:
            return
        sep = " " if block_style.startswith(">") else "\n"
        data[block_key] = sep.join(line.strip() for line in block_lines).strip()
        block_key = None
        block_style = ""
        block_lines = []

    for raw in block:
        if block_key is not None:
            if not raw.strip():
                block_lines.append("")
                continue
            if raw.startswith(" "):
                block_lines.append(raw)
                continue
            flush_block()

        if not raw.strip():
            continue
        m = re.fullmatch(r"([a-z][a-z0-9-]*):(?:\s+(.*))?", raw.rstrip())
        if m and not raw.startswith(" "):
            mapping_key = None
            key, value = m.group(1), m.group(2)
            if key in data:
                errors.append(f"duplicate key '{key}'")
            if key == "tags":
                if value:
                    errors.append("tags must be a block list")
                data[key] = []
            elif allow_mappings and key in allow_mappings:
                if value:
                    errors.append(f"mapping key '{key}' must have nested entries")
                data[key] = {}
                mapping_key = key
            elif allow_block_scalars and value in {"|", "|-", ">", ">-"}:
                block_key = key
                block_style = value
                block_lines = []
                data[key] = ""
            elif value is None:
                errors.append(f"key '{key}' has no value")
                data[key] = ""
            elif value.startswith('"'):
                try:
                    data[key] = json.loads(value)
                except ValueError:
                    errors.append(f"key '{key}' is not a valid quoted string")
                    data[key] = ""
            elif value.startswith(("'", "[", "{", "|", ">", "&", "*", "!")):
                errors.append(f"key '{key}': use a plain or double-quoted scalar")
                data[key] = ""
            else:
                data[key] = value.strip()
            continue
        item = re.fullmatch(r"\s+-\s+(.+)", raw.rstrip())
        if item and key == "tags":
            data["tags"].append(item.group(1).strip())
            continue
        if mapping_key is not None and raw.startswith(" "):
            sub = re.fullmatch(r"\s+([A-Za-z0-9_.-]+):\s*(.*)", raw.rstrip())
            if sub:
                data[mapping_key][sub.group(1)] = sub.group(2).strip().strip('"')
                continue
        errors.append(f"unparseable frontmatter line: {raw!r}")
    flush_block()
    return data, errors


def validate_skill_frontmatter(path: str, expected_name: str, text: str) -> list[str]:
    block, _ = split_frontmatter(text)
    if block is None:
        return [f"{path}: missing YAML frontmatter"]
    data, errs = parse_frontmatter(
        block, allow_block_scalars=True, allow_mappings={"metadata"}
    )
    out = [f"{path}: {e}" for e in errs]
    for field in SKILL_REQUIRED:
        if field not in data:
            out.append(f"{path}: missing skill frontmatter field '{field}'")
    for field in data:
        if field not in SKILL_ALLOWED:
            out.append(f"{path}: unknown skill frontmatter field '{field}'")
    name = data.get("name", "")
    if "name" in data:
        if not _SKILL_NAME.fullmatch(name):
            out.append(f"{path}: skill name '{name}' must match [a-z0-9-]+")
        elif name != expected_name:
            out.append(
                f"{path}: skill name '{name}' must match directory '{expected_name}'"
            )
    if "description" in data and len(data["description"].strip()) < 40:
        out.append(f"{path}: skill description too short to be useful")
    return out


def validate_frontmatter(path: str, text: str) -> list[str]:
    block, _ = split_frontmatter(text)
    if block is None:
        return [f"{path}: missing YAML frontmatter"]
    data, errs = parse_frontmatter(block)
    out = [f"{path}: {e}" for e in errs]
    for field in REQUIRED:
        if field not in data:
            out.append(f"{path}: missing frontmatter field '{field}'")
    for field in data:
        if field not in REQUIRED:
            out.append(f"{path}: unknown frontmatter field '{field}'")
    if data.get("category") not in CATEGORIES and "category" in data:
        out.append(f"{path}: category '{data['category']}' not in vocabulary")
    if data.get("status") not in STATUSES and "status" in data:
        out.append(f"{path}: status '{data['status']}' not in vocabulary")
    if "title" in data and not data["title"].strip():
        out.append(f"{path}: empty title")
    if "summary" in data and len(data["summary"].strip()) < 40:
        out.append(f"{path}: summary too short to be useful")
    tags = data.get("tags")
    if tags is not None and not tags:
        out.append(f"{path}: tags must not be empty")
    return out


def strip_code(text: str, inline: bool = True) -> str:
    """Remove fenced blocks (and inline code) so example links are ignored."""
    out, fence = [], None
    for line in text.split("\n"):
        m = re.match(r"^\s*(```+|~~~+)", line)
        if m:
            marker = m.group(1)[0]
            if fence is None:
                fence = marker
            elif fence == marker:
                fence = None
            continue
        if fence is None:
            out.append(re.sub(r"`[^`]*`", "", line) if inline else line)
    return "\n".join(out)


def slugify(heading: str) -> str:
    text = re.sub(r"`", "", heading).strip().lower()
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"[^\w\- ]", "", text)
    return text.replace(" ", "-")


def anchors(text: str) -> set[str]:
    seen: dict[str, int] = {}
    result = set()
    for line in strip_code(text, inline=False).split("\n"):
        m = re.match(r"^#{1,6}\s+(.*?)\s*#*\s*$", line)
        if not m:
            continue
        slug = slugify(m.group(1))
        n = seen.get(slug, 0)
        seen[slug] = n + 1
        result.add(slug if n == 0 else f"{slug}-{n}")
    return result


def check_links(root: Path, path: str, text: str, tracked: set[str],
                dirs: set[str], cache: dict[str, set[str]]) -> tuple[list[str], set[str]]:
    errors: list[str] = []
    linked: set[str] = set()
    _, body = split_frontmatter(text)
    for target in _LINK.findall(strip_code(body)):
        if _SCHEME.match(target) or target.startswith("/"):
            continue
        ref, _, fragment = target.partition("#")
        if not ref:
            resolved = path
        else:
            resolved = os.path.normpath(
                os.path.join(os.path.dirname(path), unquote(ref))).replace(os.sep, "/")
        if resolved not in tracked and resolved.rstrip("/") not in dirs:
            errors.append(f"{path}: broken link '{target}' (no tracked '{resolved}')")
            continue
        linked.add(resolved)
        if fragment and resolved.endswith(".md") and resolved in tracked:
            if resolved not in cache:
                cache[resolved] = anchors((root / resolved).read_text(encoding="utf-8"))
            if unquote(fragment).lower() not in cache[resolved]:
                errors.append(f"{path}: anchor '#{fragment}' not found in {resolved}")
    return errors, linked


def is_skill_doc(path: str) -> bool:
    return bool(_SKILL_MD.fullmatch(path) or _SKILL_REF.fullmatch(path))


def check(root: Path) -> list[str]:
    files = tracked_files(root)
    tracked = set(files)
    dirs = {os.path.dirname(f) for f in files}
    dirs |= {os.path.dirname(d) for d in list(dirs) if d}
    mds = sorted(f for f in files if f.lower().endswith(".md"))
    errors: list[str] = []
    cache: dict[str, set[str]] = {}
    index_links: set[str] = set()
    for path in mds:
        name = os.path.basename(path)
        if not (name.endswith(".md") and _STEM.fullmatch(name[:-3])):
            errors.append(f"{path}: Markdown filename must be uppercase (e.g. {name[:-3].upper()}.md)")
        text = (root / path).read_text(encoding="utf-8")
        m_skill = _SKILL_MD.fullmatch(path)
        if m_skill:
            errors += validate_skill_frontmatter(path, m_skill.group(1), text)
        elif "/" in path:
            errors += validate_frontmatter(path, text)
        elif split_frontmatter(text)[0] is not None:
            errors.append(f"{path}: repository-root documents must not have frontmatter")
        link_errors, linked = check_links(root, path, text, tracked, dirs, cache)
        errors += link_errors
        if path == INDEX:
            index_links = linked
    if INDEX not in tracked:
        errors.append(f"{INDEX}: documentation index is missing")
    else:
        for path in mds:
            if path != INDEX and not is_skill_doc(path) and path not in index_links:
                errors.append(f"{INDEX}: does not link to {path}")
    return errors


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--root", type=Path,
                        default=Path(__file__).resolve().parents[2])
    args = parser.parse_args(argv)
    errors = check(args.root)
    for e in errors:
        print(e, file=sys.stderr)
    if errors:
        print(f"documentation check failed: {len(errors)} problem(s)", file=sys.stderr)
        return 1
    print("documentation check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

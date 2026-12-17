#!/usr/bin/env python3
"""Cross-build equality check: run every native tool call on two builds.

MCR-18. ``make`` writes one wrapper per tool of the reference build into a
shim directory. Point any harness at that directory (for example
``mcr_qa_harness.py oracle-suite --build SHIMS``): each call then runs the
reference build (normally Linux) and the candidate build (normally the
Windows build under Wine) with identical arguments, environment and stdin.
The candidate writes into a mirrored copy of every temporary directory
named on the command line. Exit status, stdout and every file in those
directories must match byte for byte. The harness always receives the
reference result, so the suite itself also checks the reference against
the original game.

Each mismatch is recorded as JSON under the report directory with the
first differing file, line, CSV column and both raw values. ``summary``
prints the totals. Example::

    python3 -m analysis.qa_harness.cross_build make \\
        --reference build/core --candidate build/windows-core \\
        --shims build/cross-check --reports analysis/raw/mcr18/cross
    TMPDIR=$PWD/analysis/raw/mcr18/tmp python analysis/scripts/mcr_qa_harness.py \\
        oracle-suite --profile cached --build build/cross-check --json
    python3 -m analysis.qa_harness.cross_build summary --reports analysis/raw/mcr18/cross
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def wine_environment(candidate: Path) -> dict[str, str]:
    env = dict(os.environ)
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    env.setdefault("WINEPREFIX", str(candidate.parent / "wine-tests"))
    env.setdefault("WINEDEBUG", "-all")
    # No audio driver: tools must never reach the host sound server.
    env.setdefault("WINEDLLOVERRIDES", "mscoree,mshtml,winepulse.drv,winealsa.drv,wineoss.drv=")
    env.setdefault("SDL_AUDIO_DRIVER", "dummy")
    return env


def make(args) -> None:
    shims, reports = args.shims.resolve(), args.reports.resolve()
    shims.mkdir(parents=True, exist_ok=True)
    reports.mkdir(parents=True, exist_ok=True)
    count = 0
    for tool in sorted(args.reference.resolve().iterdir()):
        if not tool.name.startswith("mcr_") or not tool.is_file() or not os.access(tool, os.X_OK):
            continue
        exe = args.candidate.resolve() / (tool.name + ".exe")
        if not exe.exists():
            continue
        wrapper = shims / tool.name
        wrapper.write_text(
            "#!/bin/sh\n"
            f"PYTHONPATH='{ROOT}' exec {sys.executable} -m analysis.qa_harness.cross_build run "
            f"--reference '{tool}' --candidate '{exe}' --reports '{reports}' -- \"$@\"\n")
        wrapper.chmod(wrapper.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        count += 1
    print(f"{count} tools in {shims}")


def temp_roots(argv: list[str]) -> list[Path]:
    """Directories under TMPDIR that a call may read or write."""
    base = Path(tempfile.gettempdir()).resolve()
    roots: list[Path] = []
    for arg in argv:
        if not arg.startswith("/"):
            continue
        path = Path(arg).resolve()
        if path == base or base not in path.parents:
            continue
        # The first directory below TMPDIR (a harness temp directory).
        top = base / path.relative_to(base).parts[0]
        if top not in roots and (top.is_dir() or not top.exists()):
            roots.append(top)
    return roots


def snapshot(root: Path) -> dict[str, bytes]:
    files = {}
    if root.is_dir():
        for path in sorted(root.rglob("*")):
            if path.is_file():
                files[str(path.relative_to(root))] = path.read_bytes()
    return files


def first_difference(name: str, ref: bytes, cand: bytes) -> dict:
    out = {"file": name, "reference_bytes": len(ref), "candidate_bytes": len(cand)}
    a, b = ref.split(b"\n"), cand.split(b"\n")
    header = a[0].decode(errors="replace").split(",") if a else []
    for n, (x, y) in enumerate(zip(a, b)):
        if x == y:
            continue
        out["line"] = n + 1
        xs, ys = x.decode(errors="replace").split(","), y.decode(errors="replace").split(",")
        columns = []
        for i, (u, v) in enumerate(zip(xs, ys)):
            if u != v:
                columns.append({"column": i, "name": header[i] if i < len(header) else None,
                                "reference": u, "candidate": v})
            if len(columns) >= 8:
                break
        out["columns"] = columns
        out["reference_line"] = x.decode(errors="replace")[:400]
        out["candidate_line"] = y.decode(errors="replace")[:400]
        return out
    out["line"] = min(len(a), len(b)) + 1
    out["note"] = "one output is a prefix of the other"
    return out


def run(args) -> int:
    argv = args.argv[1:] if args.argv and args.argv[0] == "--" else args.argv
    stdin = sys.stdin.buffer.read() if not sys.stdin.isatty() else b""
    roots = temp_roots(argv)
    mirror_base = Path(tempfile.mkdtemp(prefix="mcr-cross-"))
    mapping = {}
    for i, root in enumerate(roots):
        twin = mirror_base / f"t{i}"
        if root.is_dir():
            shutil.copytree(root, twin, symlinks=True)
        mapping[str(root)] = str(twin)

    def rewrite(text: str) -> str:
        for src, dst in mapping.items():
            text = text.replace(src, dst)
        return text

    started = time.monotonic()
    ref = subprocess.run([str(args.reference), *argv], input=stdin, capture_output=True)
    ref_seconds = time.monotonic() - started
    started = time.monotonic()
    cand = subprocess.run(["wine", str(args.candidate), *[rewrite(a) for a in argv]],
                          input=stdin, capture_output=True, env=wine_environment(args.candidate))
    cand_seconds = time.monotonic() - started

    def unmap(data: bytes) -> bytes:
        for src, dst in mapping.items():
            data = data.replace(dst.encode(), src.encode())
        return data.replace(b"\r\n", b"\n")

    problems = []
    if ref.returncode != cand.returncode:
        problems.append({"exit": [ref.returncode, cand.returncode],
                         "candidate_stderr": cand.stderr.decode(errors="replace")[-2000:]})
    if ref.stdout != unmap(cand.stdout):
        problems.append(first_difference("<stdout>", ref.stdout, unmap(cand.stdout)))
    for i, root in enumerate(roots):
        mine, theirs = snapshot(root), snapshot(mirror_base / f"t{i}")
        for name in sorted(set(mine) | set(theirs)):
            x, y = mine.get(name), theirs.get(name)
            if x is None or y is None:
                problems.append({"file": name, "missing_in": "reference" if x is None else "candidate"})
            elif x != y and x != unmap(y):
                problems.append(first_difference(name, x, unmap(y)))
    shutil.rmtree(mirror_base, ignore_errors=True)

    key = hashlib.sha256("\0".join([args.reference.name, *argv]).encode() + stdin).hexdigest()[:16]
    record = {"tool": args.reference.name, "argv": argv, "stdin_sha256": hashlib.sha256(stdin).hexdigest(),
              "stdin_bytes": len(stdin), "equal": not problems, "problems": problems[:8],
              "reference_seconds": round(ref_seconds, 3), "candidate_seconds": round(cand_seconds, 3),
              "files_compared": sum(len(snapshot(r)) for r in roots), "stdout_bytes": len(ref.stdout)}
    (args.reports / f"{args.reference.name}-{key}.json").write_text(json.dumps(record, indent=1))
    if problems:
        # Keep what is needed to rerun the call by hand.
        keep = args.reports / f"{args.reference.name}-{key}"
        keep.mkdir(exist_ok=True)
        (keep / "stdin.bin").write_bytes(stdin)
        (keep / "reference.out").write_bytes(ref.stdout)
        (keep / "candidate.out").write_bytes(unmap(cand.stdout))
    sys.stdout.buffer.write(ref.stdout)
    sys.stderr.buffer.write(ref.stderr)
    return ref.returncode


def summary(args) -> int:
    records = [json.loads(p.read_text()) for p in sorted(args.reports.glob("*.json"))]
    equal = [r for r in records if r["equal"]]
    print(f"{len(records)} calls, {len(equal)} identical, {len(records) - len(equal)} different")
    tools: dict[str, list[int]] = {}
    for r in records:
        t = tools.setdefault(r["tool"], [0, 0])
        t[0 if r["equal"] else 1] += 1
    for name, (same, diff) in sorted(tools.items()):
        print(f"  {name}: {same} identical, {diff} different")
    total_bytes = sum(r["stdout_bytes"] for r in records)
    print(f"  stdout compared: {total_bytes} bytes; files compared: {sum(r['files_compared'] for r in records)}")
    for r in records:
        if not r["equal"]:
            print(json.dumps({k: r[k] for k in ("tool", "argv", "problems")}, indent=1)[:3000])
    return 0 if len(equal) == len(records) else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    m = sub.add_parser("make")
    m.add_argument("--reference", type=Path, required=True)
    m.add_argument("--candidate", type=Path, required=True)
    m.add_argument("--shims", type=Path, required=True)
    m.add_argument("--reports", type=Path, required=True)
    r = sub.add_parser("run")
    r.add_argument("--reference", type=Path, required=True)
    r.add_argument("--candidate", type=Path, required=True)
    r.add_argument("--reports", type=Path, required=True)
    r.add_argument("argv", nargs=argparse.REMAINDER)
    s = sub.add_parser("summary")
    s.add_argument("--reports", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "make":
        make(args)
        return 0
    if args.command == "run":
        return run(args)
    return summary(args)


if __name__ == "__main__":
    sys.exit(main())

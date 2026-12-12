#!/usr/bin/env python3
"""Static call-site table for MCR-13 combat presentation (sound and effect requests).

Reads an objdump disassembly of the pinned executable (produced with
`objdump -d --no-show-raw-insn AsphaltDuell.exe > text.dis`) and the inventory
function list, attributes each direct `call` to a target to its enclosing
function, and recovers the immediate pushed as the first (last-pushed) argument
for the sound enqueue routine FUN_00443e10.

Output is JSON on stdout. Non-immediate arguments are reported as `null` with
the preceding instructions so they can be reviewed by hand. Nothing here writes
to the repository; the disassembly and the executable stay in ignored paths.

Usage:
    python3 -I analysis/scripts/mcr13_combat_callsites.py \
        --dis analysis/raw/mcr13-combat/text.dis \
        --functions analysis/inventory/functions.json \
        [--target 0x443e10 --target 0x40ef00 ...]
"""
from __future__ import annotations

import argparse
import bisect
import json
import re
import sys
from pathlib import Path

INSN_RE = re.compile(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*)$")
PUSH_IMM_RE = re.compile(r"^push\s+\$(0x[0-9a-f]+|-?\d+)$")
CALL_RE = re.compile(r"^call\s+(0x[0-9a-f]+)")
DEFAULT_TARGETS = ["0x443e10"]
LOOKBACK = 12


def parse_disassembly(path: Path) -> list[tuple[int, str, str]]:
    insns: list[tuple[int, str, str]] = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        match = INSN_RE.match(line)
        if match:
            insns.append((int(match.group(1), 16), match.group(2), match.group(3).strip()))
    return insns


def load_functions(path: Path) -> list[tuple[int, int, str]]:
    data = json.loads(path.read_text(encoding="utf-8"))
    ranges: list[tuple[int, int, str]] = []
    for fn in data["functions"]:
        for start, end in fn.get("body_ranges", []):
            ranges.append((int(start, 16), int(end, 16), fn.get("name", fn["id"])))
    ranges.sort()
    return ranges


def enclosing(ranges: list[tuple[int, int, str]], starts: list[int], va: int) -> str | None:
    # Body ranges are sorted by start; the nearest preceding range that contains
    # the address is the owner. Ranges do not overlap in the inventory.
    index = bisect.bisect_right(starts, va) - 1
    if index < 0:
        return None
    start, end, name = ranges[index]
    return name if start <= va <= end else None


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dis", required=True, type=Path)
    parser.add_argument("--functions", required=True, type=Path)
    parser.add_argument("--target", action="append", default=[])
    args = parser.parse_args(argv)
    targets = {int(t, 16) for t in (args.target or DEFAULT_TARGETS)}

    insns = parse_disassembly(args.dis)
    ranges = load_functions(args.functions)
    starts = [r[0] for r in ranges]
    index_of = {va: i for i, (va, _, _) in enumerate(insns)}

    rows = []
    for i, (va, mnemonic, operands) in enumerate(insns):
        if mnemonic != "call":
            continue
        match = CALL_RE.match(f"call {operands}")
        if not match or int(match.group(1), 16) not in targets:
            continue
        window = insns[max(0, i - LOOKBACK):i]
        argument = None
        for prior_va, prior_mn, prior_ops in reversed(window):
            pushed = PUSH_IMM_RE.match(f"{prior_mn} {prior_ops}")
            if pushed:
                argument = int(pushed.group(1), 0)
                break
            if prior_mn in ("call", "ret", "jmp"):
                break
        rows.append({
            "call_va": f"0x{va:08x}",
            "target": f"0x{int(match.group(1), 16):08x}",
            "enclosing_function": enclosing(ranges, starts, va),
            "first_argument_immediate": argument,
            "context": [f"{v:x}: {m} {o}".rstrip() for v, m, o in window[-4:]]
            if argument is None else [],
        })
    json.dump({"schema": "mcr13-combat-callsites/1", "count": len(rows), "sites": rows},
              sys.stdout, indent=1)
    sys.stdout.write("\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))

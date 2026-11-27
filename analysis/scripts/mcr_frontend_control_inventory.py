#!/usr/bin/env python3
"""Frontend control coverage over the actionable controls of the RT_DIALOG templates.

The curated input is analysis/frontend_controls.json; the output is
docs/FRONTEND-CONTROL-COVERAGE.md.

    python3 analysis/scripts/mcr_frontend_control_inventory.py           # write
    python3 analysis/scripts/mcr_frontend_control_inventory.py --check   # verify

When the hash-pinned executable is present (--exe, original/asphalt-duell/ or
/mnt/asphalt) the curated control list is also compared with the templates;
otherwise that step is skipped and reported as skipped.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dump_frontend_dialogs as dialogs_tool  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
INPUT = "analysis/frontend_controls.json"
OUTPUT = "docs/FRONTEND-CONTROL-COVERAGE.md"
EXE_CANDIDATES = (ROOT / "original/asphalt-duell/AsphaltDuell.exe",
                  Path("/mnt/asphalt/AsphaltDuell.exe"))
TEMPLATE_COUNT = 33
ORIGINAL = ("observed", "static", "unobserved")
NATIVE = ("implemented", "partial", "absent")
# Window class ordinals; static (0x82) is never actionable.
CLASS_KINDS = {0x80: ("button", "check"), 0x81: ("edit",), 0x83: ("list",),
               0x84: ("slider",), 0x85: ("combo",)}
CHECK_STYLES = {2, 3, 4, 5, 6, 9}
GROUP_BOX = 7


def validate(data: dict, root: Path) -> list[str]:
    """Schema errors of the curated input (needs no game data)."""
    errors = []
    refs = data.get("evidence", {})
    for key, path in refs.items():
        if not (root / path).is_file():
            errors.append(f"evidence '{key}': no file {path}")
    if data.get("executable_sha256") != dialogs_tool.PINNED_SHA256:
        errors.append("executable_sha256 is not the pinned build")
    ids = [t["id"] for t in data["templates"]]
    if len(ids) != TEMPLATE_COUNT or len(set(ids)) != len(ids):
        errors.append(f"expected {TEMPLATE_COUNT} distinct templates, got {len(set(ids))}")
    for template in data["templates"]:
        seen = set()
        for control in template["controls"]:
            where = f"{template['id']}/{control['id']}"
            if control["id"] in seen:
                errors.append(f"{where}: duplicate control")
            seen.add(control["id"])
            if not control.get("label"):
                errors.append(f"{where}: missing label")
            if control.get("kind") not in {k for v in CLASS_KINDS.values() for k in v}:
                errors.append(f"{where}: unknown kind {control.get('kind')}")
            for side, allowed in (("original", ORIGINAL), ("native", NATIVE)):
                entry = control.get(side, {})
                if entry.get("status") not in allowed:
                    errors.append(f"{where}: bad {side} status {entry.get('status')}")
                if entry.get("evidence") not in refs:
                    errors.append(f"{where}: bad {side} evidence {entry.get('evidence')}")
    return errors


def actionable(templates: dict) -> dict:
    """{(template id, control id): kind choices} from parsed dialog templates."""
    result = {}
    for template_id, dialog in templates.items():
        for control in dialog["controls"]:
            kinds = CLASS_KINDS.get(control["class"])
            if kinds is None:
                continue
            if control["class"] == 0x80:
                button_type = control["style"] & 0xF
                if button_type == GROUP_BOX:
                    continue
                kinds = ("check",) if button_type in CHECK_STYLES else ("button",)
            result[(template_id, control["id"])] = kinds
    return result


def compare_templates(data: dict, templates: dict) -> list[str]:
    errors = []
    curated = {(int(t["id"], 16), int(c["id"], 16)): c["kind"]
               for t in data["templates"] for c in t["controls"]}
    expected = actionable(templates)
    if {int(t["id"], 16) for t in data["templates"]} != set(templates):
        errors.append("curated template ids differ from the executable's")
    for key in sorted(expected.keys() - curated.keys()):
        errors.append(f"0x{key[0]:02X}/0x{key[1]:X}: actionable control not curated")
    for key in sorted(curated.keys() - expected.keys()):
        errors.append(f"0x{key[0]:02X}/0x{key[1]:X}: curated control not in the template")
    for key in sorted(curated.keys() & expected.keys()):
        if curated[key] not in expected[key]:
            errors.append(f"0x{key[0]:02X}/0x{key[1]:X}: kind {curated[key]}, "
                          f"template says {expected[key][0]}")
    return errors


def totals(controls: list) -> dict:
    result = {"total": len(controls)}
    for status in ORIGINAL:
        result[status] = sum(c["original"]["status"] == status for c in controls)
    for status in NATIVE:
        result[status] = sum(c["native"]["status"] == status for c in controls)
    result["both"] = sum(c["original"]["status"] == "observed" and
                         c["native"]["status"] == "implemented" for c in controls)
    return result


def render(data: dict) -> str:
    every = [c for t in data["templates"] for c in t["controls"]]
    total = totals(every)
    local = totals([c for c in every
                    if not c.get("note", "").startswith("chat input not shown")])
    n = total["total"]
    lines = [
        "---",
        'title: "Frontend control coverage"',
        'summary: "Generated behaviour coverage of every actionable control in the 33 '
        'frontend dialog templates, with original and native status."',
        "category: tracking",
        "status: current",
        "tags:",
        "  - frontend",
        "  - coverage",
        "---",
        "",
        "# Frontend control coverage",
        "",
        f"Generated from [the curated input](../{INPUT}) by",
        "`analysis/scripts/mcr_frontend_control_inventory.py`; do not edit by hand.",
        "Run it with `--check` to verify this file. Gap FE-15 in",
        "[FRONTEND-GAPS.md](FRONTEND-GAPS.md); templates are described in",
        "[the dialog specification](../formats/ASPHALT-DUELL-DIALOGS.md). Executable",
        f"SHA-256 `{data['executable_sha256']}`.",
        "",
        "## Denominator and statuses",
        "",
        "One entry per (template id, control id) for every button, check box or radio,",
        "slider, combo, list box and edit field. Static text, plates and panels are not",
        "counted. A control shared by several contexts counts once.",
        "",
        "- Original `observed`: activated at least once in a recorded capture or trace,",
        "  with its outcome noted. Seeing the control is not enough. `static`: behaviour",
        "  known only from instructions. `unobserved`: neither.",
        "- Native `implemented`: the native control performs the modelled action.",
        "  `partial`: unresolved, restricted or inferred in some context, or without",
        "  effect. `absent`: no native control.",
        "",
        "Neither status claims pixel, timing, sound or behavioural parity, and",
        "`observed` does not mean every context or value was observed.",
        "",
        "## Totals",
        "",
        "| Measure | All template controls | Without local-play chat inputs |",
        "| --- | --- | --- |",
    ]
    for label, key in (("Original observed", "observed"), ("Original static only", "static"),
                       ("Original unobserved", "unobserved"),
                       ("Native implemented", "implemented"), ("Native partial", "partial"),
                       ("Native absent", "absent"),
                       ("Observed and implemented", "both")):
        lines.append(f"| {label} | {total[key]}/{n} | {local[key]}/{local['total']} |")
    lines += ["", "## Per template", "",
              "| Template | Purpose | Controls | Observed | Static | Unobserved | "
              "Implemented | Partial | Absent |",
              "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for template in data["templates"]:
        row = totals(template["controls"])
        count = row["total"]
        cells = [f"{row[k]}/{count}" if count else "-" for k in ORIGINAL + NATIVE]
        lines.append(f"| `{template['id']}` | {template['title']} | {count} | "
                     + " | ".join(cells) + " |")
    for heading, status in (("Unobserved controls", "unobserved"),
                            ("Static-only controls", "static")):
        lines += ["", f"## {heading}", ""]
        found = False
        for template in data["templates"]:
            names = [f"{c['label']} (`{c['id']}`)" for c in template["controls"]
                     if c["original"]["status"] == status]
            if names:
                found = True
                lines.append(f"- `{template['id']}` {template['title']}: {', '.join(names)}.")
        if not found:
            lines.append("None.")
    lines += [
        "", "## What the denominator excludes", "",
        "- Keyboard routes (focus movement, Enter, Escape, slider keys) and pointer",
        "  states (hover, press, drag).",
        "- State-dependent edges: the same control in another mode, profile or",
        "  selection, enabled and disabled variants, individual combo or list rows,",
        "  slider values and confirmation outcomes per calling screen.",
        "- Run-time visibility: controls the game hides, shows or overlaps at run time",
        "  are not modelled. Template controls are counted even when hidden; the second",
        "  totals column only removes chat inputs not shown in local play (inferred",
        "  from local captures and the native composition).",
        "- Anything not in an `RT_DIALOG` template: the launcher, intro skip input,",
        "  race controls and controls created in code.",
        "",
        "It is therefore a control denominator, not an exhaustive behaviour-edge",
        "inventory; the [state graph](FRONTEND-STATE-GRAPH.md) retains the edges.",
        "",
    ]
    return "\n".join(lines)


def find_executable(explicit: Path | None) -> Path | None:
    for path in ([explicit] if explicit else EXE_CANDIDATES):
        if path.is_file():
            return path
    return None


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="verify, write nothing")
    parser.add_argument("--exe", type=Path, help="local pinned executable")
    args = parser.parse_args(argv)
    data = json.loads((ROOT / INPUT).read_text(encoding="utf-8"))
    errors = validate(data, ROOT)
    executable = find_executable(args.exe)
    if args.exe and executable is None:
        errors.append(f"no such executable: {args.exe}")
    if executable is None:
        print("SKIP: template verification (executable not present)")
    elif not errors:
        raw = executable.read_bytes()
        if hashlib.sha256(raw).hexdigest() != dialogs_tool.PINNED_SHA256:
            errors.append(f"{executable}: not the pinned build")
        else:
            image = dialogs_tool.Image(raw)
            errors += compare_templates(data, dialogs_tool.dialogs(image))
            if not errors:
                print(f"templates match {executable}")
    if not errors:
        text = render(data)
        output = ROOT / OUTPUT
        if not args.check:
            output.write_text(text, encoding="utf-8")
        elif not output.is_file() or output.read_text(encoding="utf-8") != text:
            errors.append(f"{OUTPUT} is stale; run without --check")
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        return 1
    result = totals([c for t in data["templates"] for c in t["controls"]])
    print(" ".join(f"{k}={v}" for k, v in result.items()))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError, struct.error) as error:
        raise SystemExit(f"FAIL: {error}") from error

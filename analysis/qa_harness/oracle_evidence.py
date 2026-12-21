"""Index the private runner files used by CTest and original-state comparisons.

Presence determines registration only. The capture readers still authenticate
the inputs and reject bad records. The certification suite never uses this list.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys


READINESS = Path("analysis/raw/qa-harness/readiness")
FOLLOWUP = Path("analysis/raw/runtime-traces/mcr03/followup")
CAPTURE_LOGS = ("runner_stdout.log", "qa-io/shim.log")
RUNNER_LOGS = ("smoke.log", "game-display-check.log", "result.txt")


def absent(path):
    # An unreadable entry or a dangling link is a broken input, not an absent one.
    try:
        path.lstat()
    except FileNotFoundError:
        return True
    return False


def dependencies(repo, name):
    capture = repo / READINESS / name
    manifest_path = capture / "manifest.json"
    if absent(manifest_path):
        return {"missing": [str(manifest_path.relative_to(repo))]}

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    runner = Path(manifest["evidence_dir"])
    parent = repo / FOLLOWUP
    if runner.parent != parent or runner.resolve().parent != parent.resolve():
        raise ValueError(f"{name}: unexpected runner location")

    plan_path = capture / "plan.json"
    plan = {} if absent(plan_path) else json.loads(plan_path.read_text(encoding="utf-8"))
    if not isinstance(plan, dict):
        raise ValueError("expected a capture plan object")
    files = [manifest_path, plan_path, *(capture / log for log in CAPTURE_LOGS)]
    files.extend(runner / log for log in RUNNER_LOGS)
    clicks = plan.get("qa_clicks")
    if clicks:
        files.append(runner / "qa-clicks.txt")
        files.extend(runner / f"picker-qa-{i}.ppm" for i in range(1, len(clicks) + 1))
    return {"runner": str(runner.relative_to(repo)),
            "required": [str(path.relative_to(repo)) for path in files],
            "missing": [str(path.relative_to(repo)) for path in files if absent(path)]}


def certification_inputs():
    """Mirror the subset of oracle_suite.evaluate that reads MCR-03 runner logs."""
    if not __package__:
        sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from analysis.qa_harness import oracle_suite as suite

    for case in (*suite.fun_cases.PREPARED, *suite.GRID):
        yield case, [case + "a"]
        if "repeat-" + case in suite.REPEATS:
            yield "repeat-" + case, [case + "a", case + "b"]
    yield "commands-versus", ["versus-2"]
    yield "p1-substitution", ["versus-lap"]
    yield "computer-lap", ["versus-lap"]
    yield "repeat-computer-lap", ["versus-lap", "versus-lap-repeat"]
    yield "n4-keep", ["keep-a"]
    yield "repeat-n4-keep", ["keep-a", "keep-b"]
    for case in (*suite.CHAMPIONSHIP, suite.CHAMPIONSHIP_DRIVE, suite.CHAMPIONSHIP_FINISH,
                 *suite.LUNAR, *suite.CHAMPIONSHIP_LOCAL, *suite.CHAMPIONSHIP_LEDGER,
                 *suite.CHAMPIONSHIP_LEAGUE):
        yield case, [case, case + "-repeat"]


def inventory(repo, index, *, certification=False):
    tests = {}
    captures = {}
    for line in index.splitlines():
        test, *names = line.split("\t")
        if not names or test in tests:
            raise ValueError(f"invalid capture declaration for {test}")
        tests[test] = names
    if certification:
        tests.update(("oracle-suite/" + case, inputs) for case, inputs in certification_inputs())
    for names in tests.values():
        for name in names:
            if not name or Path(name).name != name or name == "..":
                raise ValueError("expected a capture directory name")
            if name in captures:
                continue
            try:
                captures[name] = dependencies(repo, name)
            except (OSError, KeyError, TypeError, ValueError) as error:
                # Broken private metadata must neither disable the validator
                # nor make unrelated targets impossible to configure.
                captures[name] = {"missing": [], "error": str(error)}
    unavailable = [test for test, names in tests.items() if any(captures[n]["missing"] for n in names)]
    return {"tests": tests, "captures": captures, "unavailable": unavailable}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("index", type=Path, help="oracle-captures.tsv from CMake")
    parser.add_argument("--with-certification", action="store_true",
                        help="also index the certification cases that use these runner logs")
    parser.add_argument("--output", type=Path, help="write the inventory and print only names with missing inputs")
    parser.add_argument("--check", action="store_true", help="exit 1 for missing files, 2 for invalid metadata")
    args = parser.parse_args()
    report = inventory(Path(__file__).resolve().parents[2], args.index.read_text(encoding="utf-8"),
                       certification=args.with_certification)
    data = json.dumps(report, indent=2) + "\n"
    if args.output:
        args.output.write_text(data, encoding="utf-8")
        for test in report["unavailable"]:
            print(test)
    else:
        print(data, end="")
    errors = {name: row["error"] for name, row in report["captures"].items() if "error" in row}
    for name, error in errors.items():
        print(f"Cannot index runner logs for {name}: {error}", file=sys.stderr)
    if args.check and errors:
        return 2
    return int(args.check and bool(report["unavailable"]))


if __name__ == "__main__":
    raise SystemExit(main())

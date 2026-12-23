"""Reproducible native application matrix. Every row gets a new private network."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import subprocess
import sys

from .lan_arena import UNSCORED
from .lan_windows import OUTPUT, ROOT


def cases(group):
    if group == "versus":
        yield "first", "--case versus --offline"
        yield "swap", "--case versus --swap --network lan --degraded"
        yield "one-cpu", "--case versus --network lan --computers 1"
        yield "mixed", "--case versus --network lan --course 1 --computers 6"
    elif group == "seats":
        yield "lobby", "--case lobby --network lan"
        yield "split", "--case grid --seats 21 --network lan --course 1 --computers 5"
        yield "eight", "--case grid --seats 44 --network lan --degraded"
        yield "three", "--case grid --seats 212 --course 1 --computers 3"
    elif group == "fun":
        for route in ("death", "capture", "keep"):
            for limit in ("score", "minutes"):
                extra = " --network lan" if limit == "score" else ""
                if route == "keep" and limit == "score":
                    extra += " --degraded"
                yield f"{route}-{limit}", f"--case fun --route {route} --limit {limit}{extra}"
        yield "handoff", "--case fun --route keep --limit minutes --handoff --network lan"
        yield "split", "--case fun --route keep --limit minutes --seats 21 --network lan"
    elif group == "championship":
        yield "first", "--case championship --network lan"
        yield "swap", "--case championship --swap --network lan --degraded"
        yield "eight", "--case championship --network lan --seats 44"
        yield "three", "--case championship --seats 212"
        yield "loss", "--case loss --fast --network lan --offline"
    elif group == "admission":
        yield "overflow", "--case admission --seats 441"
        yield "compaction", "--case admission --seats 422"
    elif group == "faults":
        yield "host", "--case faults --host-faults all --fps 60 --network lan --degraded"
        yield "guest", "--case faults --guest-faults all --fps 60 --network lan --degraded"
        # Eight cars fill the list of 4000 skid marks, which draws from the
        # race's random stream from then on. Guesses must not touch it.
        cuts = ",".join(f"network@{tick}:1500" for tick in range(700, 4000, 600))
        yield "marks", f"--case faults --computers 6 --guest-faults {cuts} --fps 60 --network lan"
    elif group == "recovery":
        for phase in ("lobby", "garage", "loading", "race", "settlement"):
            for actor in ("guest", "host"):
                for fault in ("leave", "kill", "hang", "kick"):
                    if fault == "kick" and (actor != "guest" or phase not in ("lobby", "race")):
                        continue
                    seats = "12" if actor == "guest" else "21"
                    yield f"{phase}-{actor}-{fault}", (
                        f"--case recovery --network lan --seats {seats} --at {phase} "
                        f"--actor {actor} --fault {fault} --fast")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("group", choices=["versus", "seats", "admission", "recovery", "fun", "championship",
                                          "faults"])
    parser.add_argument("--exe", type=Path)
    parser.add_argument("--guest-exe", type=Path)
    parser.add_argument("--only", nargs="+", help="run selected rows for diagnosis")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    rows = dict(cases(args.group))
    if args.only and not set(args.only) <= rows.keys():
        parser.error(f"unknown row, choose from {', '.join(rows)}")
    if args.list:
        for name, options in rows.items():
            print(name, options)
        return
    dest = OUTPUT / (datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")+"-suite-"+args.group)
    dest.mkdir(parents=True)
    print(dest, flush=True)
    extra = []
    if args.exe:
        extra += ["--exe", str(args.exe.resolve())]
    if args.guest_exe:
        extra += ["--guest-exe", str(args.guest_exe.resolve())]
    report = dict(group=args.group, selected=args.only, passed=False, rows={})
    for name, options in rows.items():
        if args.only and name not in args.only:
            continue
        cmd = [sys.executable, "-m", "analysis.qa_harness.lan_application", *options.split(), *extra]
        log = dest / (name + ".log")
        print("Running", name, flush=True)
        attempts = []
        while True:
            with log.open("w") as output:
                # All display and network operations have bounded waits. Let the
                # supervisor reap its isolated workers on an assertion failure.
                result = subprocess.run(cmd, cwd=ROOT, stdout=output, stderr=subprocess.STDOUT)
            lines = log.read_text().splitlines()
            # The scripted drivers steer in real time. One may not bring the
            # flag home within the minute, and then there is no score to check.
            if len(attempts) == 2 or not lines or lines[-1] != f"RuntimeError: {UNSCORED}":
                break
            print(name, "nobody scored, playing again", flush=True)
            attempts.append(next((Path(s).name for s in lines if s.startswith(str(OUTPUT) + "/")), None))
        folder = next((Path(s) for s in lines if s.startswith(str(OUTPUT) + "/")), None)
        row = dict(command=cmd, exit=result.returncode, passed=False, unscored=attempts)
        if folder and folder.parent == OUTPUT:
            row["run"] = folder.name
            manifest = folder / "manifest.json"
            if result.returncode == 0 and manifest.exists():
                info = json.loads(manifest.read_text())
                row.update(passed=info["status"] == "PASS", run=folder.name, tree=info["tree"],
                           sha256=info["sha256"], quit_ms=info["quit_ms"], transport=info["transport"])
                if "recovery" in info:
                    row["detection_ms"] = info["recovery"]["detection_ms"]
        report["rows"][name] = row
        if not row["passed"]:
            print("\n".join(lines[-8:]), flush=True)
        print(name, "PASS" if row["passed"] else "FAIL", flush=True)
        (dest / "suite.json").write_text(json.dumps(report, indent=2)+"\n")
    report["passed"] = bool(report["rows"]) and all(r["passed"] for r in report["rows"].values())
    builds = {json.dumps((row.get("tree"), row.get("sha256")), sort_keys=True)
              for row in report["rows"].values()}
    report["same_builds"] = len(builds) == 1
    report["complete"] = (report["passed"] and not args.only and report["same_builds"]
                          and report["rows"].keys() == rows.keys())
    (dest / "suite.json").write_text(json.dumps(report, indent=2)+"\n")
    return 0 if report["complete" if not args.only else "passed"] else 1


if __name__ == "__main__":
    sys.exit(main())

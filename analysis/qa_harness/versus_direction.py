"""Compare the per-driver direction latch and signed warning count after motion."""
import argparse
import json
from pathlib import Path
import subprocess

from . import versus_capture as capture, versus_replay as replay
from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import digest, require
from .state_oracle import Field, Sample, compare

CASES = ("versus-direction", "versus-forward")
SCHEMA = "mcr.versus-direction.v1"
WARNING = tuple(Field(f"p{i}.{key}", key, source, kind, entity=f"vehicle[{i}]")
                for i in range(2) for key, source, kind in (
                    ("ticks", "car+0xa18", "i32"),
                    ("eligible", "0x43d731 (derived)", "u8")))
FIELDS = (*replay.FIELDS, *WARNING)


def reference(frames):
    # Skip setup (-2). A comparison of eligibility does not test blink or pixels.
    for row, frame in zip(replay.original(frames), frames, strict=True):
        if row.tick == -2:
            continue
        for i in range(2):
            rate = frame.car(i, 0x8b8)
            require(rate == 120, "unexpected coordinator rate")
            count = frame.car(i, 0xa18)
            row.values[f"p{i}.ticks"] = count
            row.values[f"p{i}.eligible"] = int(count > 2 * rate)
        yield Sample(row.tick, row.values)


def native_rows(output, end):
    rows = iter(line.split(",") for line in output.splitlines()
                if line.startswith("W,") or line.split(",", 1)[0].lstrip("-").isdigit())
    for tick in range(-2, end + 1):
        values = {}
        if tick >= -1:
            warning = next(rows, [])
            require(warning[:2] == ["W", str(tick)], f"missing warning at {tick}")
            values.update((f.name, int(raw)) for f, raw in zip(WARNING, warning[2:], strict=True))
        for i in range(2):
            row = next(rows, [])
            require(row[:2] == [str(tick), str(i)], f"missing driver at {tick}/{i}")
            for key, raw in zip(replay.KEYS, row[2:], strict=True):
                kind = replay.SOURCES[key][0]
                values[f"p{i}.{key}"] = float(raw) if kind.startswith("f") else int(raw)
        if tick >= -1:
            yield Sample(tick, values)
    require(next(rows, None) is None, "extra checkpoints")


def check(case, root, second, native, dat):
    verify_dat(dat)
    repeat = replay.repeat(root, second, name=case)
    _, frames, _, controls = capture.load(case, root)
    _, other, _, _ = capture.load(case, second)
    expected = list(reference(frames))
    size = len(expected)
    strict = compare(FIELDS, expected, reference(other), start=-1, expected=size, strict=True)
    first = next((r for r in expected if r.values["p0.eligible"]), None)
    require(not any(r.values["p1.eligible"] for r in expected), "unexpected P1 warning")
    if case == "versus-direction":
        require(first is not None and first.values["p0.ticks"] == 241, "missing P0 warning")
    else:
        turn = expected[922 + 1].values
        require(first is None and turn["p0.checkpoint"] == 1 and turn["p0.crossing_flag"]
                and turn["p0.vx"] > 1.9, "missing forward checkpoint turn")
    end = size - 2
    request = f"{end}\n0 0\n" + "".join(f"{s} {t}\n" for s, t, _ in controls)
    producer = digest(native)
    result = subprocess.run([native.resolve(), dat.resolve(), "--direction"], text=True,
                            input=request, capture_output=True, timeout=90, check=True)
    require(producer == digest(native), "producer changed")
    live = compare(FIELDS, expected, native_rows(result.stdout, end),
                   start=-1, expected=size, strict=False)
    return dict(schema=SCHEMA, scenario=case, producer_sha256=producer,
                first_warning=first.tick if first else None, original_repeat=repeat, direction_repeat=strict,
                live=live, status="PASS" if all(r["status"] == "PASS"
                for r in (repeat, strict, live)) else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=CASES)
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_replay"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--local", action="store_true")
    args = parser.parse_args()
    root = capture.DIRECTORY / args.case
    second = capture.DIRECTORY / (args.case + "-repeat")
    if args.local and not all(p.exists() for p in (root, second, args.dat)):
        print("Missing local Versus direction capture, repeat or DAT")
        return 77
    report = check(args.case, root, second, args.native, args.dat)
    print(json.dumps(report, indent=2))
    return 0 if report["status"] == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())

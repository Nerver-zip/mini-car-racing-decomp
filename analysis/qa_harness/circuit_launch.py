"""Shared coordinator capture admission and eight-car circuit replay projection."""
import subprocess

from . import fun_capture as fc, race_commands
from .state_oracle import Field, Sample
from .versus_replay import SOURCES
from .telemetry import mask_to_original_input
from .versus_grid import controller_samples


def opening_frames(io, end, streams, course):
    state = dict(line.split("=", 1) for line in (io / "step_state.txt").read_text().splitlines()
                 if "=" in line)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == course and
               int(state["CALL_SEQ"]) == end + 10, "incomplete full-grid launch")
    inputs = [[0, 0, 0] for _ in range(end+1)]
    for driver, spans in enumerate(streams):
        for start, stop, mask in spans:
            for tick in range(start, min(end+1, stop)):
                inputs[tick][driver] = mask
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, dict(end=end, world=course, roster=range(8)), inputs, mode=0))
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    fc.require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == 10000 and
               all(r[3] != 0 for r, _ in draws[1:]), "unexpected seed")
    # The final render may follow the last post-motion publication.
    published = frames[-1].draws
    fc.require(all(event[1:5] == (3, frames[-1].tick, 2, 0x40bfda)
                   for event, _ in draws[published:]), "unexpected trailing RNG draws")
    fc.verify_checkpoints(frames, draws[:published], presentation_sites=(0x40bfda,))
    return frames, inputs


def decode_launch(io, end, spans, difficulty, course=0, *, applied_inputs=None, additional=()):
    streams = (spans, *additional)
    frames, inputs = opening_frames(io, end, streams, course)
    controls = [[mask_to_original_input(row[i]) for row in inputs] for i in range(len(streams))]
    decisions = race_commands.decode_grid((io / "commands.bin").read_bytes(), end, frames, controls[0],
                                          additional_controls=controls[1:], players=8, controller=(io / "controller.bin").read_bytes())
    snapshots, applied = controller_samples(decisions, difficulty)
    if applied_inputs is not None:
        applied_inputs.update(applied)
    return frames, snapshots


COLUMNS = dict(x="x", y="y", z="z", vx="vx", vy="vy", yaw="yaw",
               checkpoint="cp", laps="lap", crossing_flag="flag", ticks="count")
LAYOUT = {**SOURCES, "ticks": ("i32", 0xa18)}
FIELDS = tuple(Field(f"p{i}.{k}", k, f"car+{offset:#x}", kind,
                     1e-6 if kind == "f64" else 0, f"vehicle[{i}]")
               for i in range(8) for k in COLUMNS for kind, offset in [LAYOUT[k]])


def reference(frames):
    for tick, frame in enumerate(frames[2:]):
        yield Sample(tick, {f"p{i}.{k}": frame.car(i, offset, fc.FORMATS[kind])
                            for i in range(8) for k in COLUMNS for kind, offset in [LAYOUT[k]]})


def native_rows(native, dat, options, end, spans, setup=None, course=0, *, trace=None):
    result = subprocess.run([native, dat, "--course", str(course), "--sample-direction", str(end), *options],
                            text=True, capture_output=True, timeout=120, check=True)
    if setup is not None:
        header = result.stdout.splitlines()
        if trace is not None:
            trace.extend(header[8:-1])
            header = header[:8] + header[-1:]
        fc.require(len(header) == 9, "missing participant metadata")
        verify_roster(header[:8], setup)
    yield from decode_motion(result.stderr, end, spans, course)


def verify_roster(header, setup, humans=1):
    fc.require(len(header) == 8, "expected eight launch rows")
    for i, line in enumerate(header):
        row = dict(pair.split("=") for pair in line.split())
        expected = dict(driver=i, resource=setup["resources"][i], laps=setup["laps"][i],
                        profile=setup["profiles"][i-humans] if i >= humans else -1)
        fc.require({k: int(v) for k, v in row.items()} == expected,
                   f"different initial setup {row} expected {expected}")


def decode_motion(output, end, spans, course, *, additional=()):
    streams = (spans, *additional)
    lines = iter(output.splitlines())
    for tick in range(end+1):
        values = {}
        for i in range(8):
            row = dict(pair.split("=") for pair in next(lines).split())
            fc.require((int(row["course"]), int(row["tick"]), int(row["driver"])) == (course, tick, i),
                       "grid course or order")
            if i < len(streams):
                keys = next((m for a, b, m in streams[i] if a <= tick < b), 0)
                fc.require(int(row["keys"]) == keys, f"different human {i} input at {tick}")
            row["x"], row["y"], row["z"] = row["xyz"].split(",")
            for key, column in COLUMNS.items():
                parse = float if LAYOUT[key][0] == "f64" else int
                values[f"p{i}.{key}"] = parse(row[column])
        yield Sample(tick, values)
    fc.require(next(lines, None) is None, "extra grid samples")

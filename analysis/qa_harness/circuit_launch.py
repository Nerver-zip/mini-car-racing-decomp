"""Shared coordinator capture admission and eight-car circuit replay projection."""
from dataclasses import dataclass
from hashlib import sha256
import subprocess

from . import cpu_comparison as cpu, fun_capture as fc, race_commands, versus_grid as grid, versus_setup
from .state_oracle import Field, Sample, compare
from .versus_replay import SOURCES
from .telemetry import mask_to_original_input


def expand_keys(end, streams, count):
    inputs = [[0]*count for _ in range(end+1)]
    for driver, spans in enumerate(streams):
        for start, stop, mask in spans:
            for tick in range(start, min(end+1, stop)):
                inputs[tick][driver] = mask
    return inputs


def opening_frames(io, end, streams, course):
    state = dict(line.split("=", 1) for line in (io / "step_state.txt").read_text().splitlines()
                 if "=" in line)
    fc.require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == course and
               int(state["CALL_SEQ"]) == end + 10, "incomplete full-grid launch")
    inputs = expand_keys(end, streams, 3)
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


@dataclass(frozen=True)
class ControllerTrace:
    snapshots: dict
    applied: dict
    commands: str


def replay_commands(decisions, end, humans):
    """Only the sampled latch and contact side effect cross into the replay."""
    slots = grid.cpu_rows(humans)
    fc.require(list(decisions) == list(slots) and
               all(len(rows) == end+2 for rows in decisions.values()), "invalid CPU stream extent")
    lines = []
    for tick in range(-1, end+1):
        for who in slots:
            decision = decisions[who][tick+1]
            fc.require(decision.tick == tick, "misordered CPU command")
            c = decision.command
            lines.append(f"{tick} {who} {c.steering} {c.throttle} {c.buttons} {int(c.clear_contact)}\n")
    return "".join(lines)


def decode_launch(io, end, spans, difficulty, course=0, *, additional=(), channels=None):
    streams = (spans, *additional)
    frames, inputs = opening_frames(io, end, channels or streams, course)
    if channels is not None:
        inputs = expand_keys(end, streams, len(streams))
    controls = [[mask_to_original_input(row[i]) for row in inputs] for i in range(len(streams))]
    decisions = race_commands.decode_grid((io / "commands.bin").read_bytes(), end, frames, controls[0],
                                          additional_controls=controls[1:], players=8, controller=(io / "controller.bin").read_bytes())
    snapshots, applied = grid.controller_samples(decisions, difficulty)
    return frames, ControllerTrace(snapshots, applied, replay_commands(decisions, end, len(streams)))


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


def native_rows(native, dat, options, end, spans, setup=None, course=0, *, trace=None,
                additional=(), commands=None):
    result = subprocess.run([native, dat, "--course", str(course), "--sample-direction", str(end), *options],
                            input=commands, text=True, capture_output=True, timeout=120, check=True)
    if setup is not None:
        header = result.stdout.splitlines()
        # --local-season stops after its first probe. The standalone
        # course probe also prints one human-readable result line.
        if "--local-season" not in options:
            fc.require(header and header[-1].startswith("course="), "missing course summary")
            header.pop()
        if trace is not None:
            trace.extend(header[8:])
            header = header[:8]
        verify_roster(header, setup, humans=1+len(additional))
    yield from decode_motion(result.stderr, end, spans, course, additional=additional)


PARAMETERS = (*range(0x110, 0x148, 4), 0x1ac, 0x1b8)


def profile_words(line, expected_row):
    tag, row, *words = line.split(",")
    fc.require(tag == "V" and int(row) == expected_row, "missing or reordered CPU profile")
    values = tuple(map(int, words))
    fc.require(len(values) == len(PARAMETERS) and all(0 <= v <= 0xffffffff for v in values),
               "invalid CPU parameter block")
    return values


def compare_parameters(lines, snapshots, humans):
    """Compare the initialized profile and difficulty-adjusted words as raw bits."""
    expected, actual, fields = {}, {}, []
    for line, slot in zip(lines, grid.cpu_rows(humans), strict=True):
        before = snapshots[slot, 1, 0][0]
        for offset, value in zip(PARAMETERS, profile_words(line, slot), strict=True):
            name = f"cpu{slot}.parameter_{offset:x}"
            fields.append(Field(name, "profile", f"controller+{offset:#x}", "u32", 0., f"CPU{slot}"))
            expected[name] = grid.unpack(before, offset, "I")
            actual[name] = value
    return compare(tuple(fields), [Sample(-1, expected)], [Sample(-1, actual)],
                   expected=1, start=-1, strict=True)


def compare_launch(root, native, dat, options, course, channels, setup, first, second, original, repeat):
    """Separate vehicle integration under original commands from live AI errors."""
    humans = len(channels)
    end = len(first) - 3
    fc.require(original.commands == repeat.commands, "changed recorded CPU commands")
    reports = dict(original_repeat=compare(FIELDS, reference(first), reference(second),
                                           expected=end+1, strict=True))

    def run(mode, **kwargs):
        rows = native_rows(native, dat, [*options, mode], end, channels[0], setup, course,
                           additional=channels[1:], **kwargs)
        return compare(FIELDS, reference(first), rows, expected=end+1, strict=False)

    reports["recorded"] = run("--replay-cpus", commands=original.commands)
    reports["recorded"]["commands_sha256"] = sha256(original.commands.encode("ascii")).hexdigest()
    lines = []
    reports["live"] = run("--trace-cpus", trace=lines)
    objects = [line for line in lines if line.startswith(("W,", "G,"))]
    profiles = [line for line in lines if line.startswith("V,")]
    output = "\n".join(line for line in lines if not line.startswith(("W,", "G,", "V,")))
    observations, _, decisions, draws, roster, _, equipment, *_ = grid.parse_live(output, humans=humans)
    reports["setup"] = versus_setup.compare_setup(root, draws)
    reports["repeat_setup"] = versus_setup.compare_setup(root.with_name(root.name + "-repeat"), draws)
    models = [row[1] for row in roster.values()]
    paints = [row[2] for row in roster.values()]
    fields = grid.GRID_EQUIPMENT
    observed = list(cpu.equipment_samples(first, fields))
    reports["equipment"] = compare(fields, observed, equipment, start=-2, expected=len(first), strict=True)
    reports["repeat_equipment"] = compare(fields, observed, cpu.equipment_samples(second, fields),
                                          start=-2, expected=len(first), strict=True)
    for prefix, frames, trace in (("", first, original), ("repeat_", second, repeat)):
        reports[prefix+"roster"] = grid.compare_live_roster(
            roster, frames, trace.snapshots, models, paints, humans=humans)
        reports[prefix+"parameters"] = compare_parameters(profiles, trace.snapshots, humans)
        stream, *_ = grid.build_shadow_input(frames, trace.snapshots, humans=humans)
        reports[prefix+"observations"] = grid.live_observation_comparison(
            stream, observations, end, humans=humans)
        decision, controls, targets, *_ = grid.compare_shadow(
            decisions, trace.snapshots, trace.applied, end, humans=humans)
        reports[prefix+"decision"] = decision
        reports[prefix+"controls"] = controls
        reports[prefix+"targets"] = targets
    return reports, objects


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

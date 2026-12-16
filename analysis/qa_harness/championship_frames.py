"""Register desktop Championship renders against independent original repeats."""
from __future__ import annotations

from hashlib import sha256
import json
import csv
import re
import subprocess
import tempfile
from pathlib import Path

from . import championship_local as local
from .fun_capture import digest, require


PREVIEW = Path("build/dev/mcr_frontend_preview_states")
TEMPLATES = {
    "results": ("frontend-postrace-results", "results"),
    "rating": ("frontend-postrace-rating", "rating"),
    "promotion": ("frontend-postrace-new-league", "new_league"),
    "out": ("frontend-postrace-rating", "not_qualified"),
    "menu": ("frontend-edges-gamemenu-bind", "w05"),
}


def ticks(name):
    # The first Easy pair predates explicit CAPTURE requests. Only its
    # terminal batch frame survives. Keep those original runs admissible.
    return (489,) if name == local.NAME else (0, 360, 480)


def packed_inputs(name):
    return pack_channels(local.keyboard_channels(name))


def pack_channels(channels):
    """Primary mask and high bytes for the shim's P1KEY and P2KEY maps."""
    for shift, spans in zip((0, 16, 24), channels):
        for start, stop, mask in spans:
            yield start, stop, mask << shift


def setup(out: Path, difficulty: str, count: int, profile: bytes):
    name = next(k for k, v in local.CASES.items() if v == (difficulty, count))
    root = local.capture.DIRECTORY / local.run_name(name)
    ids = []
    for path in (root, root.with_name(root.name + "-repeat")):
        run = local.observe(path, name)[0]
        manifest = json.loads((path / "plan.json").read_text())
        require(manifest["profile_sha256"] == sha256(profile).hexdigest(),
                "reference controls or driver setup changed")
        ids.append(run)
    require(ids[0] != ids[1], "expected independent original runs")
    return replay_setup(out, name, ids, profile, local.keyboard_channels(name), count, ticks(name))


def ledger_setup(out, difficulty, players, profile, native, dat, *, control="standard"):
    from . import championship_ledger as ledger
    seed = {"standard": 10000, "events": 10000, "contention": ledger.CONTENTION_SEED,
            "holdout": ledger.HOLDOUT_SEED}[control]
    name = ledger.case_name(difficulty, players, seed=seed, events=control == "events")
    root = local.capture.DIRECTORY / name
    replay = ledger.replay_case(name, native, dat, None)
    _, streams, _, _ = replay
    ids = []
    for path in (root, root.with_name(name + "-repeat")):
        manifest, io = local.capture.validate_observation(
            name, path, lambda _, shim: ledger.plan(name, shim, replay), ledger.CHANNELS)
        require((io / "audio_events.txt").is_file(), "missing original event channel")
        ids.append(Path(manifest["evidence_dir"]).name)
    require(ids[0] != ids[1], "missing independent finish")
    contract, config = ledger.plan(name, digest(local.capture.SHIM_DLL), replay)
    require(contract["profile_sha256"] == sha256(profile).hexdigest(), "different desktop bindings")
    samples = tuple(int(x) for x in re.findall(r"^CAPTURE=(\d+)$", config, re.M))
    humans = max(1, players)
    channels = local.encode_streams(streams, contract["first_end"])
    env, report = replay_setup(out, name, ids, profile, channels, humans, samples, seed=seed)
    report.update(first_end=contract["first_end"], second_end=contract["second_end"])
    env.update(MCR_QA_RENDER_ONLY_CAPTURE_TICKS="1",
               MCR_QA_VERSUS_LOG="1", MCR_QA_VERSUS_COSMETICS="1",
               MCR_AUDIO_EVENT_LOG=str(out / "audio.csv"), MCR_AUDIO_LOOP_LOG=str(out / "loops.csv"))
    return env, report


def replay_setup(out, name, ids, profile, channels, count, samples, *, seed=10000):
    script = out / "input.txt"
    script.write_text("".join(f"{a} {b} {m}\n" for a, b, m in pack_channels(channels)))
    env = dict(MCR_QA_VERSUS_SEED=str(seed), MCR_QA_INPUT_SCRIPT=str(script),
               MCR_QA_RACE_CAPTURE_DIR=str(out), MCR_QA_VERSUS_STRIDE20="1",
               MCR_QA_RACE_CAPTURE_TICKS=",".join(f"1:{t}" for t in samples))
    return env, dict(schema="mcr.championship-frames.v1", case=name, runs=ids,
                     profile_sha256=sha256(profile).hexdigest(), input_sha256=digest(script),
                     seats=count, samples=samples,
                     native_flags=env, policy="RGB565, same coordinates, no masks", frames=[])


def regions(count):
    yield "screen", (0, 0, 640, 480)
    for seat in range(count):
        compact = count > 2
        right = compact and seat % 2 == 1
        upper = count > 1 and seat < (2 if compact else 1)
        x = 320 if right else 0
        y = 20 if upper else 240 if count > 1 else 0
        w = 320 if compact else 640
        yield f"p{seat}.world", (x, y, w, 220 if count > 1 else 460)
        yield f"p{seat}.status", (x, 0 if upper else 460, w, 20)
        if count > 1:
            row = 22 if upper else 440 if compact else 418
            yield f"p{seat}.counters", (520 if right else 0, row,
                                        120 if compact else 200, 20 if compact else 40)
            yield f"p{seat}.name", (x + w//2 - 32, 120 if upper else 360, 64, 20)
    left, top = ((0, 0), (10, 163), (403, 283), (243, 163))[count - 1]
    yield "map", (left, top, 155, 155)


def rgb565(path, *, desktop=False):
    """Private X11 captures include the desktop. The game starts at (0, 0)."""
    import numpy as np
    from PIL import Image

    with Image.open(path) as image:
        if desktop:
            require(image.width >= 640 and image.height >= 480, f"truncated panel {path}")
            image = image.crop((0, 0, 640, 480))
        require(image.size == (640, 480), f"unexpected dimensions in {path}")
        rgb = np.asarray(image.convert("RGB"), dtype=np.uint16)
    return (rgb[:, :, 0] >> 3 << 11) | (rgb[:, :, 1] >> 2 << 5) | (rgb[:, :, 2] >> 3)


def frame_regions(original, native, count):
    import numpy as np

    mismatch = rgb565(original) != rgb565(native)
    crops = {}
    for name, (x, y, w, h) in regions(count):
        sample = mismatch[y:y+h, x:x+w]
        failures = np.argwhere(sample)
        first = [int(failures[0, 1]) + x, int(failures[0, 0]) + y] if len(failures) else None
        crops[name] = dict(xywh=[x, y, w, h], pixels=int(sample.size),
                           mismatch=len(failures), first_xy=first)
    return crops


def compare_frames(out: Path, report: dict):
    root = local.capture.DIRECTORY / local.run_name(report["case"])
    count = report["seats"]
    for tick in report["samples"]:
        frame = Path("qa-io/frames_full") / f"frame_full_{tick:06d}.ppm"
        # The original indexes frames by tick only. The second launch
        # replaces each requested frame through its final tick inclusive.
        race = 2 if tick <= report.get("second_end", -1) else 1
        directory = out / "first" if race == 1 and "second_end" in report else out
        native = directory / f"race{race}_{tick}.ppm"
        original = root / frame
        require(digest(original) == digest(root.with_name(root.name + "-repeat") / frame),
                f"original image repeat differs at {tick}")
        crops = frame_regions(original, native, count)
        report["frames"].append(dict(race=race, tick=tick, original_sha256=digest(original),
                                     native_sha256=digest(native), regions=crops))
        print(f"{root.name} tick {tick} RGB565 mismatches {crops['screen']['mismatch']}/307200")
    failures = [frame["tick"] for frame in report["frames"] if frame["regions"]["screen"]["mismatch"]]
    report["status"] = "DIVERGED" if failures else "PASS"
    (out / "frames.json").write_text(json.dumps(report, indent=2) + "\n")
    require(not failures, f"RGB565 frame mismatch at ticks {failures}")


TABLE = (0, 95, 640, 356)


def pointer_tiles(preview, dat, panels):
    """Render all DAT 139 phases on independent, pointer-free template captures."""
    import numpy as np
    from .drive_oracle import verify_dat

    verify_dat(dat)
    backgrounds = []
    with tempfile.TemporaryDirectory() as temp:
        source, target = (Path(temp) / name for name in ("under", "over"))
        with source.open("wb") as output:
            for path, (x, y) in panels:
                require(0 <= x < 640 and 0 <= y < 480, "pointer outside panel")
                panel = rgb565(path)
                tile = panel[y:y+32, x:x+32].astype("<u2")
                backgrounds.append(tile)
                # A dismissal at y=457 leaves only 23 visible rows. Supply a
                # full tile to the compositor, then compare every visible pixel.
                height, width = tile.shape
                # The clipped x86 path blends against column zero.
                output.write(np.array([x, y], dtype="<u2").tobytes())
                output.write(np.pad(panel[y:y+32, 0], (0, 32-height)).astype("<u2").tobytes())
                output.write(np.pad(tile, ((0, 32-height), (0, 32-width))).tobytes())
        subprocess.run([preview, "pointer", dat, target, source], check=True, timeout=60)
        require(target.stat().st_size == len(panels)*16*32*32*2,
                "incomplete pointer phases, rebuild mcr_frontend_preview_states")
        phases = np.fromfile(target, dtype="<u2").reshape(len(panels), 16, 32, 32)
    return [(tile, bank[:, :tile.shape[0], :tile.shape[1]])
            for tile, bank in zip(backgrounds, phases, strict=True)]


def template_path(folder, panel):
    from analysis.scripts.mcr_frontend_parity import find_native

    scenario, capture_name = TEMPLATES[panel]
    path = Path(__file__).parent / "scenarios" / f"{scenario}.json"
    template = find_native(folder, scenario, capture_name, json.loads(path.read_text()))
    require(template is not None, f"run the {scenario} frontend scenario first")
    return template


def pointer_templates(keys, preview, dat, templates):
    # Only static controls under the pointer come from these clean canvases.
    files = {key: (template_path(templates, key[0]), key[1]) for key in dict.fromkeys(keys)}
    tiles = dict(zip(files, pointer_tiles(preview, dat, list(files.values())), strict=True))
    hashes = {key: digest(path) for key, (path, _) in files.items()}
    return tiles, hashes


def pointer_comparison(original, native, mouse, phases):
    """Only the pointer phase may vary. A capture can also fall between redraws."""
    import numpy as np

    x, y = mouse
    target = original[y:y+32, x:x+32]
    background = native[y:y+32, x:x+32]
    require(x >= 0 and y >= 0 and target.size and target.shape == background.shape
            and phases.shape == (16, *target.shape), "bad pointer sample")
    outside = int(np.count_nonzero(original != native) - np.count_nonzero(target != background))
    errors = [int(np.count_nonzero(target != background))]
    errors.extend(np.count_nonzero(phases != target, axis=(1, 2)).tolist())
    best = errors.index(min(errors))
    return dict(xy=list(mouse), phase=best-1 if best else None,
                outside=outside, residual=outside+errors[best])


PREVIEW_BOX = (332, 93, 588, 221)
MENU_BOXES = {"accounts": (67, 107, 264, 198), "name": (467, 47, 627, 75),
              "preview": PREVIEW_BOX}


def course_phases(preview, dat, race):
    """All forward and reverse animation states for one expected course."""
    import numpy as np

    with tempfile.TemporaryDirectory() as temp:
        target = Path(temp) / "course"
        subprocess.run([preview, "championship", dat, target, str(race)], check=True, timeout=60)
        require(target.stat().st_size == 256*128*256*2, "incomplete course animation")
        return np.fromfile(target, dtype="<u2").reshape(256, 128, 256)


def course_comparison(image, phases):
    """Match one rendered phase against the entire preview without a pixel mask."""
    import numpy as np

    x1, y1, x2, y2 = PREVIEW_BOX
    target = image[y1:y2, x1:x2]
    require(target.shape == (128, 256) and phases.shape == (256, *target.shape),
            "bad course preview")
    errors = np.count_nonzero(phases != target, axis=(1, 2))
    best = int(errors.argmin())
    return dict(phase=2*(best % 128), reverse=best >= 128, residual=int(errors[best]),
                exact_states=int(np.count_nonzero(errors == 0)))


def panel_comparison(paths, boxes, *, pointer=None, course=None):
    """Retain all raw pairwise totals, even when timing changes animated regions."""
    import numpy as np

    a, b, native = (rgb565(path, desktop=i < 2) for i, path in enumerate(paths))
    item = dict(hashes=[digest(p) for p in paths], regions={})
    captures = {"primary": a, "repeat": b, "native": native}
    errors = {"repeat": a != b, "primary_native": a != native, "repeat_native": b != native}
    for name, box in dict(full=(0, 0, 640, 480), **boxes).items():
        x1, y1, x2, y2 = box
        differences = {key: int(np.count_nonzero(diff[y1:y2, x1:x2])) for key, diff in errors.items()}
        item["regions"][name] = dict(box=box, rgb565_differences=differences)
    if course is not None:
        item["preview"] = {key: course_comparison(image, course)
                           for key, image in captures.items()}
    if pointer is not None:
        # The desktop PNG can itself contain a cursor. Fit all three
        # independently. No pixels from either original enter the reference.
        (x, y), (background, phases) = pointer
        base = native.copy()
        # The driver name can extend into the transparent top of the tile.
        # Keep the live panel there and compare it directly across captures.
        # Use the clean template only where DAT 139 changes a pixel.
        tile = np.s_[y:y+32, x:x+32]
        unchanged = (np.all(phases == background, axis=0)
                     & (a[tile] == native[tile]) & (b[tile] == native[tile]))
        base[tile] = np.where(unchanged, native[tile], background)
        phases = np.where(unchanged, native[tile], phases)
        item["pointer"] = {}
        for key, image in captures.items():
            if course is not None:
                # Draw the best complete preview before comparing everything
                # outside the cursor. A single wrong preview pixel still fails.
                fit = item["preview"][key]
                state = 128*fit["reverse"] + fit["phase"]//2
                left, top, right, bottom = PREVIEW_BOX
                base[top:bottom, left:right] = course[state]
            item["pointer"][key] = pointer_comparison(image, base, (x, y), phases)
    return item


def panel_errors(item):
    """The course and cursor can each animate. Static regions must agree exactly."""
    errors = [key for key, region in item["regions"].items()
              if key not in ("full", "preview") and any(region["rgb565_differences"].values())]
    if "preview" in item["regions"]:
        require("preview" in item, "course preview states missing")
    for animation in ("preview", "pointer"):
        if any(fit["residual"] for fit in item.get(animation, {}).values()):
            errors.append(animation)
    return errors


def ledger_panel_schedule(actions, seats):
    """The original runner captures each panel before moving to the next click."""
    first = next((i for i, row in enumerate(actions) if row[0] == "circuit_settlement.bin"), None)
    # Each seat presses Start. The two-race desktop captures only the first
    # driver's next menu. Full-season desktops capture each one separately.
    require(first and 1 <= seats <= 4 and [row[0] for row in actions[first:]] ==
            ["circuit_settlement.bin", "circuit_rating.bin"] + ["menu"] * seats, "unexpected ledger panels")
    return [(i+1, (kind, tuple(actions[i-1][-2:]))) for i, kind in
            enumerate(("results", "rating", "menu"), first)]


def compare_panels(out, report, *, preview, dat, templates=None):
    """Check the table and preview crops, or all pixels with supplied pointer templates."""
    from . import championship_ledger as ledger

    name = report["case"]
    _, players = ledger.CASES[name]
    root = local.capture.DIRECTORY / name
    prefix = f"local{players}" if players else "single"
    originals = [local.capture.observation_metadata(r) for r in (root, root.with_name(name+"-repeat"))]
    runs = [Path(m["evidence_dir"]) for m, _ in originals]
    plan = originals[0][1]
    require(runs[0].resolve() != runs[1].resolve() and report["runs"] == [r.name for r in runs]
            and plan == originals[1][1] and plan["schema"] == ledger.SCHEMA
            and report["seats"] == max(1, players)
            and all(report[key] == plan[key] for key in ("profile_sha256", "first_end", "second_end"))
            and report["input_sha256"] == digest(out / "input.txt"), "unmatched ledger panel inputs")
    schedule = ledger_panel_schedule(plan["qa_clicks"], report["seats"])
    if templates is not None:
        tiles, hashes = pointer_templates((key for _, key in schedule), preview, dat, templates)
    panels = {"race_results": {"table": TABLE}, "overall_rating": {"table": TABLE},
              "game_menu_race2": MENU_BOXES}
    results, failures = {}, []
    for (panel, boxes), (index, key) in zip(panels.items(), schedule, strict=True):
        paths = [p / f"picker-qa-{index}.ppm" for p in runs] + [out / f"{prefix}_{panel}.png"]
        # All three screenshots could show the same stale course. Require A2.
        course = course_phases(preview, dat, 2) if "preview" in boxes else None
        pointer = None if templates is None else (key[1], tiles[key])
        item = panel_comparison(paths, boxes, course=course, pointer=pointer)
        if templates is not None:
            item["template_sha256"] = hashes[key]
        failures.extend(f"{panel}.{key}" for key in panel_errors(item))
        results[panel] = item
    return dict(case=name, scope="regions" if templates is None else "full",
                panels=results, static_failures=failures)


def compare_cosmetics(out, io, ends):
    from . import circuit_records as records

    data = (io / "circuit_ledger.bin").read_bytes()
    expected_samples = sum(end + 1 for end in ends)
    require(len(data) == records.STRIDE * expected_samples, "incomplete cosmetic reference")
    rows = iter(re.findall(r"^versus_cosmetics (-?\d+) (\d+)$",
                           (out / "process.log").read_text(), re.M))
    first, count, offset = None, 0, 0
    for race, end in enumerate(ends, 1):
        header = next(rows, None)
        require(header and header[0] == "-1", f"missing race {race} initialization")
        for tick in range(end + 1):
            row = next(rows, None)
            require(row and int(row[0]) == tick, f"missing native cosmetics at {race}/{tick}")
            actual = int(row[1])
            expected = records.HEADER.unpack_from(data, offset)[16]
            offset += records.STRIDE
            if actual != expected:
                count += 1
                if first is None:
                    first = dict(race=race, tick=tick, original=expected, native=actual)
    report = dict(samples=expected_samples, mismatches=count, first_difference=first)
    (out / "cosmetics.json").write_text(json.dumps(report, indent=2) + "\n")
    return first


def audio_launches(path):
    """The original appends enqueues across starts. Split at the repeated first lamp."""
    from .fun_audio_compare import LINE
    races = []
    for line in path.read_text().splitlines():
        event = LINE.search(line)
        require(event is not None, "invalid original audio event")
        tick, site, cue = int(event[1]), int(event[2], 16), int(event[3])
        if (tick, site, cue) == (119, 0x4210a9, 360):
            require(not races or races[-1][-1][0] > 480, "unexpected repeated countdown")
            races.append([])
        require(races, "missing initial countdown")
        races[-1].append((tick, cue))
    require(len(races) == 2, "missing next-race audio")
    return races


def audio_report(reference, native):
    from itertools import zip_longest
    require(native, "missing native event log")
    first = next((dict(index=i, original=a, native=b)
                  for i, (a, b) in enumerate(zip_longest(reference, native)) if a != b), None)
    return dict(original=len(reference), native=len(native), first_difference=first,
                status="PASS" if first is None else "DIVERGED",
                by_id={str(cue): dict(original=[t for t, k in reference if k == cue],
                                      native=[t for t, k in native if k == cue])
                       for cue in sorted({k for _, k in reference + native})})


def compare_ledger(out, report, *, preview, dat):
    root = local.capture.DIRECTORY / report["case"]
    reference = audio_launches(root / "qa-io/audio_events.txt")
    repeat = audio_launches(root.with_name(root.name + "-repeat") / "qa-io/audio_events.txt")
    require(reference == repeat, "different original audio enqueues")
    ends = report["first_end"], report["second_end"]
    audio = []
    for race, path in enumerate(("race1_audio.csv", "audio.csv")):
        with (out / path).open() as stream:
            native = [(int(row["tick"]), int(row["id"])) for row in csv.DictReader(stream)]
        # The desktop keeps driving while the last image is read.
        if race == 1:
            native = [(t, cue) for t, cue in native if t <= ends[1]]
        audio.append(audio_report(reference[race], native))
    (out / "audio.json").write_text(json.dumps(audio, indent=2) + "\n")
    summary = compare_panels(out, report, preview=preview, dat=dat)
    (out / "panels.json").write_text(json.dumps(summary, indent=2) + "\n")
    panels = summary["static_failures"]
    cosmetics = compare_cosmetics(out, root / "qa-io", ends)
    compare_frames(out, report)
    require(not panels, f"different panel regions {panels}")
    require(cosmetics is None, f"cosmetic draw mismatch at {cosmetics}")
    for i, result in enumerate(audio, 1):
        require(result["status"] == "PASS", f"race {i} audio differs at {result['first_difference']}")


def main():
    """Recheck completed ledger desktops offline without overwriting the original reports."""
    import argparse
    from .drive_oracle import DAT_SHA, DEFAULT_DAT, verify_dat

    parser = argparse.ArgumentParser(description=main.__doc__)
    parser.add_argument("desktops", type=Path, nargs="+", help="ledger smoke directories with frames.json")
    parser.add_argument("--preview", type=Path, default=PREVIEW)
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--templates", type=Path, default=local.capture.DIRECTORY.parent / "frontend-scenarios")
    args = parser.parse_args()
    verify_dat(args.dat)
    rows = []
    for out in args.desktops:
        report = json.loads((out / "frames.json").read_text())
        require(report["schema"] == "mcr.championship-frames.v1" and report["status"] == "PASS",
                "incomplete desktop frame comparison")
        meta = json.loads((out / "metadata.json").read_text())
        require(meta["dat_sha256"] == DAT_SHA, "different desktop DAT")
        item = compare_panels(out, report, preview=args.preview, dat=args.dat, templates=args.templates)
        rows.append(dict(item, runs=report["runs"], native_sha256=meta["native_executable_sha256"]))
    ok = all(not row["static_failures"] for row in rows)
    print(json.dumps(dict(schema="mcr.championship-panels.v1", status="PASS" if ok else "DIVERGED",
                          preview_sha256=digest(args.preview), reports=rows), indent=2))
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

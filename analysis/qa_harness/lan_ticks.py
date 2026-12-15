"""Validate and compare LNP3 network loop observations at committed steps."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

ROW = struct.Struct("<336I")
HEADER = ("round", "tick", "ms", "polls", "mode", "course", "stage", "count",
          "requested", "empty", "effects_rng", "step_return",
          "rng", "draws", "finish_count", "timer")
CAR = ("x", "y", "vx", "vy", "yaw", "steer", "throttle", "buttons", "health",
       "rank", "place", "active", "laps", "checkpoint", "remaining", "score",
       "lap_passes", "resource", "money", "attack", "repair", "crossing", "finish_lock",
       *(f"victim{i}" for i in range(8)), "z", "vz")
SHARED = ("round", "tick", "mode", "course", "stage", "count", "effects_rng", "step_return",
          "rng", "draws", "finish_count", "timer")


def rows(data):
    if data[:4] != b"LNP3" or len(data) <= 4 or (len(data)-4) % ROW.size:
        raise ValueError("missing, empty or partial LNP3 stream")
    for raw in ROW.iter_unpack(memoryview(data)[4:]):
        head = dict(zip(HEADER, raw[:16], strict=True))
        if not 1 <= head["count"] <= 8 or not head["round"]:
            raise ValueError("invalid active driver count or round")
        head["cars"] = []
        for n in range(head["count"]):
            base = 16 + n * 40
            fields = [raw[i] | (raw[i+1] << 32) for i in range(base, base+10, 2)]
            fields.extend(raw[base+10:base+36])
            fields.extend(raw[i] | (raw[i+1] << 32) for i in (base+36, base+38))
            head["cars"].append(dict(zip(CAR, fields, strict=True)))
        yield head


def select_round(data, number):
    # The coordinator is first called at init, then at tick 0 in the loop.
    current = start = steps = 0
    end = None
    for i, frame in enumerate(rows(data)):
        if frame["round"] != current:
            if frame["round"] != current + 1 or (current and steps < 2):
                raise ValueError("missing round or loop")
            if frame["round"] == number:
                start = i
            if current == number:
                end = i
            current, steps = frame["round"], 0
        if frame["tick"] != max(0, steps - 1):
            raise ValueError(f"non-contiguous loop at round {current} row {steps}")
        steps += 1
    if not 1 <= number <= current or steps < 2:
        raise ValueError("missing selected round or loop")
    return b"LNP3" + data[4+start*ROW.size:4+end*ROW.size if end is not None else None]


def raw_seed(state, draws):
    # The selector advances once when seeding, then counts later draws.
    # Invert that affine map by exponentiation to bound even corrupt input.
    modulus = 1 << 32
    scale = pow(214013, -1, modulus)
    add = -scale * 2531011
    count = draws + 1
    while count:
        if count & 1:
            state = (scale * state + add) % modulus
        add = (scale + 1) * add % modulus
        scale = scale * scale % modulus
        count >>= 1
    return state


def describe(data):
    first = last = None
    masks = set()
    first_throttle, finish, turn = {}, {}, {}
    frames = 0
    for frame in rows(data):
        if first is None:
            first = frame
        last = frame
        masks.add(frame["requested"])
        for i, car in enumerate(frame["cars"]):
            if car["throttle"]:
                first_throttle.setdefault(i, frame["tick"])
            if car["steer"]:
                turn.setdefault(i, [frame["tick"], hex(car["steer"])])
            if car["place"] != 0xffffffff:
                finish.setdefault(i, frame["tick"])
        frames += 1
    return {"sha256": hashlib.sha256(data).hexdigest(), "frames": frames,
            "first": [first["round"], first["tick"]], "last": [last["round"], last["tick"]],
            "ms": (last["ms"] - first["ms"]) % (1 << 32), "polls": last["polls"],
            "empty": last["empty"], "inputs": sorted(masks),
            "seed_inferred": raw_seed(first["rng"], first["draws"]),
            "draws": [first["draws"], last["draws"]], "first_throttle": first_throttle,
            "first_steer": turn, "place_tick": finish,
            "resources": [car["resource"] for car in first["cars"]],
            "laps": [car["laps"] for car in last["cars"]],
            "places": [car["place"] for car in last["cars"]]}


def differences(a, b):
    for field in SHARED:
        if a[field] != b[field]:
            yield field, a[field], b[field]
    for i, (left, right) in enumerate(zip(a["cars"], b["cars"])):
        for field in CAR:
            if left[field] != right[field]:
                yield f"car[{i}].{field}", left[field], right[field]


def compare(left, right, *, repeat=False):
    result = {"schema": "mcr.lan.original-ticks.v3", "a": describe(left), "b": describe(right),
              "scope": "independent repeat" if repeat else "peer agreement",
              "policy": "exact shared fields", "first": None, "compared": 0,
              "mismatches": 0, "field_counts": {}}
    if len(left) != len(right) and not repeat:
        raise ValueError("unequal LNP3 row counts")
    for a, b in zip(rows(left), rows(right)):
        result["compared"] += 1
        changed = False
        for field, x, y in differences(a, b):
            changed = True
            counts = result["field_counts"]
            counts[field] = counts.get(field, 0) + 1
            if result["first"] is None:
                result["first"] = dict(row=result["compared"], tick=a["tick"], field=field,
                                       left=hex(x), right=hex(y), xor=hex(x ^ y))
        result["mismatches"] += int(changed)
    if len(left) != len(right):
        result["mismatches"] += abs(len(left)-len(right)) // ROW.size
        if result["first"] is None:
            result["first"] = {"row": result["compared"]+1, "field": "length"}
    return result


def complete_round(data, humans):
    initial = next(rows(data))
    final = next(rows(b"LNP3" + data[-ROW.size:]))
    count = initial["count"]
    if not (1 <= humans <= count == final["count"] and initial["timer"] == 600 and
            initial["finish_count"] == 0 and final["timer"] == 1 and
            humans <= final["finish_count"] <= count and final["step_return"] == 1):
        raise ValueError("incomplete network runout")
    places = [car["place"] for car in final["cars"] if car["place"] != 0xffffffff]
    if (any(car["place"] == 0xffffffff for car in final["cars"][:humans]) or
            len(set(places)) != final["finish_count"] or len(places) != len(set(places)) or
            any(place >= count for place in places)):
        raise ValueError("missing or duplicate finish place")


def verified(run, role, number):
    from PIL import Image

    manifest = json.loads((run / "pair.json").read_text())
    if (manifest.get("capture") != "inputs" or manifest.get("exit") not in (0, 1) or
            (run / "network-interfaces.txt").read_text().strip() != "lo" or
            not (run / "games-exited").is_file() or (run / "timeout-triggered").exists() or
            (run / "aborted").exists()):
        raise ValueError("missing successful isolated capture")
    path = run / role
    data = (path / "lan.bin").read_bytes()
    files = ["lan.bin", "screens.jsonl", "inputs.jsonl", "keys.bin", "initial.ini"]
    if manifest["scenario"] == "finish":
        files.append("pilot.jsonl")
    for name in files:
        if hashlib.sha256((path / name).read_bytes()).hexdigest() != manifest["files"][role][name]:
            raise ValueError(f"{role} {name} changed after capture")
    selected = select_round(data, number)
    complete_round(selected, sum(map(int, manifest["seats"])))
    shots = [json.loads(row) for row in (path / "screens.jsonl").read_text().splitlines()]
    # Consecutive assertions may sample the same panel several times.
    # Never certify a partial rematch with the first race's screenshots.
    panels = []
    for shot in shots:
        label = shot["expected"]
        if label == ("results" if len(panels) % 2 == 0 else "rating"):
            panels.append(shot)
    masks = {}
    for index, (label, box) in enumerate((("results", (68, 172, 610, 330)),
                                          ("rating", (239, 126, 595, 340))), 2*(number-1)):
        if index >= len(panels):
            raise ValueError(f"missing {label} observation")
        shot = panels[index]
        file = path / shot["frame"]
        if hashlib.sha256(file.read_bytes()).hexdigest() != shot["sha256"]:
            raise ValueError(f"modified {label} observation")
        with Image.open(file) as image:
            mask = image.convert("L").crop(box).point(lambda v: 255 if v >= 207 else 0)
            masks[label] = hashlib.sha256(mask.tobytes()).hexdigest()
    if manifest["scenario"] != "withdraw" and not any(frame["round"] == 2 for frame in rows(data)):
        raise ValueError("missing rematch")
    if number == 1:
        summary = describe(selected)
        mixed = manifest["scenario"] in ("mixed", "championship", "seats")
        if not mixed and sorted(summary["places"]) != [0, 1]:
            raise ValueError("incomplete two-car settlement")
        if manifest["scenario"] == "finish" and summary["laps"] != [1, 1]:
            raise ValueError("missing two natural lap completions")
        if mixed and len(summary["places"]) != 8:
            raise ValueError("missing full grid")
    return selected, manifest, masks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--repeat", type=Path)
    parser.add_argument("--round", type=int, default=1)
    args = parser.parse_args()
    a, first, left = verified(args.run, "mcr03", args.round)
    b, second, right = verified(args.repeat or args.run, "mcr03" if args.repeat else "guest", args.round)
    for field in ("seats", "scenario", "capture", "observer", "media"):
        if first[field] != second[field]:
            raise ValueError(f"mismatched {field}")
    result = compare(a, b, repeat=bool(args.repeat))
    result.update(scenario=first["scenario"], observer=first["observer"],
                  revisions=[first["revision"], second["revision"]], media=first["media"],
                  presentation_masks=[left, right])
    if left != right:
        result["mismatches"] += 1
        if result["first"] is None:
            result["first"] = {"field": "presentation_masks"}
    print(json.dumps(result, indent=2))
    return int(bool(result["mismatches"]))


if __name__ == "__main__":
    raise SystemExit(main())

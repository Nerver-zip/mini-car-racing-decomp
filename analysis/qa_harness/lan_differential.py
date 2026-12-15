"""Compare paired LNP3 observations to independently verified MCRJ1 native peers.

The replay input is the sequence of *delivered* game commands, reconstructed
from observed targets on four-tick boundaries. Never treat this as a live LAN
playability run. No positions, outcomes, RNG state or game memory are injected.
"""

import argparse
from hashlib import sha256
from itertools import zip_longest
import json
import math
from pathlib import Path
import struct

from . import lan_journal as native
from . import lan_ticks as original
from .lan_journal import need

SCHEMA = "mcr.lan.cross.v1"
EXE = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
OBSERVER = "d09eafa395f71fa06c1753c6e424491162ad024f91868da199fae9dfc8823d1e"
FUN_OBSERVER = "73eca860385946185debb5dbc0217f362d07e3f4ba81f86badb2480abc8ab497"
DELIVERY_OBSERVER = "443a65a14775961256188facebb2440886cb7d07e4e2348592c7a94a274d0b8a"
RETAIN = 0x200
DOUBLE = ("x", "y", "z", "vx", "vy", "vz", "yaw")
SINGLE = ("throttle", "steer")


def verified_original(folder):
    a, left, images = original.verified(folder, "mcr03", 1)
    b, right, other = original.verified(folder, "guest", 1)
    observer = {"inputs": OBSERVER, "objectives": FUN_OBSERVER,
                "delivery": DELIVERY_OBSERVER}.get(left["capture"])
    need(left == right and observer and left["observer"] == observer and
         left["seats"] == "11" and left["media"]["post-run mounted executable"] == EXE and
         left["media"]["post-run mounted DAT"] == DAT, "unverified original pair")
    check = original.compare(a, b)
    need(not check["mismatches"] and images == other, "original peers disagree")
    if left["capture"] == "delivery":
        check["delivery"] = original.compare_delivery(original.deliveries(folder / "mcr03", 1),
                                                        original.deliveries(folder / "guest", 1))
        need(not check["delivery"]["mismatches"], "original deliveries disagree")
    if left["capture"] in ("objectives", "delivery"):
        check["objectives"] = original.compare_goals(original.goals(folder / "mcr03", 1),
                                                       original.goals(folder / "guest", 1))
        need(not check["objectives"]["mismatches"], "original objective traces disagree")
    last = next(original.rows(b"LNP3" + a[-original.ROW.size:]))
    need(last["timer"] == 1 and last["finish_count"] == 2 and last["step_return"] == 1,
         "incomplete original runout")
    return a, left, check, images


def mask(car):
    forward = {0: 0, 0x3f800000: 1, 0xbf800000: 2}
    turn = {0: 0, 0xbf800000: 4, 0x3f800000: 8}
    need(car["throttle"] in forward and car["steer"] in turn and
         car["buttons"] <= 31, "unsupported game command")
    return forward[car["throttle"]] | turn[car["steer"]] | (car["buttons"] << 4)


def instructions(data, delivery=None):
    frames = original.rows(data)
    init = next(frames)
    resources = [c["resource"] for c in init["cars"]]
    need(sorted(resources) == [266, 280], "expected two purchased vehicles")
    scripts = ["", ""]
    previous = [None, None]
    for step, frame in enumerate(frames):
        if step % 4:
            continue
        for seat, car in enumerate(frame["cars"]):
            value = mask(car)
            if delivery is not None:
                present, retired = delivery[step//4]
                need(not retired, "unexpected retirement during a natural finish")
                if not present & (1 << seat):
                    value = RETAIN
            if previous[seat] != value:
                scripts[seat] += f"1 {step} 0 {value}\n"
                previous[seat] = value
    return scripts


def scripts(folder, data, source):
    delivery = original.deliveries(folder / "mcr03", 1) if source["capture"] == "delivery" else None
    return instructions(data, delivery)


def plan(folder):
    data, manifest, check, _ = verified_original(folder)
    need(manifest["scenario"] in ("finish", "death", "capture", "keep"),
         "this input route requires a natural finish")
    swap = next(original.rows(data))["cars"][0]["resource"] == 280
    limit = "score" if manifest["capture"] in ("objectives", "delivery") else "minutes"
    return manifest["scenario"], check["a"]["seed_inferred"], scripts(folder, data, manifest), swap, limit


def selector_draws(seed, word):
    for count in range(1000000):
        seed = (214013*seed+2531011) & 0xffffffff
        if seed == word:
            return count
    raise ValueError("selector state is unreachable within the setup draw limit")


def circuit_frames(journal):
    # The paired hook returns from 0x4201b0. Timers and ordinary place
    # assignments at 0x41f868 -> 0x421320 are visible on the following row.
    # Rank and lap updates happen before 0x4201b0 returns.
    timer, places = 600, [0xffffffff]*journal.count
    current = None
    word = draws = None
    for record in journal.shared:
        if record[0] == "R":
            word = record[1]
            draws = selector_draws(journal.header[2], word)
        elif record[0] == "G":
            if current:
                yield current
            _, tick, stage, after, effects, *_ = record
            current = dict(round=1, tick=max(0, tick), mode=0, course=journal.header[3],
                           stage=stage & 0xffffffff, timer=timer, effects_rng=effects,
                           count=journal.count, finish_count=sum(p != 0xffffffff for p in places),
                           step_return=1, rng=word, draws=draws, cars=[])
            timer = after
        elif record[0] == "C":
            seat = record[2]
            row = {k: v if k in DOUBLE else v & 0xffffffff
                   for k, v in zip(original.CAR, record[3:], strict=True)}
            places[seat], row["place"] = row["place"], places[seat]
            current["cars"].append(row)
    need(current is not None and word is not None and timer == 0, "missing setup or native runout")
    yield current


def arena_frames(journal):
    # Arena results are already locked and numbered inside 0x4201b0.
    # The post-step session timer equals the observed countdown.
    current = None
    word = draws = None
    for record in journal.shared:
        if record[0] == "G":
            if current:
                yield current
            _, tick, stage, timer, effects, *_ = record
            current = dict(round=1, tick=max(0, tick), mode=2, course=41+journal.header[3],
                           stage=stage & 0xffffffff, timer=timer, effects_rng=effects,
                           count=journal.count, finish_count=0, step_return=1, cars=[])
        elif record[0] == "U":
            if record[2] != word:
                word = record[2]
                draws = selector_draws(journal.header[2], word)
            current.update(rng=word, draws=draws)
        elif record[0] == "C":
            row = {k: v if k in DOUBLE else v & 0xffffffff
                   for k, v in zip(original.CAR, record[3:], strict=True)}
            current["finish_count"] += row["place"] != 0xffffffff
            current["cars"].append(row)
    need(current and word is not None and current["timer"] == 1, "missing arena runout")
    yield current


def objective_frames(journal, rows):
    # LNF2 is defined for score-limited matches. Compare ownership and
    # all three coordinates even as the holder moves. Inactive fields
    # must be canonical zero on the observer side as well.
    left, right = [], []
    records = (record for record in journal.shared if record[0] == "U")
    variant = journal.header[4]-2
    for r, goal in zip(records, rows, strict=True):
        _, tick, _, remaining, limit, owner, counter, present, x, y, z = r
        ground = goal["owner"] == 0xffffffff and variant != 0
        left.append(dict(goal, ground=int(ground)))
        right.append(dict(round=1, tick=max(0, tick), variant=variant, limit=limit,
                          duration=0, remaining=remaining & 0xffffffff,
                          owner=0xffffffff if owner == 255 else owner,
                          ground=present, flag_x=x, flag_y=y, flag_z=z,
                          keep_counter=counter if variant == 2 and owner != 255 else 0))
    return original.compare_goals(left, right)


def difference(data, frames):
    result = dict(compared=0, mismatches=0, field_counts={}, max_abs={}, first=None)
    for index, (a, b) in enumerate(zip_longest(original.rows(data), frames)):
        if a is None or b is None:
            if result["first"] is None:
                result["first"] = dict(index=index, field="length")
            result["mismatches"] += 1
            continue
        result["compared"] += 1
        failed = False
        for key, x, y in original.differences(a, b):
            failed = True
            counts = result["field_counts"]
            counts[key] = counts.get(key, 0)+1
            name = key.split(".")[-1]
            if name in DOUBLE or name in SINGLE:
                fmt, width = ("<d", 8) if name in DOUBLE else ("<f", 4)
                error = abs(struct.unpack(fmt, x.to_bytes(width, "little"))[0] -
                            struct.unpack(fmt, y.to_bytes(width, "little"))[0])
                need(math.isfinite(error), "non-finite value")
                result["max_abs"][key] = max(result["max_abs"].get(key, 0), error)
            if result["first"] is None:
                result["first"] = dict(index=index, tick=a["tick"], field=key,
                                       original=hex(x), native=hex(y), xor=hex(x ^ y))
        result["mismatches"] += int(failed)
    return result


def presentation(folder, masks):
    from PIL import Image
    results = {}
    for role in ("peer1", "peer2"):
        result = {}
        for label, box in (("results", (68, 172, 610, 330)), ("rating", (239, 126, 595, 340))):
            shot = next(iter(sorted((folder / role).glob(f"*-{label}.png"))), None)
            need(shot is not None, f"missing native {label}")
            with Image.open(shot) as image:
                bright = image.convert("L").crop(box).point(lambda v: 255 if v >= 207 else 0)
                value = sha256(bright.tobytes()).hexdigest()
                result[label] = dict(original=masks[label], native=value, equal=value == masks[label])
        results[role] = result
    return results


def compare(folder, run):
    data, source, pair, masks = verified_original(folder)
    meta = json.loads((run / "manifest.json").read_text())
    need(meta["status"] == "PASS" and meta["case"] == "replay" and meta["sha256"]["dat"] == DAT
         and meta["seats"] == [1, 1] and meta["seed"] == pair["a"]["seed_inferred"],
         "wrong native fixture")
    for path, digest in meta["traces"].items():
        file = (run / path).resolve()
        need(file.is_relative_to(run.resolve()) and sha256(file.read_bytes()).hexdigest() == digest,
             f"modified native artifact {path}")
    commands = scripts(folder, data, source)
    journals = []
    for i, role in enumerate(("peer1", "peer2")):
        need((run / role / "commands.txt").read_text() == commands[i], "wrong replay input")
        journal, = native.rounds(run / role / "race")
        journals.append(journal)
    shared = native.compare(journals)
    modes = {"finish": 1, "death": 2, "capture": 3, "keep": 4}
    need(modes.get(source["scenario"]) == shared["mode"], "wrong mode projection")
    projection = (circuit_frames if shared["mode"] == 1 else arena_frames)(journals[0])
    supplementary = {}
    if source["capture"] == "delivery":
        records = original.deliveries(folder / "mcr03", 1)
        windows = journals[0].windows
        observed = [(sum((cmd != RETAIN) << i for i, cmd in enumerate(w[3:5])), w[2])
                    for w in windows.values()]
        supplementary["delivery"] = original.compare_delivery(records, observed)
    if source["capture"] in ("objectives", "delivery"):
        supplementary["objectives"] = objective_frames(journals[0], original.goals(folder / "mcr03", 1))
    return dict(schema=SCHEMA, **supplementary, policy="exact bits, no numerical allowance", scenario=source["scenario"],
                original=dict(revision=source["revision"], files=source["files"],
                              media=source["media"], observer=source["observer"], peers=pair),
                native=dict(revision=meta["source"], tree=meta["tree"], hashes=meta["sha256"], peers=shared,
                            inputs=[sha256(s.encode()).hexdigest() for s in commands]),
                state=difference(data, projection), panels=presentation(run, masks))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("native", type=Path)
    args = parser.parse_args()
    result = compare(args.original, args.native)
    print(json.dumps(result, indent=2))
    return int(bool(result["state"]["mismatches"] or result.get("objectives", {}).get("mismatches")
                    or result.get("delivery", {}).get("mismatches")
                    or any(
        not m["equal"] for p in result["panels"].values() for m in p.values())))


if __name__ == "__main__":
    raise SystemExit(main())

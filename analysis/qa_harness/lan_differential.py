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


def verified_original(folder, number=1):
    a, left, images = original.verified(folder, "mcr03", number)
    b, right, other = original.verified(folder, "guest", number)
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


def instructions(data, delivery=None, *, championship=False):
    frames = original.rows(data)
    init = next(frames)
    resources = [c["resource"] for c in init["cars"]]
    need(len(resources) == (8 if championship else 2) and sorted(resources[:2]) == [266, 280],
         "expected two purchased vehicles and the selected CPU count")
    scripts = ["", ""]
    previous = [None, None]
    for step, frame in enumerate(frames):
        if step % 4:
            continue
        for seat, car in enumerate(frame["cars"][:2]):
            value = mask(car)
            if delivery is not None:
                present, retired = delivery[step//4]
                need(not retired, "unexpected retirement during a natural finish")
                if not present & (1 << seat):
                    value = RETAIN
            if previous[seat] != value:
                scripts[seat] += f"{init['round']} {step} 0 {value}\n"
                previous[seat] = value
    return scripts


def scripts(folder, data, source):
    delivery = original.deliveries(folder / "mcr03", 1) if source["capture"] == "delivery" else None
    return instructions(data, delivery, championship=source["scenario"] in ("championship", "league"))


def retire_at(data):
    """Both players retire on the same committed four-step boundary."""
    frames = original.rows(data)
    next(frames)
    for frame in frames:
        if frame["finish_count"]:
            cars = frame["cars"][:2]
            tick = frame["tick"]
            need(tick and tick % 4 == 0 and frame["finish_count"] == 2 and
                 [c["place"] for c in cars] == [7, 6] and all(
                     not c["active"] and c["finish_lock"] for c in cars),
                 "expected simultaneous retirement before any natural finish")
            return tick
    raise ValueError("missing retirement")


def reference_rounds(folder):
    first = verified_original(folder)
    yield first
    if first[1]["scenario"] == "league":
        need(first[1]["capture"] == "inputs", "unexpected first-league observer")
        seed = first[2]["a"]["seed_inferred"]
        resource = next(original.rows(first[0]))["cars"][0]["resource"]
        for number in range(2, 11):
            item = verified_original(folder, number)
            need(item[1] == first[1] and item[2]["a"]["seed_inferred"] == seed and
                 next(original.rows(item[0]))["cars"][0]["resource"] == resource,
                 "changed Championship session, seed or participant")
            yield item


def plan(folder):
    source = list(reference_rounds(folder))
    data, manifest, check, _ = source[0]
    route = manifest["scenario"]
    need(route in ("finish", "death", "capture", "keep", "championship", "league"),
         "unsupported replay route")
    swap = next(original.rows(data))["cars"][0]["resource"] == 280
    limit = "score" if manifest["capture"] in ("objectives", "delivery") else "minutes"
    pauses = [retire_at(d) for d, *_ in source] if route in ("championship", "league") else []
    streams = [scripts(folder, d, manifest) for d, *_ in source]
    return (route, check["a"]["seed_inferred"], ["".join(s) for s in zip(*streams, strict=True)],
            swap, limit, pauses)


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
    retirements = {w[1]: w[2] for w in journal.shared if w[0] == "W" and w[2]}
    for record in journal.shared:
        if record[0] == "R":
            word = record[1]
            draws = selector_draws(journal.header[2], word)
        elif record[0] == "G":
            if current:
                yield current
            _, tick, stage, after, effects, *_ = record
            current = dict(round=journal.header[0], tick=max(0, tick), mode=0, course=journal.header[3],
                           stage=stage & 0xffffffff, timer=timer, effects_rng=effects,
                           count=journal.count, finish_count=sum(p != 0xffffffff for p in places),
                           step_return=1, rng=word, draws=draws, cars=[])
            timer = after
        elif record[0] == "C":
            seat = record[2]
            row = {k: v if k in DOUBLE else v & 0xffffffff
                   for k, v in zip(original.CAR, record[3:], strict=True)}
            # The caller processes pending retirements before the observed
            # coordinator step (0x41f633). Their places are already visible.
            if retirements.get(record[1], 0) & (1 << seat) and places[seat] == 0xffffffff:
                need(row["place"] != 0xffffffff, "retirement without a place")
                current["finish_count"] += 1
                places[seat] = row["place"]
            else:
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


def presentation(folder, masks, number):
    from PIL import Image
    results = {}
    for role in ("peer1", "peer2"):
        result = {}
        for label, box in (("results", (68, 172, 610, 330)), ("rating", (239, 126, 595, 340))):
            shots = sorted((folder / role).glob(f"*-{label}.png"))
            need(1 <= number <= len(shots), f"missing native {label} in race {number}")
            shot = shots[number-1]
            with Image.open(shot) as image:
                bright = image.convert("L").crop(box).point(lambda v: 255 if v >= 207 else 0)
                value = sha256(bright.tobytes()).hexdigest()
                result[label] = dict(original=masks[label], native=value, equal=value == masks[label])
        results[role] = result
    return results


def compare(folder, run):
    sources = list(reference_rounds(folder))
    _, source, pair, _ = sources[0]
    meta = json.loads((run / "manifest.json").read_text())
    need(meta["status"] == "PASS" and meta["case"] == "replay" and meta["sha256"]["dat"] == DAT
         and meta["seats"] == [1, 1] and meta["seed"] == pair["a"]["seed_inferred"],
         "wrong native fixture")
    for path, digest in meta["traces"].items():
        file = (run / path).resolve()
        need(file.is_relative_to(run.resolve()) and sha256(file.read_bytes()).hexdigest() == digest,
             f"modified native artifact {path}")
    streams = [scripts(folder, data, source) for data, *_ in sources]
    readers = []
    for role, pieces in zip(("peer1", "peer2"), zip(*streams, strict=True), strict=True):
        need((run / role / "commands.txt").read_text() == "".join(pieces), "wrong replay input")
        readers.append(native.rounds(run / role / "race"))
    reports = []
    for number, (item, commands) in enumerate(zip(sources, streams, strict=True), 1):
        journals = [next(reader, None) for reader in readers]
        need(all(j and j.header[0] == number for j in journals), "missing or reordered native round")
        reports.append(compare_round(folder, run, item, meta, commands, journals))
    need(all(next(reader, None) is None for reader in readers), "unexpected native rematch")
    if len(reports) == 1:
        return reports[0]
    return dict(schema="mcr.lan.series.v1", scenario=source["scenario"], rounds=reports)


def compare_round(folder, run, item, meta, commands, journals):
    data, source, pair, masks = item
    shared = native.compare(journals)
    modes = {"championship": 0, "league": 0, "finish": 1, "death": 2, "capture": 3, "keep": 4}
    need(modes.get(source["scenario"]) == shared["mode"], "wrong mode projection")
    if shared["mode"] == 0:
        pause = retire_at(data)
        need([row[0] for row in journals[0].pauses] == [pause] and
             all(v[2] == (0 if t < pause else 3) for t, v in journals[0].windows.items()),
             "wrong Championship pause or retirement boundary")
    projection = (circuit_frames if shared["mode"] < 2 else arena_frames)(journals[0])
    supplementary = {}
    if source["capture"] == "delivery":
        records = original.deliveries(folder / "mcr03", 1)
        windows = journals[0].windows
        observed = [(sum((not native.retained(cmd)) << i for i, cmd in enumerate(w[3:5])), w[2])
                    for w in windows.values()]
        supplementary["delivery"] = original.compare_delivery(records, observed)
    if source["capture"] in ("objectives", "delivery"):
        supplementary["objectives"] = objective_frames(journals[0], original.goals(folder / "mcr03", 1))
    return dict(schema=SCHEMA, **supplementary, policy="exact bits, no numerical allowance", scenario=source["scenario"],
                original=dict(revision=source["revision"], files=source["files"],
                              media=source["media"], observer=source["observer"], peers=pair),
                native=dict(revision=meta["source"], tree=meta["tree"], hashes=meta["sha256"], peers=shared,
                            inputs=[sha256(s.encode()).hexdigest() for s in commands]),
                state=difference(data, projection), panels=presentation(run, masks, shared["round"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("native", type=Path)
    args = parser.parse_args()
    result = compare(args.original, args.native)
    print(json.dumps(result, indent=2))
    return int(any(row["state"]["mismatches"] or row.get("objectives", {}).get("mismatches")
                   or row.get("delivery", {}).get("mismatches")
                   or any(not m["equal"] for p in row["panels"].values() for m in p.values())
                   for row in result.get("rounds", [result])))


if __name__ == "__main__":
    raise SystemExit(main())

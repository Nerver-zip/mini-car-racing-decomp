"""Action transitions and required witnesses for the Fun equipment matrix."""
from __future__ import annotations

import struct

from . import fun_capture as fc, fun_shot_motion as motion
from .state_oracle import Field, Sample

# Ordering within the independent producer is extra, rear, then manager.
# Empty-slot rejection here means a sampled rising edge with zero remaining.
# A held button alone is insufficient evidence of a fresh request.
SLOTS = (("extra_ammo", 8), ("rear_ammo", 16), ("front0_ammo", 1))
ACTION_KEYS = ("phase", "sequence", "actor", "button", "before", "after", "rejected")
ACTIONS = tuple(Field(k, k, "car+0x89c and inventory", "u32") for k in ACTION_KEYS)


def actions(samples, drivers, timeline=None):
    previous = None
    for row in samples:
        events = []
        if row.tick >= 0:
            for phase, (key, mask) in enumerate(SLOTS):
                for driver in range(drivers):
                    prefix = f"p{driver}."
                    before, after = previous[prefix+key], row.values[prefix+key]
                    rising = row.values[prefix+"buttons"] & ~previous[prefix+"buttons"] & mask
                    if after < before or rising:
                        event = dict(phase=phase, sequence=len(events), actor=driver, button=mask,
                                     before=before, after=after, rejected=int(after >= before))
                        events.append(event)
                        if timeline is not None:
                            timeline.append(dict(tick=row.tick, **event))
        previous = row.values
        yield Sample(row.tick, row.values, row.pools | {"actions": events})


def outcome(capture, timeline):
    """Verify observed outcomes independently of native equality in the declared windows."""
    frames = capture.checkpoints[2:]
    roster = capture.plan["roster"]
    slots = [list(motion.SHOT.iter_unpack(f.shots)) for f in frames]
    evidence = []
    for driver, (_, purchase) in enumerate(roster):
        front, rear, special = fc.loadout(purchase)
        if front < 0 and rear < 0 and special < 3:
            continue
        button = 1 if front >= 0 else 16 if rear >= 0 else 8
        own = [a for a in timeline if a["actor"] == driver and a["button"] == button]
        accepted = [a["tick"] for a in own if not a["rejected"]]
        rejected = [a["tick"] for a in own if a["rejected"] and a["before"] == a["after"] == 0]
        fc.require(accepted and all(e["before"] == e["after"]+1 for e in own if not e["rejected"]),
                   f"missing consumption P{driver}")
        entry = dict(driver=driver, activation=accepted, empty_press=rejected)
        if front >= 0:
            live = [(i, s) for i, records in enumerate(slots) for s in records
                    if s[8:10] == (front, driver)]
            fc.require(live and live[0][0] == accepted[0] and live[-1][0] < frames[-1].tick,
                       f"front {front} did not complete its flight")
            entry.update(front=front, last_live=live[-1][0], departure=live[-1][0]+1)
            if front == 0:
                fc.require(accepted == list(range(504, 721, 24)), "missing ten-shot cadence")
            else:
                fc.require(len(accepted) == 1, f"unexpected repeated shot P{driver}")
            if front in (2, 3, 6, 7):
                fc.require(rejected == [564], f"missing empty front control P{driver}")
            if front == 3:
                heights = [s[7] for _, s in live]
                fc.require(max(heights) - min(heights) > 0.1, "missing sloped flight")
                entry.update(ground_range=[min(heights), max(heights)])
        elif rear >= 0:
            fc.require(accepted == [504] and rejected == [564 if rear == 4 else 570],
                       f"missing deployment or empty rear control P{driver}")
            entry.update(rear=rear)
            if rear == 4:
                fragments = [(i, s) for i, records in enumerate(slots) for s in records if s[8] == 9]
                fc.require(fragments and len(slots[612]) == 8 and fragments[0][0] == 612
                           and fragments[-1][0] < frames[-1].tick and all(s[9] == driver for _, s in fragments)
                           and any(frames[t].car(1, 0x908) < frames[t-1].car(1, 0x908) for t, _ in fragments),
                           "missing fragment burst, damage or departure")
                entry.update(fragment=9, born=612, departure=fragments[-1][0]+1)
        else:
            fc.require(accepted == [504] and rejected == [534], "missing extra or empty control")
            entry.update(extra=special-3)
            if special == 3:
                fc.require(frames[504].car(driver, 0x748, "d") > 0 and frames[505].car(driver, 0x7a5, "B") == 0
                           and frames[573].car(driver, 0x748, "d") < 0 and frames[574].car(driver, 0x7a5, "B") == 1
                           and frames[-1].car(driver, 0x7a5, "B") == 2, "missing Jumpjet landing")
                entry.update(landing=574)
            else:
                fc.require([f.car(driver, 0x874) for f in frames[504:673]] == list(range(168, -1, -1))
                           and abs(frames[534].car(driver, 0x730, "d")) > 0.01, "missing Nitro runout")
                entry.update(expiry=672)
        evidence.append(entry)
    fc.require(evidence, "no equipment observed")
    return evidence


def deck(frames):
    """The prepared pose starts above the lower road. Track one round across the layer change."""
    path = [(f.tick, s[11]) for f in frames if f.phase == 2
            for s in motion.SHOT.iter_unpack(f.shots) if s[8:10] == (2, 0)]
    changes = [(b[0], a[1], b[1]) for a, b in zip(path, path[1:]) if a[1] != b[1]]
    fc.require(path and path[0] == (504, 1) and changes == [(607, 1, 0)] and path[-1][0] < frames[-1].tick,
               "missing deck transition or expiry")
    return dict(activation=504, layers=changes, departure=path[-1][0]+1)


def pickup_from_pool(capture, tick):
    """Resolve the consumed slot independently of the plan and the native callback."""
    before, after = (struct.iter_unpack("<fffh2xiB11x", capture.pool(t)) for t in (tick-1, tick))
    replaced = [(slot, old[3]) for slot, (old, new) in enumerate(zip(before, after, strict=True))
                if old[3] in (9, 10) and old[4] >= 0 and new[4] > old[4] and new[3] in (9, 10)]
    fc.require(len(replaced) == 1, "missing or ambiguous prepared replacement slot")
    slot, kind = replaced[0]
    frame = capture.checkpoints[tick+2]
    actors = [i for i in range(frame.players) if frame.car(i, 0x9c8 + 4*(kind-5)) == 180]
    fc.require(len(actors) == 1 and frame.counter - capture.checkpoints[tick+1].counter == 4,
               "missing or ambiguous prepared collector or replacement draws")
    return tick, actors[0], slot, kind


def prepared_placements(capture, text, name, report):
    """Compare original and native gameplay draws starting at placement, including prepared runs."""
    from . import fun_grid as grid
    from .state_oracle import compare

    names = ("phase", "tick", "stream", "caller", "before", "counter", "after", "result")
    fields = tuple(Field(k, k, "placement RNG", "u32", entity="gameplay") for k in names)
    original = [dict(zip(names, row[1:], strict=True)) for row, _ in capture.draws if row[3] == 1]
    native, pickups = [], []
    for line in text.splitlines():
        if line.startswith("PLACEMENT,"):
            tick, kind, before, value, after = map(int, line.split(",")[1:])
            fc.require(0 <= kind < 4 and (tick == -2 or 0 <= tick <= capture.plan["end"]),
                       "invalid placement callback")
            native.append(dict(phase=0 if tick == -2 else 2, tick=max(0, tick), stream=1,
                               caller=(grid.INITIAL if tick == -2 else grid.REPLACEMENT)[kind],
                               before=before, counter=len(native), after=after, result=value))
        elif line.startswith("PICKUP,"):
            pickups.append(tuple(map(int, line.split(",")[1:])))
    expected = {"r20": [(596, 1, 21, 10)], "r226": [(650, 1, 11, 10)]}.get(name, [])
    frames = capture.checkpoints
    observed = [pickup_from_pool(capture, tick) for tick, *_ in expected]
    fc.require(observed == expected, "wrong prepared replacement")
    if name == "r226":
        protection = [f.car(1, 0xb8c, "B") for f in frames[2:]]
        changes = [(t, protection[t]) for t in range(1, len(protection)) if protection[t-1] != protection[t]]
        fc.require(changes == [(529, 0), (650, 1)], "missing Active Armor loss or recovery")
        report["armor"] = changes
    fc.require(len(original) == frames[-1].counter and original, "incomplete reference placements")

    def sequence(draws, items):
        # The prepared pose can begin hundreds of calls after placement.
        # Retain negative setup phases and every intervening empty tick.
        source = iter(draws)
        current = next(source, None)
        contacts = iter(items)
        pickup = next(contacts, None)
        for tick in range(-2, capture.plan["end"]+1):
            group, events = [], []
            while current and (-2 if current["phase"] == 0 else current["tick"]) == tick:
                group.append(current)
                current = next(source, None)
            while pickup and pickup[0] == tick:
                events.append(dict(actor=pickup[1], slot=pickup[2], kind=pickup[3]))
                pickup = next(contacts, None)
            yield Sample(tick, {"draws": len(group)}, dict(rng=group, pickups=events))
        fc.require(current is None and pickup is None, "out-of-order placement")

    contact = tuple(Field(k, k, "pickup", "u32") for k in ("actor", "slot", "kind"))
    result = compare((Field("draws", "calls", "0x46f1f0", "u32"),), sequence(original, observed),
                     sequence(native, pickups), pools={"rng": fields, "pickups": contact},
                     start=-2, expected=capture.plan["end"]+3, strict=True)
    result.update(schema="mcr.prepared-placements.v1", first_tick=-2, last_tick=capture.plan["end"])
    report.update(game_draws=len(original), gameplay=result, pickups=pickups)
    if result["first_divergence"]:
        detail = result["first_divergence"]
        old = report["first_divergence"]
        report["status"] = "DIVERGED"
        if not old or detail["tick"] < old["tick"]:
            report["first_divergence"] = detail

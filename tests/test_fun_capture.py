"""Certification controls for the Fun v2 recorder. No installed game required."""
from __future__ import annotations

import dataclasses
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import fun_capture as fc, fun_grid, fun_grid_contact as contact, fun_repeat
from analysis.qa_harness.state_oracle import Sample, compare
from analysis.qa_harness.fun_cases import PLANS


def grid_car():
    car = bytearray(fc.CAR_SIZE)
    for offset in (0x910, 0x928, 0x940, 0x958, 0x970):
        struct.pack_into("<i", car, offset - fc.CAR_START, -1)
    struct.pack_into("<4d2f", car, 0x848-fc.CAR_START, 5., .6000000238418579,
                     .14000000059604645, 9., 9., 15.)
    struct.pack_into("<ii", car, 0x904-fc.CAR_START, 60, 60)
    return bytes(car)


def checkpoint(phase, tick, shots=0):
    return (fc.HEADER.pack(0x324e5546, phase, tick, tick, 2, 41, 0, 2, shots, 0, 0, 0, 0, tick, 0, 0, 0)
            + grid_car()*2 + bytes(48*shots))


def fixture():
    body = checkpoint(0, 0) + checkpoint(1, 0) + checkpoint(2, 0) + checkpoint(2, 1, 9)
    plan = {"end": 1, "roster": [[0, "none"], [0, None]], "world": 41, "controls": [[], []]}
    return body, plan


class FunCaptureTest(unittest.TestCase):
    def test_full_global_pool_and_inactive_slots(self):
        body, plan = fixture()
        frames = list(fc.frames(io.BytesIO(body), plan, fc.masks(plan)))
        fc.verify_grid(frames[0], plan["roster"])
        objects = (bytes(16) + struct.pack("<16xi12x", -1)*600)*2
        c = fc.Capture(Path("test"), {}, plan, frames, [], memoryview(objects))
        rows = list(fun_repeat.samples(c))
        self.assertEqual([r.tick for r in rows], [-2, -1, 0, 1])
        self.assertEqual(rows[2].pools, dict(shots=[], objects=[], rng=[]))
        self.assertEqual(len(rows[3].pools["shots"]), 9)
        other = list(fun_repeat.samples(c))
        other[3].pools["shots"][8]["owner"] = 1
        result = compare(fun_repeat.fields(2), rows, other, expected=4, start=-2,
                         strict=True, pools=fun_repeat.POOLS)
        self.assertEqual(result["matching_prefix"], 3)
        self.assertEqual(result["first_divergence"]["entity"], "shots[8]")
        self.assertEqual(result["first_divergence"]["field"], "owner")
        with self.assertRaisesRegex(ValueError, "loadout"):
            fc.verify_grid(frames[0], [[0, "none"], [0, "defense:1"]])

    def test_grid_world_consumers_and_slots(self):
        stream = ["R,-2,0,0,5,2,3", "R,-2,1,1,3,1,4", "I,4,2,9", "G,0,4,2,9,2",
                  "O,0,0,1,2,3,10,1234,0", "O,0,599,1,2,3,9,1234,0"]
        rows = list(fun_grid.native_world(stream, 0))
        for replacement, entity, field, tick in (
            (["R,-2,0,1,5,2,3", "R,-2,1,0,3,1,4", *stream[2:]], "rng[0]", "caller", -2),
            ([*stream[:-1], stream[-1].replace("599", "598")], "objects[1]", "slot", 0),
        ):
            result = compare(fun_grid.GAME, rows, fun_grid.native_world(replacement, 0),
                             expected=3, start=-2, pools=fun_grid.POOLS, strict=True)
            diff = result["first_divergence"]
            self.assertEqual((diff["entity"], diff["field"], diff["tick"]), (entity, field, tick))
        for invalid in (stream[:-1], stream + stream[-1:], stream[:4]+stream[4:][::-1],
                        stream[:-1]+[stream[-2]], stream[:3], stream[2:3]*2):
            with self.assertRaises(ValueError):
                list(fun_grid.native_world(invalid, 0))

    def test_cross_stream_order_is_observable(self):
        stream = ["C,-2,0,0,0,38,2531011", "R,-2,0,0,5,2,3", "I,3,1,2531011", "G,0,3,1,2531011,0"]
        rows = list(fun_grid.native_world(stream, 0))
        swapped = [stream[1], stream[0], *stream[2:]]
        diff = compare(fun_grid.GAME, rows, fun_grid.native_world(swapped, 0), strict=True,
                       pools=fun_grid.POOLS, expected=3, start=-2)["first_divergence"]
        self.assertEqual((diff["entity"], diff["field"]), ("rng[0]", "stream"))
        with self.assertRaisesRegex(ValueError, "misplaced draw"):
            list(fun_grid.native_world([stream[0], *stream], 0))

    def test_pair_events_keep_zero_and_order(self):
        body = bytearray(2*contact.ROW)
        for offset in (0, contact.ROW):
            struct.pack_into("<4I", body, offset, 0, 1, 0, 0)
        for index in range(4):
            base = contact.ROW + 16 + index*contact.BODY - fc.CAR_START
            struct.pack_into("<i", body, base+0x908, 30)
            struct.pack_into("<i", body, base+0xa0c, index % 2)
            struct.pack_into("<i", body, base+0xb0c, 40 if index >= 2 else -1)
        row, = contact.reference(body, 0)
        events = row.pools["events"]
        self.assertEqual([(r["subject"], r["amount"]) for r in events], [(1, 0), (0, 0)])
        swapped = dataclasses.replace(row, pools={"events": events[::-1]})
        result = compare(contact.FIELDS, [row], [swapped], expected=1, strict=True,
                         pools={"events": contact.EVENTS})
        self.assertEqual(result["first_divergence"]["field"], "sequence")
        with self.assertRaisesRegex(ValueError, "incomplete"):
            list(contact.reference(body[:-1], 0))
        body[contact.ROW] = 1
        with self.assertRaisesRegex(ValueError, "pair header"):
            list(contact.reference(body, 0))

    def test_simultaneous_deployment_has_two_ordered_events(self):
        before = Sample(503, {"p0.active": 1, "p1.active": 1, "p0.rear_ammo": 1, "p1.rear_ammo": 1},
                        {"objects": [], "events": []})
        after = Sample(504, {"p0.active": 1, "p1.active": 1, "p0.rear_ammo": 0, "p1.rear_ammo": 0},
                       {"objects": [{"slot": 25, "owner": 0}, {"slot": 26, "owner": 1}], "events": []})
        timeline = []
        # A preceding init sample has no observable coordinator transition.
        list(fun_grid.transitions([dataclasses.replace(before, tick=-1), after], 2, timeline))
        fun_grid.verify_transitions(PLANS["n2-both"], timeline, [])
        for bad in (timeline[::-1], timeline[:1], [*timeline, timeline[-1]],
                    [timeline[0], dict(timeline[1], amount=0)]):
            with self.assertRaisesRegex(ValueError, "deployments"):
                fun_grid.verify_transitions(PLANS["n2-both"], bad, [])
        with self.assertRaisesRegex(ValueError, "deployments"):
            fun_grid.verify_transitions(PLANS["n2-p1"], timeline, [])

    def test_charge_mutation_identifies_third_driver(self):
        values = {f.name: (0.0 if f.kind.startswith("f") else 0) for f in fun_grid.fields(3)}
        other = values | {"p2.front0_ammo": 1}
        diff = compare(fun_grid.fields(3), [Sample(0, values)], [Sample(0, other)],
                       expected=1, strict=True)["first_divergence"]
        self.assertEqual((diff["tick"], diff["entity"], diff["field"]),
                         (0, "vehicle[2]", "p2.front0_ammo"))

    def test_same_armor_and_steering_cannot_hide_wrong_model(self):
        b, p = fixture()
        row = next(fc.frames(io.BytesIO(b), p, fc.masks(p)))
        car = bytearray(row.cars[1])
        struct.pack_into("<d", car, 0x848-fc.CAR_START, 3.)
        with self.assertRaisesRegex(ValueError, "parameters P1"):
            fc.verify_grid(dataclasses.replace(row, cars=(row.cars[0], bytes(car))), p["roster"])

    def test_header_shape_and_tails(self):
        b, p = fixture()
        for broken in (b"", b[:-1], b+bytes(1), b[1:], checkpoint(0, 0)*2+b,
                       b.replace(checkpoint(2, 1, 9), checkpoint(2, 1, 501))):
            with self.assertRaises(ValueError):
                list(fc.frames(io.BytesIO(broken), p, fc.masks(p)))
        for wrong in (dict(world=42), dict(roster=[[0, "none"]]*3), dict(end=2)):
            with self.assertRaises(ValueError):
                list(fc.frames(io.BytesIO(b), {**p, **wrong}, [[0]*3]*3))
        with self.assertRaises(ValueError):
            list(fc.frames(io.BytesIO(b), p, [[0]*3, [0, 1, 0]]))

    def test_missing_event_or_late_input(self):
        b, p = fixture()
        frames = list(fc.frames(io.BytesIO(b), p, fc.masks(p)))[2:]
        fc.verify_events(["shots:9", "undamaged:1"], frames)
        for events in ([], ["moving:1"], ["health:1:1:60"], ["unknown"], ["shots:10"]):
            with self.assertRaises(ValueError):
                fc.verify_events(events, frames)
        with self.assertRaises(ValueError):
            fc.masks({**p, "end": 501, "controls": [[], [[500, 502, 1]]]})

    def test_rng_ordinals_and_checkpoints(self):
        seed = fc.DRAW.pack(0, 0, 0, 0, 0x4191a7, 0, 0, 2531011, 0)
        after = (2531011 * 214013 + 2531011) & 0xffffffff
        row = [1, 0, 0, 1, 0x421b78, 2531011, 0, after, (after >> 16) & 0x7fff]
        draw = fc.DRAW.pack(*row)
        self.assertEqual(list(fc.rng_rows(seed+draw))[-1][1], (after, None, 1))
        for data in (draw, seed+seed, seed+draw+draw, draw[:-1], b""):
            with self.assertRaises(ValueError):
                list(fc.rng_rows(data))
        for col in (0, 5, 6, 7, 8):
            altered = row.copy()
            altered[col] ^= 1
            with self.assertRaises(ValueError):
                list(fc.rng_rows(seed+fc.DRAW.pack(*altered)))

    def test_garage_preflight(self):
        for case in PLANS.values():
            fc.verify_purchases(case.roster)
        for model, buy in ((4, "weapon:5"), (0, "weapon:6"), (4, "special:3"),
                           (0, "defense:5"), (-1, "none")):
            with self.subTest(model=model, buy=buy), self.assertRaises(ValueError):
                fc.verify_purchases([(0, "none"), (model, buy)])

    def test_plan_guards(self):
        case = PLANS["n1"]
        p = dict(schema=fc.SCHEMA, mode="deathmatch", class_name="input-only",
                 seed=10000, phases=["grid", "init", "post"], start=0, end=640, stride=1000000000,
                 world=41, setup=[], channels=list(fc.CHANNELS), profile_sha256="a"*64,
                 shim_sha256="b"*64, events=list(case.events), roster=case.roster,
                 controls=[case.p0, case.p1])
        p["class"] = p.pop("class_name")
        p = json.loads(json.dumps(p))
        m = dict(schema=fc.SCHEMA, drivers=2, end_tick=640, p0_model=4, purchase="defense:1",
                 rear_trace=True, special_trace=True, model1=0, buy1=None, model2=0, buy2=None, p0_keys=p["controls"][0],
                 p1_keys=p["controls"][1], audio_trace=False, d27_probe=False,
                 contact_probe=False, shim_config_extra=[], prepared_pose=None,
                 seeded_profile_sha256="a"*64, shim_dll_sha256="b"*64)
        config = """MODE=batch
ALLOW_FALSE_START=1
CAPTURE_EVERY=0
RENDER_STRIDE=1000000000
MAX_SIM_TICKS=650
MAX_TOTAL_STEPS=9000
EXIT_ON_DONE=1
FUN_TRACE=1
FUN_DUEL_POSE_TRACE=1
FUN_COLLISION_TRACE=1
FUN_DUEL_EMP_TRACE=1
FUN_PROJ_STATE_FROM=480
FUN_PROJ_STATE_TRACE=640
FUN_REAR_TRACE=1
FUN_REAR_TRACE_END=640
FUN_ORACLE_END=640
FUN_ORACLE_SEED=10000
FUN_RNG_TRACE=1
FUN_COSMETIC_RNG_FULL=1
FUN_DUEL_SPECIAL_TRACE=1
KEY=500:506:0x81
KEY=506:640:0x01
FUN_P1_INPUT_SCRIPT=1
P1KEY=500:580:0x09
P1KEY=580:640:0x01
"""
        case.verify(p)
        self.assertEqual(fc.check_plan(p, m, config)[504], [129, 9, 0])
        probe = config.replace("FUN_REAR_TRACE=1", "FUN_CONTACT_PROBE=1\nFUN_REAR_TRACE=1")
        fc.check_plan(p, dict(m, contact_probe=True), probe)
        with self.assertRaises(ValueError):
            fc.check_plan(p, m, probe)
        deck_config = config.replace("KEY=500", fc.DECK+"\nKEY=500", 1)
        prepared = p | {"world": 10, "class": "prepared", "setup": [fc.DECK]}
        setup = dict(m, shim_config_extra=[fc.DECK])
        fc.check_plan(prepared, setup, deck_config)
        for bad in (p, dict(prepared, world=41), prepared | {"class": "input-only"}):
            with self.assertRaises(ValueError):
                fc.check_plan(bad, setup, deck_config)
        for corrupt in (config+"FUN_PREPARE_POSE_TICK=500", config.replace("0x09", "0x01"),
                        config.replace("TRACE_END=640", "TRACE_END=600"), config+"KEY=510:520:0x01"):
            with self.assertRaises(ValueError):
                fc.check_plan(p, m, corrupt)
        for change in (dict(drivers=3), dict(model1=4), dict(end_tick=600), dict(shim_dll_sha256="c"*64),
                       dict(rear_trace=False), dict(special_trace=False)):
            with self.assertRaises(ValueError):
                fc.check_plan(p, {**m, **change}, config)
        with self.assertRaises(ValueError):
            case.verify({**p, "events": ["moving:0"]})

    def test_independent_identity(self):
        capture = fc.Capture(Path("a"), dict(run="copy", evidence_dir="/original/123"), {}, [], [], None)
        with patch.object(fun_repeat, "load_capture", return_value=capture):
            with self.assertRaisesRegex(ValueError, "independent"):
                fun_repeat.check(Path("a"), Path("b"))

    def test_changed_missing_swapped_and_empty_channels(self):
        with tempfile.TemporaryDirectory() as tmp:
            io_dir = Path(tmp)
            entries = {}
            for i, name in enumerate((*fc.CHANNELS, "config.txt", "shim.log", "step_state.txt",
                                      "fun_launch_car.bin")):
                path = io_dir / name
                path.write_bytes(bytes([i]))
                entries[name] = dict(bytes=1, sha256=fc.digest(path))
            fc.verify_channels(io_dir, entries)
            refill = io_dir / "fun_refill.bin"
            for b in (b"", b"stale", (io_dir / "fun_duel_emp.bin").read_bytes()):
                refill.write_bytes(b)
                with self.assertRaisesRegex(ValueError, "fun_refill"):
                    fc.verify_channels(io_dir, entries)
            entries.pop(refill.name)
            with self.assertRaisesRegex(ValueError, "missing required"):
                fc.verify_channels(io_dir, entries)

    def test_render_draw_must_precede_motion_and_match_the_verified_caller(self):
        b, p = fixture()
        frames = list(fc.frames(io.BytesIO(b), p, fc.masks(p)))
        start = dataclasses.replace(frames[2], polls=1)
        end = dataclasses.replace(start, tick=1, draws=2)
        render = ((0, 3, 0, 2, 0x40bfda), (None, None, None))
        update = ((1, 2, 1, 2, 0x40bfda), (None, None, None))
        fc.verify_checkpoints([start, end], [render, update], presentation_sites=(0x40bfda,))
        for seq, sites in [([render, update], ()), ([update, render], (0x40bfda,))]:
            with self.assertRaisesRegex(ValueError, "misplaced"):
                fc.verify_checkpoints([start, end], seq, presentation_sites=sites)

    def test_nonfinite_state_and_poll_cadence(self):
        b, p = fixture()
        rows = list(fc.frames(io.BytesIO(b), p, fc.masks(p)))
        rows[2] = dataclasses.replace(rows[2], polls=1)
        fc.verify_checkpoints(rows, [])
        car = bytearray(grid_car())
        struct.pack_into("<f", car, 0x894-fc.CAR_START, float("nan"))
        for reason, change in (("non-finite", dict(cars=(grid_car(), bytes(car)))),
                               ("poll", dict(polls=2)),
                               ("invalid shot", dict(shots=bytes(41) + bytes([2]) + bytes(6)))):
            with self.assertRaisesRegex(ValueError, reason):
                fc.verify_checkpoints(rows[:-1]+[dataclasses.replace(rows[-1], **change)], [])

    def test_grid_accepts_only_initial_config_and_inputs(self):
        p = dict(world=41, roster=[[4, "defense:1"], [0, None]], controls=[[], [[500, 502, 9]]],
                 end=502, seed=10000, setup=[])
        p["class"] = "input-only"
        lines = fun_grid.commands(p).splitlines()
        self.assertEqual(lines[:3], ["41 2 502 10000", "4 -1 0 0", "0 -1 -1 0"])
        self.assertEqual(lines[-4:], ["0 0", "0 9", "0 9", "0 0"])
        for bad in ({"class": "prepared"}, {"setup": ["FUN_PREPARE_RAM_BOOSTER=0"]}):
            with self.assertRaisesRegex(ValueError, "input-only"):
                fun_grid.commands({**p, **bad})

    def test_shared_keyboard_projects_space_to_each_bound_driver(self):
        p = dict(roster=[[0, "special:3"], [4, "defense:1"]], end=506,
                 controls=[[[500, 506, 17]], [[500, 506, 128]]])
        self.assertEqual(list(fun_grid.bound_keys(p))[504], [17, 144])
        p["roster"].append([4, "none"])
        p["controls"].append([[500, 506, 68]])
        self.assertEqual(list(fun_grid.bound_keys(p))[504], [17, 144, 84])
        self.assertEqual(list(fun_grid.bound_keys(p))[506], [0, 0, 0])
        p["controls"][0] = [[500, 506, 256]]
        with self.assertRaisesRegex(ValueError, "unsupported grid key"):
            list(fun_grid.bound_keys(p))

    def test_grid_coverage_and_order(self):
        b, p = fixture()
        frames = list(fc.frames(io.BytesIO(b), p, fc.masks(p)))
        rows = list(fun_grid.reference(frames))
        csv = [f"{r.tick},{i}," + ",".join(str(r.values[f"p{i}.{k}"]) for k in fun_grid.COLUMNS)
               for r in rows for i in range(2)]
        self.assertEqual(list(fun_grid.native_rows("\n".join(csv), 2, 1)), rows)
        for bad in (csv[:-1], csv+csv[:1], [csv[1], csv[0], *csv[2:]]):
            with self.assertRaisesRegex(ValueError, "grid row"):
                list(fun_grid.native_rows("\n".join(bad), 2, 1))

    def test_duplicate_or_missing_player(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "rows"
            data = struct.pack("<4I", 499, 0, 499, 1)
            path.write_bytes(data)
            fc.fixed_rows(path.parent, "rows", 8, 499, 500, 2)
            for invalid in (data[:8], data[:8]*2, data[8:]+data[:8], b""):
                path.write_bytes(invalid)
                with self.assertRaises(ValueError):
                    fc.fixed_rows(path.parent, "rows", 8, 499, 500, 2)


if __name__ == "__main__":
    unittest.main()

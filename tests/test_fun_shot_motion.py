"""Asset-free negative controls for the global Fun manager."""
from pathlib import Path
import struct
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from analysis.qa_harness import fun_grid as grid, fun_grid_contact as contact, fun_shot_motion as motion
from analysis.qa_harness.state_oracle import Sample, compare
from analysis.qa_harness import fun_equipment, fun_terrain as terrain


def shot(owner=0, weapon=5, mask=0):
    return motion.SHOT.pack(0., 0., 0., 1., 0., 0., 2., 0., weapon, owner, 1, 0, mask, 30)


def first_step(data):
    return list(motion.original(data, [SimpleNamespace(shot_count=x) for x in (0, 0, 12)], 3))


class ManagerTest(unittest.TestCase):
    def test_pickup_requires_one_reused_slot_and_a_single_collector(self):
        def record(life):
            return struct.pack("<fffh2xiB11x", 1., 2., 3., 10, life, 255)

        frames = [None, None, SimpleNamespace(counter=40),
                  SimpleNamespace(players=2, counter=44, car=lambda i, off: 180 if i and off == 0x9dc else 0)]
        slots = [record(5)*2, record(4)+record(100)]
        capture = SimpleNamespace(pool=slots.__getitem__, checkpoints=frames)
        self.assertEqual(fun_equipment.pickup_from_pool(capture, 1), (1, 1, 1, 10))
        for slots[1] in (record(4)*2, record(100)*2):
            with self.assertRaises(ValueError):
                fun_equipment.pickup_from_pool(capture, 1)
        slots[1] = record(100)+record(4)
        frames[-1].car = lambda i, off: 180
        with self.assertRaises(ValueError):
            fun_equipment.pickup_from_pool(capture, 1)

    def test_twelve_shots_and_reordered_owners(self):
        records = [motion.ROW.pack(0, i, 12, 3, shot(i//6), shot(i//6), bytes(160)) for i in range(12)]
        rows = first_step(b"".join(records))
        self.assertEqual(motion.verify_interaction("busy", rows, [])["simultaneous"], 12)
        a = Sample(0, {"counter": 0}, {"motion": rows[-1]})
        swapped = [dict(r) for r in rows[-1]]
        swapped[5]["owner"], swapped[6]["owner"] = 1, 0
        b = Sample(0, {"counter": 0}, {"motion": swapped})
        diff = compare((grid.GAME[1],), [a], [b], expected=1, strict=True, pools={"motion": motion.FIELDS})["first_divergence"]
        self.assertEqual((diff["entity"], diff["field"]), ("motion[5]", "owner"))
        for bad in (records[:8], records[:-1], records[1:]+records[:1], records*2, []):
            with self.assertRaises(ValueError):
                first_step(b"".join(bad))
        with self.assertRaises(struct.error):
            first_step(b"".join(records)[:-1])

    def test_manager_identity_and_target_continuity(self):
        def guided(target):
            return dict(owner=1, weapon=1, target=target)
        first = [guided(2), dict(owner=2, weapon=8, target=-1)]
        rows = [[], [], first, [guided(0)]]
        self.assertEqual(motion.verify_interaction("retarget", rows, [])["retarget_tick"], 1)
        with self.assertRaisesRegex(ValueError, "target change"):
            motion.verify_interaction("retarget", [first, [], [guided(0)]], [])
        for first_mask, second_mask in ((1, 4), (4, 0)):
            frame = SimpleNamespace(tick=0, shots=shot(1, 8, first_mask) + shot(1, 8, second_mask))
            with self.assertRaisesRegex(ValueError, "persistent"):
                motion.verify_interaction("persistent", rows, [frame])
        frame = SimpleNamespace(tick=7, shots=shot(1, 8, 5))
        self.assertEqual(motion.verify_interaction("persistent", rows, [frame])["persistent_tick"], 7)

    def test_contact_mask_and_immunity_precede_first_accepted_hit(self):
        # The predicate succeeds three times. Owner immunity and P1's
        # existing hit bit leave only the third test eligible.
        steps = [dict(slot=0, owner=0, weapon=8)]
        samples = [Sample(1, {}, {"motion": steps})]
        rows = [(1, 0, i, 1, 0, 8, 1, 2) for i in range(3)]
        original, = motion.attach_contacts(samples, rows, 3)
        self.assertEqual(original.pools["hits"], [dict(sequence=0, owner=0, participant=2, weapon=8)])
        native, = motion.attach_contacts(samples, rows, 3, [(1, 0, 1, 8)])
        self.assertEqual(native.pools["hits"][0]["participant"], 1)
        for wrong in (rows[1:], rows[:-1], rows[::-1], rows*2, [(1, 1, 0, 1, 0, 8, 1, 2)]):
            with self.assertRaises(ValueError):
                list(motion.attach_contacts(samples, wrong, 3))

    def test_actions_retain_consumption_then_empty_edge(self):
        def row(tick, held, ammo):
            return Sample(tick, {"p0.buttons": held, "p0.front0_ammo": ammo,
                                 "p0.extra_ammo": 0, "p0.rear_ammo": 0})
        events = []
        rows = [row(-1, 0, 1), row(0, 1, 0), row(1, 1, 0), row(2, 0, 0), row(3, 1, 0)]
        list(fun_equipment.actions(rows, 1, events))
        self.assertEqual([(e["tick"], e["rejected"]) for e in events], [(0, 0), (3, 1)])

    def test_cluster_is_created_only_after_the_manager_pass(self):
        zero = SimpleNamespace(shot_count=0)
        born = SimpleNamespace(shot_count=8, shots=shot(weapon=9)*8)
        self.assertEqual(list(motion.original(b"", [zero, zero, born], 2)), [[], [], []])
        with self.assertRaisesRegex(ValueError, "manager calls"):
            list(motion.original(b"", [zero, zero, born, born], 2))
        born.shots = shot(weapon=0)*8
        with self.assertRaisesRegex(ValueError, "manager calls"):
            list(motion.original(b"", [zero, zero, born], 2))

    def test_terrain_preserves_order_and_detects_truncation(self):
        header = terrain.HEADER.pack(504, 0, 2, 120)
        first = terrain.TRIANGLE.pack(2, 1, 3)+bytes(58)
        second = terrain.TRIANGLE.pack(8, 1, 3)+bytes(58)
        self.assertEqual(list(terrain.candidates(header+first+second)), [(504, 120, [first, second])])
        with self.assertRaisesRegex(ValueError, "incomplete"):
            list(terrain.candidates(header+first+second[:-1]))
        rows = b"".join(terrain.HEIGHT.pack(504, 0, height, 1., i, 1, 3, 0)
                        for i, height in enumerate((2., 1., 0.5, 1.5)))
        self.assertEqual(terrain.selected_faces(rows), {504: ((2, 1, 3), 0.5)})
        for bad in ([(503,)*8], [(504,)*8]*2, [(505,)*8]):
            with self.assertRaises(ValueError):
                list(terrain.project(bad, 504, 504))

    def test_empty_and_truncated_native_slots(self):
        self.assertEqual(list(grid.parse_shots(["T,0,0"], 3, 0)), [[], [], []])
        for lines in ([], ["T,0,501"], ["T,0,9"], ["T,0,0", "T,0,0"]):
            with self.assertRaises(ValueError):
                list(grid.parse_shots(lines, 3, 0))

    def test_pair_permutation_and_discontinuous_pose(self):
        records = bytearray(contact.ROW*6)
        for i, (a, b) in enumerate([(1, 0), (2, 0), (2, 1)]*2):
            struct.pack_into("<4I", records, i*contact.ROW, 0, a, b, 0)
        row, = contact.reference(records, 0, 3)
        self.assertEqual(len(row.values), len(contact.fields(3)))
        with self.assertRaisesRegex(ValueError, "pair header"):
            list(contact.reference(records[contact.ROW:]+records[:contact.ROW], 0, 3))
        struct.pack_into("<d", records, contact.ROW*5+16, 0.25)
        with self.assertRaisesRegex(ValueError, "discontinuous"):
            list(contact.reference(records, 0, 3))


if __name__ == "__main__":
    unittest.main()

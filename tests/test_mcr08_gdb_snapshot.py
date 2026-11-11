"""Focused checks for the opt-in MCR-08 scene-composition trace."""
import importlib.util
import pathlib
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "analysis/scripts/mcr03-winedbg-map-call.py"
SPEC = importlib.util.spec_from_file_location("mcr03_winedbg_map_call", SCRIPT)
trace = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(trace)


class Mcr08GdbSnapshotTest(unittest.TestCase):
    def test_memory_dumps_use_gdb_compatible_unparenthesized_addresses(self):
        with tempfile.TemporaryDirectory() as directory:
            commands = trace.scene_composition_snapshot_gdb_commands(
                12345, pathlib.Path(directory)
            )

        dump_lines = [
            line for line in commands.splitlines()
            if line.startswith("dump binary memory ")
        ]
        self.assertEqual(len(dump_lines), 11)
        for line in dump_lines:
            fields = line.split()
            self.assertEqual(len(fields), 6, line)
            self.assertNotIn("(", fields[-2], line)
            self.assertNotIn(")", fields[-2], line)
            self.assertNotIn("(", fields[-1], line)
            self.assertNotIn(")", fields[-1], line)

    def test_trace_keeps_same_frame_scene_and_flip_breakpoints(self):
        with tempfile.TemporaryDirectory() as directory:
            commands = trace.scene_composition_snapshot_gdb_commands(
                12345, pathlib.Path(directory)
            )

        self.assertIn("break *0x421880", commands)
        self.assertIn("break *0x421913", commands)
        self.assertIn("MCR08_SCENE_RENDER_ARGS", commands)
        self.assertIn("MCR08_SCENE_VIEW", commands)
        self.assertIn("MCR08_VEHICLE_AFTER_RENDER", commands)

    def test_projected_body_trace_captures_before_and_after_face_call(self):
        with tempfile.TemporaryDirectory() as directory:
            commands = trace.projected_body_snapshot_gdb_commands(
                12345, pathlib.Path(directory)
            )

        breakpoints = [
            line for line in commands.splitlines()
            if line.startswith("break *")
        ]
        self.assertEqual(breakpoints, [
            "break *0x00424278",
            "break *0x004242c8 if $mcr08_body_face_pending == 1",
            "break *0x4242cd if $mcr08_body_face_pending == 2",
            "break *0x423eb5 if *(int *)($ecx + 0x48) == 198",
            "break *0x423eba if $mcr08_quad_pending == 1",
        ])
        lines = commands.splitlines()
        face_break_index = lines.index(breakpoints[1])
        self.assertEqual(lines[face_break_index - 1], "end")
        self.assertEqual(lines[-2:], ["set $mcr08_quad_pending = 0", "continue"])
        self.assertGreater(lines.index("continue", face_break_index), face_break_index)
        self.assertIn("MCR08_PROJECTED_BODY_RETURN", commands)
        self.assertIn("MCR08_FACE_CALL_PRE", commands)
        self.assertIn("MCR08_BODY_FACE_BUFFER_METADATA", commands)
        self.assertIn("MCR08_BODY_WHEEL_RENDERER_STATE_CAPTURE=passed", commands)
        self.assertIn("$mcr08_body_renderer+0x280 $mcr08_body_renderer+0x2cc", commands)
        self.assertIn("$mcr08_body_renderer + 0x40", commands)
        self.assertIn("$mcr08_body_renderer + 0x48", commands)
        dump_lines = [
            line for line in commands.splitlines()
            if line.startswith("dump binary memory ")
        ]
        self.assertEqual(len(dump_lines), 17)
        self.assertIn("MCR08_BODY_FACE_POST_CAPTURE=passed", commands)
        self.assertFalse(any("before-137a0.rgb565" in line for line in dump_lines))
        for line in dump_lines:
            fields = line.split()
            self.assertEqual(len(fields), 6, line)
            self.assertNotIn("(", fields[-2], line)
            self.assertNotIn(")", fields[-2], line)
            self.assertNotIn("(", fields[-1], line)
            self.assertNotIn(")", fields[-1], line)


if __name__ == "__main__":
    unittest.main()

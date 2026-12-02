"""Asset-free checks for original frontend input translation and evidence gates."""
import importlib.util
from pathlib import Path
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "analysis/scripts/mcr_frontend_walk_original.py"
spec = importlib.util.spec_from_file_location("frontend_original_walk", SCRIPT)
walk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(walk)


class OriginalWalkTest(unittest.TestCase):
    def test_key_names_are_translated_for_win32_helper(self):
        steps = [{"action": "key", "key": key, "expect": "screen"}
                 for key in ("Escape", "BackSpace", "Return", "space")]
        text = walk.commands({"steps": steps})
        self.assertIn("gamekey Backspace\n", text)
        self.assertIn("gamekey Enter\n", text)
        self.assertIn("gamekey Space\n", text)
        steps.append({"action": "key", "key": "UnknownKey", "expect": "screen"})
        with self.assertRaisesRegex(ValueError, "unsupported Win32 scenario key"):
            walk.commands({"steps": steps})

    def test_bounded_quit_does_not_hide_unrelated_runner_failure(self):
        expected = ["shot w00", "quit"]
        result = "Wine entrypoint process exit status: 1"
        output = "Wine returned a nonzero status"
        self.assertEqual(
            walk.validate_runner_termination(1, output, result, expected),
            "wine-exit-one-after-driver-quit")
        self.assertEqual(walk.validate_runner_termination(0, "", "", expected),
                         "runner-exit-zero")
        with self.assertRaisesRegex(RuntimeError, "original runner failed"):
            walk.validate_runner_termination(1, "hash verification failed",
                                             result, expected)
        with self.assertRaisesRegex(RuntimeError, "original runner failed"):
            walk.validate_runner_termination(2, output, result, expected)
        with self.assertRaisesRegex(RuntimeError, "original runner failed"):
            walk.validate_runner_termination(1, output, result, ["shot w00"])

    def test_driver_rejects_failed_or_missing_actions(self):
        expected = ["click 1 2", "gamekey Backspace", "shot w00", "quit"]
        good = ("t=0.0 click 1 2\nsent XTEST left click\n"
                "t=1.0 gamekey Backspace\n"
                "SendInput Backspace scan-code=0x0e key-down=1 key-up=1\n"
                "t=2.0 shot w00\nt=3.0 quit\n")
        with tempfile.TemporaryDirectory() as directory:
            run = Path(directory)
            (run / "w00.png").touch()
            walk.validate_drive_log(good, expected, run)
            with self.assertRaisesRegex(RuntimeError, "Win32 key failed"):
                walk.validate_drive_log(
                    good.replace("SendInput Backspace scan-code=0x0e key-down=1 key-up=1",
                                 "usage: mcr03-win32-sendinput.exe KEY MILLISECONDS"),
                    expected, run)
            with self.assertRaisesRegex(RuntimeError, "complete command sequence"):
                walk.validate_drive_log(good.replace("t=3.0 quit\n", ""), expected, run)
            (run / "w00.png").unlink()
            with self.assertRaisesRegex(RuntimeError, "screenshot missing"):
                walk.validate_drive_log(good, expected, run)


if __name__ == "__main__":
    unittest.main()

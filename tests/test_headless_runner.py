"""Asset-free safety checks for the Wine runner entry point."""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
RUNNER = ROOT / "analysis/scripts/run-mcr03-wine.sh"
LOGGER = ROOT / "analysis/scripts/mcr03-bounded-log.py"
KEY_HELPER = ROOT / "analysis/scripts/mcr03-x11-key.py"


@unittest.skipUnless(os.name == "posix" and shutil.which("bash"), "requires POSIX bash")
class RunnerSafetyTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="mcr-runner-test-")
        self.addCleanup(self.temp.cleanup)
        self.bin = pathlib.Path(self.temp.name)
        (self.bin / "dirname").symlink_to(shutil.which("dirname"))
        (self.bin / "readlink").symlink_to(shutil.which("readlink"))
        self.marker = self.bin / "executed"
        for name in ("bwrap", "env", "findmnt", "flock", "python3", "rg", "sha256sum", "strace", "timeout", "wine", "wineboot", "wineserver", "winepath"):
            stub = self.bin / name
            stub.write_text("#!/bin/sh\nprintf invoked > \"$MCR_TEST_MARKER\"\nexit 99\n")
            stub.chmod(0o755)
        self.env = {"PATH": str(self.bin), "HOME": self.temp.name, "MCR_TEST_MARKER": str(self.marker)}

    def run_runner(self, *args, runner=RUNNER, **env):
        return subprocess.run([shutil.which("bash"), str(runner), *args], env={**self.env, **env}, text=True, capture_output=True, timeout=10)

    def test_missing_xvfb_fails_without_host_fallback_or_execution(self):
        result = self.run_runner("/not-a-disc", DISPLAY=":0", WAYLAND_DISPLAY="wayland-0", XDG_RUNTIME_DIR="/run/user/1000")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("headless dependency not found: Xvfb", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_invalid_language_fails_before_setup(self):
        result = self.run_runner("/not-a-disc", MCR03_GAME_LANGUAGE="invalid")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("MCR03_GAME_LANGUAGE must be english, german, or profile", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_explicit_host_mode_requires_a_display(self):
        result = self.run_runner("--display-mode", "host", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("neither a usable Wayland socket nor an X11 display", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_wayland_path_cannot_escape_the_masked_runtime(self):
        result = self.run_runner("/not-a-disc", WAYLAND_DISPLAY="../../host.sock", XDG_RUNTIME_DIR="/run/user/1000")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot safely mask the host Wayland socket", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_trailer_input_delay_is_bounded_before_setup(self):
        result = self.run_runner("--skip-trailer-after", "121", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--skip-trailer-after must be at most 120 seconds", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_mouse_input_coordinates_are_bounded_before_setup(self):
        result = self.run_runner("--click-after", "10", "1024", "100", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--click-after coordinates must fit the 1024x768 private display", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_pointer_motion_coordinates_and_delay_are_bounded_before_setup(self):
        for args, message in (
            (("--move-after", "10", "1024", "100"), "coordinates must fit"),
            (("--move-after", "181", "10", "100"), "delay must be at most 180 seconds"),
        ):
            result = self.run_runner(*args, "/not-a-disc")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(message, result.stderr)
            self.assertFalse(self.marker.exists())

    def test_key_hold_duration_is_bounded_before_setup(self):
        result = self.run_runner("--key-hold-after", "10", "Up", "10001", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--key-hold-after duration must be at most 10000 milliseconds", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_key_hold_name_is_bounded_before_setup(self):
        result = self.run_runner("--key-hold-after", "10", "Up;id", "1000", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--key-hold-after key must contain only letters, digits, or underscores", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_win32_key_hold_delay_is_bounded_before_setup(self):
        result = self.run_runner(
            "--win32-key-hold-after", "121", "Escape", "500", "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(
            "--win32-key-hold-after delay must be at most 120 seconds",
            result.stderr,
        )
        self.assertFalse(self.marker.exists())

    def test_win32_key_hold_name_is_bounded_before_setup(self):
        result = self.run_runner(
            "--win32-key-hold-after", "120", "Escape;id", "500", "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(
            "--win32-key-hold-after key must contain only letters, digits, or underscores",
            result.stderr,
        )
        self.assertFalse(self.marker.exists())

    def test_win32_key_hold_is_accepted_with_bounded_headless_capture(self):
        result = self.run_runner(
            "--win32-key-hold-after",
            "120",
            "Escape",
            "500",
            "/not-a-disc",
            DISPLAY=":0",
            MCR03_CAPTURE_SCREEN="1",
            MCR03_CAPTURE_DELAY_SECONDS="140",
            MCR03_TIMEOUT_SECONDS="150",
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("headless dependency not found: Xvfb", result.stderr)
        self.assertNotIn("--win32-key-hold-after", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_race_start_gate_wait_is_bounded_before_setup(self):
        result = self.run_runner(
            "--key-hold-after-race-start", "10", "61", "Up", "1000", "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--key-hold-after-race-start wait must be at most 60 seconds", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_key_helper_rejects_long_hold_before_display_access(self):
        result = subprocess.run(
            [sys.executable, str(KEY_HELPER), "Up", "--hold-ms", "10001"],
            text=True,
            capture_output=True,
            timeout=5,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--hold-ms must be at most 10000 milliseconds", result.stderr)

    def test_key_helper_bounds_race_start_gate_before_display_access(self):
        result = subprocess.run(
            [sys.executable, str(KEY_HELPER), "Up", "--wait-for-green-start", "61"],
            text=True,
            capture_output=True,
            timeout=5,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--wait-for-green-start must be from 1 through 60 seconds", result.stderr)

    def test_key_helper_accepts_ungated_bounded_sendinput(self):
        helper = ROOT / "analysis/raw/mcr03-win32-sendinput.exe.so"
        if not helper.is_file() or not os.access(helper, os.X_OK):
            self.skipTest("Wine SendInput helper has not been built")
        result = subprocess.run(
            [
                sys.executable,
                str(KEY_HELPER),
                "Escape",
                "320",
                "240",
                "--hold-ms",
                "500",
                "--sendinput-helper",
                str(helper),
            ],
            env={**os.environ, "DISPLAY": "", "XAUTHORITY": ""},
            text=True,
            capture_output=True,
            timeout=5,
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("expected a private numbered X11 display", result.stderr)

    def test_scheduled_capture_is_bounded_before_setup(self):
        result = self.run_runner("--capture-at", "241", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--capture-at delay must be at most 240 seconds", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_intro_capture_bound_is_accepted_before_display_check(self):
        result = self.run_runner("--capture-at", "240", "/not-a-disc", MCR03_TIMEOUT_SECONDS="245")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("headless dependency not found: Xvfb", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_late_qa_capture_is_bounded_by_runtime_in_either_arg_order(self):
        # Give the dependency checks readable test files. Missing Xvfb
        # stops the runner before any display or game process can start.
        runner = self.bin / RUNNER.relative_to(ROOT)
        runner.parent.mkdir(parents=True)
        shutil.copyfile(RUNNER, runner)
        shim = self.bin / "analysis/raw/qa-harness/bin/dinput.dll"
        shim.parent.mkdir(parents=True)
        shim.touch()
        config = self.bin / "qa.txt"
        config.write_text("MODE=batch\n")
        for delay, expected in (("416", "headless dependency not found: Xvfb"),
                                ("720", "--capture-at delay must be before runtime timeout")):
            qa, capture = ["--qa-shim-config", str(config)], ["--capture-at", delay]
            for args in (qa + capture, capture + qa):
                with self.subTest(args=args):
                    result = self.run_runner(*args, "/not-a-disc", runner=runner,
                                             MCR03_TIMEOUT_SECONDS="720")
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(expected, result.stderr)
                    self.assertFalse(self.marker.exists())

    def test_capture_burst_count_is_bounded_before_setup(self):
        result = self.run_runner(
            "--capture-burst-after", "20", "21", "50", "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(
            "--capture-burst-after count must be from 2 through 20",
            result.stderr,
        )
        self.assertFalse(self.marker.exists())

    def test_file_io_trace_flag_is_bounded_before_setup(self):
        result = self.run_runner("/not-a-disc", MCR03_TRACE_FILE_IO="true")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("MCR03_TRACE_FILE_IO must be 0 or 1", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_mcr08_scene_composition_flag_is_bounded_before_setup(self):
        result = self.run_runner(
            "/not-a-disc", MCR08_SCENE_COMPOSITION_TRACE="true"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("MCR08_SCENE_COMPOSITION_TRACE must be 0 or 1", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_mcr08_scene_composition_requires_mcr07_scene_array_trace(self):
        result = self.run_runner(
            "/not-a-disc", MCR08_SCENE_COMPOSITION_TRACE="1"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(
            "MCR08_SCENE_COMPOSITION_TRACE requires MCR07_SCENE_ARRAY_TRACE=1",
            result.stderr,
        )
        self.assertFalse(self.marker.exists())

    def test_mcr08_scene_composition_accepts_existing_array_trace_switch(self):
        result = self.run_runner(
            "/not-a-disc",
            MCR07_SCENE_ARRAY_TRACE="1",
            MCR08_SCENE_COMPOSITION_TRACE="1",
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("MCR08_SCENE_COMPOSITION_TRACE", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_mcr08_projected_body_trace_flag_is_bounded(self):
        result = self.run_runner("/not-a-disc", MCR08_PROJECTED_BODY_TRACE="true")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("MCR08_PROJECTED_BODY_TRACE must be 0 or 1", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_mcr08_projected_body_trace_rejects_composition_trace(self):
        result = self.run_runner(
            "/not-a-disc",
            MCR07_SCENE_ARRAY_TRACE="1",
            MCR08_SCENE_COMPOSITION_TRACE="1",
            MCR08_PROJECTED_BODY_TRACE="1",
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(
            "MCR08_PROJECTED_BODY_TRACE cannot be combined with MCR08_SCENE_COMPOSITION_TRACE",
            result.stderr,
        )
        self.assertFalse(self.marker.exists())

    def test_mcr08_projected_body_trace_accepts_opt_in(self):
        result = self.run_runner("/not-a-disc", MCR08_PROJECTED_BODY_TRACE="1")
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("MCR08_PROJECTED_BODY_TRACE", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_log_sink_caps_and_drains_output(self):
        output = self.bin / "log"
        data = b"x" * (17 * 1024 * 1024)
        subprocess.run([sys.executable, str(LOGGER), str(output)], input=data, check=True, timeout=15)
        written = output.read_bytes()
        self.assertTrue(written.endswith(b"[diagnostic output truncated]\n"))
        self.assertLess(len(written), len(data))

    def test_qa_shim_config_rejects_missing_file_before_setup(self):
        result = self.run_runner("--qa-shim-config", "/nonexistent/qa.txt", "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--qa-shim-config file is not readable", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_qa_shim_io_dir_requires_config_before_setup(self):
        result = self.run_runner("--qa-io-dir", self.temp.name, "/not-a-disc")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--qa-io-dir requires --qa-shim-config", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_qa_shim_config_requires_headless_mode_before_setup(self):
        cfg = self.bin / "qa.txt"
        cfg.write_text("MODE=batch\n", encoding="utf-8")
        result = self.run_runner(
            "--display-mode", "host", "--qa-shim-config", str(cfg), "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--qa-shim-config is available only in headless mode", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_qa_shim_config_requires_game_run_before_setup(self):
        cfg = self.bin / "qa.txt"
        cfg.write_text("MODE=batch\n", encoding="utf-8")
        result = self.run_runner(
            "--smoke-only", "--qa-shim-config", str(cfg), "/not-a-disc"
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("--qa-shim-config requires a game run", result.stderr)
        self.assertFalse(self.marker.exists())

    def test_native_directplay_rejects_host_launcher_and_qa_shim_before_setup(self):
        cfg = self.bin / "qa.txt"
        cfg.write_text("MODE=batch\n", encoding="utf-8")
        for args, message in (
            (("--display-mode", "host"), "available only in headless mode"),
            (("--launcher",), "only for the game entry point"),
            (("--qa-shim-config", str(cfg)), "cannot be combined with --qa-shim-config"),
        ):
            result = self.run_runner("--native-directplay", *args, "/not-a-disc", DISPLAY=":0")
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("--native-directplay", result.stderr)
            self.assertIn(message, result.stderr)
            self.assertFalse(self.marker.exists())

    def test_paired_observations_refuse_unisolated_or_ambiguous_setup(self):
        for args, message in (
            (("--paired-capture", "screens", "--drive"), "requires --native-directplay"),
            (("--paired-capture", "inputs", "--native-directplay"), "requires --native-directplay"),
            (("--paired-capture", "inputs", "--native-directplay", "--drive",
              "--smoke-only"), "requires --native-directplay"),
            (("--paired-capture", "inputs", "--native-directplay", "--drive",
              "--display-mode", "host"), "available only in headless mode"),
            (("--paired-capture", "inputs", "--native-directplay", "--drive",
              "--qa-shim-config", "anything"), "cannot be combined"),
            (("--paired-capture", "inputs", "--native-directplay", "--drive",
              "--click-after", "2", "10", "10"), "accepts driver inputs only"),
            (("--paired-capture", "../../config"), "screens, inputs, objectives or delivery"),
            (("--paired-seats", "51"), "one digit per peer"),
            (("--paired-seats", "21"), "requires --paired-capture"),
        ):
            with self.subTest(args=args):
                result = self.run_runner(*args, "/not-a-disc", DISPLAY=":0")
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(message, result.stderr)
                self.assertFalse(self.marker.exists())

    def test_paired_observer_cannot_replace_offline_shim(self):
        from analysis.qa_harness.build_shim import build_shim
        with self.assertRaisesRegex(ValueError, "separate run directory"):
            build_shim(paired=True)
        with self.assertRaisesRegex(ValueError, "paired input"):
            build_shim(self.bin, objectives=True)
        with self.assertRaises(ValueError):
            build_shim(self.bin, delivery=True)
        with self.assertRaisesRegex(ValueError, "offline QA options"):
            build_shim(self.bin, paired=True, circuit_ledger=True)

    def test_native_directplay_is_opt_in_isolated_and_hash_pinned(self):
        source = RUNNER.read_text(encoding="utf-8")
        self.assertIn("\nNATIVE_DPLAY=0\n", source)
        self.assertIn('\nWINE_PREFIX="$REPO_ROOT/analysis/raw/wine-mcr03"\n', source)
        self.assertIn('NATIVE_DPLAY_PREFIX="$REPO_ROOT/analysis/raw/wine-mcr03-dplay"', source)
        self.assertEqual(len(re.findall(r'"dp\w+\.(?:dll|exe):[0-9a-f]{64}"', source)), 4)
        self.assertIn("NET_ARGS=(--unshare-net)", source)
        self.assertIn("unshare --user --map-root-user --net --", source)
        self.assertIn("ip route add default dev lo &&", source)
        self.assertIn("sandbox network is not loopback-only", source)
        self.assertIn("--unshare-uts --hostname mcr-sandbox", source)
        self.assertNotIn("--cap-add", source)
        self.assertIn("--tmpfs /run/systemd", source)

    def test_default_timeout_cap_is_245_without_qa_shim(self):
        result = self.run_runner("/not-a-disc", MCR03_TIMEOUT_SECONDS="246")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("runtime and capture delay must be at most 245 seconds", result.stderr)
        self.assertFalse(self.marker.exists())


if __name__ == "__main__":
    unittest.main()

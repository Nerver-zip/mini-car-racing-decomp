"""Isolated Versus observation. The plans contain no mid-race state writes."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess

from . import fun_capture as fc, race_commands
from .fun_capture import digest, require
from .fun_duel_run import load_seeded_profile, PROFILE, UNSET_ENV
from .fun_purchase_contact_run import RUNNER, RUN_ROOT, ROOT, SHIM_DLL, EXE, DAT
from .telemetry import mask_to_original_input

SCHEMA = "mcr.versus-observation.v1"
CPU_SCHEMA = "mcr.versus-observation.v2"
DIRECTORY = RUN_ROOT / "readiness"
SEED = {"drivers": [["Alpha", 0]], "players": [0, -1, -1, -1]}
CHANNELS = ("commands.bin", "fun_oracle.bin", "fun_oracle_rng.bin", "telemetry.bin")
# End inclusive, initial money slider X, human inputs in coordinator ticks.
CONTROLLER_CASES = {"cpu-lap", "cpu-gear", "versus-direction", "versus-forward"}
CASES = {
    "versus-2": (960, 486, ((500, 780, 1),)),
    # P0 keys from mcr_versus_tracks, course 0, default seed, one CPU.
    # The retired nearest-line rule warned at tick 922 in this forward turn.
    "versus-forward": (960, 386, (
        (360, 384, 1), (384, 402, 5), (402, 438, 1), (438, 444, 9),
        (444, 456, 1), (456, 462, 5), (462, 468, 1), (468, 474, 9),
        (474, 486, 1), (486, 492, 5), (492, 498, 1), (498, 504, 9),
        (504, 510, 1), (510, 516, 5), (516, 522, 1), (522, 528, 9),
        (528, 540, 1), (540, 546, 9), (546, 600, 1), (600, 606, 5),
        (606, 612, 1), (612, 618, 9), (618, 768, 1), (768, 780, 9),
        (780, 792, 1), (792, 846, 9), (846, 852, 1), (852, 864, 9),
        (864, 888, 1), (888, 894, 9), (894, 900, 1), (900, 906, 5),
        (906, 912, 1), (912, 924, 9), (924, 930, 5), (930, 948, 1),
        (948, 954, 5), (954, 960, 1),
    )),
    "versus-direction": (1350, 386, ((360, 420, 1), (420, 540, 5), (540, 1350, 1))),
    "versus-lap": (4000, 386, ((360, 438, 5), (438, 540, 1))),
}
CASES["cpu-lap"] = CASES["versus-lap"]
CASES["cpu-gear"] = CASES["versus-2"]


def plan(name, shim):
    end, money, spans = CASES[name]
    route = [[35, 320, 240], [48, 80, 154], [61, 80, 400], [105, 319, 412], [109, 444, 449],
             [115, 320, 100], [118, 386, 201], [121, 406, 234], [124, money, 267], [128, 231, 300],
             [135, 439, 432], [142, 55, 440], [149, 442, 449]]
    config = f"""MODE=batch
ALLOW_FALSE_START=1
CAPTURE_EVERY=0
RENDER_STRIDE=20
MAX_SIM_TICKS={end+10}
MAX_TOTAL_STEPS=9000
EXIT_ON_DONE=1
COMMAND_TRACE={2 if name in CONTROLLER_CASES else 1}
FUN_ORACLE_END={end}
FUN_ORACLE_SEED=10000
FUN_RNG_TRACE=1
FUN_COSMETIC_RNG_FULL=1
FUN_COLLISION_TRACE=1
"""
    if name == "cpu-gear":
        config += f"FUN_TRACE=1\nFUN_REAR_TRACE=1\nFUN_REAR_TRACE_END={end}\n"
    config += "".join(f"KEY={start}:{stop}:0x{mask:02x}\n" for start, stop, mask in spans)
    contract = dict(schema=CPU_SCHEMA if name in CONTROLLER_CASES else SCHEMA, route=route, seed_profile=SEED, end=end,
                    exe_sha256=fc.EXE_SHA, dat_sha256=fc.DAT_SHA, shim_sha256=shim,
                    config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest(),
                    profile_sha256=hashlib.sha256(load_seeded_profile(SEED)).hexdigest())
    return contract, config


def capture(name, out):
    capture_observation(out, *plan(name, digest(SHIM_DLL)))


@contextmanager
def profile_lock(directory):
    # The Wine runner locks its prefix after the harness has staged the INI.
    # Reserve the entire backup, observation and restore interval here.
    import fcntl
    with (directory / ".observation.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise ValueError("another observation owns the dedicated profile") from error
        yield


def capture_observation(out, contract, config, *, timeout=420, multiplayer=True, profile=None,
                        circuit_keys=(), preserve_profile=False, audio_runtime=None):
    """Use the isolated runner with a synthetic single-player profile and entry gates."""
    require(out.resolve().parent == DIRECTORY.resolve(), "unexpected output location")
    require(digest(EXE) == fc.EXE_SHA and digest(DAT) == fc.DAT_SHA, "canonical media required")
    refs = DIRECTORY / "entry-refs"
    gates = ("@visible", refs / "main_menu.bin")
    if multiplayer:
        gates += (refs / "mp_entry.bin",)
    require(all(ref.is_file() for ref in gates[1:]), "missing private entry references")
    with profile_lock(DIRECTORY):
        _capture_locked(out, contract, config, timeout, profile, circuit_keys, preserve_profile,
                        gates, audio_runtime)


def _capture_locked(out, contract, config, timeout, profile, circuit_keys, preserve_profile,
                    gates, audio_runtime):
    out.mkdir(exist_ok=False)
    io = out / "qa-io"
    io.mkdir()
    for index, data in enumerate(circuit_keys, 1):
        (io / f"circuit{index}.keys").write_bytes(data)
    cfg = out / "config.txt"
    cfg.write_text(config, encoding="ascii")
    (out / "plan.json").write_text(json.dumps(contract, indent=2))
    args = ["bash", RUNNER, "--qa-shim-config", cfg, "--qa-io-dir", io]
    for i, step in enumerate(contract["route"]):
        if i < len(gates):
            args += ["--click-gated", *map(str, step), str(gates[i]), "60"]
        else:
            args += ["--click-after", *map(str, step)]
    if contract.get("trace_bpf"):
        args += ["--qa-trace-bpf"]
    for action in contract.get("qa_clicks", ()):
        args += ["--qa-click-on", *map(str, action)]
    for when in contract.get("menu_frames", ()):
        args += ["--capture-at", str(when)]
    env = {k: v for k, v in os.environ.items() if k not in UNSET_ENV}
    if audio_runtime is not None:
        env["MCR03_AUDIO_RUNTIME_DIR"] = str(audio_runtime)
    env.update(MCR03_TIMEOUT_SECONDS=str(timeout), MCR03_CAPTURE_SCREEN="1", MCR03_CAPTURE_DELAY_SECONDS=str(contract["route"][-1][0]+44))
    before = digest(PROFILE) if PROFILE.exists() else None
    backup = out / "profile-before.ini"
    if before:
        shutil.copy2(PROFILE, backup)
    manifest = dict(status="invalid", plan_sha256=digest(out / "plan.json"), profile_before_sha256=before)
    def interrupted(*_):
        raise SystemExit(143)

    prior = signal.signal(signal.SIGTERM, interrupted)
    try:
        PROFILE.write_bytes(load_seeded_profile(SEED) if profile is None else profile)
        require(digest(PROFILE) == contract["profile_sha256"], "profile write failed")
        run = subprocess.run([*args, "/mnt/asphalt"], env=env, cwd=ROOT, timeout=timeout+140,
                             text=True, capture_output=True)
        (out / "runner_stdout.log").write_text(run.stdout)
        (out / "runner_stderr.log").write_text(run.stderr)
        manifest["runner_exit"] = run.returncode
        evidence = [s.removeprefix("Evidence directory: ") for s in run.stdout.splitlines()
                    if s.startswith("Evidence directory: ")]
        require(len(evidence) == 1, f"missing or duplicate evidence path (runner exit {run.returncode}, "
                f"see {out / 'runner_stderr.log'})")
        manifest["evidence_dir"] = evidence[0]
        if preserve_profile and PROFILE.exists():
            saved = out / "profile-after.ini"
            shutil.copy2(PROFILE, saved)
            manifest["profile_after_sha256"] = digest(saved)
        fc.verify_runner(out, manifest)
        require(not run.returncode and digest(SHIM_DLL) == contract["shim_sha256"], "runner or shim changed")
        manifest["status"] = "observed"
    finally:
        if before:
            shutil.copy2(backup, PROFILE)
        else:
            PROFILE.unlink(missing_ok=True)
        signal.signal(signal.SIGTERM, prior)
        restored = before == (digest(PROFILE) if PROFILE.exists() else None)
        manifest.update(profile_restored=restored, outputs={
            f.name: dict(bytes=f.stat().st_size, sha256=digest(f)) for f in io.iterdir() if f.is_file()})
        if not restored:
            manifest["status"] = "invalid"
        (out / "manifest.json").write_text(json.dumps(manifest, indent=2))
        require(restored, "profile restore failed")


def observation_metadata(root):
    """Admit a completed run and its recorded input schedule before reading captures."""
    m = json.loads((root / "manifest.json").read_text())
    require(m["status"] == "observed" and m["profile_restored"] is True and m["runner_exit"] == 0,
            "unfinished observation")
    if m["profile_before_sha256"] is not None:
        require(digest(root / "profile-before.ini") == m["profile_before_sha256"], "changed profile backup")
    require(digest(root / "plan.json") == m["plan_sha256"], "changed observation plan")
    p = json.loads((root / "plan.json").read_text())
    fc.verify_runner(root, m)
    if p.get("qa_clicks"):
        evidence = Path(m["evidence_dir"])
        actual = (evidence / "qa-clicks.txt").read_text().splitlines()
        expected = [" ".join(map(str, (i, *row))) for i, row in enumerate(p["qa_clicks"], 1)]
        require(actual == expected, "missing or reordered QA menu actions")
        require(all((evidence / f"picker-qa-{i}.ppm").stat().st_size > 0
                    for i in range(1, len(actual)+1)), "missing QA menu frame")
    return m, p


def validate_observation(name, root, plan, channels):
    m, p = observation_metadata(root)
    expected, config = plan(name, p["shim_sha256"])
    require(p == expected and len(bytes.fromhex(p["shim_sha256"])) == 32, "wrong observation plan")
    io = root / "qa-io"
    fc.verify_channels(io, m["outputs"], channels=channels)
    require((root / "config.txt").read_bytes() == (io / "config.txt").read_bytes() == config.encode("ascii"),
            "undeclared control or setup")
    return m, io


def load(name, root):
    channels = (*CHANNELS, "controller.bin") if name in CONTROLLER_CASES else CHANNELS
    if name == "cpu-gear":
        channels = (*channels, "fun_rear_objects.bin")
    m, io = validate_observation(name, root, plan, channels)
    end, _, spans = CASES[name]
    return decode_race(m, io, end, spans, course=0, seed=10000, controller="controller.bin" in channels)


def decode_race(m, io, end, spans, *, course, seed, controller):
    state = dict(s.split("=", 1) for s in (io / "step_state.txt").read_text().splitlines() if "=" in s)
    require(state["STATE"] == "DONE" and int(state["COURSE_ID"]) == course and
            int(state["CALL_SEQ"]) == end + 10, "wrong course or incomplete Versus session")
    inputs = [[0, 0, 0] for _ in range(end+1)]
    for start, stop, mask in spans:
        for tick in range(start, stop):
            inputs[tick][0] |= mask
    with (io / "fun_oracle.bin").open("rb") as stream:
        frames = list(fc.frames(stream, dict(end=end, world=course, roster=[0, 1]), inputs, mode=0))
    draws = list(fc.rng_rows((io / "fun_oracle_rng.bin").read_bytes()))
    require(draws[0][0][3:5] == (0, 0x4191a7) and draws[0][0][-1] == seed
            and all(r[3] != 0 for r, _ in draws[1:]), "unexpected race seed or reseed")
    fc.verify_checkpoints(frames, draws, presentation_sites=(0x40bfda,))
    controls = [mask_to_original_input(row[0]) for row in inputs]
    cpu = (io / "controller.bin").read_bytes() if controller else None
    decisions = race_commands.decode((io / "commands.bin").read_bytes(), end, frames, controls, controller=cpu)
    return m, frames, decisions, controls


def observe(name, root):
    manifest, frames, decisions, _ = load(name, root)
    return dict(status="PASS", schema=CPU_SCHEMA if name in CONTROLLER_CASES else race_commands.SCHEMA,
                evidence_class="observation-only",
                run=Path(manifest["evidence_dir"]).name, manifest_sha256=digest(root / "manifest.json"),
                drivers=2, first_tick=-1, last_tick=decisions[-1].tick, ticks=len(decisions),
                human_polls=frames[-1].polls, refreshed=sum(d.refresh for d in decisions),
                held=sum(not d.refresh for d in decisions), acknowledgements=[
                    d.tick for d in decisions if d.command.clear_ack],
                decision_draws=sum(d.draws_after-d.draws_before for d in decisions))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "check"))
    parser.add_argument("name", choices=CASES)
    parser.add_argument("--second", action="store_true")
    args = parser.parse_args()
    root = DIRECTORY / (args.name + ("-repeat" if args.second else ""))
    try:
        if args.action == "capture":
            capture(args.name, root)
        print(json.dumps(observe(args.name, root), indent=2))
    except (ValueError, KeyError, TypeError, OSError, subprocess.TimeoutExpired) as exc:
        print("INVALID", exc)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

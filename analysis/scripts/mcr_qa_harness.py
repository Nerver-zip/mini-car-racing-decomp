#!/usr/bin/env python3
"""Unified CLI for Original-vs-Native differential QA and interactive play."""

from __future__ import annotations

import argparse
import dataclasses
import json
import os
import struct
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from analysis.qa_harness.build_shim import DEFAULT_OUT_DIR, build_shim, sha256_file
from analysis.qa_harness import drive_oracle, fun_oracle, oracle_suite, rng_oracle
from analysis.qa_harness.comparator import compare_runs, ppm_to_png
from analysis.qa_harness.interactive import (
    start_session,
    status_session,
    step_session,
    stop_session,
)
from analysis.qa_harness.native_adapter import (
    discover_native_viewer,
    probe_native_capabilities,
    run_native_replay,
)
from analysis.qa_harness.scenario import (
    PRESETS,
    build_zeitfahren_clicks,
    resolve_scenario,
    scenario_to_mcrtrace,
    scenario_to_original_replay,
    summary_dict,
    write_shim_config,
)
from analysis.qa_harness.telemetry import (
    ORACLE_MAGIC,
    classify_original_run,
    export_csv,
    export_jsonl,
    filter_sim_records,
    load_telemetry_bin,
    telemetry_to_mcrtrace,
    telemetry_to_original_replay,
)

RUNNER_SCRIPT = REPO_ROOT / "analysis" / "scripts" / "run-mcr03-wine.sh"


def ensure_shim_built(rebuild: bool = False) -> Path:
    dll = DEFAULT_OUT_DIR / "bin" / "dinput.dll"
    if rebuild or not dll.is_file():
        return build_shim(DEFAULT_OUT_DIR)
    return dll


def capture_original_run(
    *,
    scenario_name_or_path: str,
    iso_mount: Path,
    out_dir: Path,
    course: int | None = None,
    model: int | None = None,
    variant: int | None = None,
    render_stride: int | None = None,
    rebuild_shim: bool = False,
) -> dict:
    sc = resolve_scenario(
        scenario_name_or_path,
        course=course,
        model=model,
        variant=variant,
        render_stride=render_stride,
    )
    dll_path = ensure_shim_built(rebuild=rebuild_shim)
    out_dir.mkdir(parents=True, exist_ok=True)
    qa_io_dir = out_dir / "qa-io"
    qa_io_dir.mkdir(parents=True, exist_ok=True)
    cfg_path = out_dir / "config.txt"
    write_shim_config(cfg_path, sc, mode="batch")

    clicks, start_sec = build_zeitfahren_clicks(sc.course, sc.model)
    # Long bridge/lap routes can exceed the menu-only budget on software
    # rendering. Stay within the runner's 900 s cap for QA sessions.
    timeout_s = min(900, max(220, start_sec + 80 + sc.max_sim_ticks // 8))
    capture_delay_s = start_sec + 8

    cmd = [
        "bash",
        str(RUNNER_SCRIPT),
        "--qa-shim-config",
        str(cfg_path),
        "--qa-io-dir",
        str(qa_io_dir),
        "--skip-trailer-after",
        "60",
    ]
    for sec, x, y in clicks:
        cmd.extend(["--click-after", str(sec), str(x), str(y)])
    cmd.append(str(iso_mount))

    env = dict(os.environ)
    env["MCR03_TIMEOUT_SECONDS"] = str(timeout_s)
    env["MCR03_CAPTURE_SCREEN"] = "1"
    env["MCR03_CAPTURE_DELAY_SECONDS"] = str(capture_delay_s)

    proc = subprocess.run(
        cmd,
        cwd=str(REPO_ROOT),
        env=env,
        text=True,
        capture_output=True,
        check=False,
        timeout=timeout_s + 60,
    )
    (out_dir / "runner_stdout.log").write_text(proc.stdout, encoding="utf-8")
    (out_dir / "runner_stderr.log").write_text(proc.stderr, encoding="utf-8")
    if proc.returncode != 0:
        raise RuntimeError(
            f"Original Wine capture failed (exit={proc.returncode}): "
            f"{proc.stderr.strip() or proc.stdout.strip()}"
        )

    shim_log = qa_io_dir / "shim.log"
    if not shim_log.is_file():
        raise RuntimeError(f"QA shim did not produce shim.log in {qa_io_dir}")
    shim_text = shim_log.read_text(encoding="utf-8", errors="replace")
    if "verified QA hooks on canonical AsphaltDuell.exe" not in shim_text:
        raise RuntimeError(f"QA shim hooks did not verify cleanly:\n{shim_text}")

    telem_bin = qa_io_dir / "telemetry.bin"
    if not telem_bin.is_file():
        raise RuntimeError(f"Missing telemetry stream: {telem_bin}")

    all_recs = load_telemetry_bin(telem_bin)
    sim_recs = filter_sim_records(all_recs)
    if len(sim_recs) != sc.max_sim_ticks:
        raise RuntimeError(
            f"Truncated Original telemetry in {telem_bin}: "
            f"got {len(sim_recs)} sim ticks, expected {sc.max_sim_ticks}"
        )
    run_status = classify_original_run(all_recs)
    if run_status["false_start_detected"] and not sc.allow_false_start:
        raise RuntimeError(
            "Pre-green false start detected during non-false-start Original capture "
            f"(sim_tick={run_status['false_start_sim_tick']}, "
            f"call_seq={run_status['false_start_call_seq']}); check shim countdown gating"
        )

    export_csv(all_recs, out_dir / "telemetry_all.csv")
    export_csv(sim_recs, out_dir / "telemetry.csv")
    export_jsonl(sim_recs, out_dir / "telemetry.jsonl")
    (out_dir / "replay.mcrtrace").write_text(
        telemetry_to_mcrtrace(sim_recs), encoding="utf-8"
    )
    orig_replay_path: Path | None = None
    default_dat = REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat"
    if default_dat.is_file():
        orig_replay_path = out_dir / "original_replay.mcrtrace"
        orig_replay_path.write_text(
            telemetry_to_original_replay(
                sim_recs,
                dat_source=default_dat,
                course=sc.course,
                model=sc.model,
                variant=sc.variant,
            ),
            encoding="utf-8",
        )

    png_dir = out_dir / "frames"
    png_dir.mkdir(parents=True, exist_ok=True)
    png_files: list[str] = []
    for ppm in sorted((qa_io_dir / "frames").glob("frame_*.ppm")):
        png = png_dir / f"{ppm.stem}.png"
        ppm_to_png(ppm, png)
        png_files.append(str(png))

    # Post-HUD frames: the full 640x480 presentation after FUN_0043c390.
    # Kept separate from the pre-HUD scene frames used by the renderer diffs.
    full_png_dir = out_dir / "frames_full"
    full_png_dir.mkdir(parents=True, exist_ok=True)
    full_png_files: list[str] = []
    for ppm in sorted((qa_io_dir / "frames_full").glob("frame_full_*.ppm")):
        png = full_png_dir / f"{ppm.stem}.png"
        ppm_to_png(ppm, png)
        full_png_files.append(str(png))

    # Bind the reference to the verified media, exact capture and input plan.
    # The runner only prints these hashes after checking its pins.
    mounted = {line.split("  ", 1)[1]: line.split("  ", 1)[0]
               for line in proc.stdout.splitlines() if "  mounted " in line}
    manifest = {
        "exe_sha256": mounted["mounted executable"],
        "dat_sha256": mounted["mounted DAT"],
        "telemetry_sha256": sha256_file(telem_bin),
        "config_sha256": sha256_file(cfg_path),
        "scenario": summary_dict(sc),
        "run_status": run_status,
        "shim_dll": str(dll_path),
        "shim_sha256": sha256_file(dll_path),
        # Telemetry record semantics version 2: the 0xfe slot carries the
        # green/red arrow booster push counter (car+0xa54, formerly the
        # coordinator lap total) and the 0x58 vel_z slot reads the dynamics
        # vertical velocity car+0x748 (formerly the +0x720 seed triple
        # member). The compare gates the booster_push_ticks and vel_z
        # channels on this version so pre-extension captures keep their
        # recorded field semantics. Version 3 additionally means the shim
        # streamed 512-byte v2 records whose trailing channels carry the
        # per-tick movement/slope inputs (slope_magnitude and friends in
        # qa_telemetry.h).
        # Semantics 4 additionally records full-width ORC1 state.
        "telemetry_semantics": (4 if all_recs[0].oracle_magic == ORACLE_MAGIC
                                else 3 if all_recs[0].version == 2 else 2),
        "total_records": len(all_recs),
        "sim_records": len(sim_recs),
        "countdown_records": len(all_recs) - len(sim_recs),
        "frames_png": png_files,
        "frames_full_png": full_png_files,
        "frames_full_dir": str(qa_io_dir / "frames_full"),
        "telemetry_bin": str(telem_bin),
        "telemetry_csv": str(out_dir / "telemetry.csv"),
        "mcrtrace": str(out_dir / "replay.mcrtrace"),
        "original_replay": str(orig_replay_path) if orig_replay_path else None,
    }
    (out_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def _resolve_original_dir(orig_dir: Path) -> tuple[Path, Path, dict]:
    qa_telem = orig_dir / "qa-io" / "telemetry.bin"
    direct_telem = orig_dir / "telemetry.bin"
    telem_bin = qa_telem if qa_telem.is_file() else direct_telem
    if not telem_bin.is_file():
        raise FileNotFoundError(f"Could not find telemetry.bin in {orig_dir}")
    qa_frames = orig_dir / "qa-io" / "frames"
    direct_frames = orig_dir / "frames"
    frames_dir = qa_frames if qa_frames.is_dir() else direct_frames
    manifest_path = orig_dir / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.is_file() else {}
    return telem_bin, frames_dir, manifest


def cmd_build_shim(args: argparse.Namespace) -> int:
    dll = build_shim(args.out_root)
    print(json.dumps({"dll": str(dll), "sha256": sha256_file(dll)}, indent=2))
    return 0


def cmd_list_scenarios(args: argparse.Namespace) -> int:
    items = [summary_dict(s) for s in PRESETS.values()]
    if args.json:
        print(json.dumps(items, indent=2))
        return 0
    for item in items:
        print(
            f"{item['name']:<16} ticks={item['max_sim_ticks']:<4} "
            f"captures={item['capture_ticks']}  {item['description']}"
        )
    return 0


def cmd_capture_original(args: argparse.Namespace) -> int:
    manifest = capture_original_run(
        scenario_name_or_path=args.scenario,
        iso_mount=args.iso,
        out_dir=args.out_dir,
        course=args.course,
        model=args.model,
        variant=args.variant,
        render_stride=args.render_stride,
        rebuild_shim=args.rebuild_shim,
    )
    print(json.dumps(manifest, indent=2))
    return 0


def cmd_run_native(args: argparse.Namespace) -> int:
    args.out_dir.mkdir(parents=True, exist_ok=True)
    cap_ticks: list[int] = []
    eff_dat = args.dat or (REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat")
    if args.mcrtrace is not None:
        trace_path = args.mcrtrace
        course = 0 if args.course is None else args.course
        model = 2 if args.model is None else args.model
        variant = 8 if args.variant is None else args.variant
    else:
        sc = resolve_scenario(
            args.scenario,
            course=args.course,
            model=args.model,
            variant=args.variant,
        )
        course, model, variant = sc.course, sc.model, sc.variant
        cap_ticks = [t + 1 for t in sc.capture_ticks]
        caps = probe_native_capabilities(discover_native_viewer(args.viewer))
        use_original_trace = (
            args.native_backend != "mcr09"
            and caps.supports_original_drive_replay
            and eff_dat.is_file()
        )
        if use_original_trace:
            trace_path = args.out_dir / "original_replay.mcrtrace"
            trace_path.write_text(
                scenario_to_original_replay(sc, dat_source=eff_dat),
                encoding="utf-8",
            )
        else:
            trace_path = args.out_dir / "replay.mcrtrace"
            trace_path.write_text(scenario_to_mcrtrace(sc), encoding="utf-8")

    if args.capture_ticks:
        cap_ticks = [int(tok) for tok in args.capture_ticks.split(",") if tok.strip()]

    res = run_native_replay(
        trace_path,
        args.out_dir,
        course=course,
        model=model,
        variant=variant,
        capture_ticks=cap_ticks,
        viewer_path=args.viewer,
        dat_path=args.dat,
        backend=args.native_backend,
    )
    summary = {
        "mode": res.mode,
        "schema": res.schema,
        "note": res.note,
        "viewer": str(res.viewer_path),
        "mcrtrace": str(res.mcrtrace_path),
        "diagnostic_csv": str(res.diagnostic_csv_path),
        "records": len(res.records),
        "captures": {str(k): str(v) for k, v in res.captures.items()},
        "duration_s": round(res.duration_s, 3),
    }
    print(json.dumps(summary, indent=2))
    return 0


def cmd_compare(args: argparse.Namespace) -> int:
    args.out_dir.mkdir(parents=True, exist_ok=True)
    if args.original_run is not None:
        telem_bin, orig_frames_dir, manifest = _resolve_original_dir(args.original_run)
        sc_meta = manifest.get("scenario", {})
        course = int(sc_meta.get("course", 0)) if args.course is None else args.course
        model = int(sc_meta.get("model", 2)) if args.model is None else args.model
        variant = int(sc_meta.get("variant", 8)) if args.variant is None else args.variant
        expected_ticks = int(sc_meta["max_sim_ticks"]) if "max_sim_ticks" in sc_meta else None
        allow_false_start = bool(args.allow_false_start or sc_meta.get("allow_false_start", False))
    else:
        orig_dir = args.out_dir / "original"
        manifest = capture_original_run(
            scenario_name_or_path=args.scenario,
            iso_mount=args.iso,
            out_dir=orig_dir,
            course=args.course,
            model=args.model,
            variant=args.variant,
            render_stride=args.render_stride,
            rebuild_shim=args.rebuild_shim,
        )
        telem_bin = Path(manifest["telemetry_bin"])
        orig_frames_dir = orig_dir / "qa-io" / "frames"
        sc_meta = manifest["scenario"]
        course = int(sc_meta["course"])
        model = int(sc_meta["model"])
        variant = int(sc_meta["variant"])
        expected_ticks = int(sc_meta["max_sim_ticks"])
        allow_false_start = bool(args.allow_false_start or sc_meta.get("allow_false_start", False))

    all_recs = load_telemetry_bin(telem_bin)
    sim_recs = filter_sim_records(all_recs)
    native_dir = args.out_dir / "native"
    native_dir.mkdir(parents=True, exist_ok=True)

    eff_dat = args.dat or (REPO_ROOT / "extracted" / "asphalt-duell" / "datfile.dat")
    caps = probe_native_capabilities(discover_native_viewer(args.viewer))
    use_original_trace = (
        args.native_backend != "mcr09"
        and caps.supports_original_drive_replay
        and eff_dat.is_file()
    )
    if use_original_trace:
        trace_path = args.out_dir / "aligned_original_replay.mcrtrace"
        trace_path.write_text(
            telemetry_to_original_replay(
                sim_recs,
                dat_source=eff_dat,
                course=course,
                model=model,
                variant=variant,
            ),
            encoding="utf-8",
        )
    else:
        trace_path = args.out_dir / "aligned_replay.mcrtrace"
        trace_path.write_text(telemetry_to_mcrtrace(sim_recs), encoding="utf-8")

    orig_cap_ticks: list[int] = []
    if orig_frames_dir.is_dir():
        for ppm in sorted(orig_frames_dir.glob("frame_*.ppm")):
            try:
                orig_cap_ticks.append(int(ppm.stem.split("_")[1]))
            except (IndexError, ValueError):
                pass
    native_cap_ticks = [t + 1 for t in orig_cap_ticks]

    nat = run_native_replay(
        trace_path,
        native_dir,
        course=course,
        model=model,
        variant=variant,
        capture_ticks=native_cap_ticks,
        viewer_path=args.viewer,
        dat_path=args.dat,
        backend=args.native_backend,
        # The Original capture is a Time Trial, which draws Normal as Good
        # (FUN_0041ed10 0x41eedd..0x41eeee); the Native replay is a free drive.
        extra_viewer_args=[]
        if args.car_graphics is None
        else ["--car-graphics", str(max(args.car_graphics, 1))],
    )
    tols = {
        "planar_rel_dist": args.pos_tol,
        "pos_x_delta": args.pos_tol,
        "pos_y_delta": args.pos_tol,
        "speed": args.speed_tol,
        "yaw_rad": args.yaw_tol,
    }
    report = compare_runs(
        sim_recs,
        nat.records,
        orig_frames_dir=orig_frames_dir,
        native_frames_dir=native_dir / "frames",
        out_dir=args.out_dir,
        tolerances=tols,
        native_mode=nat.mode,
        native_schema=nat.schema,
        native_note=nat.note,
        expected_ticks=expected_ticks,
        all_original_records=all_recs,
        allow_false_start=allow_false_start,
        original_semantics_version=int(manifest.get("telemetry_semantics", 0)),
    )
    print(json.dumps(report, indent=2))
    return 0


def cmd_play(args: argparse.Namespace) -> int:
    if args.play_cmd == "start":
        ensure_shim_built(rebuild=args.rebuild_shim)
        res = start_session(
            session_dir=args.session_dir,
            iso_mount=args.iso,
            course=args.course,
            model=args.model,
            variant=args.variant,
            render_stride=args.render_stride,
            session_timeout_s=args.session_timeout,
            ready_timeout_s=args.ready_timeout,
            viewer_path=args.viewer,
        )
    elif args.play_cmd == "status":
        res = status_session(args.session_dir)
    elif args.play_cmd == "step":
        res = step_session(
            session_dir=args.session_dir,
            ticks=args.ticks,
            keys=args.keys,
            compare_native=args.compare_native,
            native_backend=args.native_backend,
            allow_false_start=args.allow_false_start,
            step_timeout_s=args.step_timeout,
        )
    elif args.play_cmd == "stop":
        res = stop_session(args.session_dir)
    else:
        raise AssertionError(f"Unhandled play subcommand {args.play_cmd}")
    print(json.dumps(res, indent=2))
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="command", required=True)

    oracle = sub.add_parser("oracle", help="Verify cached Time Trial state without Wine or SDL")
    source = oracle.add_mutually_exclusive_group(required=True)
    source.add_argument("--original-run", type=Path, nargs="+", metavar="DIR")
    oracle.add_argument("--repeat-run", type=Path, help="Compare an independent Original capture strictly")
    oracle.add_argument("--native", type=Path, default=drive_oracle.DEFAULT_NATIVE)
    oracle.add_argument("--dat", type=Path, default=drive_oracle.DEFAULT_DAT)
    oracle.add_argument("--strict", action="store_true", help="Require bit equality in every field")
    source.add_argument("--schema", action="store_true", help="Print field mapping and budgets")
    oracle.add_argument("--json", action="store_true", help="Print detailed machine-readable reports")
    oracle.set_defaults(func=drive_oracle.run)
    rng_oracle.register(sub)
    fun_oracle.register(sub)
    oracle_suite.register(sub)

    p_build = sub.add_parser("build-shim", help="Build PE32 dinput.dll QA shim")
    p_build.add_argument("--out-root", type=Path, default=DEFAULT_OUT_DIR)
    p_build.set_defaults(func=cmd_build_shim)

    p_list = sub.add_parser("list-scenarios", help="List built-in QA scenarios")
    p_list.add_argument("--json", action="store_true")
    p_list.set_defaults(func=cmd_list_scenarios)

    p_cap = sub.add_parser("capture-original", help="Run a deterministic scenario in isolated Wine")
    p_cap.add_argument("--scenario", default="left_turn")
    p_cap.add_argument("--iso", type=Path, default=Path("/mnt/asphalt"))
    p_cap.add_argument("--out-dir", type=Path, required=True)
    p_cap.add_argument("--course", type=int, default=None)
    p_cap.add_argument("--model", type=int, default=None)
    p_cap.add_argument("--variant", type=int, default=None)
    p_cap.add_argument("--render-stride", type=int, default=None)
    p_cap.add_argument("--rebuild-shim", action="store_true")
    p_cap.set_defaults(func=cmd_capture_original)

    p_nat = sub.add_parser("run-native", help="Replay a scenario or .mcrtrace in Native viewer")
    p_nat.add_argument("--scenario", default="left_turn")
    p_nat.add_argument("--mcrtrace", type=Path, default=None)
    p_nat.add_argument("--out-dir", type=Path, required=True)
    p_nat.add_argument("--course", type=int, default=None)
    p_nat.add_argument("--model", type=int, default=None)
    p_nat.add_argument("--variant", type=int, default=None)
    p_nat.add_argument("--capture-ticks", default="")
    p_nat.add_argument("--viewer", type=Path, default=None)
    p_nat.add_argument("--dat", type=Path, default=None)
    p_nat.add_argument(
        "--native-backend",
        choices=("auto", "original", "mcr09"),
        default="auto",
        help="Select Native replay backend (auto prefers MCR-10 --original-drive-replay when available)",
    )
    p_nat.set_defaults(func=cmd_run_native)

    p_cmp = sub.add_parser("compare", help="Compare Original Wine telemetry+frames against Native")
    p_cmp.add_argument("--scenario", default="left_turn")
    p_cmp.add_argument("--original-run", type=Path, default=None, help="Reuse cached Original dir without launching Wine")
    p_cmp.add_argument("--iso", type=Path, default=Path("/mnt/asphalt"))
    p_cmp.add_argument("--out-dir", type=Path, required=True)
    p_cmp.add_argument("--course", type=int, default=None)
    p_cmp.add_argument("--model", type=int, default=None)
    p_cmp.add_argument("--variant", type=int, default=None)
    p_cmp.add_argument("--render-stride", type=int, default=None)
    p_cmp.add_argument("--rebuild-shim", action="store_true")
    p_cmp.add_argument("--viewer", type=Path, default=None)
    p_cmp.add_argument("--dat", type=Path, default=None)
    p_cmp.add_argument(
        "--native-backend",
        choices=("auto", "original", "mcr09"),
        default="auto",
        help="Select Native replay backend (auto prefers MCR-10 --original-drive-replay when available)",
    )
    p_cmp.add_argument(
        "--allow-false-start",
        action="store_true",
        help="Allow comparing telemetry that triggered a pre-green false start instead of failing closed",
    )
    p_cmp.add_argument(
        "--car-graphics",
        type=int,
        choices=(0, 1, 2),
        default=None,
        help="Options Car Graphics level of the Original capture (profile dword 0), passed to Native",
    )
    p_cmp.add_argument("--pos-tol", type=float, default=0.05)
    p_cmp.add_argument("--speed-tol", type=float, default=0.10)
    p_cmp.add_argument("--yaw-tol", type=float, default=0.02)
    p_cmp.set_defaults(func=cmd_compare)

    p_play = sub.add_parser("play", help="Interactive paused Wine session controller")
    play_sub = p_play.add_subparsers(dest="play_cmd", required=True)

    p_ps = play_sub.add_parser("start", help="Start interactive race session paused at first unfrozen tick")
    p_ps.add_argument("--session-dir", type=Path, required=True)
    p_ps.add_argument("--iso", type=Path, default=Path("/mnt/asphalt"))
    p_ps.add_argument("--course", type=int, default=0)
    p_ps.add_argument("--model", type=int, default=2)
    p_ps.add_argument("--variant", type=int, default=8)
    p_ps.add_argument("--render-stride", type=int, default=1)
    p_ps.add_argument("--session-timeout", type=int, default=600)
    p_ps.add_argument("--ready-timeout", type=float, default=260.0)
    p_ps.add_argument("--viewer", type=Path, default=None)
    p_ps.add_argument("--rebuild-shim", action="store_true")
    p_ps.set_defaults(func=cmd_play)

    p_pst = play_sub.add_parser("status", help="Inspect current interactive session state")
    p_pst.add_argument("--session-dir", type=Path, required=True)
    p_pst.set_defaults(func=cmd_play)

    p_pstep = play_sub.add_parser("step", help="Advance N 120Hz ticks with held keys and pause")
    p_pstep.add_argument("--session-dir", type=Path, required=True)
    p_pstep.add_argument("--ticks", type=int, default=60)
    p_pstep.add_argument("--keys", default="")
    p_pstep.add_argument("--compare-native", action="store_true")
    p_pstep.add_argument("--native-backend", choices=("auto", "original", "mcr09"), default="auto")
    p_pstep.add_argument("--allow-false-start", action="store_true")
    p_pstep.add_argument("--step-timeout", type=float, default=60.0)
    p_pstep.set_defaults(func=cmd_play)

    p_pstop = play_sub.add_parser("stop", help="Cleanly terminate interactive Wine session and restore prefix")
    p_pstop.add_argument("--session-dir", type=Path, required=True)
    p_pstop.set_defaults(func=cmd_play)

    return p


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except (ValueError, TypeError, KeyError, IndexError, struct.error, OverflowError, OSError, ImportError,
            subprocess.TimeoutExpired) as exc:
        if args.func not in (drive_oracle.run, fun_oracle.run, oracle_suite.run, rng_oracle.run):
            raise
        print(f"INVALID oracle: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

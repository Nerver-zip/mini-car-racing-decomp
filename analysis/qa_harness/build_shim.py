#!/usr/bin/env python3
"""Build the freestanding 32-bit PE dinput.dll QA shim into analysis/raw/qa-harness/bin/."""

from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SHIM_DIR = REPO_ROOT / "analysis" / "qa_harness" / "shim"
DEFAULT_OUT_DIR = REPO_ROOT / "analysis" / "raw" / "qa-harness"


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run_tool(cmd: list[str]) -> None:
    subprocess.run(cmd, check=True)


def build_shim(out_root: Path = DEFAULT_OUT_DIR, *, circuit_ledger: bool = False,
               circuit_ending: bool = False, circuit_season: bool = False,
               circuit_pause: bool = False, batch_diagnostics: bool = False,
               paired: bool = False, objectives: bool = False, delivery: bool = False) -> Path:
    if delivery and not paired:
        raise ValueError("delivery observation requires the paired input observer")
    if objectives and not paired:
        raise ValueError("objective observation requires the paired input observer")
    if paired and (circuit_ledger or circuit_ending or circuit_season or circuit_pause or batch_diagnostics):
        raise ValueError("paired input observation cannot use offline QA options")
    if paired and out_root.resolve() == DEFAULT_OUT_DIR.resolve():
        raise ValueError("build the paired observer in a separate run directory")
    if batch_diagnostics and (circuit_pause or not (circuit_ending or circuit_season)):
        raise ValueError("batched diagnostics require a terminal league or a full season")
    if circuit_pause and circuit_season:
        raise ValueError("choose a cancellation league or a full season")
    circuit_ending = circuit_ending or circuit_season or circuit_pause
    for tool in ("clang", "llvm-dlltool", "lld-link"):
        if shutil.which(tool) is None:
            raise RuntimeError(f"Required toolchain binary not found in PATH: {tool}")

    build_dir = out_root / "build"
    bin_dir = out_root / "bin"
    build_dir.mkdir(parents=True, exist_ok=True)
    bin_dir.mkdir(parents=True, exist_ok=True)

    k32_lib = build_dir / "kernel32_min.lib"
    u32_lib = build_dir / "user32_min.lib"
    obj_path = build_dir / "dinput_qa_shim.obj"
    dll_path = bin_dir / "dinput.dll"

    run_tool([
        "llvm-dlltool", "-m", "i386", "-k",
        "-d", str(SHIM_DIR / "kernel32_min.def"),
        "-l", str(k32_lib),
    ])
    run_tool([
        "llvm-dlltool", "-m", "i386", "-k",
        "-d", str(SHIM_DIR / "user32_min.def"),
        "-l", str(u32_lib),
    ])
    run_tool([
        "clang", "--target=i686-pc-windows-msvc",
        "-O2", "-Wall", "-Wextra", "-Werror",
        "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
        "-I", str(SHIM_DIR),
        *(["-DMCR_QA_PAIRED"] if paired else []),
        *(["-DMCR_QA_PAIRED_DELIVERY"] if delivery else []),
        *(["-DMCR_QA_PAIRED_OBJECTIVES"] if objectives else []),
        *(["-DMCR_QA_CIRCUIT_LEDGER"] if circuit_ledger or circuit_ending else []),
        *(["-DMCR_QA_CIRCUIT_ENDING"] if circuit_ending else []),
        *(["-DMCR_QA_CIRCUIT_SEASON"] if circuit_season else []),
        *(["-DMCR_QA_CIRCUIT_PAUSE"] if circuit_pause else []),
        *(["-DMCR_QA_BATCH_DIAGNOSTICS"] if batch_diagnostics else []),
        "-c", str(SHIM_DIR / "dinput_qa_shim.c"),
        "-o", str(obj_path),
    ])
    run_tool([
        "lld-link",
        "/dll",
        "/machine:x86",
        "/nodefaultlib",
        "/Brepro",
        "/entry:DllMainCRTStartup@12",
        f"/def:{SHIM_DIR / 'dinput.def'}",
        f"/out:{dll_path}",
        str(obj_path),
        str(k32_lib),
        str(u32_lib),
    ])
    return dll_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-root", type=Path, default=DEFAULT_OUT_DIR)
    parser.add_argument("--paired", action="store_true", help="network keyboard and real-clock observer")
    parser.add_argument("--delivery", action="store_true", help="record per-seat LAN command presence")
    parser.add_argument("--objectives", action="store_true", help="additional LAN Fun state")
    parser.add_argument("--circuit-ledger", action="store_true",
                        help="include the optional paired Championship settlement observers")
    parser.add_argument("--circuit-ending", action="store_true",
                        help="include the circuit ledger and observe return from the last league")
    parser.add_argument("--circuit-season", action="store_true",
                        help="observe an entire Championship and retain frames by race number")
    parser.add_argument("--circuit-pause", action="store_true",
                        help="send Escape after 1200 updates in each race of a cancellation league")
    parser.add_argument("--batch-diagnostics", action="store_true",
                        help="defer slope trace disk sync during long terminal and season captures")
    args = parser.parse_args(argv)
    dll_path = build_shim(args.out_root, paired=args.paired, objectives=args.objectives,
                          delivery=args.delivery,
                          circuit_ledger=args.circuit_ledger,
                          circuit_ending=args.circuit_ending, circuit_season=args.circuit_season,
                          circuit_pause=args.circuit_pause, batch_diagnostics=args.batch_diagnostics)
    print(f"built {dll_path} sha256={sha256_file(dll_path)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

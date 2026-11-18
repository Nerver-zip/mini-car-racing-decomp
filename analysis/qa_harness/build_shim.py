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


def build_shim(out_root: Path = DEFAULT_OUT_DIR) -> Path:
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
    args = parser.parse_args(argv)
    dll_path = build_shim(args.out_root)
    print(f"built {dll_path} sha256={sha256_file(dll_path)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

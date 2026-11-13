#!/usr/bin/env python3
"""Hash-gate the local canonical DAT and MCR-08 projection capture fixture."""

from __future__ import annotations

import hashlib
import pathlib
import subprocess
import sys

EXPECTED_SHA256 = {
    "dat": "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4",
    "vertices": "02394bcc241df788b489e2b2954f12464e9050942376f03a41c5c39a2d72eac6",
    "matrix": "68a27647345268882309ef2f0d38ea24e50cc915d8247ac2511d3fdeb22bec71",
    "orientation": "ed869969bce8c4e19da704f33c14299bf8b40971c28a708e895156ec6a0d9669",
}
SKIP = 77


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def main() -> int:
    if len(sys.argv) != 7:
        print(
            "usage: run_native_race_projection_capture_test.py TEST_BINARY DAT_PATH VERTICES_PATH MATRIX_PATH ORIENTATION_PATH TRACE_PATH",
            file=sys.stderr,
        )
        return 2

    test_binary, dat_path, vertices_path, matrix_path, orientation_path, trace_path = map(
        pathlib.Path, sys.argv[1:]
    )
    if not test_binary.is_file():
        print(f"error: projection test binary is missing: {test_binary}", file=sys.stderr)
        return 2

    inputs = (
        ("dat", dat_path),
        ("vertices", vertices_path),
        ("matrix", matrix_path),
        ("orientation", orientation_path),
    )
    for label, path in inputs:
        if not path.is_file():
            print(f"SKIP: local {label} asset or capture is missing: {path}")
            return SKIP

    for label, path in inputs:
        actual = sha256(path)
        expected = EXPECTED_SHA256[label]
        if actual != expected:
            print(
                f"error: {label} SHA-256 mismatch: expected {expected}, got {actual}",
                file=sys.stderr,
            )
            return 1
        print(f"verified {label} SHA-256 {actual}")

    if not trace_path.is_file():
        print(f"error: MCR-09 drive trace is missing: {trace_path}", file=sys.stderr)
        return 2

    return subprocess.run(
        [str(test_binary), str(dat_path), str(vertices_path), str(matrix_path),
         str(orientation_path), str(trace_path)],
        check=False,
    ).returncode


if __name__ == "__main__":
    raise SystemExit(main())

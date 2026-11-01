#!/usr/bin/env python3
"""Hash-gate an optional local DAT asset test before it reads the archive."""
import hashlib
import pathlib
import subprocess
import sys

EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
SKIP = 77


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: run_canonical_dat_asset_test.py TEST_BINARY DAT_PATH", file=sys.stderr)
        return 2
    test_binary = pathlib.Path(sys.argv[1])
    archive = pathlib.Path(sys.argv[2])
    if not archive.is_file():
        print(f"SKIP: canonical local DAT is missing: {archive}")
        return SKIP
    if not test_binary.is_file():
        print(f"error: asset test binary is missing: {test_binary}", file=sys.stderr)
        return 2
    digest = hashlib.sha256()
    with archive.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    actual = digest.hexdigest()
    if actual != EXPECTED_DAT_SHA256:
        print(f"error: DAT SHA-256 mismatch: {actual}", file=sys.stderr)
        return 1
    print(f"verified canonical DAT SHA-256 {actual}")
    return subprocess.run([str(test_binary), str(archive)], check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())

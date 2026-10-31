#!/usr/bin/env python3
"""Reproducible, read-only inventory of legally obtained local game files.

Standard library only. Never executes target bytes or extracts archives.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys


def guess_format(header: bytes) -> dict[str, str]:
    """Recognize only well-established signatures; never guess game formats."""
    if header.startswith(b"MZ"):
        info = {"format": "MZ (DOS/Windows executable)"}
        if len(header) >= 64:
            pe_offset = struct.unpack_from("<I", header, 0x3C)[0]
            if pe_offset + 26 <= len(header) and header[pe_offset:pe_offset + 4] == b"PE\0\0":
                machine = struct.unpack_from("<H", header, pe_offset + 4)[0]
                magic = struct.unpack_from("<H", header, pe_offset + 24)[0]
                info["format"] = "PE"
                info["machine"] = {0x14C: "x86", 0x8664: "x86_64"}.get(machine, hex(machine))
                info["optional_header"] = {0x10B: "PE32", 0x20B: "PE32+"}.get(magic, hex(magic))
        return info
    signatures = (
        (b"PK\x03\x04", "ZIP"),
        (b"\x89PNG\r\n\x1a\n", "PNG"),
        (b"BM", "BMP"),
        (b"RIFF", "RIFF"),
        (b"OggS", "Ogg"),
        (b"ID3", "MP3-ID3"),
        (b"\xff\xd8\xff", "JPEG"),
    )
    for signature, label in signatures:
        if header.startswith(signature):
            return {"format": label}
    return {"format": "unknown"}


def sha256_and_header(path: Path) -> tuple[str, bytes]:
    sha = hashlib.sha256()
    header = b""
    with path.open("rb") as stream:
        while chunk := stream.read(1024 * 1024):
            if not header:
                header = chunk[:4096]
            sha.update(chunk)
    return sha.hexdigest(), header


def inventory(root: Path) -> dict:
    if not root.is_dir():
        raise ValueError(f"Not a directory: {root}")
    entries: list[dict] = []
    skipped_symlinks: list[str] = []
    for path in sorted(root.rglob("*")):
        relative = path.relative_to(root).as_posix()
        if path.is_symlink():
            skipped_symlinks.append(relative)
            continue
        if not path.is_file():
            continue
        digest, header = sha256_and_header(path)
        entries.append(
            {
                "path": relative,
                "size": path.stat().st_size,
                "sha256": digest,
                **guess_format(header),
            }
        )
    return {
        "schema_version": 1,
        "note": "Static inventory: signatures are heuristic; no binary was executed.",
        "file_count": len(entries),
        "total_size": sum(entry["size"] for entry in entries),
        "skipped_symlinks": skipped_symlinks,
        "files": entries,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="local installed-game directory")
    parser.add_argument("--out", type=Path, help="write JSON report here (default: stdout)")
    args = parser.parse_args()

    try:
        # Resolve the input once for stable traversal. No original bytes are modified.
        report = inventory(args.root.resolve(strict=True))
        output = json.dumps(report, ensure_ascii=False, sort_keys=True, indent=2) + "\n"
        if args.out:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            args.out.write_text(output, encoding="utf-8")
        else:
            sys.stdout.write(output)
    except (OSError, ValueError) as exc:
        print(f"inventory error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())


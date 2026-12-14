#!/usr/bin/env python3
"""Decode the intro or Championship ending with the pinned original routines.

Needs the pinned executable and DAT (never committed) and `gcc -m32`.
Use --compare with mcr_msd_asset_tests for a pixel-by-pixel comparison.
"""

import argparse
import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path

EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
FRAME_COUNTS = {358: 3650, 359: 2079}
FNV_OFFSET = 0xCBF29CE484222325
ROOT = Path(__file__).resolve().parents[2]


def video_frames(media):
    if media[:4] != b"MSD0" or struct.unpack_from("<HHH", media, 6) != (320, 168, 20):
        raise ValueError("unexpected movie dimensions or frame rate")
    position = 40
    while True:
        first, second = struct.unpack_from("<II", media, position)
        position += 8
        if first == 0 and second == 0:
            if position != len(media):
                raise ValueError("trailing movie data")
            return
        if not first or second != 88200 or position + second + first > len(media):
            raise ValueError("invalid record lengths")
        video = media[position + second:position + second + first]
        position += second + first
        at = 0
        while at < len(video):
            size = struct.unpack_from("<H", video, at)[0]
            if size < 2 or at + size > len(video):
                raise ValueError("invalid frame length")
            yield video[at:at + size]
            at += size


def fnv1a(data, value=FNV_OFFSET):
    for byte in data:
        value = ((value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path,
                        default=ROOT / "original/asphalt-duell/AsphaltDuell.exe")
    parser.add_argument("--dat", type=Path,
                        default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--entry", type=int, choices=FRAME_COUNTS, default=358,
                        help="358 for the intro or 359 for the Championship ending")
    parser.add_argument("--compare", type=Path, help="path to mcr_msd_asset_tests")
    parser.add_argument("--output", type=Path, help="keep the RGB565 frames here")
    args = parser.parse_args()
    if args.output and (args.output.exists() or args.output.is_symlink()):
        parser.error("--output needs a fresh path")
    for path, expected in ((args.exe, EXE_SHA256), (args.dat, DAT_SHA256)):
        with path.open("rb") as source:
            if hashlib.file_digest(source, "sha256").hexdigest() != expected:
                raise SystemExit(f"{path} is not the pinned build")
    with args.dat.open("rb") as dat:
        dat.seek(args.entry * 8)
        offset, length = struct.unpack("<II", dat.read(8))
        dat.seek(offset)
        media = dat.read(length)
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        count = 0
        with (work / "frames.bin").open("wb") as stream:
            for frame in video_frames(media):
                stream.write(struct.pack("<I", len(frame)))
                stream.write(frame)
                count += 1
        if count != FRAME_COUNTS[args.entry] or count != struct.unpack_from("<I", media, 20)[0]:
            raise SystemExit("incomplete source movie")
        subprocess.run(["gcc", "-m32", "-O1", "-o", work / "oracle",
                        ROOT / "analysis/scripts/mcr-msd-original-decoder.c"],
                       check=True, timeout=120)
        output = args.output or work / "frames.565"
        subprocess.run([work / "oracle", args.exe, work / "frames.bin", output],
                       check=True, timeout=600)
        size = output.stat().st_size
        if size != count * 320 * 168 * 2:
            raise SystemExit("incomplete original decoder output")
        if args.compare:
            subprocess.run([args.compare, args.dat, str(args.entry), output],
                           check=True, timeout=1200)
        signature = hashlib.sha256()
        fingerprint = FNV_OFFSET
        with output.open("rb") as stream:
            while block := stream.read(1 << 20):
                signature.update(block)
                fingerprint = fnv1a(block, fingerprint)
    print(f"entry={args.entry} frames={count} bytes={size} fnv1a={fingerprint:016x} "
          f"sha256={signature.hexdigest()}")


if __name__ == "__main__":
    main()

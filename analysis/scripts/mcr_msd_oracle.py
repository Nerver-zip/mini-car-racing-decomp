#!/usr/bin/env python3
"""Decode the intro with the original routines and print a fingerprint.

Needs the pinned executable and DAT (never committed) and `gcc -m32`.
The FNV-1a value over all output words is asserted by the MSD asset test.
"""

import argparse
import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path

EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
INTRO_ENTRY = 358
ROOT = Path(__file__).resolve().parents[2]


def intro_frames(dat):
    offset, length = struct.unpack_from("<II", dat, INTRO_ENTRY * 8)
    media = dat[offset:offset + length]
    position = 40
    while True:
        first, second = struct.unpack_from("<II", media, position)
        position += 8
        if first == 0 and second == 0:
            return
        video = media[position + second:position + second + first]
        position += second + first
        at = 0
        while at < len(video):
            size = struct.unpack_from("<H", video, at)[0]
            if size < 2:
                raise ValueError("invalid frame length")
            yield video[at:at + size]
            at += size


def fnv1a(data):
    value = 0xCBF29CE484222325
    for byte in data:
        value = ((value ^ byte) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path,
                        default=ROOT / "original/asphalt-duell/AsphaltDuell.exe")
    parser.add_argument("--dat", type=Path,
                        default=ROOT / "extracted/asphalt-duell/datfile.dat")
    parser.add_argument("--output", type=Path, help="keep the RGB565 frames here")
    args = parser.parse_args()
    dat = args.dat.read_bytes()
    for name, data, expected in (("executable", args.exe.read_bytes(), EXE_SHA256),
                                 ("DAT", dat, DAT_SHA256)):
        if hashlib.sha256(data).hexdigest() != expected:
            raise SystemExit(f"{name} is not the pinned build")
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        frames = list(intro_frames(dat))
        (work / "frames.bin").write_bytes(
            b"".join(struct.pack("<I", len(frame)) + frame for frame in frames))
        subprocess.run(["gcc", "-m32", "-O1", "-o", work / "oracle",
                        ROOT / "analysis/scripts/mcr-msd-original-decoder.c"],
                       check=True)
        output = args.output or work / "frames.565"
        subprocess.run([work / "oracle", args.exe, work / "frames.bin", output],
                       check=True)
        pixels = Path(output).read_bytes()
    print(f"frames={len(frames)} bytes={len(pixels)} fnv1a={fnv1a(pixels):016x}")


if __name__ == "__main__":
    main()

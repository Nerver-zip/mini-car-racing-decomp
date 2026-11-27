#!/usr/bin/env python3
"""Correlate local menu capture windows with pinned DAT PCM; no assets are exported."""
import argparse
import hashlib
import json
import pathlib
import re
import struct

import numpy as np

EXPECTED_DAT = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
RATE = 22050
FILETIME_EPOCH = 116444736000000000


def best_correlation(window, template):
    """Return the strongest normalized match and its start in the window."""
    signal = template - template.mean()
    n = len(signal)
    if n == 0 or len(window) < n or np.dot(signal, signal) == 0:
        raise ValueError("template must be nonconstant and fit the window")
    fft_size = 1 << (len(window) + n - 2).bit_length()
    convolution = np.fft.irfft(np.fft.rfft(window, fft_size) *
                               np.fft.rfft(signal[::-1], fft_size), fft_size)
    dot = convolution[n - 1:len(window)]
    sums = np.r_[0, np.cumsum(window)]
    squares = np.r_[0, np.cumsum(window * window)]
    energy = np.maximum(squares[n:] - squares[:-n] - (sums[n:] - sums[:-n]) ** 2 / n, 1e-20)
    score = dot / np.sqrt(energy * np.dot(signal, signal))
    best = int(np.argmax(np.abs(score)))
    return best, float(score[best])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dat", type=pathlib.Path, required=True)
    parser.add_argument("--raw", type=pathlib.Path, required=True,
                        help="interleaved 22050 Hz stereo signed 16-bit little-endian capture")
    parser.add_argument("--record-start-ns", type=pathlib.Path, required=True,
                        help="wall clock sampled before starting parec (not sample aligned)")
    parser.add_argument("--events", type=pathlib.Path, required=True)
    args = parser.parse_args()
    digest = hashlib.sha256()
    with args.dat.open("rb") as dat:
        for block in iter(lambda: dat.read(1024 * 1024), b""):
            digest.update(block)
        if digest.hexdigest() != EXPECTED_DAT:
            raise SystemExit("DAT SHA-256 does not match the canonical reference")
        dat.seek(0)
        index = dat.read(425 * 8)
        if len(index) != 425 * 8:
            raise SystemExit("short DAT index")
        templates = {}
        for resource_id in (192, 193):
            offset, length = struct.unpack_from("<II", index, resource_id * 8)
            dat.seek(offset)
            data = dat.read(length)
            if len(data) != length:
                raise SystemExit(f"short DAT resource {resource_id}")
            signal = (np.frombuffer(data, dtype=np.uint8).astype(np.float64) - 128) / 128
            templates[resource_id] = signal
    raw = np.fromfile(args.raw, dtype="<i2")
    if raw.size % 2:
        raise SystemExit("capture ends with an incomplete stereo frame")
    audio = raw.reshape(-1, 2).astype(np.float64).mean(axis=1) / 32768
    start_ns = int(args.record_start_ns.read_text().strip())
    results = []
    for line in args.events.read_text().splitlines():
        fields = dict(re.findall(r"(\w+)=(0x[0-9a-fA-F]+|\d+)", line))
        if not {"id", "filetime_hi", "filetime_lo"}.issubset(fields):
            raise SystemExit("event missing ID or FILETIME fields")
        resource_id = int(fields["id"])
        if resource_id not in templates:
            results.append({"id": resource_id, "status": "not compared"})
            continue
        filetime = (int(fields["filetime_hi"], 16) << 32) | int(fields["filetime_lo"], 16)
        event_ns = (filetime - FILETIME_EPOCH) * 100
        center = (event_ns - start_ns) * RATE // 1_000_000_000
        signal = templates[resource_id]
        first = max(0, center - RATE)
        end = min(len(audio), center + 2 * RATE + len(signal))
        window = audio[first:end]
        n = len(signal)
        if len(window) < n:
            results.append({"id": resource_id, "status": "capture window missing"})
            continue
        best, score = best_correlation(window, signal)
        results.append({"id": resource_id, "status": "compared",
                        "correlation": round(score, 6),
                        "offset_from_event_ms_approx": round((first + best - center) * 1000 / RATE, 2)})
    print(json.dumps({"capture_seconds": len(audio) / RATE,
                      "timing_limit": "recorder start precedes first sample by an unmeasured delay",
                      "events": results}, indent=2))


if __name__ == "__main__":
    main()

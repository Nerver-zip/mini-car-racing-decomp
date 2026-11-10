#!/usr/bin/env python3
"""Summarize path-filtered strace reads of the canonical MCR-03 DAT file.

The output contains archive offsets, resource IDs, syscall read segments, and
first-read ordering. It never copies or prints syscall buffer contents.
"""

from __future__ import annotations

import argparse
from bisect import bisect_right
import gzip
import hashlib
import json
from pathlib import Path
import re
import sys
from typing import Any

PINNED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
PINNED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
TRACE_EVENT = re.compile(
    r"^\s*(?P<pid>\d+)\s+(?P<timestamp>\S+)\s+"
    r"(?P<call>read|pread64|lseek|_llseek)\("
    r"(?P<fd>\d+)<(?P<path>[^>]*)>,(?P<args>.*)\)\s+=\s+(?P<result>-?\d+)"
)
DAT_OPEN = re.compile(r"^\s*\d+\s+\S+\s+(?:open|openat)\(.*datfile\.dat")


class TraceError(ValueError):
    """Raised when the trace or catalog cannot support a bounded summary."""


def read_file_access_log(run_dir: Path) -> bytes:
    """Read plain or archived logs, returning the original trace bytes."""
    plain_path = run_dir / "file-access.log"
    if plain_path.is_file():
        return plain_path.read_bytes()
    gzip_path = run_dir / "file-access.log.gz"
    if gzip_path.is_file():
        with gzip.open(gzip_path, "rb") as stream:
            return stream.read()
    raise FileNotFoundError(
        f"missing file-access.log or file-access.log.gz in {run_dir}"
    )


def _resource_entries(catalog: dict[str, Any]) -> list[dict[str, int]]:
    if catalog.get("schema") != "mcr.datfile-catalog.v1":
        raise TraceError("expected an mcr.datfile-catalog.v1 catalog")
    entries = catalog.get("entries")
    archive_size = catalog.get("archive_size")
    if (not isinstance(entries, list) or len(entries) != 425
            or not isinstance(archive_size, int) or archive_size <= 0):
        raise TraceError("catalog must contain 425 entries and a positive archive size")

    checked: list[dict[str, int]] = []
    previous_end = 0
    for item in entries:
        try:
            resource_id = int(item["id"])
            offset = int(item["offset"])
            length = int(item["length"])
        except (KeyError, TypeError, ValueError) as error:
            raise TraceError("catalog entry is missing numeric id, offset, or length") from error
        if (resource_id < 0 or offset < previous_end or length <= 0
                or offset + length > archive_size):
            raise TraceError("catalog entries are overlapping or outside the archive")
        checked.append({"id": resource_id, "offset": offset, "length": length})
        previous_end = offset + length
    return checked


def _add_interval(resource: dict[str, Any], start: int, end: int) -> None:
    resource["read_calls"] += 1
    resource["bytes_read"] += end - start
    resource["intervals"].append((start, end))


def summarize_trace(trace_text: str, catalog: dict[str, Any], trace_bytes: bytes) -> dict[str, Any]:
    """Map positive read results to catalog entry ranges without reading assets."""
    entries = _resource_entries(catalog)
    offsets = [entry["offset"] for entry in entries]
    # Wine's trace has one open of the DAT, then passes duplicated descriptors
    # to worker processes. They share a single file position.
    position = 0
    resources: dict[int, dict[str, Any]] = {}
    resource_first_read_order: list[dict[str, Any]] = []
    counters = {
        "open_calls": 0,
        "read_calls": 0,
        "pread64_calls": 0,
        "lseek_calls": 0,
        "llseek_calls": 0,
        "failed_reads": 0,
        "unmapped_read_calls": 0,
        "unmapped_read_bytes": 0,
        "total_read_bytes": 0,
    }

    def attribute_range(
        start: int, length: int, pid: int, timestamp: str, syscall: str
    ) -> bool:
        end = start + length
        cursor = start
        unmapped = False
        while cursor < end:
            index = bisect_right(offsets, cursor) - 1
            if index < 0 or cursor >= entries[index]["offset"] + entries[index]["length"]:
                next_index = index + 1
                next_offset = entries[next_index]["offset"] if next_index < len(entries) else end
                stop = min(end, next_offset)
                counters["unmapped_read_bytes"] += stop - cursor
                cursor = stop
                unmapped = True
                continue

            entry = entries[index]
            stop = min(end, entry["offset"] + entry["length"])
            if entry["id"] not in resources:
                resource = {
                    "id": entry["id"],
                    "offset": entry["offset"],
                    "length": entry["length"],
                    "read_calls": 0,
                    "bytes_read": 0,
                    "intervals": [],
                    "read_events": [],
                }
                resources[entry["id"]] = resource
                resource_first_read_order.append({
                    "ordinal": len(resource_first_read_order) + 1,
                    "id": entry["id"],
                    "timestamp": timestamp,
                    "pid": pid,
                    "offset": cursor,
                    "bytes": stop - cursor,
                })
            resource = resources[entry["id"]]
            _add_interval(resource, cursor, stop)
            resource["read_events"].append({
                "timestamp": timestamp,
                "pid": pid,
                "syscall": syscall,
                "offset": cursor,
                "bytes": stop - cursor,
            })
            cursor = stop
        return unmapped

    for line in trace_text.splitlines():
        if DAT_OPEN.match(line):
            counters["open_calls"] += 1
            continue
        match = TRACE_EVENT.match(line)
        if match is None or "datfile.dat" not in match.group("path").lower():
            continue
        call = match.group("call")
        args = match.group("args")
        result = int(match.group("result"))

        if call == "read":
            counters["read_calls"] += 1
            requested = re.match(r'\s*""\.\.\.,\s*(\d+)\s*$', args)
            if requested is None:
                raise TraceError("could not parse a DAT read syscall")
            if result < 0:
                counters["failed_reads"] += 1
                continue
            start = position
            counters["total_read_bytes"] += result
            if result and attribute_range(
                    start, result, int(match["pid"]), match["timestamp"], call):
                counters["unmapped_read_calls"] += 1
            position = start + result
            continue

        if call == "pread64":
            counters["pread64_calls"] += 1
            requested = re.match(r'\s*""\.\.\.,\s*(\d+),\s*(-?\d+)\s*$', args)
            if requested is None:
                raise TraceError("could not parse a DAT pread64 syscall")
            if result < 0:
                counters["failed_reads"] += 1
                continue
            start = int(requested.group(2))
            counters["total_read_bytes"] += result
            if result and attribute_range(
                    start, result, int(match["pid"]), match["timestamp"], call):
                counters["unmapped_read_calls"] += 1
            continue

        if call == "lseek":
            counters["lseek_calls"] += 1
            seek = re.match(r"\s*(-?\d+),\s*(SEEK_SET|SEEK_CUR|SEEK_END)\s*$", args)
            if seek is None:
                raise TraceError("could not parse a DAT lseek syscall")
            if result >= 0:
                position = result
            continue

        counters["llseek_calls"] += 1
        seek = re.match(
            r"\s*(-?\d+),\s*(-?\d+),\s*\[[^]]*\],\s*(SEEK_SET|SEEK_CUR|SEEK_END)\s*$",
            args,
        )
        if seek is None:
            raise TraceError("could not parse a DAT _llseek syscall")
        if result == 0:
            high, low, whence = int(seek.group(1)), int(seek.group(2)), seek.group(3)
            delta = (high << 32) | (low & 0xFFFFFFFF)
            current = position
            if whence == "SEEK_SET":
                current = delta
            elif whence == "SEEK_CUR":
                current += delta
            else:
                current = int(catalog["archive_size"]) + delta
            position = current

    if not counters["read_calls"] and not counters["pread64_calls"]:
        raise TraceError("trace contains no parsed DAT read syscalls")
    if counters["open_calls"] != 1:
        raise TraceError("trace must show exactly one open of the DAT file")

    summarized = []
    for resource_id, resource in sorted(resources.items()):
        intervals = sorted(resource.pop("intervals"))
        merged: list[list[int]] = []
        for start, end in intervals:
            if not merged or start > merged[-1][1]:
                merged.append([start, end])
            else:
                merged[-1][1] = max(merged[-1][1], end)
        resource["unique_bytes"] = sum(end - start for start, end in merged)
        resource["unique_ranges"] = len(merged)
        summarized.append(resource)

    return {
        "schema_version": 2,
        "schema": "mcr.mcr03-dat-read-summary.v2",
        "reference_executable_sha256": PINNED_EXE_SHA256,
        "reference_dat_sha256": PINNED_DAT_SHA256,
        "trace_sha256": hashlib.sha256(trace_bytes).hexdigest(),
        "archive_size": int(catalog["archive_size"]),
        "event_counts": counters,
        "resource_reads": summarized,
        "resource_first_read_order": resource_first_read_order,
    }


def verify_run_hashes(path: Path) -> None:
    expected = {
        "post-run repository executable": PINNED_EXE_SHA256,
        "post-run repository DAT": PINNED_DAT_SHA256,
        "post-run mounted executable": PINNED_EXE_SHA256,
        "post-run mounted DAT": PINNED_DAT_SHA256,
    }
    observed: dict[str, str] = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        fields = line.split(maxsplit=1)
        if len(fields) == 2:
            observed[fields[1]] = fields[0]
    if any(observed.get(label) != digest for label, digest in expected.items()):
        raise TraceError("run hash-checks.txt does not match both pinned assets")


def parse_picker_capture(value: str) -> tuple[int, str]:
    seconds_text, separator, label = value.partition("=")
    if not separator or not label.strip():
        raise argparse.ArgumentTypeError(
            f"expected SECONDS=LABEL, got {value!r}"
        )
    try:
        seconds = int(seconds_text)
    except ValueError as error:
        raise argparse.ArgumentTypeError(
            f"picker capture time must be an integer, got {seconds_text!r}"
        ) from error
    if seconds < 0:
        raise argparse.ArgumentTypeError("picker capture time cannot be negative")
    return seconds, label.strip()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run-dir", type=Path, required=True)
    parser.add_argument("--catalog", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--picker-label",
        help="picker label visually confirmed in the run's timestamped screenshot",
    )
    parser.add_argument(
        "--picker-capture",
        action="append",
        type=parse_picker_capture,
        default=[],
        metavar="SECONDS=LABEL",
        help="visually confirmed picker label at picker-<SECONDS>s.png; repeat per capture",
    )
    args = parser.parse_args()
    try:
        verify_run_hashes(args.run_dir / "hash-checks.txt")
        trace_bytes = read_file_access_log(args.run_dir)
        catalog = json.loads(args.catalog.read_text(encoding="utf-8"))
        summary = summarize_trace(
            trace_bytes.decode("utf-8"), catalog, trace_bytes
        )
        summary["run_id"] = args.run_dir.name
        if args.picker_label and args.picker_capture:
            raise TraceError("use --picker-label or --picker-capture, not both")
        if args.picker_label:
            summary["observed_picker_label"] = args.picker_label
        if args.picker_capture:
            captures = []
            seen_seconds: set[int] = set()
            for seconds, label in sorted(args.picker_capture):
                if seconds in seen_seconds:
                    raise TraceError(f"duplicate picker capture time: {seconds}")
                seen_seconds.add(seconds)
                screenshot_name = f"picker-{seconds}s.png"
                screenshot = args.run_dir / screenshot_name
                if not screenshot.is_file():
                    raise TraceError(f"picker screenshot does not exist: {screenshot}")
                captures.append({
                    "seconds": seconds,
                    "label": label,
                    "screenshot": screenshot_name,
                    "screenshot_sha256": hashlib.sha256(screenshot.read_bytes()).hexdigest(),
                })
            summary["observed_picker_captures"] = captures
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(summary, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
        )
    except (OSError, UnicodeDecodeError, json.JSONDecodeError, KeyError,
            TypeError, ValueError, TraceError) as error:
        print(f"MCR-03 DAT read summary failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

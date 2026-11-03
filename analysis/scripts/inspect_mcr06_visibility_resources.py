#!/usr/bin/env python3
"""Audit selector-backed visibility payloads in the pinned Asphalt Duell DAT."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
from typing import Any

EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
DAT_ENTRY_COUNT = 425
DAT_INDEX_SIZE = DAT_ENTRY_COUNT * 8
MAX_PAYLOAD_SIZE = 64 * 1024 * 1024
TAIL_TABLE_BYTES = 0x1000
TILE_ROWS = 32
# FUN_0044ed60: eight ten-value rows over IDs 0..39 plus the alternate row 41..50.
SELECTOR_RESOURCE_IDS = tuple(range(40)) + tuple(range(41, 51))


class VisibilityError(ValueError):
    """A selector-backed visibility payload failed a bounds or layout check."""


@dataclass(frozen=True)
class PackedSpan:
    row: int
    start_and_code: int
    end_and_final: int

    @property
    def run_code(self) -> int:
        return self.start_and_code >> 5


@dataclass(frozen=True)
class VisibilityCell:
    code: int
    spans: tuple[PackedSpan, ...]
    span_pointer_present: bool


@dataclass(frozen=True)
class VisibilityMap:
    descriptor_word: int
    min_tile_x: int
    max_tile_x: int
    min_tile_y: int
    max_tile_y: int
    row_stride: int
    row_count: int
    cells: tuple[VisibilityCell, ...]


def _i32(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        raise VisibilityError("signed 32-bit field exceeds payload bounds")
    return struct.unpack_from("<i", data, offset)[0]


def _checked_range(data: bytes, offset: int, length: int, label: str) -> None:
    if offset < 0 or length < 0 or offset + length > len(data):
        raise VisibilityError(f"{label} exceeds payload bounds")


def parse_visibility_payload(payload: bytes) -> VisibilityMap:
    """Decode only the grid and per-cell packed spans used by FUN_0044c0c0."""
    if len(payload) < 32 or len(payload) > MAX_PAYLOAD_SIZE:
        raise VisibilityError("payload size is outside the bounded parser limit")

    header = struct.unpack_from("<8I", payload, 0)
    span_table_offset, cell_count, grid_offset = header[5], header[6], header[7]
    tail_table_offset = header[4]
    if tail_table_offset + TAIL_TABLE_BYTES != len(payload):
        raise VisibilityError("the two 512-entry tail tables do not match payload size")
    if cell_count == 0:
        raise VisibilityError("visibility grid has no cells")

    _checked_range(payload, span_table_offset, cell_count * 4, "cell span-pointer table")
    _checked_range(payload, grid_offset, 20 + cell_count, "grid descriptor and cells")
    descriptor = struct.unpack_from("<5I", payload, grid_offset)
    descriptor_word, min_x, max_x, min_y, max_y = descriptor
    row_stride = max_x - min_x
    row_count = max_y - min_y
    if row_stride <= 0 or row_count <= 0:
        raise VisibilityError("grid bounds are empty or reversed")
    if row_stride * row_count != cell_count:
        raise VisibilityError("grid dimensions do not match the declared cell count")

    cells_offset = grid_offset + 20
    codes = struct.unpack_from(f"<{cell_count}b", payload, cells_offset)
    cells: list[VisibilityCell] = []
    for index, code in enumerate(codes):
        if code != -1:
            cells.append(VisibilityCell(code, (), False))
            continue

        span_offset = _i32(payload, span_table_offset + index * 4)
        if span_offset < 0:
            # The native loader converts a negative relative pointer to null.
            cells.append(VisibilityCell(code, (), False))
            continue

        spans: list[PackedSpan] = []
        cursor = span_offset
        terminated = False
        while cursor + 3 <= len(payload):
            row, start_and_code, end_and_final = payload[cursor : cursor + 3]
            if row >= TILE_ROWS:
                raise VisibilityError("packed span row is outside the 32-row tile")
            spans.append(PackedSpan(row, start_and_code, end_and_final))
            cursor += 3
            if end_and_final & 0x80:
                terminated = True
                break
        if not terminated:
            raise VisibilityError("packed span list reaches payload end without a terminator")
        cells.append(VisibilityCell(code, tuple(spans), True))

    return VisibilityMap(
        descriptor_word,
        min_x,
        max_x,
        min_y,
        max_y,
        row_stride,
        row_count,
        tuple(cells),
    )


def summarize_visibility_map(
    resource_id: int, payload_size: int, visibility: VisibilityMap
) -> dict[str, Any]:
    cell_codes = Counter(cell.code for cell in visibility.cells)
    full_tile_codes = Counter(
        cell.code for cell in visibility.cells if cell.code not in (0, -1)
    )
    span_cells = [cell for cell in visibility.cells if cell.code == -1]
    span_codes = Counter(
        span.run_code for cell in span_cells for span in cell.spans
    )
    span_record_counts = [len(cell.spans) for cell in span_cells]
    return {
        "resource_id": resource_id,
        "payload_bytes": payload_size,
        "descriptor_word": visibility.descriptor_word,
        "tile_bounds": [
            visibility.min_tile_x,
            visibility.max_tile_x,
            visibility.min_tile_y,
            visibility.max_tile_y,
        ],
        "row_stride": visibility.row_stride,
        "row_count": visibility.row_count,
        "grid_cells": len(visibility.cells),
        "cell_codes": {str(key): cell_codes[key] for key in sorted(cell_codes)},
        "full_tile_codes": {
            str(key): full_tile_codes[key] for key in sorted(full_tile_codes)
        },
        "packed_span_cells": len(span_cells),
        "null_span_lists": sum(not cell.span_pointer_present for cell in span_cells),
        "packed_span_records": sum(span_record_counts),
        "packed_span_codes": {
            str(key): span_codes[key] for key in sorted(span_codes)
        },
        "max_records_per_list": max(span_record_counts, default=0),
    }


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def audit_archive(path: Path) -> dict[str, Any]:
    if not path.is_file():
        raise VisibilityError(f"DAT archive does not exist: {path}")
    digest = _sha256(path)
    if digest != EXPECTED_DAT_SHA256:
        raise VisibilityError(
            "DAT SHA-256 does not match the pinned Asphalt Duell archive"
        )

    archive_size = path.stat().st_size
    with path.open("rb") as stream:
        index_data = stream.read(DAT_INDEX_SIZE)
        if len(index_data) != DAT_INDEX_SIZE:
            raise VisibilityError("DAT index is truncated")
        extents = [
            struct.unpack_from("<II", index_data, index * 8)
            for index in range(DAT_ENTRY_COUNT)
        ]
        resources = []
        total_cells = 0
        total_span_cells = 0
        total_null_span_lists = 0
        total_span_records = 0
        max_records_per_list = 0
        all_cell_codes: Counter[int] = Counter()
        all_full_tile_codes: Counter[int] = Counter()
        all_span_codes: Counter[int] = Counter()

        for resource_id in SELECTOR_RESOURCE_IDS:
            offset, length = extents[resource_id]
            if (
                offset < DAT_INDEX_SIZE
                or length == 0
                or offset + length > archive_size
                or length > MAX_PAYLOAD_SIZE
            ):
                raise VisibilityError(f"resource {resource_id} has an invalid extent")
            stream.seek(offset)
            payload = stream.read(length)
            if len(payload) != length:
                raise VisibilityError(f"resource {resource_id} was truncated on read")
            visibility = parse_visibility_payload(payload)
            summary = summarize_visibility_map(resource_id, length, visibility)
            resources.append(summary)
            total_cells += summary["grid_cells"]
            total_span_cells += summary["packed_span_cells"]
            total_null_span_lists += summary["null_span_lists"]
            total_span_records += summary["packed_span_records"]
            max_records_per_list = max(
                max_records_per_list, summary["max_records_per_list"]
            )
            all_cell_codes.update(
                {int(key): value for key, value in summary["cell_codes"].items()}
            )
            all_full_tile_codes.update(
                {int(key): value for key, value in summary["full_tile_codes"].items()}
            )
            all_span_codes.update(
                {int(key): value for key, value in summary["packed_span_codes"].items()}
            )

    return {
        "schema_version": 1,
        "executable_sha256": "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af",
        "dat_sha256": digest,
        "selector_ids_source": "FUN_0044ed60, RVA 0x4ed60",
        "resource_ids": list(SELECTOR_RESOURCE_IDS),
        "summary": {
            "resources": len(resources),
            "payload_bytes": sum(item["payload_bytes"] for item in resources),
            "grid_cells": total_cells,
            "cell_codes": {
                str(key): all_cell_codes[key] for key in sorted(all_cell_codes)
            },
            "full_tile_codes": {
                str(key): all_full_tile_codes[key]
                for key in sorted(all_full_tile_codes)
            },
            "packed_span_cells": total_span_cells,
            "null_span_lists": total_null_span_lists,
            "packed_span_records": total_span_records,
            "packed_span_codes": {
                str(key): all_span_codes[key] for key in sorted(all_span_codes)
            },
            "max_records_per_list": max_records_per_list,
            "bounds_or_terminator_failures": 0,
        },
        "resources": resources,
        "limitations": [
            "The report validates selector-table candidate payloads, not the ID selected at a captured game frame.",
            "It decodes grid cells and packed spans only; it does not apply visibility rows to the vehicle renderer.",
            "The separate DirectDraw group mask and live renderer state are not captured by this archive audit.",
            "No original payload bytes are emitted.",
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dat", required=True, type=Path, help="pinned DAT archive")
    parser.add_argument("--output", type=Path, help="write JSON to this path instead of stdout")
    args = parser.parse_args(argv)
    try:
        report = audit_archive(args.dat)
    except (OSError, VisibilityError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2

    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered, encoding="utf-8")
    else:
        sys.stdout.write(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

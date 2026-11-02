#!/usr/bin/env python3
"""Synthetic regressions for the bounded MCR-03 DAT syscall summarizer."""

import importlib.util
import pathlib
import sys
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "analysis/scripts/summarize_mcr03_dat_reads.py"
SPEC = importlib.util.spec_from_file_location("mcr03_dat_read_trace", SCRIPT)
trace_parser = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = trace_parser
SPEC.loader.exec_module(trace_parser)


def catalog():
    return {
        "schema": "mcr.datfile-catalog.v1",
        "archive_size": 500,
        "entry_count": 425,
        "entries": [
            {"id": resource_id, "offset": offset, "length": length}
            for resource_id, offset, length in (
                (0, 16, 4),
                (1, 20, 8),
                (2, 40, 6),
            )
        ] + [
            {"id": resource_id, "offset": 46 + resource_id, "length": 1}
            for resource_id in range(3, 425)
        ],
    }


class Mcr03DatReadTraceTest(unittest.TestCase):
    def test_maps_reads_across_duplicated_descriptors_and_preserves_pread_offset(self):
        path = "/tmp/cd/datfile.dat"
        trace = "\n".join(
            [
                f'1 00:00:00.000001 openat(AT_FDCWD, "y:/datfile.dat", O_RDONLY) = 5<{path}>',
                f'1 00:00:00.000002 read(5<{path}>, ""..., 4) = 4',
                f'1 00:00:00.000003 lseek(5<{path}>, 20, SEEK_SET) = 20',
                f'1 00:00:00.000004 read(7<{path}>, ""..., 3) = 3',
                f'2 00:00:00.000005 lseek(7<{path}>, 0, SEEK_CUR) = 23',
                f'2 00:00:00.000006 read(5<{path}>, ""..., 7) = 7',
                f'2 00:00:00.000007 pread64(7<{path}>, ""..., 4, 40) = 4',
                f'2 00:00:00.000008 read(7<{path}>, ""..., 1) = 1',
            ]
        )
        summary = trace_parser.summarize_trace(
            trace, catalog(), trace.encode("utf-8")
        )
        resources = {row["id"]: row for row in summary["resource_reads"]}
        self.assertEqual(resources[1]["read_calls"], 2)
        self.assertEqual(resources[1]["bytes_read"], 8)
        self.assertEqual(resources[1]["unique_bytes"], 8)
        self.assertEqual(
            resources[1]["read_events"],
            [
                {
                    "timestamp": "00:00:00.000004",
                    "pid": 1,
                    "syscall": "read",
                    "offset": 20,
                    "bytes": 3,
                },
                {
                    "timestamp": "00:00:00.000006",
                    "pid": 2,
                    "syscall": "read",
                    "offset": 23,
                    "bytes": 5,
                },
            ],
        )
        self.assertEqual(resources[2]["unique_bytes"], 4)
        self.assertEqual(
            resources[2]["read_events"],
            [
                {
                    "timestamp": "00:00:00.000007",
                    "pid": 2,
                    "syscall": "pread64",
                    "offset": 40,
                    "bytes": 4,
                }
            ],
        )
        self.assertEqual(summary["event_counts"]["unmapped_read_bytes"], 7)
        self.assertEqual(summary["event_counts"]["open_calls"], 1)
        self.assertEqual(
            [row["id"] for row in summary["resource_first_read_order"]],
            [1, 2],
        )
        self.assertEqual(
            [row["ordinal"] for row in summary["resource_first_read_order"]],
            [1, 2],
        )
        self.assertEqual(summary["resource_first_read_order"][1]["timestamp"],
                         "00:00:00.000007")
        self.assertEqual(summary["resource_first_read_order"][1]["pid"], 2)
        self.assertEqual(summary["schema"], "mcr.mcr03-dat-read-summary.v2")
        self.assertNotIn("/tmp/cd", str(summary))

    def test_supports_llseek_offsets(self):
        path = "/tmp/cd/datfile.dat"
        trace = "\n".join(
            [
                f'1 00:00:00.000001 open("datfile.dat", O_RDONLY) = 5<{path}>',
                f'1 00:00:00.000002 _llseek(5<{path}>, 0, 40, [40], SEEK_SET) = 0',
                f'1 00:00:00.000003 read(5<{path}>, ""..., 6) = 6',
            ]
        )
        summary = trace_parser.summarize_trace(
            trace, catalog(), trace.encode("utf-8")
        )
        self.assertEqual(summary["resource_reads"][0]["id"], 2)
        self.assertEqual(summary["resource_reads"][0]["unique_bytes"], 6)

    def test_rejects_more_than_one_dat_open(self):
        path = "/tmp/cd/datfile.dat"
        trace = "\n".join(
            [
                f'1 00:00:00.000001 open("datfile.dat", O_RDONLY) = 5<{path}>',
                f'1 00:00:00.000002 open("datfile.dat", O_RDONLY) = 6<{path}>',
                f'1 00:00:00.000003 read(5<{path}>, ""..., 4) = 4',
            ]
        )
        with self.assertRaisesRegex(trace_parser.TraceError, "exactly one open"):
            trace_parser.summarize_trace(trace, catalog(), trace.encode("utf-8"))

    def test_requires_all_four_post_run_asset_hashes(self):
        with tempfile.TemporaryDirectory() as directory:
            hashes = pathlib.Path(directory) / "hash-checks.txt"
            hashes.write_text("wrong hash\n", encoding="utf-8")
            with self.assertRaisesRegex(trace_parser.TraceError, "hash-checks.txt"):
                trace_parser.verify_run_hashes(hashes)


if __name__ == "__main__":
    unittest.main(verbosity=2)

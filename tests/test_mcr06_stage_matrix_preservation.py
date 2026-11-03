#!/usr/bin/env python3
"""Preservation regressions for the marker-delimited MCR-06 stage matrix.

Synthetic tests only: no game assets, raw run reports or Pillow are needed.
"""

import importlib.util
import pathlib
import subprocess
import sys
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]
GENERATOR = ROOT / "analysis/scripts/render_mcr06_stage_matrix.py"
TRACKED = ROOT / "analysis/evidence/MCR-06-STAGE-MATRIX.md"
SPEC = importlib.util.spec_from_file_location("render_mcr06_stage_matrix", GENERATOR)
generator = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = generator
SPEC.loader.exec_module(generator)

BEGIN = generator.GENERATED_BEGIN
END = generator.GENERATED_END

MANUAL_BEFORE = [
    "---",
    'title: "Synthetic stage matrix"',
    'summary: "Synthetic manual header that the regeneration test must keep."',
    "category: evidence",
    "status: current",
    "tags:",
    "  - test",
    "---",
    "",
    "# Synthetic stage matrix",
    "",
    "## Current authoritative status",
    "",
    "Hand-written status that must survive regeneration.",
    "",
    "## Runtime evidence section",
    "",
    "Run `20261103T000000Z-0000001`, SHA-256 `" + "a" * 64 + "`.",
    "",
]
MANUAL_AFTER = [
    "",
    "## 2026-11-03: hand-written dated record",
    "",
    "Dated evidence that must survive regeneration, run `20261103T010203Z-1234567`.",
    "",
]
# The old block is an earlier rendering of the same generator, so every old line is reproduced.
OLD_BLOCK = ["## Per-resource matrix", "", "| row 1 |", ""]
NEW_BLOCK = ["## Per-resource matrix", "", "| row 1 |", "| row 2 |", ""]
NEW_HEADER = ["---", 'title: "Regenerated header"', "---", "", "# Regenerated header", ""]


def document(header, block):
    return [*header, BEGIN, *block, END, ""]


class MarkedBlockRegenerationTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.dir = pathlib.Path(self._tmp.name)

    def test_regeneration_replaces_only_the_marked_block(self):
        target = self.dir / "matrix.md"
        original_lines = [*MANUAL_BEFORE, BEGIN, *OLD_BLOCK, END, *MANUAL_AFTER]
        target.write_bytes("\n".join(original_lines).encode("utf-8"))

        generator.write_generated_block(target, document(NEW_HEADER, NEW_BLOCK))

        updated = target.read_bytes().decode("utf-8")
        expected = "\n".join([*MANUAL_BEFORE, BEGIN, *NEW_BLOCK, END, *MANUAL_AFTER])
        self.assertEqual(updated, expected)
        before_marker, after_marker = updated.split(BEGIN, 1)[0], updated.split(END, 1)[1]
        self.assertEqual(before_marker, "\n".join(MANUAL_BEFORE) + "\n")
        self.assertEqual(after_marker, "\n" + "\n".join(MANUAL_AFTER))
        self.assertNotIn("Regenerated header", updated)

        # A second run with the same rendered block is a byte-identical no-op.
        generator.write_generated_block(target, document(NEW_HEADER, NEW_BLOCK))
        self.assertEqual(target.read_bytes().decode("utf-8"), expected)

    def test_block_text_the_generator_cannot_reproduce_is_refused_unchanged(self):
        # Hand-written sentences inside the block would be erased by regeneration.
        hand_written_block = [
            "## Per-resource matrix", "", "| row 1 |",
            "Hand-written evidence that the generator does not produce.", "",
        ]
        target = self.dir / "hand-edited-block.md"
        original = "\n".join([*MANUAL_BEFORE, BEGIN, *hand_written_block, END, *MANUAL_AFTER])
        target.write_bytes(original.encode("utf-8"))

        with self.assertRaisesRegex(ValueError, "does not reproduce"):
            generator.write_generated_block(target, document(NEW_HEADER, NEW_BLOCK))

        self.assertEqual(target.read_bytes().decode("utf-8"), original)

    def test_new_path_receives_the_complete_standalone_document(self):
        target = self.dir / "review.md"
        rendered = document(NEW_HEADER, NEW_BLOCK)

        generator.write_generated_block(target, rendered)

        self.assertEqual(target.read_bytes().decode("utf-8"), "\n".join(rendered))

    def test_targets_without_one_valid_marker_pair_are_refused_unchanged(self):
        cases = {
            "no markers": [*MANUAL_BEFORE, *OLD_BLOCK, *MANUAL_AFTER],
            "begin marker only": [*MANUAL_BEFORE, BEGIN, *OLD_BLOCK, *MANUAL_AFTER],
            "end marker only": [*MANUAL_BEFORE, *OLD_BLOCK, END, *MANUAL_AFTER],
            "end before begin": [*MANUAL_BEFORE, END, *OLD_BLOCK, BEGIN, *MANUAL_AFTER],
            "duplicated pair": [
                *MANUAL_BEFORE, BEGIN, *OLD_BLOCK, END, *MANUAL_AFTER,
                BEGIN, *OLD_BLOCK, END,
            ],
            "altered marker text": [
                *MANUAL_BEFORE, BEGIN.replace("BEGIN", "BEGN"), *OLD_BLOCK, END, *MANUAL_AFTER,
            ],
            "marker with trailing space": [
                *MANUAL_BEFORE, BEGIN + " ", *OLD_BLOCK, END, *MANUAL_AFTER,
            ],
        }
        for name, lines in cases.items():
            with self.subTest(case=name):
                target = self.dir / f"{name.replace(' ', '-')}.md"
                original = "\n".join(lines).encode("utf-8")
                target.write_bytes(original)

                with self.assertRaises(ValueError):
                    generator.write_generated_block(target, document(NEW_HEADER, NEW_BLOCK))

                self.assertEqual(target.read_bytes(), original)

    def test_crlf_target_is_refused_unchanged(self):
        target = self.dir / "crlf.md"
        original = "\r\n".join([*MANUAL_BEFORE, BEGIN, *OLD_BLOCK, END, *MANUAL_AFTER]).encode("utf-8")
        target.write_bytes(original)

        with self.assertRaises(ValueError):
            generator.write_generated_block(target, document(NEW_HEADER, NEW_BLOCK))

        self.assertEqual(target.read_bytes(), original)

    def test_rendered_document_without_a_marker_pair_is_never_written(self):
        target = self.dir / "fresh.md"

        with self.assertRaises(ValueError):
            generator.write_generated_block(target, [*NEW_HEADER, *NEW_BLOCK])

        self.assertFalse(target.exists())


class TrackedMatrixGuardTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = TRACKED.read_text(encoding="utf-8")
        cls.lines = cls.text.split("\n")

    def heading_index(self, heading):
        matches = [index for index, line in enumerate(self.lines) if line == heading]
        self.assertEqual(len(matches), 1, f"expected exactly one {heading!r}")
        return matches[0]

    def test_tracked_matrix_has_exactly_one_valid_marker_pair(self):
        begins = [i for i, line in enumerate(self.lines) if line.startswith("<!-- BEGIN GENERATED")]
        ends = [i for i, line in enumerate(self.lines) if line.startswith("<!-- END GENERATED")]
        self.assertEqual(len(begins), 1)
        self.assertEqual(len(ends), 1)
        self.assertEqual(self.lines[begins[0]], BEGIN)
        self.assertEqual(self.lines[ends[0]], END)
        self.assertLess(begins[0], ends[0])

    def test_manual_sections_stay_outside_the_marked_block(self):
        begin = self.lines.index(BEGIN)
        end = self.lines.index(END)
        for heading in (
            "## Current authoritative status",
            "## Aggregate results",
            "## Runtime picker row and projection sample",
            "## 2026-11-03: replay matched helper rows against exact DAT 2 cells",
            "## 2026-11-03: direct row-3 output replay on desert course DAT 1",
        ):
            with self.subTest(heading=heading):
                index = self.heading_index(heading)
                self.assertTrue(index < begin or index > end)

    def test_marked_block_holds_the_generated_tables_only(self):
        begin = self.lines.index(BEGIN)
        end = self.lines.index(END)
        block = self.lines[begin + 1:end]
        self.assertTrue(begin < self.heading_index("## Per-resource matrix") < end)
        self.assertEqual(sum("| NOT_APPLIED |" in line for line in block), 104)
        self.assertFalse([line for line in block if line.startswith("## 2026-")])

    def test_frontmatter_describes_the_mixed_ownership(self):
        self.assertEqual(self.lines[0], "---")
        self.assertIn("category: evidence", self.lines)
        self.assertIn("status: current", self.lines)
        summary_lines = [line for line in self.lines if line.startswith("summary: ")]
        self.assertEqual(len(summary_lines), 1)
        summary = summary_lines[0]
        self.assertIn("manually maintained dated evidence", summary)
        self.assertIn("Only the marked block is regenerated", summary)
        self.assertNotIn("Do not edit by hand", self.text)
        self.assertNotIn("This tracked matrix is generated", self.text)
        # The generator emits the same summary when it renders a standalone document.
        summary_value = summary[len('summary: "'):-1]
        self.assertIn(summary_value, GENERATOR.read_text(encoding="utf-8"))

    def test_schema_nine_pass_flag_count_matches_the_generator(self):
        self.assertEqual(len(generator.PIPELINE), 12)
        self.assertEqual(len(generator.VIEWER_PASS_FLAGS), 14)
        self.assertEqual(generator.VIEWER_PASS_FLAGS[-2:], ("wheel_uv_pass", "wheel_material_pass"))
        # The status paragraph is hard-wrapped, so compare on normalised whitespace.
        normalized = " ".join(self.text.split())
        self.assertIn(
            f"{len(generator.VIEWER_PASS_FLAGS)} schema-9 pass flags: the "
            f"{len(generator.PIPELINE)} pipeline stages plus `wheel_uv_pass` and "
            "`wheel_material_pass`",
            normalized,
        )


class GeneratorHelpTest(unittest.TestCase):
    def test_help_describes_marker_ownership(self):
        result = subprocess.run(
            [sys.executable, str(GENERATOR), "--help"],
            capture_output=True, text=True, check=False,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("BEGIN/END", result.stdout)
        self.assertIn("refused", result.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)

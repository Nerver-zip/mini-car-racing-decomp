#!/usr/bin/env python3
"""Unit tests for the MCR-11 inventory reconciliation and audit tooling.

Run headlessly without the original game or Ghidra:
    python3 -m unittest analysis/scripts/test_mcr_preservation_audit.py -v
"""

from __future__ import annotations

import hashlib
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import mcr_preservation_audit as audit  # noqa: E402


def fn(
    entry_va,
    name,
    *,
    rva=None,
    is_external=False,
    is_thunk=False,
    thunk_target="",
    body_size=16,
    body_ranges=None,
    incoming_code=0,
    incoming_data=0,
    outgoing_code=0,
    namespace="Global",
    qualified_name=None,
):
    if is_external:
        entry_rva = None
    else:
        entry_rva = rva if rva is not None else entry_va - 0x400000
    return {
        "id": ("ext_" if is_external else "fn_") + f"{entry_va:08x}",
        "entry_va": f"{entry_va:#010x}",
        "entry_rva": (f"{entry_rva:#010x}" if entry_rva is not None else None),
        "name": name,
        "namespace": namespace,
        "qualified_name": qualified_name or name,
        "symbol_type": "Function",
        "symbol_source": "DEFAULT",
        "signature_source": "ANALYSIS",
        "is_external": is_external,
        "is_thunk": is_thunk,
        "thunk_target_va": thunk_target,
        "is_inline": False,
        "is_noreturn": False,
        "has_varargs": False,
        "parameter_count": 0,
        "stack_frame_size": 0,
        "calling_convention": "__cdecl",
        "section": "EXTERNAL" if is_external else ".text",
        "body_blocks": [] if is_external else [".text"],
        "body_size": 0 if is_external else body_size,
        "extent_min_va": "" if is_external else f"{entry_va:#010x}",
        "extent_max_va": (
            "" if is_external else f"{entry_va + body_size - 1:#010x}"
        ),
        "extent_size": 0 if is_external else body_size,
        "body_ranges": (
            []
            if is_external
            else (
                body_ranges
                if body_ranges is not None
                else [[f"{entry_va:#010x}", f"{entry_va + body_size - 1:#010x}"]]
            )
        ),
        "incoming_refs": {
            "code": incoming_code,
            "data": incoming_data,
            "other": 0,
        },
        "outgoing_refs": {"code": outgoing_code, "data": 0, "other": 0},
        "callers": [],
        "callees": [],
    }


def edge(caller, callee, kind="call", sites=None):
    return {
        "caller_va": f"{caller:#010x}",
        "callee_va": f"{callee:#010x}",
        "kind": kind,
        "sites": [f"{sites or caller:#010x}"],
    }


class FixtureInventory:
    """Create a small, valid export directory for tests."""

    def __init__(self, root: str) -> None:
        self.root = root
        program_sha = hashlib.sha256(b"synthetic").hexdigest()
        functions = [
            fn(0x00000001, "WriteFile", is_external=True, namespace="KERNEL32.DLL"),
            fn(0x00401000, "FUN_00401000", incoming_code=1, outgoing_code=2),
            fn(0x00401020, "FUN_00401020", incoming_code=1, outgoing_code=1),
            fn(0x00401100, "thunk_FUN_00401020", is_thunk=True,
               thunk_target="0x00401020", body_size=5),
            fn(0x00401200, "WriteFile_thunk", is_thunk=True,
               thunk_target="0x00000001", body_size=6),
            fn(0x00402000, "FUN_00402000", incoming_code=1),
            fn(0x00403000, "FUN_00403000"),
            fn(0x00452000, "__ftol", rva=0x52000, body_size=39,
               incoming_code=2),
        ]
        # A row-free second region entry to exercise the platform rule.
        functions[-1]["name"] = "__ftol"
        metadata = {
            "schema_version": "1.0.0",
            "exporter": {"name": "test", "version": "1.0.0"},
            "program": {
                "file_name": "Asynthetic.exe",
                "sha256": program_sha,
                "md5": "",
                "format": "Portable Executable (PE)",
                "language_id": "x86:LE:32:default",
                "compiler_spec_id": "windows",
                "compiler": "visualstudio:unknown",
                "image_base": "0x00400000",
                "min_address": "0x00400000",
                "max_address": "0x00500000",
            },
            "ghidra": {
                "version": "test",
                "release_name": "test",
                "build_date": "test",
            },
            "analysis": {
                "mode": "synthetic",
                "analysis_timeout_per_file_seconds": 1,
                "source_revision": "test-revision",
            },
            "counts": {
                "function_manager_count": len(functions),
                "functions_total": len(functions),
                "functions_internal": 7,
                "functions_external": 1,
                "functions_thunk": 2,
                "external_symbols": 2,
                "executable_bytes": 4096,
                "executable_bytes_in_function_bodies": 2048,
                "executable_bytes_not_in_function_bodies": 2048,
            },
        }
        edges = [
            edge(0x401000, 0x401020),
            edge(0x401000, 0x1),
            edge(0x401020, 0x452000),
            edge(0x402000, 0x1),
            edge(0x401100, 0x401020, "thunk"),
            edge(0x401200, 0x1, "thunk"),
        ]
        imports = [
            {
                "name": "WriteFile",
                "library": "KERNEL32.DLL",
                "entry_va": "0x00000001",
                "ordinal": 1,
                "symbol_type": "Function",
                "symbol_source": "IMPORTED",
            }
        ]
        gaps = {
            "schema_version": "1.0.0",
            "summary": {
                "executable_bytes": 4096,
                "executable_bytes_in_function_bodies": 2048,
                "executable_bytes_not_in_function_bodies": 2048,
                "undefined_bytes_outside_bodies": 0,
                "code_bytes_outside_bodies": 128,
                "data_bytes_outside_bodies": 64,
            },
            "memory_blocks": [
                {
                    "name": ".text",
                    "start_va": "0x00401000",
                    "end_va": "0x00404fff",
                    "size": 16384,
                    "read": True,
                    "write": False,
                    "initialized": True,
                    "executable": True,
                    "external": False,
                    "type": "DEFAULT",
                }
            ],
            "unrecognized_ranges": [
                {
                    "block": ".text",
                    "kind": "code_outside_function",
                    "start_va": "0x00404000",
                    "end_va": "0x0040407f",
                    "size": 128,
                    "code_units": 20,
                    "instruction_count": 20,
                    "first_instruction": "SUB ESP,0x10",
                }
            ],
            "direct_branch_targets_without_function": [],
        }
        unresolved = {
            "schema_version": "1.0.0",
            "unresolved_indirect_control_flow": [
                {
                    "function_va": "0x00401000",
                    "site_va": "0x00401008",
                    "mnemonic": "CALL",
                    "flow_type": "COMPUTED_CALL",
                    "operand": "EAX",
                    "resolved_targets": [],
                }
            ],
        }
        for name, data in (
            ("metadata.json", metadata),
            ("functions.json", {"schema_version": "1.0.0", "functions": functions}),
            ("callgraph.json", {"schema_version": "1.0.0", "edges": edges}),
            ("imports.json", {"schema_version": "1.0.0", "imports": imports}),
            ("gaps.json", gaps),
            ("unresolved_indirect.json", unresolved),
        ):
            with open(os.path.join(root, name), "w", encoding="utf-8") as fh:
                json.dump(data, fh)

    def function_map(self) -> str:
        return """# Function map

| Code | Evidence document |
| --- | --- |
| `A` | [evidence A](../../analysis/evidence/A.md) |

### Section one

| Function (RVA) | Recovered responsibility | Impl. status | C++ counterpart | Fidelity | Known limitations | Evidence |
| --- | --- | --- | --- | --- | --- | --- |
| `FUN_00401000` (`0x1000`) | Movement and speed; see `FUN_00401008`. | `PARTIALLY_IMPLEMENTED` | `src/simulation/x.cpp` (`tests/x_test.cpp`) | `BEHAVIOR_VERIFIED` for bounded cases | Untested branches. | A |
| `FUN_00401020` (`0x1020`) | Contact probe. | `ANALYZED` | none | `NONE` | No native code. | A |
| `FUN_0040c8a0` (`0xc8a0`) | Builds `(+0x80c)` probes. | `PARTIALLY_IMPLEMENTED` | `src/simulation/y.cpp` | `NONE` | Uses `|+0x80c|` here. | A |
| `FUN_00452000` (`0x52000`) | x87 conversion. | `PARTIALLY_IMPLEMENTED` | `src/render/t.cpp` | `BEHAVIOR_VERIFIED` for in-range values | Exceptional values open. | A |
| `FUN_00404040` (`0x4040`) | Address in a gap. | `ANALYZED` | none | `NONE` | Gap. | A |
"""

    def manual(self) -> dict:
        return {
            "schema_version": "1.0.0",
            "classification_overrides": {
                "fn_00402000": {
                    "primary_category": "platform_integration",
                    "confidence": "high",
                    "subsystem_tags": ["windowing"],
                    "rationale": "synthetic platform override",
                }
            },
            "implementation_overrides": {},
            "fidelity_overrides": {
                "fn_00401000": {
                    "fidelity": "runtime_observational",
                    "scope": "synthetic bounded replay",
                    "evidence": ["evidence A"],
                }
            },
            "understanding_overrides": {},
            "known_divergences": {},
            "game_roots": [{"va": "0x00401000", "role": "synthetic root"}],
            "evidence_addresses": [
                {"address": "0x00401008", "role": "evidence-only address"}
            ],
            "race_path": [
                {
                    "id": "stage",
                    "name": "Synthetic stage",
                    "functions": ["fn_00401000", "fn_00401020"],
                    "native_entries": ["src/simulation/x.cpp"],
                    "verification": "verified_bounded",
                }
            ],
        }


class ParserTests(unittest.TestCase):
    def test_embedded_pipes_and_status(self):
        root = tempfile.mkdtemp()
        fixture = FixtureInventory(root)
        parsed = audit.parse_function_map(fixture.function_map())
        self.assertEqual(len(parsed["rows"]), 5)
        by_address = {
            row["address_text"][0]: row for row in parsed["rows"]
        }
        self.assertEqual(
            by_address["0040c8a0"]["implementation_status"],
            "PARTIALLY_IMPLEMENTED",
        )
        self.assertIn("|+0x80c|", by_address["0040c8a0"]["limitations"])
        self.assertEqual(
            by_address["0040c8a0"]["native_paths"],
            ["src/simulation/y.cpp"],
        )
        self.assertEqual(by_address["00401000"]["fidelity_status"], "VERIFIED")
        self.assertEqual(by_address["00452000"]["fidelity_status"], "VERIFIED")
        self.assertIn(int("00404040", 16), parsed["mentioned_addresses"])

    def test_evidence_table(self):
        root = tempfile.mkdtemp()
        fixture = FixtureInventory(root)
        parsed = audit.parse_function_map(fixture.function_map())
        self.assertIn("A", parsed["evidence_docs"])
        self.assertTrue(parsed["evidence_docs"]["A"].endswith("A.md"))


class AuditTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.inventory_dir = os.path.join(self.tmp, "inventory")
        os.makedirs(self.inventory_dir)
        self.fixture = FixtureInventory(self.inventory_dir)
        self.map_path = os.path.join(self.tmp, "FUNCTION_MAP.md")
        with open(self.map_path, "w", encoding="utf-8") as fh:
            fh.write(self.fixture.function_map())
        self.manual_path = os.path.join(self.tmp, "manual.json")
        with open(self.manual_path, "w", encoding="utf-8") as fh:
            json.dump(self.fixture.manual(), fh)

    def _build(self, out_name):
        out = os.path.join(self.tmp, out_name)
        result = audit.build(
            self.inventory_dir, self.map_path, self.manual_path, out
        )
        return out, result

    def test_classification_and_validation(self):
        _, result = self._build("out1")
        classification = result["classification"]
        self.assertEqual(classification["category_total"], 8)
        self.assertEqual(
            classification["category_counts"]["external_import"], 1
        )
        self.assertEqual(
            classification["category_counts"]["import_thunk"], 1
        )
        self.assertEqual(
            classification["category_counts"]["compiler_runtime"], 2
        )
        self.assertEqual(
            classification["category_counts"]["platform_integration"], 1
        )
        self.assertEqual(classification["category_counts"]["game_logic"], 2)
        self.assertEqual(
            classification["category_counts"]["unclassified"], 1
        )
        self.assertFalse(result["coverage"]["validation"]["errors"])
        by_id = {item["id"]: item for item in classification["functions"]}
        self.assertEqual(
            by_id["fn_00401000"]["primary_category"], "game_logic"
        )
        self.assertEqual(
            by_id["fn_00402000"]["classification_rule"], "R-MANUAL"
        )
        self.assertEqual(
            by_id["fn_00401100"]["primary_category"], "compiler_runtime"
        )

    def test_reconciliation(self):
        _, result = self._build("out2")
        rec = result["reconciliation"]
        self.assertEqual(rec["function_map_unique_addresses"], 5)
        self.assertEqual(rec["recognized_addresses"], 3)
        self.assertEqual(len(rec["merged_addresses"]), 0)
        self.assertEqual(len(rec["unrecognized_addresses"]), 1)
        self.assertEqual(
            rec["unrecognized_addresses"][0]["address"], "0x00404040"
        )
        self.assertEqual(len(rec["missing_addresses"]), 1)
        self.assertEqual(rec["missing_addresses"][0]["address"], "0x0040c8a0")
        mentioned = {
            item["address"]: item for item in rec["mentioned_only_addresses"]
        }
        self.assertIn("0x00401008", mentioned)
        self.assertEqual(
            mentioned["0x00401008"]["mapping"],
            "contained_in_recognized_function",
        )
        self.assertEqual(
            rec["evidence_only_addresses"][0]["mapping"],
            "contained_in_recognized_function",
        )

    def test_preservation_and_metrics(self):
        _, result = self._build("out3")
        preservation = result["preservation"]
        entries = {item["id"]: item for item in preservation["entries"]}
        self.assertEqual(entries["fn_00401000"]["implementation"], "partial")
        self.assertEqual(
            entries["fn_00401000"]["fidelity"], "runtime_observational"
        )
        self.assertEqual(entries["fn_00401020"]["implementation"], "not_implemented")
        self.assertEqual(entries["fn_00401020"]["fidelity"], "not_compared")
        self.assertEqual(entries["fn_00452000"]["implementation"], "partial")
        self.assertEqual(entries["fn_00401100"]["implementation"], "not_applicable")
        coverage = result["coverage"]
        self.assertEqual(coverage["denominators"]["whole_executable"], 8)
        self.assertEqual(coverage["denominators"]["application_functions"], 3)
        self.assertEqual(coverage["denominators"]["race_path_functions"], 2)
        self.assertEqual(coverage["race_path"]["verified_functions"], 1)
        self.assertEqual(coverage["race_path"]["verified_percent"], 50.0)
        self.assertEqual(
            coverage["metrics"]["whole_executable"]["verified_any"]["count"], 2
        )

    def test_generated_outputs_are_deterministic(self):
        out_a, _ = self._build("det-a")
        out_b, _ = self._build("det-b")
        names = [
            "classification.json",
            "reconciliation.json",
            "preservation.json",
            "coverage.json",
            "research_priority.json",
            "COVERAGE-SUMMARY.md",
        ]
        for name in names:
            with open(os.path.join(out_a, name), "rb") as fh:
                left = fh.read()
            with open(os.path.join(out_b, name), "rb") as fh:
                right = fh.read()
            self.assertEqual(left, right, name)

    def test_validation_rejects_broken_accounting(self):
        inv = audit.Inventory(self.inventory_dir)
        with open(self.map_path, "r", encoding="utf-8") as fh:
            fn_map = audit.parse_function_map(fh.read())
        classification = audit.classify_inventory(inv, fn_map, {})
        reconciliation = audit.reconcile(inv, fn_map, classification, {})
        preservation = audit.build_preservation(
            inv, classification, reconciliation, {}
        )
        reconciliation["function_map_unique_addresses"] = 999
        errors = audit.validate(inv, classification, reconciliation, preservation)
        self.assertTrue(any("does not reconcile" in error for error in errors))


if __name__ == "__main__":
    unittest.main()

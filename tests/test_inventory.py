import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from inventory import guess_format, inventory  # noqa: E402


class InventoryTests(unittest.TestCase):
    def test_inventory_hashes_and_relative_paths(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "data").mkdir()
            (root / "data" / "example.bin").write_bytes(b"hello")
            report = inventory(root)
            self.assertEqual(report["file_count"], 1)
            item = report["files"][0]
            self.assertEqual(item["path"], "data/example.bin")
            self.assertEqual(item["sha256"], hashlib.sha256(b"hello").hexdigest())
            self.assertEqual(item["format"], "unknown")

    def test_pe32_x86_signature(self):
        header = bytearray(256)
        header[:2] = b"MZ"
        struct.pack_into("<I", header, 0x3C, 0x80)
        header[0x80:0x84] = b"PE\0\0"
        struct.pack_into("<H", header, 0x84, 0x14C)
        struct.pack_into("<H", header, 0x98, 0x10B)
        self.assertEqual(
            guess_format(bytes(header)),
            {"format": "PE", "machine": "x86", "optional_header": "PE32"},
        )

    def test_no_false_pe_assumption(self):
        self.assertEqual(guess_format(b"MZ"), {"format": "MZ (DOS/Windows executable)"})


if __name__ == "__main__":
    unittest.main()


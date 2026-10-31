import json
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest


ENTRY_COUNT = 425
INDEX_SIZE = ENTRY_COUNT * 8


def make_archive(path):
    payloads = []
    for resource_id in range(ENTRY_COUNT):
        if resource_id == 3:
            payload = b"RIFF" + struct.pack("<I", 4) + b"WAVE"
        elif resource_id == 4:
            payload = b"ABCD" * 3
        elif resource_id in (5, 6, 7):
            payload = b"SYNTHETC" + bytes([resource_id])
        else:
            payload = bytes([resource_id & 0xFF]) * (4 + resource_id % 13)
        payloads.append(payload)

    index = bytearray(INDEX_SIZE)
    offset = INDEX_SIZE
    for resource_id, payload in enumerate(payloads):
        struct.pack_into("<II", index, resource_id * 8, offset, len(payload))
        offset += len(payload)
    path.write_bytes(index + b"".join(payloads))


class DatfileCatalogCliTest(unittest.TestCase):
    def test_catalog_is_deterministic_and_rejects_malformed_index(self):
        executable = pathlib.Path(sys.argv[1]).resolve()
        with tempfile.TemporaryDirectory() as temporary_directory:
            root = pathlib.Path(temporary_directory)
            archive = root / "synthetic.dat"
            make_archive(archive)

            first = subprocess.run(
                [str(executable), str(archive), "--sample-bytes", "32"],
                check=False,
                capture_output=True,
                text=True,
            )
            second = subprocess.run(
                [str(executable), str(archive), "--sample-bytes", "32"],
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertEqual(first.returncode, 0, first.stderr)
            self.assertEqual(second.returncode, 0, second.stderr)
            self.assertEqual(first.stdout, second.stdout)

            catalog = json.loads(first.stdout)
            self.assertEqual(catalog["schema"], "mcr.datfile-catalog.v1")
            self.assertEqual(catalog["entry_count"], ENTRY_COUNT)
            self.assertEqual(catalog["sample_limit_bytes"], 32)
            self.assertEqual(catalog["entries"][3]["signature"], "RIFF/WAVE")
            self.assertEqual(catalog["entries"][0]["sample_entropy_bits_per_byte"], 0)
            self.assertEqual(catalog["entries"][4]["sample_entropy_bits_per_byte"], 2)
            self.assertTrue(
                any(
                    group["ids"] == [5, 6, 7]
                    for group in catalog["summary"]["repeated_sample_prefixes"]
                )
            )
            self.assertNotIn("SYNTHETC", first.stdout)
            self.assertNotIn("sample_hex", first.stdout)

            malformed = root / "malformed.dat"
            bad_bytes = bytearray(archive.read_bytes())
            struct.pack_into("<I", bad_bytes, 0, 0)
            malformed.write_bytes(bad_bytes)
            rejected = subprocess.run(
                [str(executable), str(malformed)],
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn("invalid archive index", rejected.stderr)

            missing = subprocess.run(
                [str(executable), str(root / "missing.dat")],
                check=False,
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(missing.returncode, 0)
            self.assertEqual(missing.stdout, "")


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)

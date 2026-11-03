#!/usr/bin/env python3
"""Synthetic unit checks for the independent PE/DAT verifier."""
import importlib.util
import pathlib
import struct
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "analysis/scripts/verify_vehicle_resources.py"
SPEC = importlib.util.spec_from_file_location("verify_vehicle_resources", SCRIPT)
verifier = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = verifier
SPEC.loader.exec_module(verifier)


def make_pe32() -> bytes:
    data = bytearray(0x300)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", data, 0x84, 0x014C, 1, 0, 0, 0, 0xE0, 0)
    optional = 0x98
    struct.pack_into("<H", data, optional, 0x10B)
    struct.pack_into("<I", data, optional + 28, 0x400000)
    section = optional + 0xE0
    data[section : section + 8] = b".data\0\0\0"
    struct.pack_into("<III", data, section + 8, 0x100, 0x1000, 0x100)
    struct.pack_into("<I", data, section + 20, 0x200)
    return bytes(data)


def make_mesh() -> bytes:
    data = bytearray(40)
    struct.pack_into("<I", data, 0, 1)
    struct.pack_into("<I", data, 36, 3)
    data.extend(struct.pack("<iii", 1, 2, 3))
    data.extend(struct.pack("<iii", -4, 5, 6))
    data.extend(struct.pack("<iii", 7, -8, 9))
    data.extend(struct.pack("<I", 1))
    face = bytearray(32)
    struct.pack_into("<4h", face, 0, 0, 1, 2, 0)
    face[27] = 3
    face[28] = 0xFF
    data.extend(face)
    data.extend(struct.pack("<II", 0, 0))  # no palette, no textures
    data.append(0xAA)  # observed one-byte tail for one face
    return bytes(data)


class VehicleResourceVerifierTest(unittest.TestCase):
    def test_va_maps_through_section_raw_offset(self):
        image = verifier.parse_pe32(make_pe32())
        section, rva, offset = verifier.map_va_to_file_offset(image, 0x401010, 4)
        self.assertEqual((section.name, rva, offset), (".data", 0x1010, 0x210))
        self.assertNotEqual(rva, offset)

    def test_va_outside_raw_section_is_rejected(self):
        image = verifier.parse_pe32(make_pe32())
        with self.assertRaises(verifier.VerificationError):
            verifier.map_va_to_file_offset(image, 0x401100, 1)

    def test_mode1_mesh_integer_bounds_and_face_fields(self):
        mesh = verifier.parse_mode1_mesh(make_mesh())
        self.assertEqual(mesh.vertices, 3)
        self.assertEqual(mesh.faces, 1)
        self.assertEqual(mesh.bounds, (-4, 7, -8, 5, 3, 9))
        self.assertEqual((mesh.triangles, mesh.quads, mesh.sentinel_selectors), (1, 0, 1))
        self.assertEqual(mesh.trailing_bytes, 1)
        self.assertEqual(mesh.face_colors, b"\0\0\0")
        self.assertEqual(mesh.texture_headers, b"")
        self.assertEqual(mesh.texture_samples, b"")
        self.assertEqual(mesh.tail, b"\xaa")
        self.assertEqual(
            mesh.component_group_geometry,
            (verifier.ComponentGroupGeometry(0xAA, 1, 3, (-4, 7, -8, 5, 3, 9)),),
        )

    def test_cpp_resource_rows_are_extracted_as_eight_by_thirteen(self):
        rows = "\n".join(
            "ResourceRow{" + ", ".join(str(model * 13 + variant) for variant in range(13)) + "}"
            for model in range(8)
        )
        parsed = verifier.parse_cpp_resource_rows(rows)
        self.assertEqual(len(parsed), 8)
        self.assertEqual(parsed[0], list(range(13)))
        self.assertEqual(parsed[-1], list(range(91, 104)))


if __name__ == "__main__":
    unittest.main()

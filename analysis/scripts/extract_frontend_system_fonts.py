#!/usr/bin/env python3
"""Extract the two pinned GDATA system fonts into the ignored resources tree."""

from __future__ import annotations

import argparse
import hashlib
import struct
from pathlib import Path

PINNED_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
RESOURCE_NAMES = ("CGSYSTEMFONT6", "CGSYSTEMFONT8")


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def pe_resource_file_offset(image: bytes, rva: int, size: int,
                            sections: list[tuple[int, int, int, int]]) -> int:
    for virtual_address, virtual_size, raw_offset, raw_size in sections:
        extent = max(virtual_size, raw_size)
        if virtual_address <= rva and rva + size <= virtual_address + extent:
            delta = rva - virtual_address
            if delta + size > raw_size or raw_offset + delta + size > len(image):
                break
            return raw_offset + delta
    raise ValueError(f"PE resource RVA 0x{rva:x} is not backed by file bytes")


def extract_resource(image: bytes, target_name: str) -> bytes:
    pe_offset = u32(image, 0x3C)
    if image[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ValueError("invalid PE signature")
    section_count = u16(image, pe_offset + 6)
    optional_size = u16(image, pe_offset + 20)
    optional_offset = pe_offset + 24
    if u16(image, optional_offset) != 0x10B:
        raise ValueError("expected the pinned PE32 executable")
    directory_offset = optional_offset + 96
    resource_rva = u32(image, directory_offset + 2 * 8)
    resource_size = u32(image, directory_offset + 2 * 8 + 4)
    section_offset = optional_offset + optional_size
    sections = []
    for i in range(section_count):
        off = section_offset + i * 40
        sections.append((u32(image, off + 12), u32(image, off + 8),
                         u32(image, off + 20), u32(image, off + 16)))
    resource_file_offset = pe_resource_file_offset(
        image, resource_rva, resource_size, sections)
    resource_tree = image[resource_file_offset:resource_file_offset + resource_size]

    def resource_string(relative_offset: int) -> str:
        length = u16(resource_tree, relative_offset)
        begin = relative_offset + 2
        return resource_tree[begin:begin + length * 2].decode("utf-16le")

    def entries(relative_offset: int):
        named = u16(resource_tree, relative_offset + 12)
        numeric = u16(resource_tree, relative_offset + 14)
        count = named + numeric
        for i in range(count):
            entry_offset = relative_offset + 16 + i * 8
            name_word = u32(resource_tree, entry_offset)
            child_word = u32(resource_tree, entry_offset + 4)
            name = (resource_string(name_word & 0x7FFFFFFF)
                    if name_word & 0x80000000 else name_word)
            yield name, child_word

    def find_directory(parent: int, name: str) -> int:
        for child_name, child_word in entries(parent):
            if child_name == name:
                if (child_word & 0x80000000) == 0:
                    raise ValueError(f"resource node {name!r} is not a directory")
                return child_word & 0x7FFFFFFF
        raise ValueError(f"resource directory entry {name!r} not found")

    root_type = find_directory(0, "GDATA")
    name_dir = find_directory(root_type, target_name)
    for language, child_word in entries(name_dir):
        if language != 1031 or (child_word & 0x80000000) != 0:
            continue
        data_entry = child_word & 0x7FFFFFFF
        data_rva = u32(resource_tree, data_entry)
        data_size = u32(resource_tree, data_entry + 4)
        file_offset = pe_resource_file_offset(image, data_rva, data_size, sections)
        return image[file_offset:file_offset + data_size]
    raise ValueError(f"German-language resource 1031 not found for {target_name}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", nargs="?", type=Path,
                        default=Path("original/asphalt-duell/AsphaltDuell.exe"))
    parser.add_argument("--output", type=Path,
                        default=Path("extracted/asphalt-duell/resources"))
    args = parser.parse_args()

    image = args.exe.read_bytes()
    digest = hashlib.sha256(image).hexdigest()
    if digest != PINNED_SHA256:
        raise SystemExit(f"unexpected executable SHA-256: {digest}")
    args.output.mkdir(parents=True, exist_ok=True)
    for name in RESOURCE_NAMES:
        blob = extract_resource(image, name)
        destination = args.output / f"GDATA_{name}.bin"
        destination.write_bytes(blob)
        print(f"{name}: {len(blob)} bytes -> {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

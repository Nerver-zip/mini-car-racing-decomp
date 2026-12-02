#!/usr/bin/env python3
"""Print the RT_DIALOG templates (and caption table) of a local executable.

Reads the user's own copy of the hash-pinned AsphaltDuell.exe and writes only
to stdout; nothing is extracted into the repository.

    python3 analysis/scripts/dump_frontend_dialogs.py /path/to/AsphaltDuell.exe
    python3 analysis/scripts/dump_frontend_dialogs.py EXE --id 0x7A --strings
"""

import argparse
import hashlib
import struct
import sys
from pathlib import Path

PINNED_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
RT_DIALOG = 5
# One entry of the caption table: (control or string id, English, German).
STRING_TABLE_ANCHOR = 0x69BD8


class Image:
    def __init__(self, data: bytes):
        self.data = data
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
            raise ValueError("not a PE32 executable")
        sections, optional_size = struct.unpack_from("<H12xH", data, pe + 6)
        optional = pe + 24
        self.base = struct.unpack_from("<I", data, optional + 28)[0]
        self.resource_rva = struct.unpack_from("<I", data, optional + 96 + 16)[0]
        self.sections = []
        for index in range(sections):
            header = optional + optional_size + 40 * index
            size, rva, raw_size, raw = struct.unpack_from("<IIII", data, header + 8)
            self.sections.append((rva, max(size, raw_size), raw, raw_size))

    def offset(self, rva: int) -> int | None:
        for start, size, raw, raw_size in self.sections:
            if start <= rva < start + size:
                return raw + rva - start if rva - start < raw_size else None
        return None


def _entries(image: Image, root: int, directory: int):
    named, numbered = struct.unpack_from("<HH", image.data, root + directory + 12)
    for index in range(named + numbered):
        yield struct.unpack_from("<II", image.data, root + directory + 16 + 8 * index)


def _name_or_ordinal(data: bytes, offset: int):
    value = struct.unpack_from("<H", data, offset)[0]
    if value == 0xFFFF:
        return struct.unpack_from("<H", data, offset + 2)[0], offset + 4
    text = []
    while value:
        text.append(chr(value))
        offset += 2
        value = struct.unpack_from("<H", data, offset)[0]
    return "".join(text), offset + 2


def parse_dialog(data: bytes, start: int) -> dict:
    """Parse a DLGTEMPLATE or DLGTEMPLATEEX. Coordinates are returned raw; the
    pinned build treats them as pixels, not dialog units."""
    signature, version = struct.unpack_from("<HH", data, start)
    extended = signature == 1 and version == 0xFFFF
    if extended:
        style = struct.unpack_from("<I", data, start + 12)[0]
        count, x, y, width, height = struct.unpack_from("<Hhhhh", data, start + 16)
        offset = start + 26
    else:
        style, _, count, x, y, width, height = struct.unpack_from("<IIHhhhh", data, start)
        offset = start + 18
    _, offset = _name_or_ordinal(data, offset)  # menu
    _, offset = _name_or_ordinal(data, offset)  # class
    title, offset = _name_or_ordinal(data, offset)
    if style & 0x40:  # DS_SETFONT
        offset += 6 if extended else 2
        _, offset = _name_or_ordinal(data, offset)
    controls = []
    for _ in range(count):
        offset = start + ((offset - start + 3) & ~3)
        if extended:
            _, _, item_style = struct.unpack_from("<III", data, offset)
            cx, cy, cw, ch, identifier = struct.unpack_from("<hhhhI", data, offset + 12)
            offset += 24
        else:
            item_style = struct.unpack_from("<I", data, offset)[0]
            cx, cy, cw, ch, identifier = struct.unpack_from("<hhhhH", data, offset + 8)
            offset += 18
        class_name, offset = _name_or_ordinal(data, offset)
        text, offset = _name_or_ordinal(data, offset)
        offset += 2 + struct.unpack_from("<H", data, offset)[0]
        controls.append({"id": identifier & 0xFFFF, "rect": (cx, cy, cw, ch),
                         "class": class_name, "text": text, "style": item_style})
    return {"title": title, "rect": (x, y, width, height), "style": style,
            "controls": controls}


def dialogs(image: Image) -> dict:
    root = image.offset(image.resource_rva)
    result = {}
    for kind, types in _entries(image, root, 0):
        if kind != RT_DIALOG:
            continue
        for name, names in _entries(image, root, types & 0x7FFFFFFF):
            for _, leaf in _entries(image, root, names & 0x7FFFFFFF):
                rva = struct.unpack_from("<I", image.data, root + leaf)[0]
                result[name] = parse_dialog(image.data, image.offset(rva))
    return result


def captions(image: Image) -> list:
    """(id, English) pairs of the pinned build's caption table."""
    data = image.data

    def entry(offset):
        identifier, english, german = struct.unpack_from("<III", data, offset)
        pointers = [image.offset(p - image.base) if p >= image.base else None
                    for p in (english, german)]
        if identifier >= 0x20000 or None in pointers:
            return None
        text = data[pointers[0]:data.index(b"\0", pointers[0])]
        return identifier, text.decode("cp1252")

    start = STRING_TABLE_ANCHOR
    while entry(start - 12):
        start -= 12
    result = []
    while entry(start):
        result.append(entry(start))
        start += 12
    return result


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--id", type=lambda v: int(v, 0), help="only this template")
    parser.add_argument("--strings", action="store_true",
                        help="also print the English caption table")
    args = parser.parse_args(argv)
    data = args.executable.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    pinned = digest == PINNED_SHA256
    if not pinned:
        print(f"warning: sha256 {digest} is not the pinned build", file=sys.stderr)
    image = Image(data)
    for identifier, dialog in sorted(dialogs(image).items()):
        if args.id is not None and identifier != args.id:
            continue
        print(f"== 0x{identifier:02X} rect={dialog['rect']} title={dialog['title']!r}")
        for control in dialog["controls"]:
            print(f"    0x{control['id']:X} {control['rect']} class={control['class']} "
                  f"style=0x{control['style']:08x} {control['text']!r}")
    if args.strings:
        if not pinned:
            raise ValueError("caption table offset is only known for the pinned build")
        for identifier, text in captions(image):
            print(f"0x{identifier:X}\t{text!r}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, struct.error, TypeError) as error:
        raise SystemExit(f"FAIL: {error}") from error

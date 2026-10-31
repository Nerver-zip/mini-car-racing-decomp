# Asphalt Duell `datfile.dat` index

## Scope and identity

This specification covers only the local Asphalt Duell archive whose SHA-256
is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
(475,009,693 bytes). Its associated executable is
`AsphaltDuell.exe`, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Do not transfer the count, layout or offsets to another edition without
comparing its executable and archive hashes.

## Observed index layout

The game reads the file from offset zero as 425 interleaved pairs. Each pair
contains a little-endian 32-bit file offset followed by a little-endian 32-bit
byte length:

| File range | Field | Interpretation |
| --- | --- | --- |
| `8 * i` .. `8 * i + 3` | `u32le offset` | File-relative start of resource `i` |
| `8 * i + 4` .. `8 * i + 7` | `u32le length` | Resource byte length |

The table occupies `425 * 8 = 3,400` bytes. The code indexes the arrays by the
caller-supplied resource number, so IDs are zero-based. It consumes no separate
magic or version field before these pairs.

For this exact archive, all 425 lengths are nonzero and all extents are within
the file. Entry 0 begins at byte 3,400; each entry ends where the next begins
(424/424 adjacent pairs); entry 424 ends exactly at EOF. The first three
extents are `(3400, 3088384)`, `(3091784, 4026544)`, and
`(7118328, 3430440)`. The final extent is `(475006483, 3210)`. The observed
record at index 366 begins at unaligned offset `0x1c46551d` and is a complete
12,428-byte PCM WAVE file (mono, 22,050 Hz, 8-bit, 12,384 data bytes).

These facts establish a contiguous partition for this build. The reader below
checks table size, file bounds and overlap with the index, but intentionally
does not require other archives to be contiguous, aligned or nonempty.

## Reader behavior observed in the executable

`FUN_0042c5f0` (RVA `0x2c5f0`) constructs a path ending in `datfile.dat`, opens
it with `CreateFileA` for read access, and reads 425 pairs into separate
offset and length arrays. The loop reads each offset first, then its length.
After loading the table, it resets the file pointer and the reader's position
fields.

- `FUN_0042c800` (RVA `0x2c800`) selects a numeric ID, sets the current entry
  length and position, and seeks to `offset[id]` using a relative seek from the
  tracked file position.
- `FUN_0042c870` (RVA `0x2c870`) bounds requested reads to the active entry;
  `0xffffffff` means the remaining bytes. Large reads are issued in 100,000-byte
  chunks.
- `FUN_0042c9b0` (RVA `0x2c9b0`) seeks within the active entry and updates both
  the entry-relative and file-relative positions.
- `FUN_0042c990` (RVA `0x2c990`) returns the active entry length, or
  `0xffffffff` when the reader handle is invalid.

The index has no observed filenames. `FUN_00450040` (RVA `0x100040`) selects
entry `0x8b` (139), reads it in full and passes it to `FUN_0043f2b0`. That
consumer parses fixed-width fields and nested arrays, but its resource type is
not identified. Separately, `FUN_00442d00`/`FUN_00442e50` select an indexed
resource and copy bytes into a DirectSound buffer. The audio path does not
establish that index 366 is the resource it consumes.

## Confirmed and unresolved content

An entry-start scan of common signatures found one RIFF/WAVE record (index 366)
and no ZIP, PNG, Ogg, ID3, JPEG or DDS signature at any other indexed entry
start. Five 64-KiB samples had Shannon entropy from 6.4434 to 6.7864 bits per
byte. These bounded checks do not identify a compression codec or prove that
other entries are uncompressed. The index itself contains only offsets and
lengths; track and vehicle payloads remain unresolved. Entry 139's image-like
interpretation is described below and remains a hypothesis about its role.

One entry has a stronger but still preliminary consumer trace. Entry 139 is
8,757 bytes at file offset `0x11a27619`. Its first six little-endian 32-bit
values are `(16, 32, 32, 0, 0, 10)`. `FUN_00450040` reads it and calls
`FUN_0043f2b0` with one top-level record. The decompiled loop walks 16 groups,
each containing 32 row records. Each row starts with a byte count followed by
that many three-byte records; the parser transforms the final two bytes as a
16-bit color and leaves the first byte untouched. The exact meaning of those
count bytes is unknown.

The color path is more specific: `FUN_00440fd0` obtains the DirectDraw
surface's pixel format, and `FUN_00450040` passes the three masks into
`FUN_0043ea50`. `FUN_0043eb60` converts source values using masks `0xf800`,
`0x07e0` and `0x001f` (5:6:5 RGB) into the configured display-channel masks.
This supports an image-like packed-color interpretation for entry 139. It
does not establish whether it is a menu element, sprite, or another image, and
it does not identify any track or vehicle data.

## Safe parser contract

The C++ parser in `include/mcr/formats/datfile_index.hpp` decodes only the
3,400-byte index and accepts the archive size as metadata. It rejects a short
index, an archive smaller than the index, an extent that starts before the
payload area, or an extent whose end exceeds the archive size. It uses widened
arithmetic for `offset + length`. It performs no I/O and contains no original
game bytes. `datfile-index` tests use synthetic table fixtures independently
of the archive. A separate `datfile-index-local-asset` CTest reads at most the
first 3,400 bytes and checks known landmarks and the contiguous partition. It
returns CTest's skip code 77, with a clear message, if
`extracted/asphalt-duell/datfile.dat` is absent. The asset check is tied to the
documented archive size and landmarks and does not establish compatibility
with other editions.

To reproduce the local index checks without writing a report file:

```sh
python3 - <<'PY'
from pathlib import Path
import struct

path = Path("extracted/asphalt-duell/datfile.dat")
size = path.stat().st_size
with path.open("rb") as stream:
    entries = [struct.unpack("<II", stream.read(8)) for _ in range(425)]
assert entries[0][0] == 3400
assert all(offset + length == entries[i + 1][0]
           for i, (offset, length) in enumerate(entries[:-1]))
assert entries[-1][0] + entries[-1][1] == size
assert entries[139] == (295859737, 8757)
with path.open("rb") as stream:
    stream.seek(entries[139][0])
    payload_header = struct.unpack("<6I", stream.read(24))
assert payload_header == (16, 32, 32, 0, 0, 10)
print(len(entries), entries[0], entries[139], payload_header, entries[-1], size)
PY
```

## REA evidence

Target executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
REA 6.8.0 with Ghidra 12.1.2: loader pseudocode `ev_9f3e3beebdcd85880333773d49a0111ed89f220e0e2c281d0977b10b8b48e2c0`,
loader body and caller `ev_b6400d92171b025787acfe197dff3972d46b603ea9caf82180b4554f51133651` / `ev_5f2bf83467d2f4b585a95badc6a8c1684929a4a22fad0732c493c0a9f19bd49a`,
resource selection `ev_ff8082b945259c0fcfa65e57543ae5315ca935dcc96fc36c66b71d05b6857943`,
bounded read `ev_892a399a116c73cc67b20b77d3bb07bdaef207c64a9e3fb92eb0f83a6b3944d8`,
relative seek `ev_e6ff444c02084a0bef08c7f54588617ddbaa3220946a6e29d373d68061b975f6`,
and length accessor `ev_e4eb03c5b967cbc46ddaf3e428ec36c897c51df993c8149db4e4586cafa1b0a4`.

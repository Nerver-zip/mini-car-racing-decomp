---
title: "datfile.dat Index and Reader Evidence"
summary: "Static analysis of how the executable reads the datfile.dat offset/length index, with RVAs and the local bounded reads used to confirm it."
category: evidence
status: current
tags:
  - datfile
  - reader
---

# Evidence: `datfile.dat` index and reader

- Investigation date: 2026-10-31
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Tool: REA 6.8.0 / Ghidra 12.1.2; local bounded Python reads
- Relevant RVAs: `0x2c5f0`, `0x2c800`, `0x2c870`, `0x2c990`, `0x2c9b0`,
  `0x3f2b0`, `0x40fd0`, `0x41650`, `0x41b60`, `0x41de0`, `0x4256f0`,
  `0x425710`, `0x43e6f0`, `0x43ea50`, `0x43eb60`, `0x50040`
- Classification: index layout observed; resource meanings mostly unknown

## Question

Can the archive be indexed safely and reproducibly, and what portion of its
layout is established strongly enough for a small reconstruction experiment?

## Observations

- `FUN_0042c5f0` opens `datfile.dat` read-only, starting at file offset zero.
  Its 425-iteration loop reads one 4-byte value into an offset array and then
  one 4-byte value into a length array. It resets file and reader positions
  after loading the table. The code path uses Win32 `CreateFileA`, `ReadFile`
  and `SetFilePointer`.
- The code reads 425 pairs, making the table 3,400 bytes. Static parsing of the
  exact 475,009,693-byte archive confirms little-endian offset/length pairs.
  All 425 extents are nonempty and within bounds. The first starts at 3,400;
  every one of 424 adjacent pairs is contiguous; the last ends at EOF.
- `FUN_0042c800` directly indexes the two arrays by resource ID, sets current
  length and position, and seeks relative to its tracked physical position.
  Its pseudocode does not show an index-range check.
- `FUN_0042c870` rejects reads extending past the active resource, treats
  `0xffffffff` as “read remaining,” and loops over large reads in 100,000-byte
  chunks. `FUN_0042c9b0` performs a bounded relative seek. `FUN_0042c990`
  returns the active length or `0xffffffff` for an invalid handle.
- A bounded scan of all 425 entry starts found one standard signature: entry
  366 is RIFF/WAVE at offset `0x1c46551d`, length 12,428, PCM, mono, 22,050 Hz,
  8-bit. Its RIFF size matches its complete extent.
- `FUN_00450040` selects resource ID 139 (`0x8b`), reads its full 8,757-byte
  extent at archive offset `0x11a27619`, and passes the copied buffer to
  `FUN_0043f2b0` with a record count of one. The exact archive bytes begin with
  six little-endian 32-bit values `(16, 32, 32, 0, 0, 10)`.
- `FUN_0043f2b0` parses 16 groups with 32 row records per group. Each row
  begins with a byte count; the loop then advances over that many 3-byte
  records and transforms the 16-bit value at bytes 1–2 in place. The meaning
  of the count byte and the first byte of each record is not established.
- Before parsing, `FUN_00450040` sets up a 640x480 DirectDraw surface and
  passes its three pixel-channel masks to `FUN_0043e6f0`. That wrapper calls
  `FUN_0043ea50`, which configures channel masks and shifts. The helper
  `FUN_0043eb60` transforms each 16-bit source value using masks
  `0xf800`, `0x07e0` and `0x001f` (RGB 5:6:5) into the configured destination
  masks. This makes entry 139 an **image-like, packed-color payload candidate**;
  its user-facing role (menu, sprite, or other image) remains unknown.
- The audio path in `FUN_00442d00`/`FUN_00442e50` uses the same index/select/read
  helpers and writes data through a DirectSound buffer. No evidence maps that
  path to entry 366 specifically.

## Hypothesis / uncertainties

- The index is a file-relative extent table for 425 opaque resources. This is
  strongly supported by the code and the exact archive partition.
- There is no separate magic or version field consumed by the indexed reader.
  No filenames appear in the index itself. This does not rule out labels or
  metadata inside payloads.
- Record continuity is observed for this archive, not asserted by the generic
  parser. No compression algorithm has been established. Five 64-KiB samples
  had entropy between 6.4434 and 6.7864 bits/byte; that range is not a
  compression test.
- No track or vehicle payload has been identified. Entry 139 has an image-like
  color-conversion path, but its rows' byte semantics and its user-facing role
  remain unknown. The WAVE record at entry 366 is the only payload with a
  validated standard file signature.
- The original reader's decompilation is not a runtime comparison. In
  particular, exact short-read behavior and malformed-file behavior remain
  unverified.

## Reproduction

The layout reproduction in `formats/DATFILE.md` reads the first 3,400 bytes
plus a 24-byte header at entry 139; it does not extract or write a payload.
Ghidra procedures can be revisited on the hash-pinned executable with:

```text
procedure_pseudo_code(0x42c5f0)
procedure_pseudo_code(0x42c800)
procedure_pseudo_code(0x42c870)
procedure_pseudo_code(0x42c9b0)
procedure_pseudo_code(0x42c990)
procedure_pseudo_code(0x450040)
procedure_pseudo_code(0x43f2b0)
procedure_pseudo_code(0x43ea50)
procedure_pseudo_code(0x43eb60)
```

To inspect the DirectDraw surface-format data flow, also query
`procedure_pseudo_code(0x440fd0)` and
`read_function_instructions(0x440fd0)`. Vtable slot labels are cross-checked
against `/usr/include/wine/windows/ddraw.h`: `IDirectDraw4` `SetDisplayMode`
and `CreateSurface`, plus `IDirectDrawSurface4` `GetPixelFormat`, `Blt`,
`BltFast` and `Flip`.

The synthetic C++ parser test uses generated fixtures and does not open or
require the game archive. The separate `datfile-index-local-asset` CTest reads
only the first 3,400 archive bytes, checks known extent landmarks and the
contiguous partition, and skips with return code 77 if the ignored local
`extracted/asphalt-duell/datfile.dat` is absent.

## Implementation / tests

`parse_datfile_index` decodes the observed table into 425 extents, uses
explicit little-endian reads, validates that the table fits and that each
payload stays outside the index and within the supplied file size, and widens
arithmetic before checking the end offset. It does not read game files or
assume all later builds share this layout. `tests/formats/datfile_index_test.cpp`
covers valid extents, little-endian values, out-of-range IDs, a truncated
table, an extent starting before the payload, out-of-bounds extents, widened
end calculations and zero-length compatibility.

## REA evidence

`datfile.dat` string and xrefs: `ev_15a27034dbcb0dcda2efbb0ac3ea6cff69e29b31f18fd97c08d6e7d1b5232de4` /
`ev_b4b55d52c49bda2b52af52a4de725ae9237b0c05326cddbb2399a3bffc83cfe9`.
Loader pseudocode and body: `ev_9f3e3beebdcd85880333773d49a0111ed89f220e0e2c281d0977b10b8b48e2c0` /
`ev_b6400d92171b025787acfe197dff3972d46b603ea9caf82180b4554f51133651`.
Caller from initialization and call instruction: `ev_5f2bf83467d2f4b585a95badc6a8c1684929a4a22fad0732c493c0a9f19bd49a` /
`ev_a3557f96b8673aa927ebcbba9fe55f2b69b0016dae273905ecf750233944b063`.
Select/read/seek/length functions: `ev_ff8082b945259c0fcfa65e57543ae5315ca935dcc96fc36c66b71d05b6857943`,
`ev_892a399a116c73cc67b20b77d3bb07bdaef207c64a9e3fb92eb0f83a6b3944d8`,
`ev_e6ff444c02084a0bef08c7f54588617ddbaa3220946a6e29d373d68061b975f6`,
`ev_e4eb03c5b967cbc46ddaf3e428ec36c897c51df993c8149db4e4586cafa1b0a4`.
Entry-139 consumer pseudocode, caller and payload parser: `ev_cb85bb18a12e31c33b3bf0da4df8b11202e0533987c9146b249d56f77d5aeaf4`,
`ev_9f90a7182dfd58759606895695a79a203dbfce30d02dec3b4f0f76351bb82e93`,
`ev_163e0727d69c4a4651f3b69d748c226664ffb80dfc5df1cbd386ca8a05508500`,
`ev_58862001dfeca822ee00ea666e457fd873dbf19f2a426596eb7ca22c31276f17`,
and `ev_e20249c661d59c54adb915d32057f051b7258db502ede211e7c1d047b36a275c`.
Pixel-mask setup, 16-bit color conversion and mask helpers:
`ev_2757c9c22cd6d919a0a4d1d8446f196ce354ab4ed58a9d25aaf8249032d33d5a`,
`ev_169f8bbbae22343b7f9b47918a300eceb468a89da60fef8fabb25979a99db278`,
`ev_7c434e446ae11c08962c32437bbdfa0c63335f1aeb4b81b20f988e6a0a107382`,
`ev_03f8dcbfea5e9d3a84f3487bcf452efc90793851935baa60b8cbaa3a81e46323`,
and `ev_001add9ae70219e9d2da140d2ed6a6ae1a1ad6d65771b08a06d47f28d1aaaed5`.
The `FUN_004256f0` pseudocode declares a `void` return, but its caller consumes
EAX; the instruction listing is used for the returned first-set-bit position.
DirectDraw surface format and Blt/BltFast/Flip pseudocode plus instruction
listings: `ev_c4b6fc14bf92ab5017ec658503d769139cdeeaefd8f479c456fda175dec43eef`,
`ev_9ba055b1860d5e183349517a6294c58cf3053d75dbca4f054fe8caa68bdfe00c`,
`ev_43422c1bb97f603635e5466ea21a6ca0eb9b9a075666f40e8aa8f40548d1eb8b`,
`ev_11b551a041e637e77a2c3fa70267ecc1d119235fac7d2be2bd005e4199328c58`,
`ev_008043a9263ff20da0e8c19af5bbea9532b31b9779a444df1cff32b8fa7a425f`,
`ev_6c626f260a00a7db025b6820a3715575e8b75d437e5d61cdae6a5c223f1af651`,
`ev_c8214edfc60ce5abd0ca7cd914ba004c4a49cf6a73a9055fe78229cfea576b4e`,
and `ev_7b25f4098ad8eba22fb57f7e2e5580934d19b1ecc0a4e5c7eaac3b97fee5ba7e`.
Audio resource path: `ev_cd2812c50bd540bb71f93e7e074c62c70ed18b971e9f6fc46370960ea7c6ae92` /
`ev_d361f82147249ee28a1a0333c6061f10801e2ed822ed580882394c70c766f52b`.

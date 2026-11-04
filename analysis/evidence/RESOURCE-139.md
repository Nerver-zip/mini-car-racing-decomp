---
title: "Resource 139 Evidence"
summary: "Evidence for the structural decoding of archive resource 139; its image, track or vehicle role remains unknown."
category: evidence
status: current
tags:
  - resource-139
  - datfile
---

# Evidence: Asphalt Duell resource 139

- Investigation date: 2026-10-31
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- REA: 6.8.0; Ghidra: 12.1.2
- Resource: ID 139, offset 295859737 (`0x11a27619`), length 8757 bytes
- Classification: structure and color-conversion path observed; resource role unknown

## Question

What payload structure does the resource-139 consumer read, and which fields
can be named without inferring coordinates or a rendered image type?

## Observed code path

Ghidra reports `FUN_00450040` at VA `0x450040`, RVA `0x50040`. Its pseudocode
selects resource ID `0x8b` (139), reads that resource, and passes the payload to
`FUN_0043f2b0` at VA `0x43f2b0`, RVA `0x3f2b0`. The direct call is at VA
`0x450165`, RVA `0x50165`.

`FUN_0043f2b0` copies six 32-bit header words to its destination structure,
uses word 0 for the 16-group loop, and word 2 for 32 rows per group. It skips
the 24-byte header and sixteen 32-bit slots before walking rows. Each row
starts with a byte count; the consumer then advances by three bytes per
record. It reads the 16-bit value at record offset `+1`, calls the color
conversion helper, writes the converted word back, and leaves the record byte
at `+0` untouched.

The helper `FUN_0043eb60` at VA `0x43eb60`, RVA `0x3eb60`, masks source values
with `0xf800`, `0x07e0`, and `0x001f`; it applies shifts and channel masks
derived from its receiver. At the parser callsite VA `0x43f33a`, Ghidra lists
`CALL 0x0043eb60`. This supports naming the input `source_rgb565` in the
structural view. It does not establish any meaning for the other byte or a
pixel coordinate system.

## Specimen validation

A bounded read of exactly the indexed 8,757-byte entry found:

- Header words `(16, 32, 32, 0, 0, 10)`.
- Row data begins at byte 88 (`6 * 4 + 16 * 4`).
- 16 groups × 32 rows = 512 rows.
- 2,719 three-byte records, with counts from 0 to 14 and 167 zero-count rows.
- The last record ends exactly at byte 8,757; there are no trailing bytes.

The portable C++ decoder checks this layout and these boundaries. It is a
structural decoder for this observed resource shape, not an image decoder.
No preview or payload bytes are included in the repository.

## Evidence references

| Evidence | REA Evidence ID | Supports |
| --- | --- | --- |
| `FUN_00450040` identity and body | `ev_cf2f40f15c2a9122611ae18a27773479a4301d7742e942577c567a0f3ae52806` | Entry identity and function body |
| Consumer pseudocode | `ev_05370814542296ae373fcea757d4c9c72785cabcb799f9d8c0b1eb4b21294052` | Resource selection, bounded read, parser invocation |
| Consumer references | `ev_7aa30b5d461e71d04198894c671c660de83989ddeccecf900d7c041037125b00` | Static caller/callee references |
| Consumer callsite listing | `ev_d3decda045fbaa32cfbbbf93c997919e1c838e97f04f44e240043fd53540677c` | Direct call at VA `0x450165` |
| Parser identity | `ev_c9a611eac95f55d621ec519e79a93b15d5787e83a4a963c706bc4bd58a4a0a10` | Entry, body range and size |
| Parser pseudocode | `ev_b0b2ce4687d71160dbc8c401568c04e36975f3cac44c6818bda651856fb0e2c5` | Header and nested-row interpretation |
| Parser instruction listing | `ev_e5472f623baf155338e82f5dbb43e3680742d7d15ef22d49d360e8699ea9c5d9` | Three-byte record stride and conversion call |
| Parser incoming reference | `ev_ec786d7147ca78e805cd2855f7d08c4a65da2efa5bb546a00e55d98b5c4cb5e2` | Direct caller at VA `0x450165` |
| Color helper identity | `ev_0ea902f214844d5d3d905cda857f77c26d604e1938e87e09baa6c2fa78558c7e` | Helper identity |
| Color helper pseudocode | `ev_3c545a9dba7a345d4e7fc3553af16de48367ff4534af3f4cac79671e47c3455a` | Source and destination channel masks |
| Color helper instruction listing | `ev_c8ed5a00c40b9818b6b82b8db14682548e381f7a11df3363d00c08ea34267719` | Mask and shift operations |

## Limits and next investigation

Ghidra pseudocode is a decompiler hypothesis, validated here against the
instruction listing and the exact local entry's length and row consumption.
The consumer is static code evidence, not a runtime trace. Trace the converted
record bytes through their owning object to a specific draw call before
assigning image coordinates or a user-facing resource type.

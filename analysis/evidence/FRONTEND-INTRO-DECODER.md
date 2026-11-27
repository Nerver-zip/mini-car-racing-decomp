---
title: "Intro frame decoder call path and output conversion"
summary: "Static observations of the pinned intro decoder plus a bounded native port and full-entry decode validation; exact pixel and audiovisual parity remain open."
category: evidence
status: in-progress
tags:
  - frontend
  - intro
  - decoder
---

# Evidence: intro frame decoder call path

- Investigation date: 2026-11-27.
- Game executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Tool: REA with Ghidra 12.2.
- Relevant RVAs: `FUN_0044e900` (`0x4e900`), `FUN_0044e580` (`0x4e580`), `FUN_004061e0` (`0x61e0`), `FUN_00405e80` (`0x5e80`), `FUN_004068d0` (`0x68d0`), `FUN_004062e0` (`0x62e0`), `FUN_00406190` (`0x6190`), `FUN_00405db0` (`0x5db0`), `FUN_00406000` (`0x6000`), `FUN_00406150` (`0x6150`), `FUN_004061b0` (`0x61b0`), and `FUN_00406550` (`0x6550`).
- Classification: original call-path and instruction facts are static; the native frame layout, plane ordering, and color interpretation are reconstructed hypotheses validated against the pinned entry but not proven pixel-identical.

## Question

What does the original do with the first MSD0 payload after `FUN_0044e900`
advances through its unsigned 16-bit frame lengths, and how far can that path
be described without guessing the media format?

## Observations

The existing entry-358 runtime trace and MSD0 inspection establish a 40-byte
`MSD0` header, paired payload lengths, 183 nonterminal records, 3,650
length-prefixed frames in the first-payload stream, and a terminal zero pair.
The frame-size word includes itself. In the pinned entry, the first frame
begins with size `23758`; its following word is `9`. Those values alone do not
establish image dimensions or color format.

In `FUN_0044e900`, the loop advances the frame pointer by the zero-extended
`u16` at VA `0x44eae1..0x44eaea`, calls `FUN_00406190` at `0x44ea49`, then
uses the decoded buffer in the display path. The same routine performs
clock-based scheduling and checks input/state flags. Its full timing, input,
thread and audio behavior is not reconstructed. The startup caller selects DAT
entry 358 at `0x4502c2..0x4502cd`; entry 358 was read while the original intro
was visible in isolated Wine.

`FUN_00406190` calls `FUN_00405db0` at `0x406198`, followed by
`FUN_00406000` at `0x40619f`. In `FUN_00405db0`:

- The frame's signed word at `param_1 + 2` is passed to `FUN_00406150`.
- The bitstream begins at `param_1 + 6`. The routine loads 32-bit words,
  byte-swaps them, then extracts variable-width fields with logical shifts.
- The initial coefficient is sign-extended from ten bits by `SHL AX, 6` then
  `SAR AX, 6` (`0x405dff..0x405e09`). A four-bit value controls a following
  run of ten-bit coefficient words (`0x405e20..0x405e61`).
- Coefficients are written as signed 16-bit values into the intermediate
  buffer referenced by decoder state at `this + 4`.

`FUN_00406150` fills a 4-by-4 short table in decoder state from four header
values and the signed frame parameter. The resulting table is read by
`FUN_00406000`. Its complete purpose and relationship to the media header are
not yet established.

`FUN_00406000` reads signed coefficient pairs and table data from decoder
state. It multiplies signed 16-bit values, applies an arithmetic right shift
by four, scales the table lookup by 32 bytes, and accumulates eight 32-bit
lanes into the output buffer at `this + 0x74` (`0x40601f..0x4060e4`). The
initial lane word is `0x40804080`. At the frame tail, it reads a signed
16-bit command count from `frame + 4`, walks that many words from the end of
the frame, advances the output pointer by each word's low 14 bits, and may
write `0x7f00` depending on the sign and bit `0x4000`
(`0x4060fb..0x406138`). The original output surface format and the semantic
meaning of the lanes and tail commands are unresolved.

The caller continues into the DirectDraw-backed display path after
`FUN_00406190`. This establishes a decoder-to-display connection; it does not
show that a native implementation produces matching pixels. The original
English intro was captured in isolated Wine through 115 seconds. A temporary
decoder prototype was visually checked against the local 30-second English
capture, but no pixel metric or mask-calibrated comparison was made.

### Initialization and output conversion

The startup media reader `FUN_0044e580` reads a 40-byte header into its state,
then calls `FUN_004061e0` with a base pointer plus a per-object offset, two
signed 16-bit header fields at offsets `+0x6` and `+0x8`, three global
pixel-mask values, and a bit-depth value. The pointer's storage provenance is
not fully established. The mask globals are loaded from the DirectDraw setup
state at `DAT_0046f164 + 0xc2ec`, `+0xc2f0`, and `+0xc2f4`; the bit-depth
argument comes from `+0xc318`. The header shorts are used in buffer-size and
layout calculations, but their exact meanings have not been independently
verified.

`FUN_004061e0` rejects setup unless the supplied bit depth is `16`. It computes
buffer sizes from the two header short values, allocates or lays out coefficient,
intermediate, output, and lookup storage, then calls `FUN_00405e80`,
`FUN_004068d0`, and `FUN_004062e0`. The allocation branches use `operator_new`
when no external buffer is supplied; when a buffer is supplied, the function
carves its working regions from that pointer. Exact ownership and cleanup
behavior remain open.

`FUN_00405e80` uses x87 `FPATAN`, `FSQRT`, and repeated `FCOS` operations to
fill the table based at decoder-state offset `+0x68`; its loop writes 16-bit
entries at a fixed 32-byte stride. The native port models the observed 4x4
cosine basis and eight-lane accumulation. The transform normalization and
table indexing are inferred from the instruction path; the original x87
rounding and complete output remain unverified. The analysis does not label
the media as a named standard or claim a complete standard-codec decoder.

`FUN_004068d0` accepts 16- or 32-bit format values and derives two values for
each of three supplied masks through helpers at `0x4256f0` and `0x425710`.
The setup call above supplies 16, so its stored output-mode flag selects the
16-bit branch. `FUN_004062e0` then builds a 16-bit lookup table at state offset
`+0xa0` from those mask-derived values and its two dimension arguments. The
native port models the recurrence as a YUV-to-RGB lookup and packs the output
as RGB565, but its SDL target masks are a native choice: the original mask
values are not tied to named color channels and the resulting words have not
been compared with original surface pixels.

`FUN_004061b0` stores a destination pointer and a destination-relative offset,
then calls `FUN_00406550`. The latter walks the decoder's internal byte data
and lookup table in block-shaped groups and writes 16-bit destination entries
for the 16-bit setup path; its other branch writes 32-bit entries. The static
path does not establish whether the three sampled byte values represent Y/U/V
or another channel layout, how the final surface is pitched, or whether every
frame uses this same output mode. Thus the path reaches a format-dependent
conversion routine, but not a verified RGB565 or other named pixel format.

## Native implementation and bounded validation

`src/formats/asphalt_duell_msd_decoder.cpp` ports one 320x168 frame to native
RGB565. Its scan permutation is `[0,4,1,8,5,2,12,9,6,3,13,10,7,14,11,15]`;
the per-scan quantizer weight is computed as `((row+1+column)*q)+32` and
stored by the mapped natural slot. The variable-length AC symbol uses the
observed ten-bit coefficient fields and run count, with `4+2*exponent` bits
consumed per AC value. The output expands the decoder's 16-bit words into a
tiled luma plane and two block-ordered half-size planes, then applies the
reconstructed lookup recurrence. These ordering, dimension, chroma, and
RGB565 choices are implementation inferences; they are not claims about the
original surface's channel masks or exact pixel equality.

The `asphalt-duell-msd-decoder` synthetic test checks a neutral image, a
four-bit AC symbol, and malformed/truncated frame errors. The hash-gated
`msd-local-asset` test decodes all 3,650 frames from entry 358 and all 183
paired PCM records from the pinned DAT. On the validation host the final asset
test took 58.60 seconds in `dev` and 52.04 seconds in `core`. The native
frontend schedules frames at 20 Hz,
plays each one-second 22,050 Hz stereo S16LE payload through SDL, and holds
the final ten-frame image until the paired final audio record reaches its
one-second boundary. Keyboard or mouse-button input skips to Main; natural
completion also enters Main. The final local Xvfb skip/re-entry smoke passed
in PID `1113915`. A no-input Xvfb run played through all entry-358 records and
reached Main in PID `1107572`; its first-frame and natural-end captures remain
ignored under `analysis/raw/qa-harness/frontend-native/20261127T133605.899453Z/`.
The final skip/re-entry capture is under
`analysis/raw/qa-harness/frontend-native/20261127T134458.721578Z/`.

The temporary prototype was visually inspected beside the ignored local
English capture
`analysis/raw/runtime-traces/mcr03/followup/20261126T152354Z-300500/picker-30s.ppm`.
The tracked regression does not compare original and native pixel values.
Exact color masks, floating-point rounding, audiovisual synchronization,
natural completion on the original English path, and the original's precise
skip-input handling remain open.

## Hypothesis / uncertainties

The bit-packed coefficient stream and table-based eight-lane reconstruction
are consistent with a block transform and raster update codec. That is an
inference from the instruction and dataflow shape, not an identified standard
such as JPEG or MPEG. No standard-codec label is assigned.

Unresolved details include the exact header field meanings, decoder-object
ownership and cleanup, transform identity and normalization, x87-equivalent
table values, original channel masks, edge padding, frame-tail command
semantics, malformed-frame behavior, frame/audio synchronization, and the
precise intro endpoint/input behavior. The native implementation makes
bounded choices for these open areas and does not establish full original
behavior.

## Reproduction

The source identity was verified before analysis:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe \
  extracted/asphalt-duell/datfile.dat
```

REA/Ghidra analyzed the pinned executable at the RVAs listed above. Evidence
records: `ev_ae03d75a84de098f7f6e6b001d7edc64e4f86379cddc895b11f29421ef3b28de`
(`FUN_0044e900` pseudocode),
`ev_48dc0fcd13e46b0ce8199564e9467dcc9cf85683ee01323258cec55c48041b8d`
(`FUN_00406190` and display-side pseudocode),
`ev_c96e166bce31965f30bbfae656f27a61247fd2ca6f03f3927168e2939289f0c5`
(`FUN_00405db0` instructions),
`ev_0b7df8a6f6548a746232ee3196c7d34808c8bc63d7b32a112d830b7056217f8a`
(`FUN_00406000` instructions), and
`ev_d08b47ba2894d05338faf57e9a562ee5ebf5cfa85983189aa3614014d9f3b436`
(`FUN_00406150` instructions). Initialization and output-conversion
pseudocode is in `ev_2ed25c97c61ebbbf76caba01320b8b3d50f3d1f154d4ac9bb9cc6ed5cb4bcd8f`
(`FUN_00405e80`, `FUN_004061e0`, `FUN_004068d0`, `FUN_004062e0`,
`FUN_004061b0`, and `FUN_00406550`), and
`ev_09cc1d80d223f39cfbe3591137f5d528b3bec0e7106112fbf1ba3c1aaf908ac8`
(`FUN_004062e0`, `FUN_00406550`, `FUN_004061b0`, and the `FUN_0044e580`
caller). The corresponding instruction evidence is
`ev_15ae1ab8d619a3c3412d59e2951cbfcb4d64954bf60b0c122f859a044f9270f5`
(`FUN_00405e80`),
`ev_f3bae8ab61b8a6f444ba4bd771db3991c20aab4ebbba1076bec4eb0b43f1c66b`
(`FUN_004061e0`),
`ev_411de7c516ce802a81ac2ceb94b3e710ef7fd763728ddf3a6432a0db0d622dae`
(`FUN_004068d0`),
`ev_595ebd5d65563a3a0d5971b56c719034cea77f57bd70a904b09d794b4c716cdc`
(`FUN_004062e0`),
`ev_f26b3adff748177e10777cbebf4fd7ac2f24c6414c443d53b753997da0777ca7`
(`FUN_004061b0`), and
`ev_5c25ee5a70f5c87f1051e7b356204598451df5ec5e9d10eb36c251409a1881e1`
(`FUN_00406550`). Ghidra pseudocode is a hypothesis; the shift, signedness,
and table-generation claims above were checked against the corresponding
x86 instruction evidence. The transform identity and output pixel semantics
remain inferences or unresolved questions.

## Implementation / tests

`parse_msd_container` and `parse_msd_frames` inspect bounded framing. The
separate `decode_msd_intro_frame` function and native player implement the
inferred frame path described above; synthetic and hash-gated asset tests
cover malformed frames and all pinned English intro frames. Remaining work is
to compare decoded C++ output quantitatively with an original capture at a
matched intro phase, recover the original display masks and rounding, and
verify original audiovisual timing and input behavior.

## REA evidence

`FUN_0044e900`: `ev_ae03d75a84de098f7f6e6b001d7edc64e4f86379cddc895b11f29421ef3b28de`.
Decoder wrapper and display helpers: `ev_48dc0fcd13e46b0ce8199564e9467dcc9cf85683ee01323258cec55c48041b8d`.
`FUN_00405db0` instructions: `ev_c96e166bce31965f30bbfae656f27a61247fd2ca6f03f3927168e2939289f0c5`.
`FUN_00406000` instructions: `ev_0b7df8a6f6548a746232ee3196c7d34808c8bc63d7b32a112d830b7056217f8a`.
`FUN_00406150` instructions: `ev_d08b47ba2894d05338faf57e9a562ee5ebf5cfa85983189aa3614014d9f3b436`.
Decoder initialization and output conversion pseudocode:
`ev_2ed25c97c61ebbbf76caba01320b8b3d50f3d1f154d4ac9bb9cc6ed5cb4bcd8f` and
`ev_09cc1d80d223f39cfbe3591137f5d528b3bec0e7106112fbf1ba3c1aaf908ac8`.
Initialization/conversion instructions:
`ev_15ae1ab8d619a3c3412d59e2951cbfcb4d64954bf60b0c122f859a044f9270f5`,
`ev_f3bae8ab61b8a6f444ba4bd771db3991c20aab4ebbba1076bec4eb0b43f1c66b`,
`ev_411de7c516ce802a81ac2ceb94b3e710ef7fd763728ddf3a6432a0db0d622dae`,
`ev_595ebd5d65563a3a0d5971b56c719034cea77f57bd70a904b09d794b4c716cdc`,
`ev_f26b3adff748177e10777cbebf4fd7ac2f24c6414c443d53b753997da0777ca7`,
and `ev_5c25ee5a70f5c87f1051e7b356204598451df5ec5e9d10eb36c251409a1881e1`.

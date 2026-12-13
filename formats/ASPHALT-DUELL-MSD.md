---
title: "Asphalt Duell MSD0 record framing"
summary: "Observed MSD0 framing and a tested native English intro decoder/player, with original pixel and audiovisual parity limits stated."
category: specification
status: in-progress
tags:
  - format
  - frontend
---

# MSD0 record framing

This describes bounded observations on the DAT with SHA-256
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
It is not a complete media format or playback specification.

The original first-payload frame decoder is partly mapped at the instruction
and call-dataflow level. A native decoder and player now cover pinned English
entries 358 and 359. Transform rounding, the original display masks, input timing,
and original/native audiovisual parity remain unverified; see the
[intro decoder evidence](../analysis/evidence/FRONTEND-INTRO-DECODER.md).

Entries 358 and 359 start with a 40-byte header beginning `MSD0`.
The parser preserves all header bytes. The native player reads the
little-endian frame rate at offset `0x0a` (u16) and frame count at
`0x14` (u32). The [ending check](../analysis/evidence/MCR-15-ENDING.md)
reads the width at `0x06` and height at `0x08` as u16 values. The word
at `0x04` is zero in resource 359. These checks apply to the pinned
media. The general validity rules for other headers remain unresolved.
After the header, each observed record contains two little-endian `u32` lengths
A and B, followed by B bytes and then A bytes. Both entries terminate exactly
at the end of the resource with a pair of zero lengths. Entry 358 has 183
nonterminal records; entry 359 has 104. Each observed nonterminal B length is
88,200 bytes. These counts and lengths are observations, not constraints for
all possible files.

Within each observed A payload, consecutive records start with a `u16le`
length including that two-byte word. At `0x44eae1..0x44eaea`, the original
loads the word without sign extension and advances the frame pointer by that
value. The pinned entry 358 has 3,650 such records (182 groups of 20 and a
final group of 10); entry 359 has 2,079 (103 groups of 20 and a final group
of 19). `parse_msd_frames` checks the word and its bounds, returning offsets
relative to the A payload. Its rejection of short or zero lengths is a native
safety policy. It does not validate or decode the remaining frame bytes.

In `FUN_0044e900` (RVA `0x4e900`), the loop reads signed header words at
offsets `0x0a`, `0x0c`, and `0x0e` and a dword at `0x14`. The sampled entry
358 contains 20, 183, 20, and 3,650 respectively. Instructions at
`0x44e9e9..0x44ea2a` use the first value in a clock-based frame scheduling
calculation, and `0x44e98b..0x44e9a6` bound the final group's frame count by
the dword. These static facts are consistent with a nominal 20-frame-per-second
sequence, but timing and audio synchronization are not yet compared at runtime.

On the pinned EXE (`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`),
`FUN_0044e580` (RVA `0x4e580`) reads 40 header bytes at `0x44e61e`, then
reads eight bytes at `0x44e75b`. At `0x44e786..0x44e7b3` it either reads or
skips the second length, then reads the first length at `0x44e7f7..0x44e802`.
For entry 358, the header values passed through `FUN_0044e880` at
`0x44e885..0x44e8ef` configure the sound manager via `FUN_00443840` as
22,050 Hz, two channels and 16 bits per sample. The latter writes PCM format
tag 1 and a WAVEFORMAT structure at `0x44386a..0x4438b6`. The second payload
is read into a buffer returned by `FUN_004439d0` and unlocked through
`FUN_00443ad0` at `0x44e771..0x44e7c4`, or skipped when no pointer is
returned. Thus its observed 88,200 bytes correspond to one second of stereo
16-bit PCM. Timing, gain, audible behavior and the first payload's decoding
remain unverified. See [frontend evidence](../analysis/evidence/FRONTEND-INVESTIGATION.md).

`parse_msd_container` is a portable, bounded framing inspector; it does not
own or decode the payloads. It requires a terminal zero pair and exact end of
input as an explicit native validation policy, not a claim about the original's
malformed-input handling. It rejects truncation and arithmetic overflow and
returns resource-relative offsets. Synthetic tests cover payload order and
malformed inputs. The `msd-local-asset` CTest uses the canonical DAT hash gate
and checks both counts and second-payload lengths. It skips when the DAT is
absent and fails on a wrong hash. These checks are format framing evidence,
not audiovisual comparison. Reproduce after building the two test targets:

```sh
cmake --preset core
cmake --build --preset core --target mcr_msd_tests mcr_msd_asset_tests
ctest --preset core -R '^(asphalt-duell-msd|msd-local-asset)$' --output-on-failure
```

The shared audio service also exposes bounded `decode_pcm_s16le` for the
observed PCM representation; its synthetic test checks signed conversion,
stereo frame alignment and invalid parameters. The asset test decodes the
entry-358 sound chunks into in-memory clips for native playback. Native video
uses a 50 ms frame cadence and starts one decoded PCM chunk alongside each
20-frame record; this schedules video and audio from the observed 20 fps / one
second record sizes. This is an implementation policy, not a captured
original/native synchronization result.

## Native intro decoder and playback

`decode_msd_intro_frame` in `src/formats/asphalt_duell_msd_decoder.cpp`
implements the mapped block path for the selected 320x168 frame size. It
parses the signed ten-bit DC value and run count, consumes variable-length AC
symbols with bounded lookahead, applies the signed quantizer weights and
table-based block transform, handles the tail update words, then expands the
observed tiled luma and block-ordered chroma data into an RGB565 surface. The
transform basis and color lookup are reconstructed from the mapped tables;
RGB565 is the native SDL target format. The original DirectDraw masks were not
captured, and the C++ floating-point table construction and channel packing
have not been proven bit-identical to the original x86 path.

The synthetic `asphalt-duell-msd-decoder` test covers a neutral frame, a short
AC symbol, frame-size mismatch and truncated data. With the canonical DAT
present, `msd-local-asset` checks the archive hash and framing, decodes all
3,650 frames of entry 358 into complete RGB565 output, and validates the 183
paired stereo PCM chunks. In the final full suites, the asset test took 58.60
seconds in `dev` and 52.04 seconds in `core` on the validation host. This
confirms supported input coverage, not exact pixel values against the original.

At launch, the native frontend reads entry 358, decodes each paired PCM record
as 22,050 Hz stereo signed 16-bit audio, and presents 20 frames per second in
a 320x168 viewport centered vertically in the native 640x480 window. A key or
mouse-button event skips to Main; close exits. Natural completion also enters
Main. This is an English-first native route. Original input filtering,
natural-end timing on the English launcher path, gain, and synchronization
have not been established. Reproduce the native checks with:

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_msd_decoder_tests mcr_msd_asset_tests mini-car-racing
ctest --preset dev -R '^(asphalt-duell-msd-decoder|msd-local-asset)$' --output-on-failure
xvfb-run -a python3 analysis/scripts/mcr-native-frontend-smoke.py
xvfb-run -a python3 analysis/scripts/mcr-native-frontend-smoke.py --natural-intro-only
```

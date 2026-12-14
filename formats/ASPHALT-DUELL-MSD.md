---
title: "Asphalt Duell MSD0 record framing"
summary: "Observed MSD0 framing, intro and ending decoder comparisons, and bounds on audiovisual playback evidence."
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
entries 358 and 359. The [intro](../analysis/evidence/FRONTEND-INTRO-DECODER.md)
and [ending](../analysis/evidence/MCR-15-ENDING.md#ending-decoder-comparison)
match the original decoder with fixed RGB565 masks. The original live
display masks and complete audiovisual timing remain open.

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
16-bit PCM. The format alone cannot establish timing, gain or device
output. See the [audio comparison](../analysis/evidence/FRONTEND-AUDIO.md).

`parse_msd_container` is a portable, bounded framing inspector; it does not
own or decode the payloads. It requires a terminal zero pair and exact end of
input as an explicit native validation policy, not a claim about the original's
malformed-input handling. It rejects truncation and arithmetic overflow and
returns resource-relative offsets. Synthetic tests cover payload order and
malformed inputs. The `msd-local-asset` CTest uses the canonical DAT hash gate
and checks both counts and second-payload lengths. It skips when the DAT is
absent and fails on a wrong hash. The dev preset enables the full asset
check. The core preset retains the synthetic framing and decoder tests.

```sh
cmake --preset dev
cmake --build --preset dev --target mcr_msd_tests mcr_msd_asset_tests
ctest --preset dev -R '^(asphalt-duell-msd|msd-local-asset)$' --output-on-failure
```

The shared audio service also exposes bounded `decode_pcm_s16le` for the
observed PCM representation. Its synthetic test checks signed conversion,
stereo frame alignment and invalid parameters. Entries 358 and 359 have
the same header words for sample rate and channel count. The asset test
round-trips every interleaved 16-bit sample from both entries. The
[native player](../src/app/frontend/intro.cpp) concatenates the second
payloads into one soundtrack and schedules video at 50 ms per frame.

## Native intro decoder and playback

`decode_msd_intro_frame` in `src/formats/asphalt_duell_msd_decoder.cpp`
implements the mapped block path for the selected 320x168 frame size. It
parses the signed ten-bit DC value and run count, consumes variable-length AC
symbols with bounded lookahead, applies the signed quantizer weights and
table-based block transform, handles the tail update words, then expands the
observed tiled luma and block-ordered chroma data into an RGB565 surface. The
transform basis and color lookup are reconstructed from the mapped tables;
RGB565 is the native SDL target format. For the 320×168 test configuration
the x86 comparison checks the resulting pixels. Individual floating-point
intermediates and other output masks remain unverified.

The synthetic `asphalt-duell-msd-decoder` test covers a neutral frame, a short
AC symbol, frame-size mismatch and truncated data. With the canonical DAT
present, `msd-local-asset` checks the archive hash and framing, 183 intro
records and 104 ending records. The original RGB565 fingerprints are
`b03e2ba4bf06a977` for all 3,650 intro frames and `f139b774c02b63a3`
for all 2,079 ending frames. Use `mcr_msd_oracle.py --entry 359 --compare
build/dev/mcr_msd_asset_tests` on x86 Linux for the ordered pixel comparison.

At launch, the native frontend reads entry 358, decodes the soundtrack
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

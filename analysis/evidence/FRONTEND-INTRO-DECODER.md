---
title: "Intro frame decoder call path and output conversion"
summary: "Intro decoder verified bit-exact for every frame, with the recovered pacing, audio start, skip inputs and destination; audio/video offset on devices is unmeasured."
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

## Decoder parity (supersedes the open decoder items below)

**Observed (differential).** `analysis/scripts/mcr_msd_oracle.py` maps the
pinned executable in a 32-bit Linux process and calls the original constructor
(`0x405c30`), setup (`0x4061e0`, 320x168, masks `0xf800/0x07e0/0x001f`, 16 bpp),
decode (`0x406190`) and convert (`0x4061b0`, pitch in pixels) routines on all
3,650 frames of entry 358. After two corrections the native decoder's output is
identical in all 196,224,000 pixels (FNV-1a `b03e2ba4bf06a977`, asserted by
`msd-local-asset`). The [Championship comparison](MCR-15-ENDING.md#ending-decoder-comparison)
also checks all 2,079 frames of DAT 359 and compares both RGB565 streams
directly, with the same masks and pitch.

- The scan order was wrong. The constructor stores the zigzag whose natural
  positions are `0,1,4,8,5,2,3,6,9,12,7,10,13,11,14,15`
  (`0x405c30..0x405cf7`); it indexes both the weights and the basis tables.
- An AC coefficient equal to zero is skipped (`0x406072..0x406085`); the
  basis table's zero level holds a truncation residue that native had added.

The earlier native output was badly wrong (scrambled blocks and speckles); the
earlier visual check did not detect it.

**Observed (against a capture).** The original output for frame 410 matches the
30-second English-media capture
`analysis/raw/runtime-traces/mcr03/followup/20261126T152354Z-300500/picker-30s.ppm`
(window 160,156..480,324) within one RGB565 level in red and green and, for
99.87% of pixels, in blue.

**Observed (static).** The player centres the 320x168 picture in a 320x240
surface (`0x44ea6c..0x44ea9e`), at row 36. Native draws it at twice the size,
640x336 from row 72. The headless capture shows the small mode centred and
unscaled in the 640x480 virtual desktop; how a physical display scales it is
not observed.

The masks above are the headless display's; other pixel formats are unverified.

## Pacing, audio and skip rule

**Observed (static, `objdump -d -M intel` of the pinned executable).** This
section supersedes the open timing, input and endpoint items elsewhere in this
note.

Setup (`0x44e580`, `0x44e880`):

- The 40-byte header gives frame rate `u16 +0x0A` (20), record count `+0x0C`
  (183), frames per record `+0x0E` (20), total frames `u32 +0x14` (3650),
  sample rate `+0x1C` (22,050) and two channels of 16 bits.
- `0x44e880` and `0x443840` create one DirectSound buffer of four segments of
  `bytes_per_second * 20 / 20` = 88,200 bytes. Four records are preloaded
  (`0x44e744..0x44e812`); a loader thread (`0x44e370`) refills a segment after
  its video record was shown and the play cursor has left it (`0x4439d0`).
  All 183 audio payloads are 88,200 bytes.

Playback (`0x44e900`):

- The clock is `0x426d30` (milliseconds from `QueryPerformanceCounter`, or
  `GetTickCount`). It is sampled at `0x44e920`, then `0x443b30(0)` at
  `0x44e938` sets the play position to segment 0 and plays the buffer looping.
  Audio therefore starts with the clock, with no programmed offset.
- Video follows the wall clock only; the audio position is never read for
  pacing. For global frame `n`, `p = elapsed_ms * 20 / 1000` (32-bit unsigned,
  `0x44e9e4..0x44e9fb`). While `p < n` the loop calls `Sleep(10)`
  (`0x44ea04..0x44ea2a`). The frame is decoded and flipped only if
  `p <= n + 1` and `p <= 3650`; otherwise it is dropped without decoding
  (`0x44ea2c..0x44ea39`). A drop does not shift the schedule.
- Input is read once before each frame by `0x426870` (message pump), not
  during the wait. The loop ends when the stop byte `+0x50` is set or the pump
  returns 2 or a value with bits `0xC` (`0x44e9c3..0x44e9de`).
- There is no tail wait. After frame 3649 the buffer is released
  (`0x44eb5b..0x44eb81`, `0x443930`), so the video ends about 182.45 s after
  the clock start and the last record's remaining half second is cut.

Skip input (window procedure `0x426050`; the stop byte is its
`context+0x11a4`):

- `WM_KEYDOWN` (`0x100`) sets it for any key, auto-repeat included
  (`0x426283..0x4262d6`).
- `WM_LBUTTONUP` (`0x202`) sets it (`0x426453..0x426465`).
- `WM_LBUTTONDOWN`, `WM_LBUTTONDBLCLK`, mouse motion, right and middle
  buttons, `WM_KEYUP` and `WM_SYSKEYDOWN` do not set it. That Windows sends
  Alt, F10 and Alt+key as `WM_SYSKEYDOWN` is Win32 behaviour (**inferred** for
  this program).
- Deactivating the application sets pump state 1 (`0x4265e0`); the pump then
  blocks and returns 2 on reactivation, which also ends the intro
  (`0x4268da..0x426920`). This path has not been exercised on the original.

Destination: the caller (`0x4502bc..0x45030d`) plays the intro once per
process and then tests for a first driver (`0x4401b0(0)`); without one it
opens the first-run flow. The intro's end reason is not consulted.

### Runtime (original, headless Wine)

Method: `run-mcr03-wine.sh` with a private PipeWire null sink,
`MCR03_TRACE_FILE_IO=1` (strace read timestamps of the DAT) and screen
captures identified against the natively decoded frames. Host load, strace
and Wine's trace channels limit precision to about 0.1 s for video; the
recorder's start latency varied between runs, so **the audio-to-video offset
cannot be measured here**.

**Observed** (runs under ignored
`analysis/raw/runtime-traces/mcr03/followup/`; times are relative to the last
preload read, which immediately precedes the clock sample):

| Run | Input and profile | Result |
| --- | --- | --- |
| `20261129T082034Z-3832826` | none; existing profile | Eleven captures from 47.9 s to 175.9 s show frames 958..3518; each capture began 0.017..0.067 s after that frame's `n * 50 ms` due time (one slow capture 0.032), with no accumulating drift. The first read after the intro is at 182.478 s (rule: 182.45 s). Main menu follows. Segment refills are a median 1.0007 s apart. |
| `20261129T081655Z-3827408` | Win32 `SendInput` Space; profile removed | Frames 13..43 on schedule (0.019..0.055 s after due); the key ends the intro after about 8.5 s and `Please create your first driver!` appears over the Drivers panel. |
| `20261129T081121Z-3820798` | none; existing profile | Segment refills 1.000..1.001 s apart for about 100 s; later host load stalled the run before the natural end. |

Not exercised on the original: left press without release, right and middle
buttons, system keys, application deactivation. The earlier X11 key attempts
that did not skip are consistent with input not reaching Wine (**inferred**).

Profiles were restored byte for byte after each run.

**Reactivation attempt (2026-12-02):** In isolated Wine run
`20261202T150400Z-3781996`, X11 focus was moved from the virtual-desktop
window to the root for three seconds and back. Screenshots before, during and
after show the intro continuing. This does not establish whether the game
received `WM_ACTIVATEAPP`: X11 focus belonged to the enclosing Wine desktop.
Two Win32 focus-probe attempts in run `20261202T150837Z-3787668` reported no
foreground window; a further probe in `20261202T151245Z-3794381` could not
see a game window in its own Wine desktop. Those attempts cannot confirm or
refute the static finding. The input driver and helper were exploratory; their
outputs remain in ignored local storage. The dedicated prefix profile was
restored and its SHA-256 matched before and after each run.

### Native

`include/mcr/app/intro_playback.hpp` holds the portable pacing and skip rules
(`intro-playback` test); `play_native_intro` supplies SDL. Audio is one
continuous stream started right after the clock sample. Differences: the
native wait sleeps 1 ms instead of `Sleep(10)`; system keys are derived from
SDL modifiers; output latency of a physical audio device and display is not
measured. After the first frame, focus loss waits for reactivation, which ends
the intro and opens the frontend. Initial SDL focus events are ignored until
that frame to avoid treating window startup as reactivation.

**Observed** (private Xvfb, `mcr_frontend_intro_check.py`): Alt, F10, right and
middle clicks and a held left button do not skip; the left release and a key do.
A private X11 focus loss stops new frames, and reactivation ends the intro and
reaches the frontend. This verifies the SDL path; the original activation path
remains a static finding.

A natural Xvfb run after the reactivation change presented all 3,650 frames
without drops and ended at 182.457 s; the disk-audio comparison reported
score 1.0 and no measured drift. This does not measure physical-device sync.

Natural run (`--natural`, disk audio driver; frame times are taken after
`SDL_RenderPresent` returns): 3,650 frames presented, none dropped, last frame
3649; lateness against `n * 50 ms` minimum 6.1, median 12.5, 99th percentile
34.5, maximum 123.8 ms (frame 0, the first present of the window; 12 frames
over 50 ms). Playback is requested 0.07 ms after the clock sample. The intro
ends at 182.457 s. The recorded soundtrack matches DAT 358 over 182 s with
score 1.0, unit gain and no drift. This measures the software path under Xvfb,
not device latency. Reproduce with
`xvfb-run -a python3 analysis/scripts/mcr_frontend_intro_check.py [--natural]`.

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
test took 58.60 seconds in `dev` and 52.04 seconds in `core`. Native pacing and
input are described under "Pacing, audio and skip rule"; the runs listed here
predate it. The final local Xvfb skip/re-entry smoke passed
in PID `1113915`. A no-input Xvfb run played through all entry-358 records and
reached Main in PID `1107572`; its first-frame and natural-end captures remain
ignored under `analysis/raw/qa-harness/frontend-native/20261127T133605.899453Z/`.
The final skip/re-entry capture is under
`analysis/raw/qa-harness/frontend-native/20261127T134458.721578Z/`.

The temporary prototype was visually inspected beside the ignored local
English capture
`analysis/raw/runtime-traces/mcr03/followup/20261126T152354Z-300500/picker-30s.ppm`.
The tracked regression does not compare original and native pixel values.
Exact color masks, floating-point rounding and the measured audiovisual offset
remain open.

## Hypothesis / uncertainties

The bit-packed coefficient stream and table-based eight-lane reconstruction
are consistent with a block transform and raster update codec. That is an
inference from the instruction and dataflow shape, not an identified standard
such as JPEG or MPEG. No standard-codec label is assigned.

Unresolved details include the exact header field meanings, decoder-object
ownership and cleanup, transform identity and normalization, x87-equivalent
table values, original channel masks, edge padding, frame-tail command
semantics, malformed-frame behavior. The native implementation makes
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
the original display masks and a device-level audiovisual comparison.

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

## Empty-profile arrival, pixel comparison

**Observed** 2026-11-29, headless Wine run `20261129T170804Z-107082`, profile
absent, intro ended by a Win32 `SendInput` Space (XTEST Escape and Return sent
earlier in the same run did not end it). The prompt appears over a Drivers
panel whose list box is **empty** (no `<Empty>` rows) and whose `Done!` button
is drawn focused. The prompt reached by deleting the last driver differs: it
shows the rows and keeps `Delete` focused.

Native drew the rows and no focus; both are corrected
(`begin_first_run`, `startup_driver_prompt`). Parity row
`first_run_after_intro` now differs in 169 RGB565 pixels, all at the pointer
(the list, buttons and box regions are exact). After natural completion with an empty profile (2026-12-02), original run
`20261202T172927Z-3982409/natural-225.png` reached the same prompt. A private
Xvfb native run with an absent profile reached `first_run_driver_prompt` after
frame 3649 (`natural-empty-20261202T173123Z`); the two full frames differ at
182 RGB565 pixels, all within the original pointer box (513..532, 385..406).
The original forced quit returned status 1; prefix profile and registry were
restored and hash-checked. Reproduce the native check with
`xvfb-run -a python3 analysis/scripts/mcr_frontend_intro_check.py --natural --empty-profile`.
This option checks the natural-end destination, not frame pacing. Two runs
of the strict `--natural` pacing check with empty profile under load completed
and reached the prompt but failed the zero-drop criterion (279 and 15 drops);
physical-device timing remains unmeasured.

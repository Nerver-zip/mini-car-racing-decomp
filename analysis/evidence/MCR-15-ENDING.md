---
title: "MCR-15 Championship final media and participant resolution"
summary: "Pinned-code terminal branch, ordered per-human elimination dialogs, DAT 359 contract, and native playback integration with evidence limits."
category: evidence
status: in-progress
tags:
  - championship
  - mcr-15
  - frontend
---

# Championship final media and participant resolution

The inspected canonical files are the Asphalt Duell executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The x86 addresses below use image base `0x400000`; assembly comes from
`objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe`.

## Final-league calls

`FUN_00419580` (RVA `0x19580`) advances the offline Championship after its
current results. At VA `0x41a149..0x41a156`, the owner league field `+0x3054`
is tested against 8. If it is 8, the coordinator enters its final branch.

- Selector 1 checks the human participant 0's qualification flag and, when
  qualified, calls `FUN_0044e580` with resource ID `0x167` (decimal 359) at
  `0x41a162..0x41a18b`.
- Selector 5 loops participant rows at `0x41a199..0x41a1d8`. Each row requires
  its active-human byte, a mapped participant ID other than `-1`, and a true
  qualification flag before calling the same media routine with resource 359
  at `0x41a1b5..0x41a1cc`.
- The coordinator then tests remaining human count at `0x41a1da..0x41a1e2`
  and league 8 at `0x41a1e8..0x41a1f0`. Either condition branches to shared
  cleanup at `0x41aa4d`, which returns 2 at `0x41aaeb..0x41ab08`.

This statically establishes that the offline terminal path requests DAT 359
once for a surviving single-player participant and once per surviving mapped
human in local selector 5. It does not establish what images or sound the
video presents, whether a full play was naturally observed, or what the
caller displays after coordinator return.

## Failed local participants

Before the final-media branch, the coordinator walks participants in stable
row order at `0x41a094..0x41a0e4`. A failed row reaches the notice path only
when its active-human byte is set and its participant mapping is not `-1`.
The call at `0x41a0ac..0x41a0bf` enters the modal pump through thunk
`FUN_00447a30` (RVA `0x47a30`, tail-jump to `FUN_00427120` at RVA `0x27120`).
If the dialog returns `0x84`, the coordinator branches to cleanup at
`0x41a0bf..0x41a0c4`. Otherwise it decrements the human count and increments
the computer count at `0x41a0ca..0x41a0de`, then continues to the next row.
These are per-participant dialog events, not one notice associated with
participant 0 for the whole local roster. The resolution sequence preserves
the order for its caller and can be stopped after a partial traversal.

`plan_championship_resolution` uses the fixed participant IDs and current
driver-slot mapping to emit each failed-human dialog in row order, then emits
DAT-359 playback for each qualified surviving human on a final win. Rows with
no driver mapping are skipped, following the original guard. `RaceSession`
copies failure names to the result report and counts terminal-media calls. The
frontend shows those names through its sequential Not Qualified screen and
plays the counted videos when that route reaches the main menu. Comparison of
the original modal response and local-player input remains open.

## DAT 359 framing and native playback

The pinned DAT index gives resource 359 extent `(414003458, 60231870)`, with
resource SHA-256 `f37446f59236bd2136527993492c39b28f4da94b86854e7f11c74e3fb8a18bf3`. Its
40-byte header starts with `MSD0`, declares 320x168 dimensions and 20 frames
per second, and reports 2,079 frames. The resource has 104 paired payload
records with a zero-length terminator. These observations agree with the
existing bounded MSD0 parser and asset test. The observed resource-358 startup
movie uses the same container framing, dimensions and rate, with 3,650 frames.

`play_native_championship_ending` lazily reads resource 359 from the caller's
DAT path, parses it with `parse_msd_container`, checks the dimensions and
20 fps / 2,079-frame timing fields through the shared `intro_timing` helper,
then calls the existing `play_native_intro` path. It
reuses the current renderer, audio backend, frame decoder, timing, input pump
and soundtrack handling without creating another SDL window. `IntroEnd`
reports completion, skip or window quit to the frontend caller. This is an
implementation path based on the common static player. An offline native
decoder probe successfully decoded all 2,079 DAT-359 frames from its 104
records into 320x168 RGB565 outputs. The canonical `msd-local-asset` test now
checks complete decoding of all DAT-359 frames, while retaining the existing
original-decoder fingerprint for DAT 358. This confirms that the current
frame decoder accepts each frame. It does not compare DAT-359 output pixels,
sound or timing with the original playback.

Inspection of local decoder output at frames 0, 400, 800, 1,200, 2,000 and
2,078 shows course and car footage, a `CONGRATULATIONS!` card at frame 1,200,
and a trophy carrying `THE WINNER` at frame 2,000. Those images support the
interpretation of resource 359 as the Championship final video, in line with
the coordinator's terminal call. The original's DAT-359 playback has not yet
been captured, and these sampled native pixels have no reference comparison.

The asset-free unit test `tests/championship/ending_test.cpp` covers ordinary
race acknowledgement, intermediate elimination notices, invalid mapping,
complete elimination, single-player final playback, mixed local failure and
survivors, and excludes CPU-only rows. It tests sequence policy and stable
participant-to-driver mapping. An exhaustive check of all 256 possible
eight-human terminal survivor masks verifies the eight-step capacity and the
original ordering of failure notices before survivor media calls. It does not
establish original/runtime presentation parity.

Run the policy test after CMake registration, then run the local resource
check when canonical DAT data is present:

```sh
cmake --build --preset core --target mcr_championship_ending_tests mcr_msd_asset_tests
ctest --preset core -R '^(championship-ending|msd-local-asset)$' --output-on-failure
```

## Limits

- No natural Championship promotion to Moon or full DAT-359 playback has
  been observed in the canonical executable.
- The `FUN_00419580` final-media calls and returned value are static evidence.
  The post-return menu or ending-screen path remains open.
- DAT-359 decoding passes against the canonical resource. Original DAT-359
  frames and audio have not been captured for comparison, so media parity is
  unresolved.
- Per-human failure-event ordering and eligibility are statically visible.
  Player-specific screen layout, focus behavior, and local acknowledgement
  behavior still require runtime comparison.

## Prepared native playback

The first desktop attempt, `20261213T142511.816049Z`, lost the X11
window on acknowledging the winning rating. A native debugger repeat,
`20261213T142554.586869Z`, stopped at the header validation throw.
The first implementation read width at +4 and height at +6. Reading
the pinned DAT extent at 414003458 showed words 0, 320 and 168 at
+4, +6 and +8. The native guard now uses +6/+8 and checks the shared
timing fields for 20 fps and 2079 frames. The asset test calls the same
guard. The portable ending test rejects shifted or truncated metadata
and invalid sizes and timing. Decoding alone had missed this failure.

```sh
python3 -m analysis.qa_harness.championship_smoke --route ending --exe build/dev/mini-car-racing
```

This explicit route uses the existing post-race diagnostic to supply a
winning rating for Alpha. It sends the ordinary OK click and waits for
the production frontend to play DAT 359 and return to the main menu.
A pass requires each frame index in order, including any recorded
drops, a completed clock and one stable X11 window. SDL uses dummy audio.
The route is separate from season tests that earn the win.

After the correction, dev run `20261213T142726.511166Z` (executable
SHA-256 `6c1ad711df6f26a509022e9429633744184a80a25c0e73815d408e8bb6a23c25`)
completed in 103938335 microseconds, presented 1392 frames and dropped
687 while other builds ran. The window stayed mapped and returned to
the main menu. This is a playback and timing trace, separate from the
DAT decoder checks. It does not establish uninterrupted presentation.

Release repeat `20261213T143338.029029Z` (SHA-256
`29c5e581df5dcb45f4c7b6f47fe2480aecb2fa892798feb2436340fe4e4de9cd`)
presented all 2079 frames in order with zero drops in 103915832
microseconds. The rating returned to the main menu with the same XID.
The two runs used different binaries and machine loads. Neither verifies
physical audio output or original/native frame equivalence.

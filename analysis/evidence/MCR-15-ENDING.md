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

The offline sequence at `0x41a094..0x41a1f0` processes every failed
human before checking the survivors. With at least one survivor, the last
notice leads to promotion in A through G or to film playback in H.
With no failures, a win in H goes directly from the rating to playback.
The [outer loop](#return-from-the-terminal-league) dispatches the frontend
after the last film.

`plan_championship_resolution` uses the fixed participant IDs and current
driver-slot mapping to emit each failed-human dialog in row order, then emits
DAT-359 playback for each qualified surviving human on a final win. Rows with
no driver mapping are skipped, following the original guard. `RaceSession`
copies failure names to the result report and counts terminal-media calls. The
frontend shows those names through its sequential Not Qualified screen and
plays the counted videos when that route reaches the main menu. The
[cancellation controls](MCR-15-ACCOUNTING.md#ten-race-cancellation-controls)
observed two failed local drivers and the ordered acknowledgements.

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
records into 320x168 RGB565 outputs. The canonical `msd-local-asset` test
initially checked complete decoding of DAT 359 and the existing
original-decoder fingerprint for DAT 358. The
[decoder comparison](#ending-decoder-comparison) below extends this to
every output pixel of DAT 359.

Inspection of local decoder output at frames 0, 400, 800, 1,200, 2,000 and
2,078 shows course and car footage, a `CONGRATULATIONS!` card at frame 1,200,
and a trophy carrying `THE WINNER` at frame 2,000. Those images support the
interpretation of resource 359 as the Championship final video, in line with
the coordinator's terminal call. In-game timing and display conversion
require a different observation.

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

## Ending decoder comparison

**Prepared original routines.** The assembly calls the decoder constructor
at `0x44e2a6` (RVA `0x5c30`), setup at `0x44e70c` (RVA `0x61e0`),
decode at `0x44ea49` (RVA `0x6190`) and conversion at `0x44eaa6`
(RVA `0x61b0`). The [existing x86 oracle](../scripts/mcr-msd-original-decoder.c)
calls those routines in the pinned image with 320×168 dimensions,
16-bit masks `f800/07e0/001f` and pitch 320. The
[driver](../scripts/mcr_msd_oracle.py) selects DAT 359 and checks the
104 paired records and header frame count. Each supplied frame includes
its 16-bit length. The oracle never launches the game.

The [native asset test](../../tests/formats/asphalt_duell_msd_asset_test.cpp)
compared all 2,079 frames in order. **Zero of 111,767,040 RGB565 pixels
differed.** The original stream is 223,534,080 bytes with little-endian
FNV-1a `f139b774c02b63a3` and SHA-256
`eb05f7667d8561cef073ba54b6f0b28bed36c6b79e7247c0d6c87064c18d45a6`.
One changed bit at pixel (23, 45) of frame 2 caused the first error at
that exact location. The same check for entry 358 again matched all
3,650 frames. A reference ending one byte before the first frame
boundary failed at frame 0. The ordinary asset check now keeps both
fingerprints. It also verifies exact conversion back to the signed PCM
values for 104 × 44,100 interleaved channel samples in the ending.

Run this test on x86 Linux with multilib support and the pinned files
available locally. The command removes the raw stream on exit.

```sh
cmake --build --preset dev --target mcr_msd_asset_tests
python3 analysis/scripts/mcr_msd_oracle.py --entry 359 --compare build/dev/mcr_msd_asset_tests
```

This comparison covers decoded images before scaling or display. The
chosen masks and pitch are controlled inputs. It does not measure the
physical display format, scheduling or audio device output.

## Limits

- The [earned-save replays](#single-player-victory-from-an-earned-save)
  exercise all ten races in the original final league. Earlier leagues
  are outside those observations.
- The observer records film entry, return and frontend dispatch. Its
  three events cannot establish the number of frames presented.
- The decoder comparison leaves the original playback clock, final
  device gain and display behavior open.
- The two-human loss control checks order and acknowledgement. Other
  focus or keyboard paths require their own comparisons.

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

## Return from the terminal league

Ghidra batches
`ev_aecdf02894733166e70489704aa03f871ca231d21f9790d736f5ab1dcd229eb0`
and
`ev_1ca7c33050376747b58cec399e46baa238b8a5976b38cf4c0c1441b249e06472`
locate the consumer of the return code on the same EXE. Ghidra warned
about incomplete recovery in RVA 0x19580. The following conclusions
come from instructions and caller references.

- VA `0x419347` calls RVA 0x19580. The return value 2 passes the
  successive tests at `0x41934c..5c` and branches to `0x419433`.
  After cleanup, `0x419472` returns AL = 1.
- At `0x418f95..9a` the setup owner calls RVA 0x19000 and keeps AL
  in BL. At `0x418fc3..cd` it returns BL via AL and pops eight
  argument bytes. At `0x4501cd..e6` the outer loop tests AL and
  jumps back to `0x45016a` on success.
- `0x4501a7` tests the byte at +0xc637. When clear, two arguments
  precede the frontend call at `0x4501b7`. The caller discards
  eight bytes at `0x4501bc`. The path with that byte set bypasses
  the frontend dispatch.

The separate [ending observer](../qa_harness/shim/qa_circuit_ledger.h)
records both sides of each Championship call to the film player and
ends its observation on the next frontend dispatch. It leaves intro
playback alone. The checker requires ten finished races followed by
one entry and return for 359 on a Single Player win, zero on loss,
and a final dispatch on either path. Elapsed milliseconds are diagnostic
and excluded from the repeat comparison. This checks a call boundary.
It cannot establish the number of decoded frames, audible playback or
the first menu pixels.

In an earlier native Easy keyboard season, pilot 24
finished all 80 races and lost by 4900 to 5200. Its earned H save
has SHA-256
`efd2328eb3bc55a7b9f1bbed4bb43e9d578daeaaf865931d6b1d7392b77b82f6`.
Loading it in a new native process and keeping the current car produced
a win by 5400 to 5100 across 206960 movement updates. Replaying the
earlier pilot 27 save
`d00584f34909c460b9b417c91ff9c7426642bb019488590b4a0ba3694b8dabd9`
with pilot 24 produced a loss by 4300 to 7900 across 209848 updates.
These are earlier native results. The checks below use regenerated
keyboard streams after the [motion corrections](MCR-15-BOUNDARIES.md).

## Single Player victory from an earned save

**Observed and compared.** The native pilot earned the first checkpoint
above, with SHA-256 beginning `efd2328e`. A fresh process loaded it
in each run. No position, rank, money, contact or outcome writes were
used. All ten races ran from the grid through Rating. The course order
was 35–39 twice. The first two drivers finished on 7800 and 4400
points, respectively. Neither run changed the saved campaign fields.
Both Single Player victories went directly from Rating to the film and then to frontend dispatch.

| Original run | Film calls | Resource | Call duration | Time from return to dispatch |
| --- | ---: | ---: | ---: | ---: |
| `20261214T010650Z-634091` | 1 | 359 | 104271 ms | 0 ms |
| `20261214T011928Z-650276` | 1 | 359 | 115405 ms | 0 ms |

Durations are differences of the captured millisecond counters. Zero
means both observations occurred within the same counter value. The
repeat verifies the ordered call boundaries. There is a real difference
in elapsed time.

The `mcr.championship-league.v1` pair `moon-win` passed with native
SHA-256 `dae31f1102cad6faaa3469f795be092e34a73f070a2048f3357bed4c64bcc830`
and journal SHA-256
`8285b2f641a53c3ce2247f4f474179b9b7cfdbe057713632f60eaec05259e0ad`.
Each comparison covers 202648 samples, 328 circuit fields, 88 lunar
fields and 2230 ordered gameplay draws. The maximum absolute circuit
error was 1.8189894035458565 × 10⁻¹² in row 7 X at sample 157331,
below the 10⁻⁶ motion limit. All discrete comparisons were exact.
The lunar projection had zero maximum numerical error. Pitch had
680397 signed-zero differences. The separate
[barrier policy](MCR-15-BOUNDARIES.md#cancelling-barrier-normals-on-moon-course-38)
checked 1080 positive-indefinite states, including their exact driver
and position in the stream.

The initial high-volume diagnostic stopped logging after hitting the
smaller RNG buffer. That invalid run (`20261214T004900Z-597636`) is
excluded. The dedicated batch observer for these two captures, SHA-256
`fb86ad590aa2c426987bd7eba8957eebc0422af4aba06f9f4942464349f4fee3`,
increases the capture capacity. Both observations had to pass the same
complete channel, event, input and repeat checks.

### Recording again on 15 December

The four Moon originals no longer had their `picker-qa-N.ppm` frames
locally, which made both Moon certification cases invalid. The same
hash-pinned League H files (`efd2328e…` and `d00584f3…`), inputs and
isolated runner recorded them again with an observer built using
`--circuit-ending --batch-diagnostics`:

| Case | Primary | Repeat | Ledger ticks | Outcome |
| --- | --- | --- | ---: | --- |
| `moon-win` | `20261215T215147Z-2621117` | `20261215T215745Z-2624405` | 202,648 | winner, one film call, dispatch |
| `moon-loss` | `20261215T220355Z-2627765` | `20261215T220838Z-2630562` | 293,374 | out, no film, dispatch |

`championship_league check` passed both, including the bounded ledger,
the Moon fields and the repeat. The superseded readiness directories
remain in the local `winH` and `lossH` archives, which are now
detached and must stay detached.

## Single Player defeat from an earned save

**Observed and compared.** Both `moon-loss` launches loaded the earlier
checkpoint beginning `d00584f3`. The keyboard pilot kept all keys
released until tick 8400 on each course, then raced normally. The
delay changed the opportunity to score. No finish or standings were
supplied. Row 3 won with 6500 points. Alpha scored 100 and placed eighth.
In both `20261214T012120Z-652244` and `20261214T013550Z-676848` the
only terminal record was frontend dispatch. No film ran and all
eight 614-byte save areas remained unchanged.

The independent pair passed `mcr.championship-league.v1` with
native SHA-256 `7728918859a5dd8dfd8572dfcf4cd493143c1ce92858b0ecd0b9c685cba2f4c4`
and input SHA-256 `c93d11589cce9190f86c300157de185b099bf82d55d6e9f113ecad1ca0a7c7cc`.
Each run checked 293374 samples, 328 circuit fields, 88 lunar fields
and 2213 gameplay draws. All discrete fields and draw order matched.
The largest finite motion difference was 6.396797265217913 × 10⁻⁷
in row 3 vertical velocity at sample 277130, below the existing 10⁻⁶
limit. The lunar projection had zero maximum error and 1102433
signed-zero pitch differences. The exact barrier comparison recorded
917 negative and 720 positive indefinite states in the motion projection
and 720 positive heights in the lunar projection.

## Local winner after eighty races

In the first two-seat [uninterrupted season](MCR-15-SEASONS.md#original-observations),
the original reached race 80 without a load or standings edits.
Rating showed Alpha in first place with 8200 and Bravo in fourth with 3700.
Rating opened Bravo's notice. Dismissing it started film 359 and the game returned to the frontend.
Original run `20261214T024408Z-801987` recorded Results, Rating and the
notice before clicks 422, 423 and 424. Each screen matched the corresponding
`season25-local` desktop panel under the [pointer policy](MCR-15-VIEWS.md#pointer-at-the-screen-edge).
The original cursor phases were 8, 14 and a frame between draws.
The desktop phases were a frame between draws, 13 and 4. No residual
RGB565 pixel differed. This comparison uses the first recording only.
The terminal calls bracketed 104,132 ms with no film skip. The last
record was frontend dispatch at the same millisecond as the film return.

## Desktop playback after eighty races

The [native season runs](MCR-15-SMOKE.md#complete-native-desktop-seasons)
reached the terminal dispatch after eight leagues of simulated racing.
Both used an ordinary menu start and scripted driving inputs. Each reached
the main menu after playback. The two-player route also dismissed Bravo's
Not Qualified notice first. No film skip input was sent.

| Release run | Frames presented | Drops | Completion in microseconds |
| --- | ---: | ---: | ---: |
| season13-single | 2079 | 0 | 103903242 |
| season13-local | 2074 | 5 | 103902104 |
| season14-single | 2079 | 0 | 103920037 |
| season14-local | 2079 | 0 | 103903000 |

The earlier release
`37b7a2659f12f63a45961d24aad88c5daeefd205693f7de85aaa5b85b0b806cb`
dropped frames 1281–1285 in the local run. The first drop was logged
at 64367725 microseconds. In the second pair both timing logs contained
every frame in order. These measurements are for the native player under
the recorded system load. They do not prove that playback is always
free of drops or that original decoded audio and timing match.

### Recorded ending audio

Two earned League H wins in the original and a prepared native win
recorded the 48 kHz stereo output from calibrated private audio sinks at
volume 100. The native executable had SHA-256
`7cf35b1720fa9321d27fab3fb8250b7c68409d58b7401f47969f2cc253e07870`.
The [soundtrack check](../qa_harness/championship_soundtrack.py)
compares each recording with the 104-second soundtrack. It checks ordered
half-second windows at a minimum correlation of 0.90 and omits the three
quiet windows near the end. It records missed windows separately.

| Recording | Matched of 205 audible windows | Median correlation of matches | Film elapsed |
| --- | ---: | ---: | ---: |
| Original `20261214T010650Z-634091` | 126 | 0.9936 | 104,271 ms |
| Original repeat `20261214T011928Z-650276` | 1 | 0.9881 | 115,405 ms |
| Native `ending20-b` | 165 | 1.0000 | 103,906.738 ms |

The primary original recording's matched windows span 3.0867 seconds
of change in alignment. The native recording spans 0.4960 seconds of
change and the player logged five dropped video frames. The original
repeat lost alignment after the first match and took 11.134 seconds
longer to return from playback. The captures establish that the soundtrack
starts in both implementations. They leave continuous playback and the
cause of the timing discrepancy unverified.

The recordings contain short runs of exact stereo silence. Between
seconds 4 and 100 of the recordings, the primary original run had 409
such runs lasting at least 5 ms, totaling 3.571 s. The original repeat
had 1218 runs totaling 12.751 s. The native recorder had 310 runs
totaling 1.813 s. The decoded reference, linearly resampled to 48 kHz
and rounded to signed 16-bit, has zero such runs in its first 96 seconds.
These measurements use each recorder's clock. They distinguish gaps
in the recorded audio from a correlation miss, while leaving the
location of the failure in the playback and recording path open.

#### Native capture before the external sink

A prepared win on review build
`611ad41b17cd0271b7bf921f4bfdbc0ed1cfab5c2318323d97a633445d58ac1d`
used the [same ending route](../qa_harness/championship_smoke.py) on
private Xvfb. Passing `SDL_AUDIO_DRIVER=disk` and a private
`SDL_AUDIO_DISK_OUTPUT_FILE` through its `audio` override recorded
48 kHz stereo float PCM before the external audio sink. The recording
has SHA-256
`d991d6b08b228495c329224214a76007d5d1963ce9354e77848431cf48b69684`.
It matched 204 of the 205 audible half-second windows, with zero change
in alignment between the first and last match. The first 96 seconds
after alignment contain no exact stereo silence lasting 5 ms. The
movie completed in 103,923.298 ms and logged 13 dropped video frames.
The recording was silent in the last audible comparison window at
102.0 s in the source soundtrack.

Two further runs changed only `SDL_AUDIO_DISK_TIMESCALE`. On this
SDL build, 1.10 slowed the disk callback and 0.90 sped it up. The movie
completed in about 103.9 wall-clock seconds in all three runs.

| Disk timescale | Audible windows matched | Last matched source time | Video frames dropped |
| --- | ---: | ---: | ---: |
| 1.10 | 188 of 205 | 94.0 s | 11 |
| 1.00 | 204 of 205 | 102.0 s | 13 |
| 0.90 | 205 of 205 | 102.5 s | 3 |

All three had zero change in alignment between the first and last match.
At 0.90 the minimum correlation rounded to 1.00000. The cutoff moved
with callback pacing while video duration stayed about the same.
The native player clears the mixer when the movie returns. These
controls show why a slower disk callback can leave the tail unplayed.
They isolate the captured native mix from the external sink and leave
real-device timing open.

The same review build was then recorded through the calibrated private
null sink at the ordinary playback rate. The 48 kHz stereo recording
has SHA-256
`e28f6030fd7b98c252293703acf309619a422a2a625a2733f0298a5c1aab2e97`.
It matched 136 of 205 audible windows. The comparator reported 66 misses,
three clips and 1.968 s of change in alignment. Between recorded seconds
4 and 100 there were 469 exact stereo silence runs lasting at least
5 ms, totaling 4.876 s. The film completed after 103,933.223 ms
with four video frames dropped. The frontend returned in the same X11
window. This repeats the gaps through the output path on the current
build. The disk controls leave the SDL-to-sink path and scheduling as
open variables.

#### Generated signal through the native audio backend

A later prepared release run recorded 203 of 205 audible windows and
presented all 2,079 video frames. Its private null-sink capture contained
thirteen runs of exact stereo silence lasting at least 5 ms. The total
was 69.33 ms, with a maximum gap of 5.33 ms.

A separate test played 106 seconds of a generated 997 Hz quadrature
tone through the same `SdlAudioBackend` and mixer on SDL 3.4.22.
The SDL disk driver recorded all 5,088,000 expected frames continuously.
The private PulseAudio-compatible sink capture contained two blocks of
exact stereo silence, each 256 frames or 5.33 ms. The adjacent tone
segments agreed with the expected phase across both blocks to within
`6e-5` radians. The total span still contained 5,088,000 frames.

This reproduces the gap size without film data or rendering and shows
that the observed silence in this control occupies existing sample
positions. The paired capture isolates the difference to the path used
by the live driver and recorder, including its scheduling. The
individual stage responsible for the gaps, their attribution in the
film recording, and physical-device playback remain unverified.
Source, commands, hashes and measurements are in the private
`analysis/raw/mcr15/cert94/audio-control/` directory.

A follow-up recorded the same generated tone at the same time with
`parec` and a native PipeWire recorder tapping the same private sink.
With SDL playback, both recorders captured the same 256 zero frames
starting at source frame 626688. Both measured a total span of
5,088,000 frames. This places the shared gap upstream of the two
recorders' individual delivery paths. Playing the same signal with
`paplay` through the same sink produced all 5,088,000 frames cleanly
in both recorders. The sink graph ran at 256 frames per processing
cycle during the SDL run and 2,048 frames during direct playback.
The two runs also used different sample formats at the playback input.
This comparison leaves the effects of buffering, format and
scheduling unresolved. Raw captures and measurements are in the
private `audio-control/live-comparison/` subdirectory.

A further control configured direct playback for the same 256-frame
cycle and 48 kHz stereo float input observed with SDL. Both recording
clients captured seven interior silences of 256 frames each. The
PipeWire recording contained 8,704 fewer frames over the active span
than the PulseAudio recording and did not preserve phase across all
candidate shared gaps. The direct control establishes that this private
pipeline can produce gaps without the application.

The next SDL run requested a 1,024-frame device buffer via the SDL
environment hint. The playback stream and sink graph still operated
at 256 frames per cycle. Both captures contained gaps, so this
experiment supplies no evidence for a larger effective buffer.
The measurements are under private `audio-control/buffering/`.

A final control used the same SDL test executable with a private
PipeWire configuration whose minimum and maximum graph cycle were
both 1,024 frames. The sink ran at 1,024 frames throughout playback.
The SDL stream still reported 256 frames. Both recorders captured
all 5,088,000 frames without a gap, and the monitored graph counters
reported zero errors. The private capture is under
`audio-control/fixed-quantum/`. This establishes gap-free delivery
for that 106-second control under the recorded conditions.

Two prepared ending runs used release SHA-256
`8496e96853ca5ab97ddc93838920149037ea88f9096953df023e82f467a03e25`.
Both used an isolated PipeWire graph set to 1,024 frames and
calibrated the 48 kHz stereo recording. Both presented 2,079 frames
with zero drops in about 103.906 seconds and returned in the same
X11 window.

| Native run | Matched audible windows | Exact stereo silence, source seconds 4–100 | Alignment change |
| --- | ---: | --- | ---: |
| `release95-ending` | 205 / 205 | Zero runs of 5 ms or longer | 0 ms |
| `release95-ending-recheck` | 204 / 205 | Two runs of 1,024 frames each | 42.7 ms |

The second run used the documented `championship_smoke` audio quantum
option and missed the window at 59.0 seconds. Both runs measured unity
of 0.999939 and three quiet windows in the source. The fixed graph
cycle does not consistently prevent gaps. The underlying cause and
physical playback remain open. Commands, calibration and timing logs,
and compact reports are private under `analysis/raw/mcr15/candidate95/`
and `analysis/raw/mcr15/native-smoke/`.

#### Direct PipeWire controls

The same release also ran the prepared ending through two SDL audio
drivers on the isolated 1,024-frame sink. Both recorders captured
26 shared gaps in the PulseAudio-compatible control. The surrounding
waveform matched consecutive source positions within one frame at
each gap. These gaps added 618.67 ms of silence to the PulseAudio
recording. The application stream ran at 256 frames in that control.

With the direct PipeWire driver, the application and sink both ran
at 1,024 frames. The two direct runs had no shared gaps of 5 ms or
longer during source seconds 4–100. The PulseAudio recorder matched
205 of 205 audible windows with zero measured drift each time. The
native PipeWire recorder matched 203 of 205 each time and logged
errors in both runs. The game dropped two video frames in the first
run and one in the repeat. Physical output and the source of the
recorder errors remain open. [Commands](../../docs/QA-HARNESS.md).

The documented CLI route then ran the same release with
`--audio-driver pipewire --audio-quantum 1024`. The capture matched
all 205 audible windows with zero measured drift and no exact stereo
silence of 5 ms or longer during seconds 4–100. The film presented
all 2,079 frames with zero drops, and the X11 window kept its identity.
This run used one recorder and the same private null sink.

Two startup attempts stopped before the game launched because the
session manager could not connect to the private PipeWire core.
Waiting for the core before starting the session manager and Pulse
bridge succeeded in both direct runs and four additional private
startup checks. Two checks used the default graph cycle and two
used 1,024 frames.

## Both local drivers eliminated

The unmodified two-seat Easy input timing produced a different
[full season outcome](MCR-15-SEASONS.md#full-season-comparisons).
In `20261214T024945Z-815639` CPU profile 17 won H with 5900 points.
Profile 20 had 5600, Alpha 5400 and Bravo 4600. Click captures 422
through 425 show Results, Rating, Alpha leaving and Bravo leaving.
The terminal trace contains only frontend dispatch. The film was
never called and the campaign save areas remained unchanged.

Under the same [pointer policy](MCR-15-VIEWS.md#pointer-at-the-screen-edge)
all four panels matched the `season25-out` desktop replay with zero
residual RGB565 pixels. The source cursor was between draws except
at Rating, where its phase was 5. Desktop phases were between draws,
13, 3 and 7. This panel check uses the first recording.

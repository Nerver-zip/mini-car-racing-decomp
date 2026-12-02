---
title: "Race audio investigation"
summary: "Pinned DirectSound format, event tracing and mapping status."
category: evidence
status: in-progress
tags:
  - audio
  - race
---

# Race audio investigation

Reference executable SHA-256:
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The instruction-level buffer format and raw resource copy are specified in
[ASPHALT-DUELL-AUDIO](../../formats/ASPHALT-DUELL-AUDIO.md). The constructor
initializes 100 resource-cache records and 16 channel records at
`0x442aa0..0x442aff`. `FUN_004434f0` duplicates an existing buffer at
`0x44358d..0x443598`. An isolated PipeWire null-sink run now captures the
original mixed output, but the DirectSound buffers and per-channel controls
are not wrapped, so the output cannot yet be attributed to a specific event.

### Event ID to resource key

The race initializer `FUN_0041dd00` writes `0x169`, `0x16c` and `0x170`
into its resource list at `0x41dd54`, `0x41dd6c` and `0x41dd84`, then calls
`FUN_00442d00` with list entries at `0x41e728..0x41e805`. The loader stores
that same DAT resource ID in its cache record at `0x442dea..0x442dee`.
`FUN_00443e10` stores its input ID in the event record at `0x443e47`;
`FUN_004444a0` copies it into the channel at `0x4445fa..0x444600`, and
`FUN_00443170` searches the cache for that channel field at
`0x4431d8..0x4431e8`. Thus the IDs are resource keys in this path, not just
numerically similar values. This is a static dataflow result; event-specific
buffer loading and playback parameters remain unobserved.
In the SHA-256-pinned DAT, entries 360, 361, 364 and 368 have lengths 4,097,
12,656, 16,692 and 8,158 bytes respectively. At the observed secondary format
their full-buffer durations would be approximately 0.186, 0.574, 0.757 and
0.370 seconds at nominal frequency; actual frequency and stop behavior are
not yet captured.

An opt-in `audio_trace` scenario setting patches the 42 direct call sites of
`FUN_00443e10` only after verifying their pinned call targets. The wrapper
calls the original routine and logs simulation tick, call site, event ID,
returned handle, coordinate bits and RNG state at enqueue under ignored
`qa-io/audio_events.txt`.
This traces enqueue requests, not buffer creation, playback or a DAT mapping;
there is no claim that queued events were audible. The headless runner uses
its isolated display and private `/dev`; no host audio sink is used.

The following bounded capture completed as `valid_drive` (1,034 simulation
records), using the scenario and an isolated read-only media mount:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/audio_c0_crash.json \
  --iso /mnt/asphalt --out-dir analysis/raw/qa-harness/audio-c0-crash
```

The queue trace contains countdown event 360 at ticks 119 and 239, green
event 361 at tick 359, and barrier event 368 at ticks 795 and 867. Calls
returned nonnegative event handles. The two barrier timings agree with the
independent collision and spark records, establishing enqueue timing for this
scenario, not the presence or parameters of audible output. Trace files and
frames are local and ignored. Engine or skid loops may use other paths and
are not disproved by their absence from this queue trace.

The native Time Trial replay, with `MCR_AUDIO=0` and
`MCR_AUDIO_EVENT_LOG=/tmp/mcr-audio-events.csv`, produced exactly the same
five `(tick, ID, resource)` rows: `(119,360,360)`, `(239,360,360)`,
`(359,361,361)`, `(795,368,368)`, `(867,368,368)`. The native log is retained
at `analysis/raw/qa-harness/audio-c0-native/native-events.csv`. Reproduce via
`compare_mcr111_hud_frames.py --original-run analysis/raw/qa-harness/audio-c0-crash`
with that environment and a distinct ignored `--out-dir`. Event-level equality
does not establish gain, pan, playback duration or mixed-output fidelity.

| Semantic event | Evidence | Sound/event ID | DAT resource | Form | Native status |
| --- | --- | --- | --- | --- | --- |
| Engine idle/acceleration | `0x40c1e9..0x40c200`, `0x40c52d..0x40c820`; course-3 loop trace | `0x172` static | 370 static | Persistent loop | **Verified at queue-control level** on 1,134 ticks; mixer playback uses approximate gain and spatial behavior. |
| Drift/skid | `0x40c1af..0x40c1c6`, `0x40c41e..0x40c526`; course-3 loop trace | `0x16d` static | 365 static | Persistent loop | **Verified at queue-control level** on 1,134 ticks; mixer playback is approximate. |
| Barrier/obstacle crash | `0x409da2..0x409da7`; course-0 ticks 795/867 | `0x170` observed enqueue | 368 static | One-shot | **Verified event timing** on two course-0 impacts; native trigger uses approximate gain/pan. |
| Destruction/explosion | `FUN_0040d380`; course-0 false-start destruction at tick 36 | `0x16c` observed enqueue | 364 by the static event-to-resource path | One-shot | **Verified event timing** against the native tick-36 event; no event-specific waveform match. |
| Glue | `0x40fda1..0x40fdd0`, descriptor 7; course-23 tick 378 | `0x19d` observed enqueue | 413 by the static event-to-resource path | One-shot | **Verified event timing** on the captured route; native playback parameters are approximate. |
| Oil | `0x40fd60..0x40fd9c`, descriptor 6; course-23 tick 155 | `0x19b` observed enqueue | 411 by the static event-to-resource path | One-shot | **Verified event timing** on one captured route; native playback parameters are approximate. |
| Spin | `0x4100ba..0x4100f5`, descriptor 12 | `0x19b` static | 411 by the static event-to-resource path | One-shot | **Inferred mapping** from the descriptor and handler; no spin event trace yet. |
| Booster | `FUN_0040e480` (`0x40e480..0x40e542`); course-4 `audio_c4_booster` trace | No separate enqueue observed during push ticks 704–852 | Engine loop 370 | Persistent engine loop | **Bounded queue evidence:** engine parameters match for 1,398 ticks; a separate booster one-shot is not established. |
| Countdown/green | `FUN_00420fb0`; course-0 ticks 119/239/359 | `0x168` / `0x169` observed enqueue | 360 / 361 by the static event-to-resource path | One-shot | **Verified event timing** against original/native logs, including the destruction route. |
| Finish / new record | `FUN_00421320` compares profile best ticks against total race ticks; one-lap queue trace | `0x1a6` (422) observed for a new record; `0x16b` (363) static on the other branch | 422 and 363 by the static event-to-resource path | One-shot requests | **Partially implemented**; the first captured request matches tick 3230; subsequent timing differs because the native RNG stream is private. |
| Respawn | Course-0 destruction/respawn queue trace; `FUN_0040ab00` | No separate enqueue observed at tick 478 | Unresolved | Unresolved | **Bounded observation:** native queues no respawn one-shot on this route; other paths remain unverified. |

### One-lap coordinator event

The 3,468-tick original capture at
`analysis/raw/qa-harness/audio-c0-lap-finish/qa-io/audio_events.txt` records
barrier event 368 at ticks 282, 590, 1052, 1868, 2621 and 3288. The native
stage-3 Time Trial replay produces the same six `(tick, ID, resource)` rows.
The original also queues event `0x1a6` (422) at ticks 3230, 3301, 3342 and
3407 from call site `0x420d66`; the native replay does not. The comparison is
retained at
`analysis/raw/qa-harness/audio-c0-lap-finish-native/event-comparison.json`.
The queue helper `FUN_0040eb50` at RVA `0x0eb50` has a separate static path
that queues `0x1a6` at VA `0x40ebed` only in switch state `-1` with parameter
2, after updating per-driver counters and timers. The one-lap trace's observed
calls come from the coordinator at RVA `0x201b0`, VA `0x420d66`: its timer
gate at `0x420ceb..0x420d06` calls `FUN_0044fcb0`, computes the next
deadline, and queues `0x1a6` (pushed at `0x420d26`) with two sentinel
coordinate arguments. The initializer below identifies its record context.

A further x86 reference search finds the counter initializer in
`FUN_00421320` (RVA `0x21320`): after the driver completion gate at
`0x42135b..0x421370`, mode field `+0x16d8 == 1` reaches a comparison of
coordinator `+0x41424` with driver-row-0 `+0xae8` at
`0x42137f..0x42138d`. If the former is greater, `0x421395..0x42139f`
sets `+0x414c0` to 10 and `+0x414c4` to current coordinator tick `+0x16d4`;
the other branch queues sound `0x16b` at `0x4213b6..0x4213c1`. The
one-lap trace ends before the ten requests can all occur. The compared
fields have now been identified: driver `+0xae8` is total race ticks,
incremented by `FUN_0040c9f0` at `0x40ca12` until the lap target and reset
during countdown. Coordinator `+0x41424` is loaded at `0x42234a..0x422380`
from the same profile tick table used by the best-time HUD; negative entries
become `0x40000000`. Thus the greater branch is the new-record case and
the other branch queues 363. `FUN_0044fcb0` at RVA `0x4fcb0` advances the
shared global RNG and returns 15 high bits (`0x44fcb0..0x44fcd9`). Its
state at finish depends on all prior consumers and remains unverified in
the native session. The captured telemetry makes the first and third/fourth
RNG transitions independently checkable: state 749644598 at tick 3229
advances to 3778475297 at tick 3230; 914487490 at 3341 advances to
3438951549 at 3342; 3438951549 at 3406 advances to 3334479180 at 3407.
Each follows `state = state * 214013 + 2531011` modulo 2^32. The 3301
transition takes nine RNG advances from the preceding tick state; the final
state yields 168, but the per-tick snapshots alone do not identify which call
used each draw. The observed gaps 71, 41 and 65 ticks are consistent with the
original signed integer interval calculation applied to 24886, 168 and
19706, respectively, including the strict greater-than tick gate. A fresh isolated `audio_c0_lap_finish` run captured the RNG at enqueue:
`0xe136f521`, `0x00a8d61e`, `0xccfa3c7d`, `0xc6c01d4c` at ticks
3230, 3301, 3342, 3407 respectively. These yield 24886, 168, 19706 and
18112, confirming the second draw at the enqueue boundary. The nine
advances within tick 3301 still do not identify the other consumers. Emulating
the signed multiply and shifts at `0x420d11..0x420d4e` for all 32,768
possible return values gives the exact deadline offset
`40 + ((random * 120 / 32767) / 3)`, with integer division. The gate uses
`deadline < current_tick`, so the next request is one tick later than that
offset. The viewer now passes explicit profile ticks into the session and schedules
the finish requests. If no profile is supplied it assumes no record, which is
not evidence of the original saved state. Its private RNG produces event 422
at ticks 3230, 3271, 3321, 3387 and 3430 on the retained one-lap replay; the
original emits at 3230, 3301, 3342 and 3407. The first tick matches, but the
subsequent divergence is expected until the shared RNG schedule is recovered.

Static processing does confirm that `FUN_00443170` passes channel values to
the DirectSound buffer's `SetVolume`, `SetPan` and `SetFrequency` slots at
`0x443246..0x443286`. `FUN_004435f0` maps a requested volume through the
manager's 256-entry table at `+0x121c` and master byte `+0xe1c`; the channel
processor then applies the 100-entry output table at `+0xe20`. These
instructions show the parameter path, but the per-channel values and table
contents have not been traced at runtime.

The original/native event comparison for `audio_c0_destruction` matches four
requests at `(36,364)`, `(119,360)`, `(239,360)` and `(359,361)`. Glue and oil
remain exact at `(378,413)` and `(155,411)`, respectively; see the hazard
section below. These are enqueue comparisons, not proof of channel settings.

### Private mixed-output capture

The marked private PipeWire runtime exposed only `mcr_null` and its monitor;
there was no route to host playback hardware. Its monitor recorded the
original 520-tick destruction run and the native live replay as ignored WAVs
under `analysis/raw/qa-harness/audio-c0-destruction-private-mix/`. The original
trace file is 228.113 seconds because it includes recorder pre-roll and
post-roll; mixed output exceeds -55 dBFS between 34.3 and 99.1 seconds, with a
maximum 100 ms RMS of -47.2 dBFS and peak of -35.3 dBFS. The original capture
completed 520 simulation ticks in about 104 seconds. The first native live
replay also completed 520 ticks, but its pre-trim output reached full-scale
peaks and clipped. A provisional shared mixer gain of 0.02 was added; it puts
the same bounded native mix near the original's measured peak range: the trimmed run peaked at -33.6 dBFS, with maximum 100 ms RMS -38.1 dBFS. This is a
master trim estimate, not the recovered DirectSound per-channel volume curve.
Following owner feedback that interactive playback was too quiet, the default
was raised fivefold to 0.10; that new level has not been measured against the
original mix and can clip in other combinations of sounds.
Both trims are superseded: see
[race voice level](FRONTEND-AUDIO.md#race-voice-level). Native and Wine run at different wall-clock speeds, and the audio recorder is
not frame-locked to sim ticks, so no waveform-alignment or spectral-equivalence
claim is made. The exact event/tick comparisons above remain the timing
authority. Raw WAVs are local only and must not be attached to a PR.

The viewer preloads the one-shot resources and the two loop resources,
then feeds the fixed 16-voice mixer to an SDL3 stream. `--no-audio` and
`MCR_AUDIO=0` disable device initialization; `MCR_AUDIO_EVENT_LOG` can still
record events. Linear interpolation, pan and voice stealing are provisional
native policies (D-14); original voice priority, attenuation, pan and buffer
stealing are not reproduced. The private mix has no sample-aligned comparison.
SDL dummy-device and invalid-driver tests pass. A two-step viewer replay exited
successfully with the dummy driver, an invalid driver (with an `audio
unavailable` warning), and `--no-audio` with an invalid driver.

### Continuous vehicle loops

`FUN_0040c150` creates persistent records with `FUN_00443d40`: `0x16d` at
`0x40c1af..0x40c1b4` is saved in driver `+0xa74`, and `0x172` at
`0x40c1e9..0x40c1ee` in `+0xa70`. Both initialize the loop flag to 1 and are
initially stopped. `FUN_0040c280` (`0x40c41e..0x40c526`) activates the first
while the driver is alive, grounded and `+0xa00 > 5`; its volume argument is
`trunc(178.5 * clamp(+0xa00 / 30 - 0.4, 0, 1))`. The second is active while
alive and gets frequency and volume updates at `0x40c736..0x40c807`. Its RPM
state uses throttle target, speed, nominal speed, ground and booster state,
with the model-dependent `+0xaac` frequency bound. Constants and branch paths
are transcribed in `RaceAudioControls`. A negative skid gain expression (slip
between the 5-unit start gate and the 12-unit gain crossing) skips both start
and stop, retaining the previous state and gain (`0x40c489..0x40c498`).

The isolated `audio_c3_drift` capture and a native replay produced 1,134
comparable tick snapshots. Engine active state, frequency and volume byte
match for all 1,134 ticks; skid active state matches for all 1,134 ticks, and
its volume and nominal 22,050 Hz frequency match on all 595 active ticks.
The report is `analysis/raw/qa-harness/audio-c3-native/loop-comparison.json`.
From the repository root, with the local canonical media mounted:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/audio_c3_drift.json --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/audio-c3-drift
MCR_AUDIO=0 MCR_AUDIO_LOOP_LOG=analysis/raw/qa-harness/audio-c3-native/native-loops.csv \
  SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 build/dev/mcr_race_viewer \
  --dat extracted/asphalt-duell/datfile.dat --drive --course 3 --model 7 --variant 8 \
  --original-drive-replay analysis/raw/qa-harness/audio-c3-drift/original_replay.mcrtrace \
  --size 640 460
python3 analysis/scripts/compare_mcr_audio_loops.py \
  analysis/raw/qa-harness/audio-c3-drift/qa-io/audio_loops.txt \
  analysis/raw/qa-harness/audio-c3-native/native-loops.csv \
  --out analysis/raw/qa-harness/audio-c3-native/loop-comparison.json
```

This is queue-level evidence for one course/model and does not prove
DirectSound playback, pan, mixer parity or unobserved x87 edge cases.

### Hazard sound keys

The descriptor initializer `FUN_0040f060` builds 32-byte records and copies
them in order into the object manager at `0x40f4f4..0x40f504`. Descriptor 6
contains kind 10 and sound key `0x19b` (stack writes `0x40f23e..0x40f27a`);
descriptor 7 contains kind 11 and key `0x19d` (`0x40f245` and `0x40f273`),
and descriptor 12 contains kind 13 and key `0x19b`
(`0x40f410..0x40f448`). `FUN_0040fcd0` selects the sound-key field at
`0x41001c..0x41002f` and enqueues it at `0x4100ef..0x4100f5`. The type-0
oil/recovery handler takes that path when its previous recovery timer is zero;
type-1 glue does so when the previous glue flag is clear; type-5 spin does so
on its first active tick. These mappings follow the known type-to-descriptor
setup in [race lifecycle evidence](MCR-10-RACE-LIFECYCLE.md). The isolated
`audio_c23_glue` capture observes glue event 413 at tick 378 and a collision
event 368 at tick 507. The native replay logs the same two events at the same
ticks; the original countdown occurs while that scenario's simulation tick is
frozen at zero and is not included in this comparison. The separate
`audio_c23_oil` capture observes oil event 411 at tick 155, and the native
replay logs the same event at tick 155. Spin timing remains unverified. The
native one-shots use the
same resource keys and reconstructed previous-state gates, but default gain
and spatial handling remain approximate.

Both hazard comparisons can be reproduced with the tracked scenario and an
isolated original capture, then a native replay. Substitute `glue` for `oil`
in both paths for the glue route:

```sh
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/audio_c23_oil.json --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/audio-c23-oil
MCR_AUDIO=0 MCR_AUDIO_EVENT_LOG=/tmp/mcr-audio-oil.csv \
  SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 build/dev/mcr_race_viewer \
  --dat extracted/asphalt-duell/datfile.dat --drive --course 23 --model 2 --variant 8 \
  --original-drive-replay analysis/raw/qa-harness/audio-c23-oil/original_replay.mcrtrace \
  --size 640 460
```

### Course-4 booster trace

The tracked `audio_c4_booster` scenario completed 1,398 simulation ticks.
The telemetry reports the push counter active from tick 704 through 852.
The 42 direct enqueue sites recorded no separate one-shot during that span;
the only post-countdown requests were barrier event 368 at ticks 979 and 1210,
which native reproduces exactly. This does not exclude indirect calls or
audible effects outside the traced queue. The existing engine loop controls
match all 1,398 captured tick snapshots, including the booster span. Initially
skid activity differed on five landing ticks because native cleared slip
during flight. The original stores slip at `0x4092d7..0x4092e9` before
the grounded-only friction gate at `0x40934a..0x409350`. The denominator
uses `+0x860`, set by `0x4087f8`, `0x408819` or `0x408871` according to
recovery, spin and surface traction. Reconstructing the airborne slip and
its denominator yields matching skid active state across all 1,398 ticks;
all 672 jointly active skid volume and frequency samples match. The native
friction response retains its prior surface/airborne threshold and is not
claimed equivalent by this audio comparison. Reports are retained under ignored
`analysis/raw/qa-harness/audio-c4-booster-native/`. This is queue-state
evidence, not proof of audible equivalence.

### Respawn audio boundary

In the 520-tick `audio_c0_destruction` run, telemetry shows the destroyed
driver becoming active again at tick 478, with health restored to 80. The
42 direct enqueue hooks record no request at that tick or afterwards through
tick 519; the prior requests are destruction at 36, countdown at 119 and
239, and green at 359. Native records the same four requests. Static inspection
of `FUN_0040ab00` (RVA `0xab00`, body `0x40ab00..0x40aee4`) finds no direct
call to `FUN_00443e10`; its other calls have not been exhaustively proven
silent. This bounds the absence of a separate enqueue on this scenario, not
all respawn modes or audible device behavior.

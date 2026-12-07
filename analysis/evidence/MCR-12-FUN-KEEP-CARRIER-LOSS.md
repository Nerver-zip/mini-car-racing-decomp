---
title: "MCR-12 Keep carrier loss, replacement and respawn"
summary: "Prepared and target-guided natural world-41 traces observe Keep carrier loss, next-update objective replacement, one sampled replacement RNG/XYZ match, and the 120-update vehicle respawn."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Keep carrier loss, replacement and respawn

- Investigation dates: 2026-12-03 and 2026-12-04 local time (runner IDs are UTC).
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim DLL SHA-256: `d0d876f2a030d952a28ef32a9cedc29d0ec57f70ad863e319c6261cf0da05083`.
- Relevant instruction ranges in the pinned executable: carrier-effect test at
  VA `0x4079da..0x407a0c` (RVA `0x79da..0x7a0c`); coordinator consumes the
  replacement request and places a new objective at VA `0x4209b9..0x4209d4`
  (RVA `0x209b9..0x209d4`). The existing [static Fun rules note](FUN-MODE-RULE-STATIC.md)
  records these paths.
- Classification: one prepared and one target-guided natural original
  world-41 Keep loss were processed by the original destruction and coordinator
  paths. The natural run observes next-update carrier clearing and objective
  replacement, then an active vehicle with full health 120 updates after the
  first inactive sample. It does not establish all damage causes, respawn
  positions, or other worlds.

REA CLI analysis of `FUN_00407950` (RVA `0x7950`) against the pinned hash
completed with Ghidra 12.2 using `TMPDIR=/var/tmp`; evidence ID
`ev_3d8a32d698f5a6f35c5183da85bb236be9a45594a2e99cbe312abdc9ad99815a`.
The retained local JSON is `analysis/raw/rea/mcr12-loss-effect-407950.json`.
The pseudocode is a hypothesis, corroborated here by the instruction range
`0x4079da..0x407a0c` and the runtime rows below; it is not runtime evidence.
Reproduce the static analysis with:

```sh
TMPDIR=/var/tmp rea function /absolute/path/to/AsphaltDuell.exe 0x00407950 --provider ghidra --format json
```

## Question

After Keep awards its first periodic point, does the original process a
carrier's destruction, clear ownership, and replace the objective without
reversing the earned score?

## Original runtime observations

Isolated run `20261204T020742Z-2589387` entered Keep variant 2 on world 41 with
one participant. The profile selected a one-minute limit and zero score limit.
No network or opponent was present. `FUN_PREPARE_PICKUP=1` moved player 0 to the
originally generated objective immediately before coordinator tick 500. It did
not write score, carrier, or objective state. The original update then
processed contact and produced carrier 0, score 1, and counter 239 at tick 500.

The original Keep coordinator awarded score 2 at tick 740 after the periodic
counter reached zero at tick 739. Carrier 0 remained active with health 60 at
tick 740. The research shim then wrote only player 0 health `-1` before the
next original update. At tick 741, the post-update trace showed health `-1`,
active field `+0x795` equal to 0, carrier still 0, and coordinator byte
`+0x3b708` equal to 1. At tick 742, the original coordinator had cleared the
carrier to `0xffffffff`, reset `+0x3b708` to 0, and moved the objective from
`(-2.8125, 3.75, 0)` to `(3.28125, -3.75, 0)`. The player score remained 2.
Remaining time was 6,816; no match limit or result transition occurred.

The ordered rows confirm that the original destruction path requests loss and
the coordinator clears ownership and places a replacement on the following
update. Static references support the path; the trace observes this one
prepared execution.

Run `20261204T033223Z-2684979` entered variant-2 Keep on world 41 with one
participant, a 7,200-tick time limit, score limit 0, and initial objective
`(0.46875, 5.15625, 0)`. The target-guided controller read the objective and
vehicle telemetry and sent steering/throttle input only. It did not write car
pose, objective, carrier, score, health, or timer. It repeatedly drove toward
course boundaries; health declined during the route and the original vehicle
lifecycle transitioned the car inactive after health crossed below zero. This
was instrumented, virtual-clocked driving, not unaided play or a full
vehicle-physics comparison.

The post-update lifecycle trace has 4,505 rows, coordinator ticks 0–4,504.
Pickup occurs at tick 1,002 and the carrier earns thirteen periodic awards,
reaching score 14 at tick 4,134. At tick 4,367 health changes from 3 to -5,
the active byte `+0x795` clears, and request byte `+0x3b708` becomes 1 while
carrier 0 is still present. At tick 4,368 the coordinator clears the carrier
to `-1`, resets the request byte, and replaces the objective at
`(0.46875, 2.34375, 0)`. Score remains 14. At tick 4,487, exactly 120 updates
after the first inactive row, health returns to 60 and the active byte is set.
The carrier remains `-1`, the replacement objective remains present, and the
match has neither expired nor reached its score limit. Health changes again
from -5 to -7 at tick 4,369 while inactive; the cause of that additional
change is not isolated.

The lifecycle trace writer stores a dword starting at car+`0x795`, while the
active field itself is a byte; the active value above is its least-significant
byte. Damage was applied through the naturally driven boundary route, but the
individual collision/hazard damage caller and amount sequence were not
instrumented. The original evidence therefore establishes one natural
carrier-death/loss/respawn sequence, not general damage or destruction parity.

The same run's 23-word `fun_state.bin` records the source at vehicle `+0xa0c`.
At tick 1,203 it is -1 with health 60; at tick 1,204 it is participant 0 with
health 51. It remains 0 at tick 4,367 when health reaches -5, and is -1 again
at tick 4,487 when the car respawns with health 60. This independently
observes self-attribution and its reset during this target-guided route. The
snapshot does not identify the writer of either damage event or record the
destruction matrix, so it cannot establish a specific environmental caller or
a Deathmatch result. The associated controller only supplied steering and
throttle; the captured fields were not prepared.

The natural run's state snapshot at tick 4,367 records global RNG state
`0x224b194a` and call counter 78; at tick 4,368 these are
`0xd7dafae5` and 79. Applying the documented 32-bit recurrence once to the
pre-state returns `22490` and produces the recorded post-state. Scaling that
word by the captured world-41 count of 509 yields candidate index 349. The
ordered native candidate at index 349 is face 340, grid `(33,37)`, XYZ
`(0.46875, 2.34375, 0)`, equal to the original coordinator snapshot. The car's
tick-4,368 telemetry position is `(-1.338206219, 1.441034819, 0)`, so that
candidate is outside the native 2-unit proximity radius.

This natural run did not enable the per-call-site RNG trace. It observes one
global generator transition during the update that clears the carrier and
replaces the flag; identifying that draw as the placement call is an inference
supported by the recovered static coordinator path and the selected candidate
matching the published XYZ. The canonical-asset regression replays the captured
pre-state and pose through native `FunFlagWorld`, then compares the draw,
post-state, candidate record, published XYZ, carrier clear and score
preservation. It does not replay the original driving or damage sequence.

## Natural respawn position sample

The same target-guided world-41 run's v2 `telemetry.bin` (SHA-256
`b033a0b9bbbaec13605b418f4103f77219df65863b5e6dfd33d6ebbe4571485a`)
records vehicle `+0xb64` as face 6. At tick 4486, the car is inactive,
health -7, XYZ `(-1.3385523914709043, 1.4387597289789884, 0)`; at tick
4487 it is active, health 60, face 6, and XYZ
`(-1.3385523914709043, 1.4387597289789884, 0.1997916696386205)`.
The XY is unchanged across these samples. The snapshot is post-update, so
its Z already includes the physics step and is not the activation helper's
raw lift. Earlier during inactivity, XY changed from tick 4367 to 4368. The native
previously froze that motion; the prepared barrier replay below now compares
the sampled inactive interval through the first post-activation update.

The coordinator calls `FUN_00409650` (RVA `0x9650`) for each participant
at `0x420344` without an active-car guard. The barrier routine has no
`+0x795` read in its `0x409650..0x409ee0` body and can update XY at
`0x409b9f..0x409ba5` and apply damage at `0x409d15`. In contrast,
`FUN_0040a0a0` checks `+0x795` at `0x40a0aa..0x40a0b6` and returns for an
inactive car. Native Fun now calls the extracted barrier pass when inactive,
using retained wheel-anchor positions; it still skips vehicle dynamics and
ground contact. Its active-car path uses the same extracted code.

A canonical world-41 asset fixture initializes native state from the original
tick 4367: XY `(-1.3378244014159721, 1.4435441673772615)`, planar velocity
`(0.21457532048225403, -0.9938141107559204)`, health -5 and recorded nominal
speed `2.2477452754974365`. It replays the inactive barrier pass and lifecycle
timer through tick 4486. Native XY and planar velocity agree within `1e-6`
and health agrees exactly at each of those 119 sampled updates. Original
records from ticks 4387–4486 have identical XY, velocity and health; native
also ceases correction at tick 4388. The previous native double-precision input
continued to bounce with a first velocity divergence of approximately 0.00257
at tick 4388. Pinned x86 stores the double XY and forward components to
float32 at `0x409697..0x4096c3` before the barrier test; native now applies
that narrowing in its inactive pass. The active path is unchanged, and the
remaining x87 intermediate-rounding behavior is not fully reconstructed.

REA/Ghidra 12.2 analyzed the pinned `FUN_00409650` as evidence
`ev_643df9408dd77bb17d9abbce6731f51cbdae2b58db69089018ee54193470685a`;
the local ignored record is `analysis/raw/rea/mcr12-inactive-barrier-409650.json`.
The pseudocode is a hypothesis; the float stores above were verified directly
against x86 and the sampled results against the separate runtime trace.

The fixture then activates the car and runs one neutral native physics step.
At tick 4487, XY, Z, yaw and pitch agree within `1e-6`, and health is 60 in
both. Original wheel anchors and the called edge were not recorded; the
fixture prepares coincident anchors at the starting pose, which select
candidates sufficient for this replay. The result strongly supports, but does
not directly trace, the barrier explanation. It is a prepared-state replay,
not a full comparison of every vehicle field, the earlier driving/destruction,
or rendering and sound. Other surfaces, inputs, participants and respawn
branches remain unverified.

On the pinned executable, `FUN_0040ab00` (RVA `0xab00`) reaches the
in-place branch at `0x40acd1..0x40acd7` only when `+0xaf8` is null and
`+0xb64` is nonnegative. It adds the double constant at `0x45c4d0` at
`0x40ada4..0x40adca`; that value is `0.20000000298023224`. The trace does
not expose `+0xaf8` or the intermediate pre-physics activation state, so it
does not independently prove which branch produced the observed XY.

REA/Ghidra 12.2 independently analyzed the activation function on the
same executable (`TMPDIR=/var/tmp`, evidence ID
`ev_a8f6e8c8774b6b302428c28afea0aa9f7d3a2dfc73443fa043c5d213fc087f64`;
local ignored JSON `analysis/raw/rea/mcr12-respawn-40ab00.json`). Its
pseudocode is a hypothesis; the branch and constant above are checked against
the x86 instructions, and the telemetry is separate runtime evidence.

A native unit fixture starts from the observed tick-4486 position and face,
with a prepared one-update timer and health, and checks that activation
preserves XY and restores health. It checks the lift against the pinned
instruction, not against the post-physics original Z. The fixture uses a
synthetic course and does not compare the full route, orientation, velocity,
post-activation physics or other face branches.

## Native implementation and test

`FunFlagWorld` now models the carrier-effect request separately from the
coordinator's loss handling: it retains an inactive carrier for the request
update, then clears ownership and replaces the objective on the next update.
The native regression reproduces the prepared original rows 740–742: carrier
0 / score 2 / counter 240, then inactive carrier 0 / score 2 / counter 239,
then no carrier / score 2 / counter 238 with a replacement. Its fixture
prepares the prior state and inactive flag; it does not reproduce the original
vehicle trajectory or damage cause. Earlier native behavior cleared the
established carrier one update too early despite the original traces above.

The canonical-asset test replays the natural world-41 replacement from the
observed RNG pre-state and car pose, after staging the loss request; it matches
the single draw, index 349, XYZ and preserved score. This is one bounded
replacement comparison, not parity for all placements. `FunVehicleLifecycle`
separately checks a 120-update respawn; full respawn pose, carrier-effect
allocation failures, other loss causes and multiplayer cases remain open.

## Preparation, provenance, and limitations

The run used `FUN_PREPARE_PICKUP=1` to prepare car XYZ and
`FUN_PREPARE_KEEP_CARRIER_DESTRUCTION=1` to prepare health after score 2. The
original game generated the objective, executed contact, awarded both points,
processed health and active state, set the carrier-loss request, cleared the
carrier, and selected the replacement position. Do not call this a natural
pickup or natural destruction.

The compact trace is retained locally under the ignored directory
`analysis/raw/qa-harness/fun-keep-carrier-loss-probe-20261204/qa-io/`:

- `fun_lifecycle.bin`: 801 rows, 60,876 bytes, SHA-256
  `75df0a562317d4918daa50c156fc03be076387b976b9d29819fb703813083622`.
- `fun_state.bin`: SHA-256
  `5d87c0c427c99b5c2db06f98e20b47066e21e2c49dfe357e5483c14f709a8801`.
- `telemetry.bin`: SHA-256
  `a621dd62ffde174668c616cd6f434c23d5e4207a9921e0fb53c9a9917850703d`.
- `shim.log`: SHA-256
  `440dbd93b94827a7424dd5b4281c1e2d85f3ab0d09d5bcd3fb8a35d3044caf79`.
- Interactive configuration SHA-256:
  `57b41585bc7d85b027c950a69e9057c21656ebb538f280f95b4e6a1d0535cba3`.
- Synthetic profile fixture SHA-256:
  `17f794f9752f355c955e28941685acc766ac6734e66a40936f684e8d4e5cd82c`.
- The profile was restored byte-for-byte; before and after SHA-256 was
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
- The runner reports its Xvfb isolation smoke passed and its entrypoint exited
  with status 0. No host display was used.

The natural run was driven by
`analysis/raw/qa-harness/fun-natural-keep-death-20261204/drive_to_keep_death.py`.
Its compact trace is retained under the ignored directory
`analysis/raw/qa-harness/fun-natural-keep-death-20261204/interactive-keep-death-run-5/qa-io/`:

- `config.txt`, 162 bytes, SHA-256
  `0aa649c94807c4c62f992793fe1570d621518ea5bd0cd999898a45f296103491`.
- `fun_lifecycle.bin`, 4,505 rows / 342,380 bytes, SHA-256
  `f2c5a31ff4c9c7521fd177f23c5ee10ab3e05a64433b836a0c2fcdd5cf31646d`.
- `fun_state.bin`, 414,460 bytes, SHA-256
  `b1c326d08adba62ca25ca41d41af821f3127a19f0da872c25b80b03ca16a1011`.
- `telemetry.bin`, 2,306,560 bytes, SHA-256
  `b033a0b9bbbaec13605b418f4103f77219df65863b5e6dfd33d6ebbe4571485a`.
- `shim.log`, 219 bytes, SHA-256
  `f9d15ed8f86ae639ab053d4be60c397a57b0cc260eea6ba88099777e34154d1f`.
- QA shim DLL SHA-256:
  `d0d876f2a030d952a28ef32a9cedc29d0ec57f70ad863e319c6261cf0da05083`.
- Synthetic profile fixture SHA-256:
  `17f794f9752f355c955e28941685acc766ac6734e66a40936f684e8d4e5cd82c`.
- Installed profile before and after both hash to
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
- The isolated Xvfb smoke passed, the repository/mounted executable and DAT
  hashes matched, and the Wine entrypoint exited with status 0. No host display
  was used. No preparation or injection line appears in the shim log.
- Diagnostic PPM frame directories were removed after compact trace
  verification; the lifecycle, state, telemetry and configuration traces
  remain locally.

Reproduce in the local canonical-asset environment with:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/raw/qa-harness/fun-keep-carrier-loss-probe-20261204/probe_keep_carrier_loss.py
```

The probe script and raw traces use ignored local files; the checked-in
evidence records the shim options, row schema, hashes, state transitions and
limits. Reproduce the target-guided natural run in the canonical-asset
environment with:

```sh
python3 analysis/raw/qa-harness/fun-natural-keep-death-20261204/drive_to_keep_death.py
```

The route uses a randomized objective and bounded wall-targeted inputs, so a
new invocation is a fresh interaction and need not reproduce these exact tick
values. The prepared and natural replacement coordinates are individual samples. The
natural world-41 sample matches natively when replayed from the captured
pre-loss RNG state; the original run did not capture the placement call site.
Weapon attribution, damage-caller details, later Keep awards, score-limit
termination, other loss conditions, respawn-position parity, other worlds,
and complete RNG consumption across repeated placements remain unverified.

## REA / static analysis

No new REA or Ghidra session was needed for this bounded run. The static
instruction ranges above were already recorded against the hash-pinned binary
in `FUN-MODE-RULE-STATIC.md`; the prepared and natural runs observe their
runtime effect and do not infer behavior from pseudocode alone.

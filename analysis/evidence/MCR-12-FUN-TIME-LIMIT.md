---
title: "MCR-12 Fun timer: natural and prepared expiry"
summary: "Hash-pinned original CTF traces confirm the green-stage start and natural one-minute expiry, including a one-player Results screen; a prepared branch probe is also retained."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - timer
---

# MCR-12: Fun timer, natural and prepared expiry

- Investigation date: 2026-12-03.
- Exact edition: canonical Asphalt Duell mounted read-only at `/mnt/asphalt`.
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`.
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- QA shim SHA-256: `dec5e29e8e377d2fe0a6ae81e66d991d8a05dc829b2569b56836e1eec4d3b36e`.
- Relevant function RVAs: `FUN_004201b0` (`0x201b0`),
  `FUN_0041efe0` (`0x1efe0`), and `FUN_00421320` (`0x21320`).
- Classification: observed timer origin, natural one-minute expiry and the
  one-player Results screen; the prepared completion branch is separately
  recorded. Multi-participant ties, the exact final runout-to-zero update,
  pause/resume and multi-participant result handling remain unverified. A later
  prepared-expiry run covers the one-player timed result's `Ok` route below.

## Question

When does the original Fun minute timer start, and what state and visible route
follow when the signed remaining-time value becomes negative?

## Observations

Run `20261203T213431Z-2213025` used a temporary one-player profile (`Alpha`,
driver slot 0) and entered Capture the Flag on world 41. The Fun options capture
at 76 seconds shows **Minutes** selected with value **1**. The original trace
reports race type 2, course 41, one participant, minute variant 1, configured
duration 7,200, and zero score limit. The checked-in screenshot, trace and
profile backup remain under ignored `analysis/raw/` paths.

`fun_state.bin` contains 1,099 post-update records of 23 little-endian
32-bit words. The countdown and timer fields show:

| Coordinator tick | Countdown stage | Configured ticks | Remaining ticks | Finished count |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 0 | 7,200 | 7,200 | 0 |
| 119 | 1 | 7,200 | 7,200 | 0 |
| 239 | 2 | 7,200 | 7,200 | 0 |
| 358 | 2 | 7,200 | 7,200 | 0 |
| 359 | 3 | 7,200 | 7,199 | 0 |
| 360 | 3 | 7,200 | 7,198 | 0 |
| 498 | 4 | 7,200 | 7,060 | 0 |

Thus the original reaches green and decrements the timer in the update recorded
at coordinator tick 359. The native `FunModeSession` counter is one-based; its
360th update reaches the same state.

Run `20261203T220043Z-2251691` repeated the one-player CTF setup without
`FUN_PREPARE_TIME_EXPIRY`. The config selected batch capture with an 8,200-tick
bound and enabled only the read-only Fun traces. The 76-second options capture
at `analysis/raw/runtime-traces/mcr03/followup/20261203T220043Z-2251691/picker-76s.ppm`
again shows **Minutes 1**. The 23-word state trace contains 8,159 updates,
coordinator ticks 0 through 8,158. The seven-word finish trace contains 7,660
updates from tick 499 through 8,158. Its terminal samples are:

| Coordinator tick | Finished count | Finish timer | Remaining ticks | Observation |
| ---: | ---: | ---: | ---: | --- |
| 7,558 | 0 | 600 | 0 | Timer reaches zero; no participant finished yet. |
| 7,559 | 0 | 600 | -1 | First naturally negative remaining-time value. |
| 7,560 | 1 | 599 | -2 | Participant finish count advances; runout has decremented once. |
| 8,158 | 1 | 1 | -600 | Last trace row while still inside the active race hook. |

No timer state was injected in this run. The captured `screen.png` at 380
seconds shows the original **Race results** panel, `1.race`, rank 1, `Alpha`,
0 points and an `Ok` button. A capture at 240 seconds still shows the race
scene. The later result capture establishes the one-player natural-timeout
presentation despite the earlier black capture from the prepared run; it does
not identify the cause of that black frame or prove the later `Ok` route. The
bounded game process reached its 410-second timeout while waiting on the
results screen (runner status 124). The profile was restored byte-for-byte;
pre-run and post-run SHA-256 are both
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.

The native session uses a one-based update counter. Its natural one-minute
terminal maps to update 7,560 for the original tick 7,559 (`remaining=-1`),
then update 7,561 for original tick 7,560 (first finished participant and
runout 599). A focused test now checks this timer state and the complete
600-update native result runout. It does not compare native and original
rendered result frames.

For the prepared-expiry probe, `FUN_PREPARE_TIME_EXPIRY=1` set only
`+0x414bc` to zero immediately before the original update at coordinator tick
499. `shim.log` records the preparation. The real update then produced
remaining time `-1` at tick 499. The next recorded update at tick 500 had
finished count 1 and finish timer `+0x41014` equal to 599. `fun_finish_trace.bin`
contains 600 seven-word records from tick 499 through tick 1098; the finish
timer falls from 600 to 1 while the participant remains at zero points. The
trace does not include the later zero transition.

The isolated screenshot `picker-130s.ppm` shows the original **Race results**
panel for `Alpha`: rank 1, 0 points, with an `Ok` button. The 140-second
capture is black and is not used to infer a subsequent screen or exit route.
The game run reached its planned 160-second bound (Wine status 124). The
original profile was restored byte-for-byte: pre-run and post-run SHA-256 were
both `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
Repository and mounted executable/DAT hashes matched before and after.

## Instruction evidence and interpretation

### Prepared timed result return

Isolated run `20261205T205656Z-585540` used the same one-player CTF route and
`FUN_PREPARE_TIME_EXPIRY=1`; it set the remaining time to zero before tick 499,
so this is a prepared expiry rather than a natural one-minute race. The
original displayed Race results with Alpha, rank 1 and 0 points at 130 seconds.
A click on `Ok` at 155 seconds led to Overall Rating with Alpha and 0 points
at 165 seconds; a second `Ok` at 175 seconds led to the Fun tracks selector at
185 seconds. The bounded run timed out at 200 seconds while on the selector
(Wine status 124); its private profile was restored with identical pre/post
SHA-256 `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
The isolation smoke passed, and mounted and repository executable/DAT hashes
matched after the run. Screenshots and finish trace remain under ignored
`analysis/raw/runtime-traces/mcr03/followup/20261205T205656Z-585540/` and
`analysis/raw/qa-harness/mcr12-timed-return/qa-io/` respectively. Screenshot
SHA-256 values for 130, 165 and 185 seconds are
`86433301502ea6197013075dfdd7c48bb3ba013da96e7d1fc750a521eb2c1e26`,
`8201a26c92979b297570c962f7c469f703a5c0d103bad32c7ad2c93c4d058763`, and
`5cea4f7251eaf6a4858ec22856fc0a8bbfb08ecc78b498ae6fd10ae69c19d89f`;
the finish-trace SHA-256 is
`b7e583259c784f6d49108e921b38228d5bb9c8a1dc14b919bf7445416b335d19`;
the shim SHA-256 is
`37a4882c99bd2667728b35fd342068a28898f765b52c1dbb637779c3424cbf4b`.

The native integration smoke below runs a complete one-minute CTF timer with
one synthetic-profile driver and neutral inputs, then checks the zero score
and clicks through the same three screens. It passed and captured the first
two native panels under `analysis/raw/qa-harness/mcr12-timed-return/native/`.
This compares the visible route and values for one participant, not the
original driving trajectory, multi-player ranking, or pixel equivalence.

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py \
  --mode capture --timed-finish-fixture --track-count 1 --timeout 180 \
  --capture-output analysis/raw/qa-harness/mcr12-timed-return/native
```

All addresses below are from the pinned executable listed above; the RVA is
the VA minus image base `0x400000`.

- `FUN_0041efe0` increments the coordinator tick and active-race tick at
  `0x41f369..0x41f372`, then calls `FUN_00421320` at `0x41f378`.
- `FUN_004201b0` checks configured time `+0x414b8` and active-race tick
  `+0x41060`, then decrements remaining time `+0x414bc` at `0x420bbf..0x420bd7`.
- In `FUN_00421320`, the time branch begins at `0x42142b`; it compares signed
  `+0x414bc` with zero at `0x4214b4` and continues when the value is
  nonnegative (`jge 0x42150f`). A negative value enters the participant finish
  writes, including the finished count at `+0x41058` (`0x4214bc..0x42150d`).
- After the result state is prepared, the routine decrements
  `+0x41014` at `0x42151f..0x42152c` and returns when it reaches zero.

The prepared runtime values (`0xffffffff` at tick 499, then finished count 1
at tick 500) agree with this signed branch. That agreement is evidence for the
prepared path, not proof of the natural terminal tick or of tie/ranking rules.

## Reproduction

The QA configuration was one key per line:

```text
MODE=batch
FUN_TRACE=1
FUN_FINISH_TRACE=1
FUN_PREPARE_TIME_EXPIRY=1
ALLOW_FALSE_START=1
MAX_SIM_TICKS=1600
MAX_TOTAL_STEPS=3000
EXIT_ON_DONE=0
```

The natural run used:

```text
MODE=batch
FUN_TRACE=1
FUN_FINISH_TRACE=1
ALLOW_FALSE_START=1
MAX_SIM_TICKS=8200
MAX_TOTAL_STEPS=16000
EXIT_ON_DONE=0
```

Its config and trace files remain under
`analysis/raw/qa-harness/fun-minute-natural-expiry-20261203T215143Z/`;
the result capture is
`analysis/raw/runtime-traces/mcr03/followup/20261203T220043Z-2251691/screen.png`.
The natural-run config SHA-256 is
`1b7adf02a0cdbf3751a6c7459c55b7fb28c6c33929a8d1c371d4f480406bd5e4`, the
state trace SHA-256 is
`41d888ed90107a743c7edf4f826bc8ca45d24873b48a318ece9c766c5c01653f`, the
finish trace SHA-256 is
`1447b0bb05749ea9d862ce8287b1c85942e5387265ccec0444bdc8942027630f`, and the
result screenshot SHA-256 is
`6659cff367f262de3ed32ee2638a2bdfd90aa795754912957856be4fe07e88a1`.

The natural run's `profile-before.ini` backup and generated `profile-fixture.ini`
are in that QA directory. The fixture uses the same `seeded_profile` helper
described below; the source profile SHA-256 was checked before and after the
run. Reproduce the bounded session after installing that fixture under the
runner's profile path. The run was protected by a shell `EXIT`/signal trap
which restored the backup:

```sh
MCR03_CAPTURE_SCREEN=1 \
MCR03_CAPTURE_DELAY_SECONDS=380 \
MCR03_TIMEOUT_SECONDS=410 \
bash analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/fun-minute-natural-expiry-20261203T215143Z/run-config.txt \
  --qa-io-dir analysis/raw/qa-harness/fun-minute-natural-expiry-20261203T215143Z \
  --capture-at 76 --capture-at 240 \
  --click-after 35 320 240 \
  --click-after 48 80 154 \
  --click-after 61 80 398 \
  --click-after 66 531 411 \
  --click-after 68 444 449 \
  --click-after 72 199 225 \
  --click-after 74 430 212 \
  --click-after 77 320 126 \
  --click-after 78 245 299 \
  --click-after 83 439 432 \
  --click-after 88 55 440 \
  --click-after 93 443 449 \
  /mnt/asphalt
```

The natural profile backup SHA-256 is
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`. The
synthetic fixture is preserved alongside it. The earlier prepared-run profile backup is
`analysis/raw/qa-harness/fun-minute-prepared-expiry-20261203T213423Z/profile-before.ini`.
It was temporarily replaced with the one-driver fixture generated by
`analysis/scripts/mcr-frontend-scenario.py::seeded_profile`, then restored
under a shell `EXIT`/signal trap.

```sh
MCR03_CAPTURE_SCREEN=1 \
MCR03_CAPTURE_DELAY_SECONDS=150 \
MCR03_TIMEOUT_SECONDS=160 \
bash analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/fun-minute-prepared-expiry-20261203T213423Z.config.txt \
  --qa-io-dir analysis/raw/qa-harness/fun-minute-prepared-expiry-20261203T213423Z \
  --capture-at 76 --capture-at 130 --capture-at 140 \
  --click-after 35 320 240 \
  --click-after 48 80 154 \
  --click-after 61 80 398 \
  --click-after 66 531 411 \
  --click-after 68 444 449 \
  --click-after 72 199 225 \
  --click-after 74 430 212 \
  --click-after 77 320 126 \
  --click-after 78 245 299 \
  --click-after 83 439 432 \
  --click-after 88 55 440 \
  --click-after 93 443 449 \
  /mnt/asphalt
```

## Unverified

- The trace stops at finish timer 1; it does not capture the following
  zero-valued update or identify the exact coordinator tick at which the game
  leaves the active-race hook.
- No multi-participant timer result was observed, so tie declaration, ranking
  of equal scores, and arbitrary-winner behavior remain unknown.
- The natural result screenshot proves the Results panel is reached for this
  one-player zero-score CTF case. The complete `Ok` route was observed only
  after a prepared expiry; natural-timeout confirmation clicks, pause and quit
  behavior remain open.

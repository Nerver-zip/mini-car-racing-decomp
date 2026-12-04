---
title: "MCR-12 prepared Keep carrier loss and replacement"
summary: "A bounded world-41 original trace observes Keep carrier destruction, the coordinator clearing carrier state, and objective relocation after a prepared pickup and health loss."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - keep-the-flag
  - runtime
---

# MCR-12: Prepared Keep carrier loss and replacement

- Investigation date: 2026-12-03 local time (the runner ID is UTC).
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
- Classification: one state-prepared original world-41 Keep loss was
  processed by the original destruction and coordinator paths. This does not
  establish naturally delivered destruction or respawn behavior.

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

## Native implementation and test

`FunFlagWorld::update` already routes an inactive carrier through
`FunModeSession::flag_lost()`, clears the carried objective and places a new
one. `tests/fun_flag_world_test.cpp` now checks this specifically in Keep after
three natural-sample periodic awards: ownership clears, an objective is
available, and score remains unchanged. This is a portable logic regression;
it does not compare the native random replacement coordinate against the
original coordinate.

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

Reproduce in the local canonical-asset environment with:

```sh
python3 analysis/qa_harness/build_shim.py
python3 analysis/raw/qa-harness/fun-keep-carrier-loss-probe-20261204/probe_keep_carrier_loss.py
```

The probe script and raw traces use ignored local files; the checked-in
evidence records the shim options, row schema, hashes, state transitions and
limits. The world-41 replacement coordinate is one sample. Natural vehicle
death, weapon attribution, respawn timing, later Keep awards, score-limit
termination, other loss conditions, and other worlds remain unverified.

## REA / static analysis

No new REA or Ghidra session was needed for this bounded run. The static
instruction ranges above were already recorded against the hash-pinned binary
in `FUN-MODE-RULE-STATIC.md`; the new work observes their runtime effect and
does not infer behavior from pseudocode alone.

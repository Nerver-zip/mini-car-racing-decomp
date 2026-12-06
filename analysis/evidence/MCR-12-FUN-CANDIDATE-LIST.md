---
title: "MCR-12 Fun objective candidate lists, worlds 41-51"
summary: "Original Capture runs match ordered compact objective records on all worlds; a world-42 trace matches the seeded pickup and first-flag sequence."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - objectives
---

# Evidence: Fun objective candidate lists on worlds 41-51

- Investigation date: 2026-12-04
- Exact game edition: Asphalt Duell, local hash-pinned reference
- Tools: repository Wine/Xvfb runner, existing QA shim call-site hooks, and the canonical-DAT asset test; no new REA output was required for this bounded comparison
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- QA shim SHA-256: `297bb06093e3a03558a33f09e330d2caea676462fe567ec5d115905cee52c96a`
- Relevant VAs / RVAs: builder call `0x00422d6e` / `0x22d6e`; target `FUN_0044d300` `0x0044d300` / `0x4d300`; course object at coordinator `+0x44c0`; output count/pointer at course `+0x3f74/+0x3f78`
- Classification: original compact output observed once in CTF on each world; complete native record lists match by count and digest; one world-42 CTF startup matches through the first flag placement

## Question

Does the native objective-candidate builder produce the original's ordered compact
record list on every Fun world?

## Capture method

The optional `FUN_CANDIDATE_TRACE=1` hook at the verified builder callsite
invoked the original `FUN_0044d300` and wrote its resulting records. The hook
logged `INFO FUN_CANDIDATE_TRACE captured ordered objective candidates`; each
race-entry snapshot also recorded the selected `COURSE_ID`. These were bounded
Capture the Flag sessions on the canonical executable and DAT, with no race
state injection. The isolated Xvfb smoke passed, inputs were sent only to that
private display, and the media mount was read-only.

Each file starts with `FNC1` and a `u32` count. Every record is four bytes:
little-endian face index `u16`, grid X `u8`, grid Y `u8`. The table reports the
count, FNV-1a 64-bit digest of the ordered record payload, and SHA-256 of the
complete header and payload. Local original records remain under ignored paths
`analysis/raw/qa-harness/fun-candidate-worldNN/original/fun_candidates.bin`.

| World | Original run | Records | Payload FNV-1a64 | Complete FNC1 SHA-256 |
|---:|---|---:|---|---|
| 41 | `20261204T045140Z-2768890` | 509 | `253e444db1d50def` | `91a02c9b6f78bb95e365021a50ca4aa6d563f82e22bc24c49d227d2cbb9c28e5` |
| 42 | `20261204T051645Z-2796493` | 617 | `ebded5d39158dbd7` | `a83fc95e2d009479935f1532f8f5a6063496acfdde80bb29e09d44381f34deef` |
| 43 | `20261204T052617Z-2807010` | 760 | `fbbff5c41b6d3629` | `0dbeb1b1d5539bed2a8730d420522143023562856388233c2384ec0b2cad9fd5` |
| 44 | `20261204T052815Z-2809173` | 511 | `54845326da03d3a2` | `ccae695f591a5002728cf12d6911e8dd9d203035b2dc998da8bfe8fad652bba4` |
| 45 | `20261204T053201Z-2813537` | 621 | `8fc65b059e82af7c` | `ad51b9653365bc786dc96a8fb514b3cee38c5ed10f0ba6443200169acfc2c1f2` |
| 46 | `20261204T053437Z-2816369` | 619 | `4f266c33adc6a232` | `43d01c2afb42dd1307a5097eaca8cc2c8d7d5be422e9eaafaadd0107b5287296` |
| 47 | `20261204T053623Z-2818464` | 847 | `d96da8cd2754fdc4` | `522ae7c78f44167eeb7e82fff566ad7f3b25d6b800ace99844c468143364d1ed` |
| 48 | `20261204T053813Z-2820637` | 645 | `1ee171bfdde264c5` | `39976e93c4bd61c9bdf9980e5acfce30b28c105a29c9d025e2d532586536170d` |
| 49 | `20261204T054229Z-2825412` | 349 | `6afc94d26f76e9ab` | `d5f87b6c0970494dbb8d01e0d94cd4058c91d39eff7d945b3f753a5d0cee7fbe` |
| 50 | `20261204T054503Z-2828197` | 567 | `94e8c0776dae6b56` | `6bea0910dc819e2e00540ddca33098f24c176009e24cd2ef2b32c3b1f226494e` |
| 51 | `20261204T054658Z-2830484` | 336 | `0211d62c89012b5e` | `102b2337c4bc07f24751a391507129da31585c5a2d2b2c88b6d45105fa4a37d2` |

For worlds 41-50, the runner recorded the isolated session's post-run reference
hash checks. The world-51 hook output and snapshot reached `STATE=DONE` with
`COURSE_ID=51`, and the shim logged clean QA completion, but that run directory
did not receive the wrapper's final result/hash-manifest files before its local
driver session ended. The pre-run hash checks passed; the executable and DAT
were mounted read-only, and their SHA-256 values were independently checked
again afterward and matched the canonical hashes above. Treat world 51's
candidate output and course snapshot as observed, while its wrapper exit status
remains unverified.

## Native comparison

`tests/fun_objective_candidates_asset_test.cpp` rebuilds the list from each
canonical DAT course and asserts all eleven original counts and FNV-1a64
payload digests. The test also compares every decoded face-grid cell's ordered
references on worlds 41-51. A direct run prints one count and digest per world;
all eleven matched the original table above.

This verifies the complete compact `(face index, grid X, grid Y)` output for one
original CTF initialization on each world. It does not prove that each internal
helper is independently equivalent.

## World-42 initialization and first flag placement

Isolated CTF run `20261204T061450Z-2859540` enabled `FUN_RNG_TRACE=1` and
`FUN_TRACE=1` in addition to the candidate hook. It followed the ordinary
one-player menu route to world 42, made no race-state writes, reached
`STATE=DONE` with exit status 0, and passed the post-run executable/DAT hash
checks. The Xvfb smoke passed and the media was mounted read-only.

The seed hook at `0x4191a7` recorded argument `707727802` and resulting RNG
state `0x377cd195`. The one-participant snapshot records car position
`(0.076133, 2.353677, 0)`. The object-pool snapshot contains 14 definition-9
and 14 definition-10 pickups in creation order. The RNG trace records 132
draws at the four initial-placement call sites `0x421b78`, `0x421b99`,
`0x421bb6` and `0x421bd3` (counts 0 through 131). The next draw, at flag
selection site `0x42308d`, began at state `0x0db24f69`, count 132, returned
`8802`, and left state `0x22629488`. Scaling that value by the 617-entry list
gives index 165. The captured compact record there is face 9, grid `(38,24)`.
The coordinator snapshot reports 617 candidates and objective
`(2.8125, -3.75, 0)`.

The asset regression begins with the observed seed argument, reproduces the
post-seed state, all 28 pickup positions and definition order, and the
pre-flag state `0x0db24f69`. Pickup positions match the object-pool snapshot
within 0.001; for definition 10, the comparison includes the observed `+0.01`
stored-height offset. The native `FunFlagWorld` then consumes the shared next
draw, selects the same face and grid cell, publishes the same XYZ, and reaches
the same post-draw state. This verifies the complete observed seed-to-first-
flag sequence for this one world-42 CTF initialization, including the 132
intervening pickup draws. It does not generalize the sequence to other tracks,
mode variants or later replacements. Captured artifacts remain local under
`analysis/raw/qa-harness/fun-rng-world42/qa-io/`:

| File | Size | SHA-256 |
|---|---:|---|
| `fun_rng_calls.bin` | 2,680 | `026981709ebcf371948922150621c8c39aa993d171083fd4122daae6a098899d` |
| `fun_state.bin` | 33,212 | `e41fec2fb10f355e2eeda47cda1f6d15ea426c2571563dd78a6da95b0717c129` |
| `fun_object_pool.bin` | 19,200 | `ca0c9f95e1018294dba1d3df2f8bc9c2b3643e3c92726027dfd189a0466153c5` |
| `fun_candidates.bin` | 2,476 | `a83fc95e2d009479935f1532f8f5a6063496acfdde80bb29e09d44381f34deef` |

## Limits

The original compact records are verified in CTF; a separate Keep initialization
was not captured. The world-42 CTF start sequence is matched for the captured
seed and one car pose. One natural world-41 Keep-loss replacement also matches
when replayed from the observed pre-loss RNG state and car pose; its trace did
not capture the RNG call site. Other tracks and modes, expanded XYZ/layer across
the candidate set, x87-sensitive edge/vertex boundaries, all 20 objective
attempts, the unsafe RNG endpoint, replacement placement after CTF scoring and
repeated sessions remain open. Do not describe flag generation or placement as
fully equivalent from these bounded comparisons.

## Reproduction

Build the optional shim and run with the owner-held canonical media mounted
read-only at `/mnt/asphalt`:

```sh
python3 analysis/qa_harness/build_shim.py
MCR03_TIMEOUT_SECONDS=600 bash analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/fun-candidate-world41/config.txt \
  --qa-io-dir analysis/raw/qa-harness/fun-candidate-world41/qa-io \
  --drive /mnt/asphalt
build/dev/mcr_fun_objective_candidates_asset_tests /mnt/asphalt/datfile.dat
```


## Repeated launches and consecutive matches

Static disassembly of `0x41917c..0x4191a7` shows the original calls
`timeGetTime()` (`0x45c088`) and seeds `0x46f1ec` via `0x44ebf0` once at
session/coordinator entry. Two isolated world-41 CTF runs (`20261206T211747Z-2084631`
and `20261206T212313Z-2091750`, profile restored to `f3e2723dd2...`) verify:

- **Fresh launches vary:** Launch 2 (`fun_rng_calls.bin` `4e21a816...`,
  `fun_state.bin` `d12fa2e2...`) seeded `934713683` (`0xa5b5deca`) and placed
  the initial flag at `(-3.3125, 4.21875, 0.0)` (`ret=25459`). Launch 1
  (`fun_rng_calls.bin` `a58f604b...`, `fun_state.bin` `8dc04497...`) seeded
  `935051882` (`0x7fd57f85`) and placed Match 1's flag at `(0.9375, -2.8125, 0.0)`
  (`ret=9300`).
- **Consecutive matches vary without re-seeding:** After cancelling Match 1 and
  re-entering world 41 CTF from the Fun tracks selector inside the same Wine
  process (`20261206T212313Z-2091750`), `0x4191a7` was not called again;
  `0x46f1ec` continued advancing from its Match-1 state through Match 2's
  pickups and placed Match 2's flag at `(-0.9375, 0.46875, 0.0)` (`ret=17577`).
- **Reproducibility from RNG state:** Given the `0x46f1ec` LCG state, candidate
  list, and car position, placements are deterministic (as verified on world 42
  startup and world 41 Keep-loss replacement).

Native `native_original_drive_loop.cpp` already seeds `fun_refill_rng` from
wall-clock milliseconds (`std::chrono::steady_clock`) with an optional
`MCR_QA_FUN_RNG_SEED` deterministic override for tests.

The QA config is:

```text
MODE=batch
FUN_CANDIDATE_TRACE=1
MAX_SIM_TICKS=1
MAX_TOTAL_STEPS=1000
EXIT_ON_DONE=1
```

The driver route enters Multiplayer, selects split-screen Fun and Capture the
Flag, then opens the course selector. Starting from world 41, one click on the
right single-arrow button `(512,239)` advances one world; confirm at `(443,449)`.
The bounded trace enters the selected race and records the candidate call. Keep
the wait after the last course selection long enough for the race-entry hook to
run. The runner hashes the pinned executable/DAT before and after each normal
session, and its display smoke must pass; never fall back to the host display.

For the world-42 seeded startup, use the same route and add the one right-arrow
click to select world 42. The recorded driver waited 20 seconds after
confirmation before closing the bounded session. This config enables the
candidate, RNG and state hooks:

```sh
MCR03_TIMEOUT_SECONDS=600 bash analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/fun-rng-world42/config.txt \
  --qa-io-dir analysis/raw/qa-harness/fun-rng-world42/recheck \
  --drive /mnt/asphalt
build/dev/mcr_fun_objective_candidates_asset_tests /mnt/asphalt/datfile.dat
```


## Repeated launches and consecutive matches

Static disassembly of `0x41917c..0x4191a7` shows the original calls
`timeGetTime()` (`0x45c088`) and seeds `0x46f1ec` via `0x44ebf0` once at
session/coordinator entry. Two isolated world-41 CTF runs (`20261206T211747Z-2084631`
and `20261206T212313Z-2091750`, profile restored to `f3e2723dd2...`) verify:

- **Fresh launches vary:** Launch 2 (`fun_rng_calls.bin` `4e21a816...`,
  `fun_state.bin` `d12fa2e2...`) seeded `934713683` (`0xa5b5deca`) and placed
  the initial flag at `(-3.3125, 4.21875, 0.0)` (`ret=25459`). Launch 1
  (`fun_rng_calls.bin` `a58f604b...`, `fun_state.bin` `8dc04497...`) seeded
  `935051882` (`0x7fd57f85`) and placed Match 1's flag at `(0.9375, -2.8125, 0.0)`
  (`ret=9300`).
- **Consecutive matches vary without re-seeding:** After cancelling Match 1 and
  re-entering world 41 CTF from the Fun tracks selector inside the same Wine
  process (`20261206T212313Z-2091750`), `0x4191a7` was not called again;
  `0x46f1ec` continued advancing from its Match-1 state through Match 2's
  pickups and placed Match 2's flag at `(-0.9375, 0.46875, 0.0)` (`ret=17577`).
- **Reproducibility from RNG state:** Given the `0x46f1ec` LCG state, candidate
  list, and car position, placements are deterministic (as verified on world 42
  startup and world 41 Keep-loss replacement).

Native `native_original_drive_loop.cpp` already seeds `fun_refill_rng` from
wall-clock milliseconds (`std::chrono::steady_clock`) with an optional
`MCR_QA_FUN_RNG_SEED` deterministic override for tests.

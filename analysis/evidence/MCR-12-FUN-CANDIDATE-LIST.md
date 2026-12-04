---
title: "MCR-12 world-41 objective candidate list"
summary: "An isolated original Capture the Flag run captured all 509 ordered world-41 objective candidate records; the native asset test matches the complete record sequence."
category: evidence
status: current
tags:
  - evidence
  - fun-modes
  - objectives
---

# Evidence: world-41 objective candidate list

- Investigation date: 2026-12-04
- Exact game edition: Asphalt Duell, local hash-pinned reference
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- QA shim SHA-256: `297bb06093e3a03558a33f09e330d2caea676462fe567ec5d115905cee52c96a`
- Tools: repository Wine/Xvfb runner and `analysis/qa_harness/build_shim.py`; static call-path notes from REA/Ghidra 12.2
- Relevant VAs / RVAs: builder call `0x00422d6e` / `0x22d6e`; target `FUN_0044d300` `0x0044d300` / `0x4d300`; course object at coordinator `+0x44c0`; output count/pointer at course `+0x3f74/+0x3f78`
- Classification: observed runtime output and native record comparison; coordinate expansion and other worlds remain unverified

## Question

Does the native world-41 objective-candidate builder produce the same full
ordered compact record list as the canonical original for a flag mode?

## Observations

The runner's pre/post hash checks matched the canonical executable and DAT
hashes above. The isolation smoke passed on private Xvfb `:99`; the run used
the network-isolated Wine sandbox and the verified canonical hook callsite.
Run directory:
`analysis/raw/runtime-traces/mcr03/followup/20261204T045140Z-2768890/`.

The driver log records the main-menu to Multiplayer, split-screen Fun, Capture
the Flag option, vehicle selector, game menu, and course-selector confirmation
clicks. The `fun-options.png` screenshot records the mode panel before the
Capture selection click; the click at `(319,126)` selects the second row,
Capture the Flag. The bounded run reached world 41 and its hook initialization
step. No race state was injected.

With `FUN_CANDIDATE_TRACE=1`, the optional call hook at VA `0x422d6e` invoked
the original `FUN_0044d300` and wrote its resulting records. The shim logged
`INFO FUN_CANDIDATE_TRACE captured ordered objective candidates`. The local
ignored artifact is
`analysis/raw/qa-harness/fun-candidate-world41/qa-io/fun_candidates.bin`:

- Header: `FNC1`, count `509`.
- Record size: 4 bytes, little-endian face index `u16`, grid X `u8`, grid Y
  `u8`; payload length `2,036` bytes.
- SHA-256 of the complete header and records:
  `91a02c9b6f78bb95e365021a50ca4aa6d563f82e22bc24c49d227d2cbb9c28e5`.
- SHA-256 of the record payload alone:
  `8b9fbea9ca338c37676f3700ee1f9e56ad568872cf9cc7ecc276cec3373789d8`.
- FNV-1a 64-bit digest of the payload, used by the asset regression:
  `0x253e444db1d50def`.

The canonical-asset test rebuilds all candidate records for DAT world 41 and
asserts count `509` plus that full ordered-payload digest. It passed. The same
test continues to build worlds 42–51, but those lists have not been captured
from the original.

## Interpretation and limits

The native builder's compact candidate membership, face indices, grid
coordinates, and record order match the original output for this world-41
Capture the Flag setup. This is a bounded behavioral comparison of the final
records from `FUN_0044d300`, not proof that each internal helper independently
matches. It also does not compare the expanded candidate Z/layer, all 20
selection attempts, participant-distance rejection, the global RNG call order,
or the final objective position in this run. An earlier world-41 original
selection sample is compared separately in the asset regression.

Do not generalize this list to worlds 42–51 or to every initialization
context. Horizontal/vertex boundary precision and `FUN_0044d500` expansion
remain open.

## Reproduction

Build the optional shim and run from the repository root, with the owner-held
canonical media mounted read-only at `/mnt/asphalt`:

```sh
python3 analysis/qa_harness/build_shim.py
MCR03_TIMEOUT_SECONDS=600 bash analysis/scripts/run-mcr03-wine.sh \
  --qa-shim-config analysis/raw/qa-harness/fun-candidate-world41/config.txt \
  --qa-io-dir analysis/raw/qa-harness/fun-candidate-world41/qa-io \
  --drive /mnt/asphalt
build/dev/mcr_fun_objective_candidates_asset_tests /mnt/asphalt/datfile.dat
```

The config sets `MODE=batch`, `MAX_SIM_TICKS=1`, `MAX_TOTAL_STEPS=1000`,
`EXIT_ON_DONE=1`, and `FUN_CANDIDATE_TRACE=1`. The isolated driver file in the
run directory records the menu inputs. Create the local config with:

```text
MODE=batch
FUN_CANDIDATE_TRACE=1
MAX_SIM_TICKS=1
MAX_TOTAL_STEPS=1000
EXIT_ON_DONE=1
```

The runner's bounded timeout and
display-isolation smoke must pass; do not use the host display.

## Implementation / tests

`tests/fun_objective_candidates_asset_test.cpp` pins the original world-41
count and complete compact-record digest. The portable builder remains
independent of SDL and filesystem services. Its separate cell tests still
compare decoded cell references for all eleven Fun worlds.

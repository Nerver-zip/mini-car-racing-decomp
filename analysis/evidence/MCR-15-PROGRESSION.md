---
title: "MCR-15 Championship advancement"
summary: "Qualification, rank display, replacement budgets, elimination and save intent in the offline coordinator."
category: evidence
status: in-progress
tags:
  - championship
  - mcr-15
  - simulation
---

# Championship advancement

Canonical Asphalt Duell SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
VAs below use base 0x400000. See the [award and threshold analysis](MCR-15-ACCOUNTING.md)
and [schedule and save layout](MCR-15-SETUP.md). Inspect with
`objdump -d -Mintel original/asphalt-duell/AsphaltDuell.exe`.

## Qualification and rating

The prepared x86 check executes 0x419b62–0x419c78 including the original
0x44f7c0 lookup. It supplies a private owner with one human and seven CPUs,
eight point balances, a tenth-race index and the mode, league and difficulty.
It compares the resulting eight qualification bytes to championship_qualifiers.
The 240 cases cover both offline modes, all eight leagues, all three difficulties
and five vectors per combination. They include a negative row, all zeros, ties,
and points one below, at and one above each threshold. All flags matched.
This stops before network checks, dialogs, participant replacement or saving.

```sh
cmake --build --preset core --target mcr_championship_qualification_tests
analysis/raw/qa-harness/oracle-v1/env/bin/python -m analysis.qa_harness.championship_qualification \
  build/core/mcr_championship_qualification_tests
```

At 0x41c513–0x41c5b3 the menu selects rank for selector 1 or Moon,
and the threshold for selector 5 on leagues 0–6. The sort at
0x41c605–0x41c640 orders eight rows by signed cumulative points, preserving
participant order on ties. It searches for ID zero and formats one-based
rank and one-based race at 0x41c64b–0x41c698. At 0x437074–0x43714e the
rating panel colors only the first four or three sorted rows for selector
1, or just the first on Moon in either mode. The qualification pass can
include **more** drivers on ties. Ordinary selector 5 colors rows marked
at 0x437475 with points at least the signed threshold.

## Offline post-rating state

Static, with asset-free tests in tests/championship/progress_test.cpp.
The portable advance_championship step starts after the award ledger.

- 0x419f3a–0x419f5c increments race for selectors 1 and 5. At ten,
  0x419f98–0x419fe0 increments league and clears the race index.
- 0x41a00c–0x41a07e sums the qualified rows' gross installed prices, car
  price and cash, dividing by count before scaling by 50, 65 or 74 percent.
  Both additions and the low IMUL wrap in 32 bits. Signed division truncates
  towards zero. The minimum is the initial money. The input equipment value
  excludes cash and uses the full original prices, without trade-in discounts.
- 0x41a094–0x41a0de skips qualified rows. Failed human rows with a valid
  local mapping run the failure dialog before decrementing human count and
  incrementing CPU count. 0x41a0e4–0x41a119 skips replacements at league 8,
  otherwise resets the cursor to zero at 64 and increments after assigning
  each new ID. Arguments to 0x41bfa0 are row, new league, ID, budget and 1.
- 0x41a149–0x41a1d8 dispatches 0x44e580 for qualified P0 in selector 1
  or each eligible mapped human in selector 5 at league 8. The helper's
  presentation and return flow remain open. At 0x41a1da–0x41a200 no
  remaining humans or league 8 skip promotion. Only selector 1 then calls
  0x41c130. Save intent alone does not write the profile.
- On continuation, 0x41a38a–0x41a3b1 clears eight points fields at
  +0x33f0 and the 64 cumulative dwords at +0x315c. Qualified cash survives.

The unit test advances 80 scripted races with tied points. It also checks
one partial elimination with noncontiguous survivors, cursor wrap, a later
total loss, and a tied Moon win. These exercise state transitions only.
A normal frontend race, original dialog playback and persistence round
trip have not been demonstrated by these tests.

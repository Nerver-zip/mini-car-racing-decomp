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

### Rank display in the local Moon menu

The independent original recordings of the two-seat Easy win and
defeat agree on the rank and account fields in all 20 League H
menus per outcome. The original displays participant zero's rank
in both players' menus, consistent with the ID-zero
search at `0x41c64b..0x41c698`. The review build displays the rank
of the driver currently shopping. At the first Moon start, Bravo
saw `1/1. race` in the original and `2/1. race` in the review
build. At the last start the values were `1/10. race` and
`4/10. race`.

In each outcome, all ten differences were confined to the Rank value
in Bravo's menu, with 501 to 608 differing pixels per comparison. Both drivers'
credits and points and all ten of Alpha's menus agreed. The [strict
season repeat](MCR-15-SEASONS.md#comparison-policy) matched the
underlying ratings, qualification and both loss notices.

The four-seat Easy campaign independently repeated all 40 Moon menu
rank values. The primary three-seat Medium recording
`20261214T195317Z-1507863` also displayed participant zero's rank in
each Moon menu after Charlie became the only local driver. At the
first Moon launch, the original displayed `1/1. race` while the
earlier native build displayed Charlie's `3/1. race`. By the last
launch, the corresponding values were `8/10. race` and `3/10. race`.

The audit compared the white RGB565 glyph coverage at the rank field
with the local font's rendering of all eight possible ranks for the
race number. Each original sample matched one complete reference.
The diagnostic logs are private under
`analysis/raw/mcr15/candidate95/race69-owner-immunity-trial/rank-audit/`.

The game menu sorts all eight participant scores at
`0x41c5b3..0x41c63e` and looks up participant zero at
`0x41c64b..0x41c659`. The native frontend now publishes participant
zero's display rank alongside per-driver points and credits. When
participant zero is a CPU, the rank label still uses that row, and
the active player's account and controls still follow their own row.
The asset-free route test checks the display rank and survivor's rank
after elimination. The composition test checks the same visible rank in
two local turns with different individual ranks. The corrected compositor
matches the rank glyph coverage in all 50 observed three- and four-seat
Moon menus.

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
  or each eligible mapped human in selector 5 at league 8. The
  [terminal observer](MCR-15-ENDING.md) records the call, return and
  menu dispatch separately. At 0x41a1da–0x41a200 no
  remaining humans or league 8 skip promotion. Only selector 1 then calls
  0x41c130. Save intent alone does not write the profile.
- On continuation, 0x41a38a–0x41a3b1 clears eight points fields at
  +0x33f0 and the 64 cumulative dwords at +0x315c. Qualified cash survives.

The unit test advances 80 scripted races with tied points. It also checks
one partial elimination with noncontiguous survivors, cursor wrap, a later
total loss, and a tied Moon win. These exercise state transitions only.
A normal frontend race, original dialog playback and persistence round
trip have not been demonstrated by these tests.

## Uninterrupted Single Player league

The [league protocol](../../docs/QA-HARNESS.md#uninterrupted-league-observations)
uses the ordinary New route on Easy with seed 10000, pilot 27 and a stock
car. Original run `20261213T180511Z-4128184` took only menu and keyboard
inputs after setup. The journal SHA-256 is
`36802dc7b4f55703a3064ceffcf12be625fbfd86d5fa61f7d3f0b48311238699`.
Independent
repeat `20261213T183845Z-4165296` matched the 215,951,332-byte ledger,
RNG streams, pickup slots, rating records and post-run profile byte for
byte. The strict repeat also passed with segment pointers normalized to
route indices. Its semantic ledger SHA-256 is
`1f4ec0e0d6b0c6b8dd146b67d0a4fc8f2b0685fc64ce92ad6a50e98c028c9de7`.

The release comparison executable with SHA-256
`aa1823ca633353989db7f2f5ee1ec862f064472213b3e1d46ba9c2c67231a79a`
matched each original over all 134,633 updates from DAT 0–4 twice and DAT 5 through tick
480. The maximum absolute error was 9.095e−13 on P4 X at concatenated
tick 93073. The first bit difference was 8.43e−23 on P0 VX at tick
360 of the first race. The motion tolerance was 1e−6. Discrete fields, all 1,300
gameplay draws and two panels per race matched exactly. The separate
call-site log covers the seed and 511 draws. The full oracle recorded
357,265 calls across all streams.

At the tenth rating the ordered participant IDs and points were
0 (6900), 7 (5500), 1 (4200), 5 (2700), 3 (2500), 4 (2500), 6 (1200)
and 2 (500). The next launch retained CPU profiles 0, 4 and 6 and
inserted profiles 7–10, in row order 0, 7, 8, 9, 4, 10, 6.
After the tenth rating, Ok opened New League and a second Ok
returned to the game menu. Frames `picker-qa-36.ppm` through
`picker-qa-38.ppm` in the primary run show the three panels.
Alpha entered League B with 16600 credits, zero points and rank 1.
The original and native promoted profile bytes at 0x3ae–0x613 have
SHA-256 `c5a035296f0e2b55c30f819d65eddca2b11d3a9394250aa4b40ba6592c3e072e`.
The other seven drivers retained their previous 614-byte blocks.

A first diagnostic compared the tenth original settlement to the
already reset next-season account, showing 6900 against zero. The
[session](../../src/app/race_session.cpp) now returns the account
snapshot immediately after applying awards. The checker reads that
snapshot for all ten races and compares the next launch separately.
No scoring formula is duplicated in the checker.

## Natural local promotions

**Observed and compared.** Both cases started in the ordinary local
menu. Each original and its independent repeat played courses 0–4
twice and launched course 5 through tick 480. Inputs came from the
frozen driving journals. No standings, survivor lists or profile balances
were set between races. The `mcr.championship-league.v1` comparison
used native SHA-256
`aa1823ca633353989db7f2f5ee1ec862f064472213b3e1d46ba9c2c67231a79a`.

| Case | Original | Independent repeat | Samples × fields | Gameplay draws | Largest absolute difference |
| --- | --- | --- | ---: | ---: | --- |
| local-2-easy | `20261213T231341Z-437990` | `20261214T003046Z-560567` | 136654 × 328 | 1173 | 1.137 × 10⁻¹³, row 4 Y at 25484 |
| local-4-hard | `20261213T222450Z-332493` | `20261213T234945Z-487985` | 132637 × 328 | 1241 | 9.095 × 10⁻¹³, row 6 X at 17250 |

Both pairs passed. Discrete fields and draw order matched exactly.
The motion budget was 10⁻⁶. The journal SHA-256 values in table order are
`45fdb8f0adf24931ddb6d0fc83a8e9fe8fd4fe118334ca5a0766eb32bc5ec874`
and `94057936793f32e2bb990b3aaf1a874abe48673aa74a4151ceb045334a3ddac5`.

On Easy, Alpha and Bravo placed sixth and seventh with 2900 and
2500 points. Both continued. On Hard, Charlie and CPU row 4 tied
at 2200. They were third and fourth. Alpha, Bravo and Delta scored
1900, 1800 and 1900, respectively, and received the three notices
in that order. Charlie kept row 2 and profile 2 in the only remaining
view. Both local cases preserved all eight 614-byte campaign records.
On Hard, Rating opened Alpha's notice and Delta's notice opened New League.
The primary and repeat captured Rating at click 68, the three notices
at clicks 69–71, New League at 72 and Charlie's game menu at 73.
See [desktop controls after promotion](MCR-15-LOCAL.md#controls-after-promotion)
for the independent screen checks.

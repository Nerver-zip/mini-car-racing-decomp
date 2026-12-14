---
title: "Championship accounting and end-of-league static investigation"
summary: "Pinned-binary shared race-row construction, ledger transfer, cancellation path, qualification and progression evidence; paired Championship races and remaining limits."
category: evidence
status: current
tags:
  - championship
  - accounting
  - static-analysis
  - evidence
---

# Championship accounting and end-of-league static investigation

## Scope and provenance

The static investigation and input-only finish used the pinned Asphalt Duell executable, SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, with DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The disassembly was produced locally with `objdump -d -Mintel`. RVAs below use
image base `0x400000`. The [finish comparison](#input-only-finish-and-settlement) records the runtime scope.

The mode-6 Versus race-row formulas are not a separate Championship
specification. The pinned executable calls the same row builder for selectors
1, 5 and 6. This establishes the shared arithmetic and static row construction,
with the natural Medium event values checked in the two-race trace below. Existing
`MCR-14-RESULTS.md` evidence separately records which mode-6 inputs were
observed naturally and which remain synthetic.

## Observed and established Championship behavior

The available original frontend observations establish a ten-race rating
screen. Easy captures show the first four rows green. One failed campaign
reached `Not Qualified` naturally after ten canceled races. One promotion to
League B was reached only after standings were changed in memory, so the
resulting promotion screen and follow-on menu were observed, while the
qualification decision and earned standings were not. See
[`FRONTEND-POSTRACE.md`](FRONTEND-POSTRACE.md#not-qualified-0x91-and-new-league-0x93).

The campaign post-race coordinator is in the function body beginning at VA
`0x419580` (RVA `0x19580`). In the mode-1 and mode-5 branches, VA
`0x419f3a..0x419f5c` increments coordinator dword `+0x3058`, compares the
incremented value with 10, and enters the end-of-season path when it is at
least 10. The race counter is reset to zero at VA `0x419fe0`. This statically
supports ten races per rating cycle for those branches. The frontend's ten-race
observation independently agrees.

### Common post-race participant ledger transfer

The result-processing branch calls `FUN_0041ac40` at VA `0x419a66`. When its
return is 3 and the state dword tested at `0x419a85..0x419a8e` differs from 3,
the loop at VA `0x419aa5..0x419b59` commits eight participant result rows. It
has no mode-specific branch inside the transfer loop and runs before the mode
1/5 season gate at `0x419b62`; the same transfer block is also used by Versus.
This establishes the Championship ledger transfer when that branch runs, but
not how the race result rows are composed.

The source rows are eight dwords each at coordinator `+0x305c + 0x20*i`; the
corresponding eight cumulative result dwords are at `+0x315c + 0x20*i`. The
loop advances the source/cumulative row by `0x20` and participant records by
`0x6c`. Every result dword is added to its corresponding cumulative dword.
The fourth result dword (row offset `+0x0c`, source `+0x3068 + 0x20*i`) is also
added to the participant points balance at `+0x33f0 + 0x6c*i` (participant
offset `+0x50`). The last four result dwords (row offsets `+0x10..+0x1c`,
source `+0x306c..+0x3078 + 0x20*i`) are summed and added to credits at
`+0x33ec + 0x6c*i` (participant offset `+0x4c`). The first three result fields
are accumulated in the eight-field history but are not added to these two
balances by this loop.

These are 32-bit `add` operations, so the raw dword results wrap modulo
`2^32`; the instructions do not saturate balances or convert points into
credits. Portable transfer code is in
[`championship_rewards.hpp`](../../include/mcr/simulation/championship_rewards.hpp),
with an asset-free standalone regression at
[`rewards_test.cpp`](../../tests/championship/rewards_test.cpp). The helper
applies one eight-row pass and deliberately has no duplicate-publication guard;
it does not generate the source row fields or decide when the post-race branch
should be called.

```sh
c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude \
  tests/championship/rewards_test.cpp -o /tmp/mcr15-championship-rewards-test
/tmp/mcr15-championship-rewards-test
```

The field indices and destinations above are static instruction findings from
VA `0x419aa5..0x419b59`. The row formula is now covered below; no natural
Championship per-race event ledger was captured, so these tests do not validate
its event inputs or reconcile a race's displayed values to the balances.

### Shared race-row construction for selectors 1, 5 and 6

`FUN_0041ac40` (VA `0x41ac40`) dispatches selectors 1, 5 and 6 through
`FUN_00421f10` at `0x41af0a`. After that call and the shared cleanup, the
common path reaches `FUN_0041b1c0` at `0x41b059` whenever its local result code
is neither `-1` nor `3`; selector 3 is the explicit mode guard that skips this
call (`0x41b046..0x41b059`). Therefore selectors 1 and 5 use the same result
row formulas as selector 6 on this path. This is a static call-path finding;
it does not establish that each mode produces the same source event values.

`FUN_0041b1c0` first clears the eight rows at `+0x305c + 0x20*i` and its
temporary 8-by-8 event matrix at `+0x325c`. It copies the active participant
square from the race-state matrix at `+0x23ff0` (car record `+0xb38`, stride
`0xbb8`) and negates each copied diagonal dword (`0x41b203..0x41b2b8`). During
the later fold, each output row skips its matching matrix column
(`0x41b2cf..0x41b2e7`), then adds each off-diagonal cell to result field 0 if
that column's participant dword at `+0x33a8 + 0x6c*j` is `-1`; every other
value routes the cell to field 1 (`0x41b2cf..0x41b2fd`). Fields 0 and 1 are
added for the result table's `Kills` column (`FUN_00444d30`,
`0x444f94..0x444fa1`). The split condition and dword arithmetic are exact;
calling the two buckets “human” and “CPU” is a Versus-side mapping, not a
semantic result of this comparison alone.

For each result row `i`, `FUN_0041b1c0` copies the race-state dword at
`+0xaf4` into field 2 (`0x41b31d..0x41b32f`). Its point and money fields are
then constructed from the already ordered participant place:

| Row field | Source/formula | Evidence |
| --- | --- | --- |
| 0, 1 | Attributed event-matrix counts as described above | `0x41b2bc..0x41b2fd` |
| 2 | Raw race-state dword `+0xaf4`; copied unchanged | `0x41b323..0x41b32f` |
| 3 | Points by zero-based place: `1000, 600, 400, 300, 200, 100, 0, 0` | `0x41b1c8..0x41b254`, `0x41b3fc..0x41b417` |
| 4 | Race-state dword `+0x980` times 100 | `0x41b332..0x41b344` |
| 5 | Wrapping 32-bit `(field 0 + field 1) * 150` | `0x41b347..0x41b35a` |
| 6 | Race-state dword `+0x988` times 500 | `0x41b35d..0x41b36f` |
| 7 | Rank credit by place: `1600, 1400, 1200, 1000, 800, 600, 400, 200` | `0x41b1c8..0x41b254`, `0x41b409..0x41b420` |

The results renderer derives `Extras` from fields 4–6, `Rank` from field 7,
`Total` from fields 4–7 and `Points` from field 3 (`0x444fea..0x44508e`).
Fields 4–7 are 32-bit dwords; the multiply/shift/LEA sequences wrap modulo
`2^32`. The portable formula helper is
[`compose_championship_race_row`](../../include/mcr/simulation/championship_rewards.hpp),
with raw arithmetic coverage in the standalone test. The companion
`aggregate_championship_race_event_matrix` reproduces the active-square copy,
diagonal handling, off-diagonal fold and `-1`/other bucket test. The same
`championship_race_event_component` predicate is used by Versus' incremental
victim accounting in `VersusResults::record_destruction`; its mapping of the
native human/CPU roster to `-1`/other is explicit there. These helpers model the
two observed routines separately: matrix inputs and participant values are
still game-state inputs, not a complete account of where all modes produce
them.

The field-2 source is copied from each car's `+0xaf4`. In the common driver
initializer `FUN_0040d440`, the event-lane field at `+0xaec` is set to `-1`,
`+0xaf0` and `+0xaf4` are cleared (`0x40d5dc..0x40d62b`). The event dispatcher
`FUN_0040eb50` selects its `+0xaec` lane before updating counters; the
`+0xaf4` increments are in other selected event lanes (`0x40ebf6..0x40ecd1`).
The mode-1/5/6 setup calls the common initializer for each participant at
`0x420065`; therefore a fresh circuit result has field 2 zero. This field is
not a Championship award source on that path.

The cancellation chain reaches normal row construction and the ledger commit
for selectors 1, 5 and 6. In the in-race branch of `FUN_0041f960` (RVA
`0x1f960`), dialog result `0x430` takes VA `0x41fb3b..0x41fb53`: it calls
`FUN_004231b0(this, 0)`, stores event result 2 through its result pointer and
returns false. The race loop at `0x41f1d6..0x41f1dd` branches to
`0x41f39a..0x41f3ac`, calls vtable slot `+0xc`, and returns that event result
without the normal per-tick update at `0x41f234`. `FUN_00421f10` propagates
result 2 to `FUN_0041ac40` (`0x41af0a..0x41af21`). After cleanup,
`FUN_0041ac40` skips `FUN_0041b1c0` only for local result `-1` or `3`, and has a
separate no-row return for result `4` (`0x41b023..0x41b032`). Result 2
therefore reaches the common row builder whenever the selector is not 3
(`0x41b046..0x41b059`); selectors 1, 5 and 6 all use this dispatch path.

Cancel has already set the order-cache byte `+0x41488` and rebuilt
`+0x4148c`. The row builder sees the cache and copies that map to `+0x335c`
without replacing the Cancel-specific order (`0x41b3ab..0x41b3d0`). The
finished drivers keep their finish places; unfinished rows are filled in
previous-rank order, with rows whose flag dword at `+0x2af9c + 4*i` has mask
`0x2` before rows without that mask (`0x423254..0x423331`). The result builder
assigns place-based points and rank credit to the resulting active rows along
with the current matrix/event-derived fields. `FUN_0041ac40` then returns 3
for this shared path (`0x41b07a..0x41b07f`). In `FUN_00419580`, mode selector
1, 5 or 6 is not 3, so return 3 passes the guard at `0x419a78..0x419a8e` and
the loop commits the eight result rows to cumulative totals, points and
credits (`0x419aa5..0x419b59`).

For an ordinary result, `FUN_0041b1c0` calls `FUN_004231b0` with argument 1
when the order-cache byte is clear (`0x41b3af..0x41b3c6`); unfinished rows
then retain previous-rank order without the mask-`0x2` grouping. Cancel sets
the cache first and supplies argument 0, so the builder keeps the already
grouped Cancel map instead of replacing it with normal result order.

The order flag is the dword at coordinator `+0x2af9c + 4*i`, tested with mask
`0x2` in `FUN_004231b0` (`0x4232af..0x423324`). During standard setup,
`FUN_00421f10` initializes each word to zero (`0x421fa7..0x421fab`), sets bit
0 for an active row, and ORs mask `0x2` after `FUN_00403490` returns true
(`0x421fcd..0x422008`).
That call is reached for nonnegative descriptor profile values; the
profile-negative branch increments the expected non-controller count instead
(`0x421fd4..0x422010`). This establishes the flag producer and the exact
ordering predicate. Interpreting it as a human/controller row follows that
setup context and the Versus completion gate.

The first frontend run reached `Not Qualified` after ten canceled races.
It lacked the account snapshots needed to check the awards. The
[later cancellation runs](#ten-race-cancellation-controls) record the full
ledger before and after every settlement. The prepared x86 tests below
remain separate controls on constructed inputs.

### Prepared offline x86 differential fixture

[`championship_awards.py`](../qa_harness/championship_awards.py) maps the
hash-pinned executable into Unicorn and executes `FUN_004231b0` and
`FUN_0041b1c0` over four constructed 8-participant states. The scenarios cover
partial Cancel with mixed finishes, Cancel before any finish, ordinary result
ordering, and cancellation with signed-boundary matrix/event values. The
driver compares both order maps and all 8×8 output rows against the native
order, matrix-attribution and row-composition helpers. This exercises all
32-bit output fields, both attribution buckets, extras multipliers, place
tables, and wrapping arithmetic. It checks the pinned EXE hash before running
and compares the generated values with
[`championship_awards_x86_fixture.json`](../../tests/championship/championship_awards_x86_fixture.json).
This is prepared offline instruction execution, not original gameplay, and it
does not prove that the constructed source events occur naturally.

```sh
nice -n 15 analysis/raw/qa-harness/oracle-v1/env/bin/python \
  analysis/qa_harness/championship_awards.py
c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude \
  tests/championship/rewards_test.cpp src/simulation/versus_results.cpp \
  -o /tmp/mcr15-championship-rewards-test
/tmp/mcr15-championship-rewards-test
```

### Local Multiplayer qualification thresholds

The mode-5 branch at VA `0x419b62..0x419b80` runs end-of-season processing
after the tenth race. It calls `FUN_0044f7c0` at VA `0x419b94`, passing league
`+0x3054` and difficulty `+0x3048`. RVA `0x4f7c0` constructs a 24-dword
lookup table in its stack frame, computes index `3 * league + difficulty`, and
returns that entry. The helper has no bounds check; the table below applies to
ordinary league indices 0–7 and difficulty indices Easy=0, Medium=1, Hard=2.
The values simplify to signed dword
`1400 + 200 * league + 400 * difficulty`. I ran that exact helper body on the
pinned binary with Unicorn 2.1.4 in x86-32 mode: mapped the PE `.text` bytes
(file offset `0x1000`, VA `0x401000`), set a cdecl stack of
`[return-sentinel, league, difficulty]`, executed from VA `0x44f7c0` to the
return sentinel, and read EAX. The 24 runs covered all league/difficulty pairs;
the index calculation is visible at `0x44f80c..0x44f869`. Its complete output
was:

| League index | Easy | Medium | Hard |
| ---: | ---: | ---: | ---: |
| 0 | 1400 | 1800 | 2200 |
| 1 | 1600 | 2000 | 2400 |
| 2 | 1800 | 2200 | 2600 |
| 3 | 2000 | 2400 | 2800 |
| 4 | 2200 | 2600 | 3000 |
| 5 | 2400 | 2800 | 3200 |
| 6 | 2600 | 3000 | 3400 |
| 7 | 2800 | 3200 | 3600 |

For mode 5 below league index 7, VA `0x419bcc..0x419bea` visits the
participant rows at `+0x33f0 + 0x6c*i` and sets a local qualified byte when
cumulative points are **greater than or equal to** that helper result. The
comparison is signed (`cmp` followed by `jge`). Therefore a score equal to the
threshold qualifies. The direct observed Multiplayer game-menu label “Points
Needed” and this helper's use at VA `0x41cdbd` agree with this points-unit
interpretation. A second consumer at VA `0x437462` calls the helper and then
compares a participant points dword against its result at `0x437475`; signed
`jl` takes the below-threshold branch. The threshold branch in the coordinator
is omitted for league 7.

The threshold and ranking paths are disjoint. At VA `0x419bb7`, `jne 0x419bef`
sends mode 1 to the ranking pass. In mode 5, `je 0x419bef` at `0x419bc0`
sends league 7 to that pass. For mode 5 leagues 0–6, after threshold flags
are set, `jmp 0x419c78` at `0x419bea` skips the ranking pass entirely. Thus
ordinary local Multiplayer qualification is the inclusive points threshold
alone; there is no top-place minimum fallback in that branch.

For mode 1 and mode 5 league 7, the ranking pass at VA `0x419bef..0x419c78`
starts with all local qualification bytes zero. Its count is one in league 7.
In leagues 0–6, `neg difficulty; sbb eax,eax; add eax,4` produces four for
Easy and three for Medium or Hard. The code copies this count to `EDI` and runs
exactly that many iterations. Each scans rows still marked unqualified,
selects a greatest signed points value, then marks rows whose points are
greater than or equal to that cutoff. Ties at the cutoff qualify together, so
the number selected can exceed the loop count. The selection accumulator starts
at zero (`xor esi,esi` at `0x419c2e`); its signed `jl` at `0x419c3e` ignores
candidate scores below zero. This is a zero floor, not an unconditional
top-score fallback: negative rows are never selected by this pass, even when
they are the highest remaining scores. The participant initializer writes
zero to cumulative points at `0x41bffe..0x41c005`; the sign distribution of all
Championship award writers is not established in this note.

The original frontend evidence shows the first four rows green on Easy,
compatible with the mode-1 top-four ranking pass, but it does not prove that
qualification rule. It is not a direct capture of a natural end-of-season
promotion decision. The memory-injected Single Player
promotion demonstrates the dialog path only, and does not verify an earned
qualification result. Mode 5's ordinary-league threshold and League 7 ranking
pass are checked in the [qualification study](MCR-15-PROGRESSION.md).

### Network seat and caption branch

**Correction to the first static reading.** After setting participant
qualification bytes, the coordinator first tests engine `+0x5e68` at
`0x419c78..0x419c85`. Zero jumps directly to `0x419de3`. The nonzero
path at VA
`0x419c8b..0x419cc6` asks `FUN_004336b0` (RVA `0x336b0`) for each of four local
seat ordinals. That helper scans eight rows and returns an index for a row whose
two bytes at offsets `+0x78` and `+0x79` are both nonzero. The caller reads that
row's qualification byte; if any of the four mapped rows qualifies, it takes
the `0x419ce2` branch. If none qualifies, it takes `0x419d97`. Thus the shared
transition gate is “at least one mapped local seat qualifies,” not “every
local seat qualifies.” On the qualifying path, the loop at
`0x419ce2..0x419d61` visits all eight rows. For an unqualified human
it looks up localized caption **ID** `0x163` at `0x419d00..0x419d05`.
The [caption lookup](MCR-02-STRUCTURED-RESOURCE-MAP.md) scans 12-byte
records and returns the language pointer at `0x426c70..0x426cab`.
The format accepts a name and reports the driver's failure to qualify.
`0x419d13..0x419d26` formats it and passes the text to `0x4359f0`, which
shifts four previous messages by 71 bytes apiece. The call at `0x419d45`
reaches the network participant removal path at `0x432450`. Its
`this+0x34` test uses the same location, engine `+0x5e34+0x34`.
When no mapped seat qualifies, stack byte `+0x13` directs
`0x419f28..0x419f37` to zero coordinator dword `+0x304c`.

The offline notices have their own [later per-driver
branch](MCR-15-ENDING.md#failed-local-participants) at `0x41a0ac`.
The caption ID above supplies no extra offline dialog. No network
session or remote delivery was tested.

### Single Player ranking and runtime evidence

The mode-1 branch skips the mode-5 threshold setup at VA
`0x419bb9..0x419bea` and initializes all qualified bytes to zero. The common
ranking pass therefore selects the top four/three score bands (or top one in
league 7), with ties at any cutoff adding all tied rows. These are static
selection rules. The original injected League B screen covered only the
presentation. The [uninterrupted Easy pair](MCR-15-PROGRESSION.md#uninterrupted-single-player-league)
later verified an earned mode-1 promotion and the resulting save.

### Budget calculation used when refilling CPU rows

A separate calculation later in the same post-race body at VA
`0x419f98..0x41a07e` computes a CPU participant budget. For each row whose
qualification byte is set, the loop calls `FUN_0044fce0` with its equipment
record, adds the row's current credits at participant offset `+0x4c` and the
model price from `FUN_0044f770`, sums those asset-plus-cash values and divides
by the selected row count using signed `IDIV` (truncation toward zero). The
model-price function returns
`[9800, 10000, 15000, 20000, 27000, 40000, 52000, 64000]` for model indices
0–7 (`0x44f770..0x44f7bb`). The equipment helper at RVA `0x4fce0` totals
installed item prices through the component price helpers. At VA
`0x419fc8..0x419fdf`, the stack table contains percentages 50, 65 and 74; VA
`0x41a05a..0x41a078` selects by difficulty, multiplies the mean by that
percentage and divides by 100 with signed multiply-high arithmetic (exact
integer result for nonnegative inputs). The result is clamped to at least
coordinator `+0x3040`. For nonterminal leagues, it is passed as the money
argument to participant initializer `FUN_0041bfa0` at VA
`0x41a102..0x41a119` while rebuilding non-qualified participant rows. If no
qualified row contributes to the average, the sum/count remain zero and the
clamp yields at least `+0x3040`.

The rating cutoff reads the cumulative points dword at participant offset
`+0x50` (`+0x33f0` in the coordinator), while this budget reads credits at
`+0x4c` (`+0x33ec`) and adds equipment/model values. No points-to-credit
conversion appears in these qualification and refill paths; this does not
resolve the distinct Championship race-award writers.

When processing surviving records, VA `0x41a1e8..0x41a200` first requires
coordinator `+0x304c > 0`, `+0x3054 != 8`, and mode `+0x3034 == 1` before
calling the saved-Championship writer at RVA `0x1c130`. The writer therefore
runs on the observed Single Player promotion path, subject to those guards.
The save routine stores league, difficulty, name cursor, and participant
balances, names, car blocks and start slots, as detailed in
[`FRONTEND-LOAD-CHAMPIONSHIP.md`](FRONTEND-LOAD-CHAMPIONSHIP.md#static-reading).
The no-survivor and terminal-league paths skip this call in the inspected
branch. The existing save note records the split Championship as not saved.

In the end-of-season loop, VA `0x41a432..0x41a537` tests participant records.
For the mode-6 branch only, it obtains an RNG value from `0x44ec20`, scales it
with signed integer arithmetic and compares it against candidate row indices,
retrying collisions before calling the CPU participant initializer at RVA
`0x1bfa0`. This is evidence for a randomized opponent insertion/replacement
path in mode 6. It is not evidence that Championship CPUs are regenerated this
way. The surrounding code distinguishes mode IDs and invokes participant
initialization for eligible rows, but this static pass did not map every flag
or establish Championship roster identities across races.

## Versus runtime evidence for the shared builder

`MCR-14-RESULTS.md`, section “Results data and ranking,” records the following
mode-6 computations from the pinned image and bounded original comparisons:

- RVA `0x41b260..0x41b2b8` reads an 8-by-8 matrix of car event counters at
  `+0xb38`, negating diagonal entries. `0x4205a2..0x4205ef` limits attributed
  victim counts to before lap completion and finish lock. `0x41b2cf..0x41b2fd`
  separates non-self kills. The row builder at `0x444f94..0x444f9f` adds the
  kill/accident fields, and `0x444fb3..0x444fca` negates diagonal accident
  values.
- RVA `0x41b31d..0x41b36f` computes extras from event counter `+0x980 * 100`,
  kills times 150, and event counter `+0x988 * 500`. `0x444fea..0x444ff5`
  sums these components. The `+0x988` term is a lap-lead bonus in the observed
  mode-6 path.
- RVAs `0x41b1d3..0x41b254` and `0x41b409..0x41b420` assign points
  `1000, 600, 400, 300, 200, 100, 0, 0` and rank credits from 1600 down to 200
  in steps of 200. The result reader sums credit components and reads points
  separately. RVA `0x419aa5..0x419b59` adds race rows to cumulative totals,
  credits money components, and adds points. The rating sort uses strict
  smaller-than comparisons, so equal cumulative points retain prior order.

The formula code is statically shared with selectors 1 and 5 as described
above. Original/native comparisons for the sampled Versus scenarios,
including eight-driver results, validate mode-6 row and display values; they
do not provide natural Championship event inputs or ledger reconciliation.
In particular, the source event counters and participant attribution need
natural evidence in each Championship variant before treating a shared formula
as a complete accounting specification.

## Input-only finish and settlement

On the canonical EXE and DAT above, run `20261213T134119Z-3888686` used
Single Player New, Easy, seed 10000, one human and seven CPUs on DAT 0.
The pilot supplied 387 keyboard spans, SHA-256
`ccadf6420ff0dcdc8d361c5c0f3a40b674b74797672dd79746b4b5463ffe3a10`.
There were no prepared places, money or cars. The batch clock and initial
seed were controlled. The first attempt missed the driver selection and
was discarded. In the longer protocol the first visibility wait expired
but the following main-menu reference matched. The four private frames
at 257, 670, 690 and 710 seconds show the starting garage, results,
rating and next garage. Both launches and a clean exit were observed.

The original count increased at 10615, 10708, 10714, 10768, 10772,
10807, 10829 and 11009. All 10868 (tick, finish count, runout) samples
from 499 through 11366 matched the live native race. P0 finished fourth.
The first runout decrement is visible at 10768. Course 1 subsequently
ran through tick 480 with 481 telemetry records. The native driver
retained the settled session and pressed Start without another purchase.
The same 80-field projection used for launch checks passed on DAT 1.
The first floating-point bit difference was P0 VX at 360 and the maximum
absolute error was 5.551115123125783e-17 on P3 VX at 441. No positions
were supplied to the simulation.

The independent run `20261213T135547Z-3901695` restored the profile and
passed `python3 -m analysis.qa_harness.championship_finish check` under
`mcr.championship-finish.v1`. The two originals had identical input
configuration, full finish stream (SHA-256
`6930f55d54e49f7c2b281747936317844c88596375be8711eab7de650d533d0e`)
and paired opening motion streams (SHA-256
`2f055acd62d09aeb75ee19e72f2c31b754d713628f421642541c21bca709bd62`).
The second race opened with gameplay RNG state 834146970. The results
and rating frames differed only around the pointer. The finish stream
covers the whole runout, while motion samples stop at tick 480 of each race.

The following is a manual transcription of the visible original rows.
Participant IDs use the launch profile order and pinned CPU name table,
independent of finish order. The QA driver calls the production
`RaceSession::complete` and advances both panels. Its emitted values
matched every row in order. The rating screen highlighted the first four,
keeping participant 3 ahead of 4 at zero.

| ID | Kills | Accidents | Extras | Rank | Total | Points |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 7 | 0 | 0 | 200 | 1600 | 1800 | 1000 |
| 6 | 1 | 0 | 150 | 1400 | 1550 | 600 |
| 1 | 0 | 0 | 0 | 1200 | 1200 | 400 |
| 0 | 0 | 0 | 0 | 1000 | 1000 | 300 |
| 2 | 1 | 0 | 250 | 800 | 1050 | 200 |
| 5 | 1 | 0 | 150 | 600 | 750 | 100 |
| 3 | 1 | 0 | 150 | 400 | 550 | 0 |
| 4 | 3 | 0 | 550 | 200 | 750 | 0 |

P0 purchased model 0 for 9800 from 11500. The visible 1700 increased
to 2700 after the 1000 rank award. The next menu shows 300 points, rank
4 and race 2 in League A. These displays bound the net award. They cannot
identify unobserved intermediate writes, every pickup or CPU spending.

## Two-race account and event traces

The opt-in `mcr.circuit-ledger.v1` observer uses the pinned executable and
DAT above. Its shim SHA-256 is
`815afd0eadc5de9101614e657efbfb00f1fe108e7a975b7520c99f570b1668e0`.
The [reproduction commands](../../docs/QA-HARNESS.md#championship-race-ledgers)
use a seeded profile, initial RNG, timed driving keys and ordinary menu clicks.
The observers copy the following state without writing race outcomes.

- **Launch, return and settlement.** The owner calls RVA `0x1ac40` at
  VA `0x419a66`, calls RVA `0x1b1c0` at `0x41b059` before computing
  awards and reaches RVA `0x44750` at `0x419e47` with the settled rows.
  The launch for the next course includes CPU purchases. The three observation
  points require the sequence launch, unsettled, settled, launch. Ghidra
  through REA (`ev_bf660768923ca6b4c73f05804e1a53bd1ccc369bc87d5faae3f7c4ce7aa2b881`)
  supplied the control-flow leads. The stack cleanup at `0x41b0c7`
  and `0x444766` is 8 and 28 bytes respectively. The latter and the
  pushes at `0x419e19..37` establish seven stack arguments including the
  mapping, despite the six-argument decompiler signature.
- **Accounting.** Each snapshot contains owner `+0x3034..+0x36ff`.
  Relative to the enclosing owner, `+0x305c` holds eight award DWORDs per
  participant, `+0x315c` the cumulative rows and `+0x325c` the source by
  victim matrix with negated diagonal. `+0x335c` maps place to participant
  and `+0x337c` is the inverse. Each `+0x33a0 + 0x6c*i` record supplies
  profile at +8, 16 car fields at +12, credits at +0x4c and points at +0x50.
  The checks cover all eight rows at each stage and compare the unsettled
  accounts to launch. Original calls and the native journal keep identity
  distinct from placement. Both circuit modes use `VersusResults` and the
  same signed addition and destruction-matrix reduction.
- **Ranking.** At `0x437039`, RVA `0x36e60` invokes RVA `0x372c0`.
  The latter sorts the index table at +0x1f54 by cumulative points with
  stable ties (`0x43736e..3ab`) and writes the threshold markers at
  +0x1f4c (`0x437462..4a2`). The observer at return `0x4374bc` reads
  eight IDs and eight markers. REA/Ghidra cross-check
  `ev_a8b54d60850a1fa9b9ac05bbdc79aa55262edf9737432df75c5d4198cae7d14a`.
- **Timing.** The checkpoint at `0x41f234` follows movement and current
  rank publication at coordinator +0x41018. It precedes the finish pass at
  `0x41f378`. Timer +0x41014, finish count +0x41058 and places +0x41038
  therefore refer to the previous publication. The 17-word header and
  eight records of 34 integers and seven binary64 values also preserve
  the keys, RNG cursors, damage source, HP, checkpoint, wrong-way state,
  finish locks, event counters, combos, timers and raw matrix.
  [Reader and field list](../qa_harness/circuit_records.py).

### Completed paired comparisons

| Seats | Difficulty | Primary | Repeat | Ticks | Max absolute error | Gameplay draws | CPU buyers |
| --- | --- | --- | --- | ---: | ---: | ---: | --- |
| Single | Easy | `20261213T172321Z-4076163` | `20261213T172752Z-4080763` | 11848 | 5.6843e-14 | 401 | 2, 5, 7 |
| Single | Medium | `20261213T164645Z-4034952` | `20261213T165309Z-4043567` | 11655 | 1.7077e-10 | 348 | 2, 5, 6 |
| Single | Hard | `20261213T171029Z-4062099` | `20261213T171642Z-4069300` | 11675 | 4.5475e-13 | 401 | 2 |
| 1 | Easy | `20261213T190213Z-4193706` | `20261213T190605Z-4230` | 11848 | 5.6843e-14 | 401 | 2, 5, 7 |
| 1 | Medium | `20261213T194250Z-43797` | `20261213T194725Z-50874` | 11655 | 1.7077e-10 | 348 | 2, 5, 6 |
| 1 | Hard | `20261213T191731Z-13600` | `20261213T192203Z-19047` | 11675 | 4.5475e-13 | 401 | 2 |
| 2 | Easy | `20261213T173231Z-4086523` | `20261213T173732Z-4091282` | 12005 | 5.6843e-14 | 365 | 3, 6 |
| 2 | Medium | `20261213T193509Z-33219` | `20261213T193918Z-39092` | 11737 | 7.276e-12 | 387 | 3, 6, 7 |
| 2 | Hard | `20261213T201651Z-90181` | `20261213T202029Z-94431` | 11584 | 9.3259e-15 | 365 | 6 |
| 3 | Easy | `20261213T192525Z-21783` | `20261213T193009Z-26973` | 11888 | 8.3724e-07 | 308 | 7 |
| 3 | Medium | `20261213T175909Z-4121558` | `20261213T183424Z-4160514` | 11679 | 1.819e-12 | 331 | 4, 7 |
| 3 | Hard | `20261213T195711Z-61417` | `20261213T200300Z-72007` | 11698 | 1.819e-12 | 308 | 4, 7 |
| 4 | Easy | `20261213T200743Z-77823` | `20261213T201224Z-83604` | 11988 | 2.4603e-08 | 295 | 5 |
| 4 | Medium | `20261213T190922Z-6787` | `20261213T191318Z-10599` | 11682 | 5.6843e-14 | 329 | 5 |
| 4 | Hard | `20261213T165834Z-4049734` | `20261213T170318Z-4055448` | 11551 | 5.2386e-10 | 295 | 5 |

Every row uses the same original repeat and native error policies.
The number of ticks includes 481 observations after the second launch.
CPU buyers are zero-based participant IDs whose equipment changed in
the shop between the settled and launch observations.

### Single Player Medium

Original runs `20261213T164645Z-4034952` and `20261213T165309Z-4043567`
used seed 10000 and logical script SHA-256
`1ea914007a12bba00d57473e636f987ad948e58ac2ea1dd3d8899570f09cd2ba`.
The original semantic repeat was exact. The stock native replay matched
all discrete fields across 11,655 ticks × 328 values on courses 0 and 1.
The first binary64 bit difference was P0 VX at tick 360 (8.43e-23).
The largest absolute error was 1.70774e-10 on P7 VY at 9283, within the
existing 1e-6 motion policy. Of 44,051 recorded draws, 348 were gameplay
draws compared to the native stream. Profiles 11–17 persisted in order.
The 672 account fields, awards, ratings, slot changes and next menu matched.

| Driver | Start | Extras | Rank credits | Settled | After shop | Points | Next slot |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 1700 | 0 | 1200 | 2900 | 2900 | 400 | 2 |
| 1 | 400 | 100 | 400 | 900 | 900 | 0 | 6 |
| 2 | 1700 | 0 | 1000 | 2700 | 200 | 300 | 3 |
| 3 | 400 | 350 | 200 | 950 | 950 | 0 | 7 |
| 4 | 950 | 350 | 800 | 2100 | 2100 | 200 | 4 |
| 5 | 400 | 100 | 600 | 1100 | 100 | 100 | 5 |
| 6 | 500 | 450 | 1400 | 2350 | 1350 | 600 | 1 |
| 7 | 750 | 0 | 1600 | 2350 | 2350 | 1000 | 0 |

The [pickup ledger](MCR-15-PICKUPS.md#full-race-collections) accounts for
600 credits. At ticks 880, 1028, 2688, 5628 and 7134 the credited pairs
(source, victim) were (3,0), (6,1), (6,2), (4,3) and (6,5). The five
credits contribute 750. A destruction sound at 10721 adds no matrix
entry. The two zero-point recipients retain their rating order, 1 then 3.

### Four-player Hard

The selector-5 pair above keeps profiles 22–25 across both launches. The
four human balances, initially 1700 each, become 2900, 3200, 2000 and 2450.
The 295 gameplay draws out of 26,205 total draws agree with the native
calls. The maximum error is on P7 VX at tick 5319. P5 spends 2000 before
race two. P2 and P6 both earn zero points. The finish order ends in 6, 2
while the stable rating ends in 2, 6. Their starting slots for the next
race remain 7 and 6 respectively for P2 and P6. This separates driver
identity, finish order and rating in a natural local race.

### Reader corrections and rejected evidence

The first reader compared a null segment pointer at car +0xaf8 to a native
index of -1 at tick 0. Initialization at `0x407cf8` and `0x407fa0` clears
the pointer. The crossing at `0x40cb8e` stores a route reference. The
reader now validates alignment and bounds against the recorded route base
and count and hashes the index including the null sentinel. All 328 fields
participate in the repeat signature.

Run `20261213T164953Z-4039397` lost the runner footer after a shell
source edit during execution. The profile was restored. This invalid run
is excluded. In the valid pair the legacy finish stream differed in
DWORD 3, a constant unused Fun limit (+0x41438). Only mode 2 branches at
`0x42132e..35` to `0x42142b` and reads this limit at `0x421450`.
The two initial values were `0x7b494c27` and `0x7ac24c27`. The reader
requires a constant within each race and hashes the other six words
exactly. A changing limit, differing meaningful field, incorrect recipient,
missing release, duplicate settlement or changed tie order fails the
[asset-free controls](../../tests/test_circuit_ledger.py).

## Second course landing precision

The first input-only single-player Easy league attempt
`20261213T174113Z-4097255` is diagnostic. The previous journal SHA-256
`d91faeca9c4a1549e5378d550c20fea7b3c25da3482a4eb08f57c119e18dca7f`
and the landing-only correction first choose different keys on race five at
tick 8520. The comparisons below concern only the common inputs on
race two. These observations do not establish promotion.

For the same pinned build, the first out-of-policy sample in the
328-field circuit ledger was tick 16312 (race two, tick 4945), row 4
VX at +0x738. The original had 0.07455229014158249, the port
0.07455342262983322. The maximum absolute difference during the race
reached 0.000020816922187805176. The first larger shift after position differences below
2e−13 occurred at tick 2175 on row 3. VZ at +0x748 was
0.34431241521153105 versus 0.3443124458259605.

REA Ghidra batch
`ev_2290d71afb4baba5cae45a0feba5e086605303c161a46e95d0c2ed0b95c9a7d`
identified the math helpers. In RVA `0xa0a0`, VAs `0x40a263..275`
compute the face cosine and sine and spill each to a DWORD. The landing
angle spills at `0x40a41b`. Calls at `0x40a423` and `0x40a430` reach
`FCOS` at `0x452832` and `FSIN` at `0x452782`. Only then do
`0x40a428` and `0x40a435` spill to DWORD. The projected terms feed
the QWORD VZ store at `0x40a4c4` and the shared landing factors.

For the native pre-contact angle `0x1.9a9428p-3`, the float sine
overload returned `0x1.97d580p-3`. Evaluating in double and storing
to binary32 gives `0x1.97d57ep-3` and exactly the observed VZ.
The shared [contact pass](../../src/simulation/physics/contact.cpp)
now reuses the face pair for all branches and applies the same
trigonometric rounding at landing. The [synthetic contact regression](../../tests/simulation/original_physics_test.cpp)
uses the native entry velocity on a synthetic face. The same race-two
keys then produced a maximum error of 4.55e−13 over 15489 updates
with no discrete mismatches. The policy remains 1e−6. Other platforms'
math libraries and general bitwise x87 equivalence remain unverified.

## Recovery controls and near-straight turns

The same diagnostic Easy run continued into course 3. A private
fixed-input replay used the staged race-indexed keyboard files with
zero continuation after the stream ended. It reproduced the first
three race and rating panels. The old inputs did not complete the
fourth race in the original. This is a rejected league capture,
retained to localize movement errors. It cannot certify any outcome.

Ghidra resolved the two routines in batches
`ev_77aa9da694f04f7fe512f4dac7d11916a2bef446df6893126df9b12935b5e516`
and
`ev_676dfe266917517fa37670c8d83c6bb77f95a1105bc32002d519ff218958008c`.
Instruction checks on the pinned EXE isolate two effects.

1. At race-four tick 4122, row 6, yaw at +0x770 was
   13.419216107125424 in the original and 13.419216108487619 in
   the landing-corrected port. Health dropped from 21 to 16 on the
   following update. RVA `0xd2b0` loads the recovery coefficient
   from +0x880 as a QWORD and spills it to DWORD at VA `0x40d2e8`
   for steering and `0x40d33b` for throttle. The traction computation
   at `0x4087e1` still uses the full value. With alpha 89/90 and
   steering +1 requested, the previous -0x1.3f6f28p-1 becomes
   -0x1.36322ep-1. The unrounded blend yielded -0x1.363230p-1.
   The resulting DWORD radius at `0x408b49` changed from
   1.2203569412231445 to 1.2203570604324341. This recovered the
   observed yaw and all seven pose and velocity fields at impact.
2. The next shift exceeded 1e−11 in the same row at tick 10295.
   X differed by 1.1641532182693481e−10. The first policy breach
   after the latch correction was row 6 VY at 12397, error 1.29e−6.
   At VA `0x408fed..409015` the signed angle is stored as QWORD,
   then cosine and sine return through x87 and spill separately
   to QWORD. The ordinary CRT paths execute FCOS and FSIN at
   `0x452832` and `0x452782`. For native turn magnitude
   `0x1.3985ac7ce3317p-26` and radius `0x1.98782ep+19`, direct
   binary64 cosine gave `0x1.fffffffffffffp-1`. The extended result
   rounds to `0x1.ffffffffffffep-1` on the QWORD store. The large
   radius magnifies that bit when adding the centre at `0x40908d`.
   The port uses the half-angle identity to round the small decrement
   on the 64-significand-bit grid close to one. Elsewhere it uses
   the platform's extended trig overload. This bounds the observed
   case without claiming full CRT emulation.

The diagnostic widened-trig build compared all 60000 updates of the
fourth race, eight drivers, 34 discrete fields (including normalized
route indices) and seven floating fields each. Maximum absolute error
was 1.4210854715202004e−14, no discrete mismatches, no finish on either
side. Allowing the pilot to choose new keys changes the fourth race
starting at tick 11514. The [motion tests](../../tests/simulation/original_physics_test.cpp)
exercise both control blends and a synthetic radius of 2^19.

### Two-player Hard steering control

Original run `20261213T195206Z-55486` is **invalid for settlement**.
Seven cars finished before the 11999-update recording limit. The script
`ab410c5ef1d65c11a6a7c19ce933653c0ff36b8b1f4579d58957c35c75947aa0`
came from the earlier pilot build. Its first out-of-budget sample was
driver 1 Y at tick 4758, absolute difference 1.2910187221493175e−6.
The corrected build agrees up to the first changed steering decision,
at tick 8892, when its driver 0 supplies mask 5 instead of 1.

To separate pilot feedback from vehicle behavior, the private diagnostic
fed the original two mask bytes per update back through the existing
six-tick keyboard latch. It held the same grid and seed. All 11999 updates
of the 328-field projection passed with the normal 1e−6 continuous bound,
maximum 1.7763568394002505e−15, exact discrete fields and the same
unfinished race. The normalized reference digest was
`ec11b1e3773e3b634404a80818903e2d69d4122063ccb5f408c35a118eea39aa`.
The raw capture and control are retained under
`analysis/raw/mcr15/rejected13/`. The independently generated steering
stream for new recordings is pinned in
[the ledger scenarios](../qa_harness/championship_ledger.py).

## Ten-race cancellation controls

**Static evidence.** REA with Ghidra 12.2 returned all five requested
procedures for the executable above, evidence
`ev_319b0f8dc8124eec8b798c89595569ea3ae1850eeeefbd3d676ca2ca1e237c0d`.
The batch covered RVAs `0x1efe0`, `0x1f960`, `0x231b0`, `0x1b1c0` and
`0x19580`. The instructions resolve two ambiguities in the pseudocode.

- At VA `0x423380..0x42338e`, a comparison with `0x1b` sets the byte
  at `+0x414ad` for Escape. This is an instruction range outside the
  recognized procedures in the inventory. The race loop reads it at
  `0x41f1af`, clears it at `0x41f1c1` and passes a pointer to the result
  at `0x41f1cd..0x41f1d6`. Ghidra omitted this stack argument. The
  handler stores 2 through it at `0x41fb4a` after caching the ordering.
- The zero branch at `0x41f97b..0x41f983` selects the offline dialogs.
  The shared circuit setup stores zero at `+0x16d8` at `0x421f29`.
  `0x41fa99..0x41fab0` therefore opens template `0x65` with Ok and
  Cancel race. Time Trial stores one at `0x422303` and selects `0x8f`,
  adding Start again. The separate template `0x85` has the network
  controls including Leave Game and Kick. The decrement at `0x41fafa`
  followed by subtraction of `0x42f` at `0x41fafd` selects control
  `0x430` for Cancel race. The dialog and caption dump verifies both
  labels and IDs. This corrects the earlier [Fun pause
  interpretation](FUN-MODE-RULE-STATIC.md).

**Input-only observations.** The [league checker](../qa_harness/championship_league.py)
uses seed 10000, Easy, stock purchases and ordinary menu actions. After
1,200 updates, the [observer](../qa_harness/shim/qa_circuit_ledger.h)
posts Escape down and up to the active game window. The isolated runner
then clicks Cancel race at (320, 260) and acknowledges each panel.
It supplies no race result, qualification flags or balances. The last
movement tick is 1199 and the runout counter remains 600. The native
replay uses the same keys and calls `RaceSession::complete` with
`RaceExit::cancelled` after the corresponding update.

| Case | Original run | Independent repeat | Gameplay draws | After final tick | Pickup releases | Maximum absolute error |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Single Player | `20261213T222546Z-334266` | `20261213T224508Z-379947` | 1188 | 115 | 18 | 3.553e−15 |
| Two local players | `20261213T221232Z-308050` | `20261213T223516Z-359383` | 1099 | 58 | 22 | 6.662e−16 |

Each run matched 12,000 updates of 328 fields, every award and all ten
ratings. The first floating-point bit difference was P0 VX at tick 360,
8.4261e−23. The motion tolerance is 1e−6. Discrete fields match exactly.
All humans finished on zero points. The local notices were Alpha then
Bravo. The primary captures `picker-qa-57.ppm` and `picker-qa-58.ppm`
show the two names. All four runs returned to the frontend without
playing the ending. All eight 614-byte championship areas retained
their prior contents. The two pairs passed strict original repeats,
including 6,961 and 9,293 RNG calls across all streams respectively.

**First rejected check.** The reader originally rejected the last 58
draws of the local run as trailing events. At `0x41a0e4..0x41a119` the
coordinator builds CPUs for failed rows before testing for no remaining
humans at `0x41a1da`. The original made two calls each at return sites
`0x41b867` and `0x41b978`, 53 at `0x41bb62` and one at `0x41bc52`.
The native session already emitted the same calls. The [reader](../qa_harness/championship_ledger.py)
now includes these setup calls in the exact site, state and value
comparison even when the next grid never opens. A presentation draw
must precede setup and belong to the actual last movement tick. The
bounded command window ends at tick 24 and cannot identify that tick.
[Negative tests](../../tests/test_circuit_ledger.py) reject a missing
pause, a one-update shift, reordered notices and draws in the wrong phase.

Reproduce with [the league procedure](../../docs/QA-HARNESS.md#uninterrupted-league-observations)
and the observer built with `--circuit-pause` (SHA-256
`f3f56486e3ed4373db3d339f6eb57b1b60b5aa2d209941f33ba16ac0367725f8`).
For the caption IDs, run
`python3 analysis/scripts/dump_frontend_dialogs.py original/asphalt-duell/AsphaltDuell.exe --strings`.
The first probe timed out before the race and the second supplied a
DirectInput mask without opening Pause. The shorter Escape control
`20261213T220707Z-296955` reached race two after 600 updates. These
three probes contribute no ten-race comparisons.

The observations do not cover every interruption time, every simultaneous
object overlap, the network branch or host desktop timing.

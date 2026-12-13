---
title: "Championship accounting and end-of-league static investigation"
summary: "Pinned-binary shared race-row construction, ledger transfer, cancellation path, qualification and progression evidence; natural accounting remains open."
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
while the Championship's natural event values and participant-value
distribution still require runtime accounting evidence. Existing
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

The observed campaign reached `Not Qualified` after ten naturally canceled
races, consistent with cancellation advancing the race count and committing
the same award path. No natural post-cancel row snapshot reconciles the exact
event counters or resulting balances, so the prepared x86 tests below verify
the shared code with constructed state rather than a natural race's numeric
award.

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
pass are established statically; natural local Multiplayer qualification has
not been captured.

### Local-seat qualification branch

After setting participant qualification bytes, the coordinator at VA
`0x419c8b..0x419cc6` asks `FUN_004336b0` (RVA `0x336b0`) for each of four local
seat ordinals. That helper scans eight rows and returns an index for a row whose
two bytes at offsets `+0x78` and `+0x79` are both nonzero. The caller reads that
row's qualification byte; if any of the four mapped rows qualifies, it takes
the `0x419ce2` branch. If none qualifies, it takes `0x419d97`. Thus the shared
transition gate is “at least one mapped local seat qualifies,” not “every
local seat qualifies.” On the qualifying path, the loop at
`0x419ce2..0x419d61` visits all eight participant rows and invokes callback
`0x426c70` with event `0x163` for a row whose qualification byte is zero and
whose byte at participant offset `+0x00` is nonzero. The event's exact user-facing
meaning is not established by this static trace; partial natural qualification
has not been captured. The no-local-qualifier path reaches a separate state
transition. It sets stack byte `+0x13`; at VA `0x419f28..0x419f37` that causes
coordinator dword `+0x304c` to be zeroed before the later save guard.

### Single Player ranking and runtime evidence

The mode-1 branch skips the mode-5 threshold setup at VA
`0x419bb9..0x419bea` and initializes all qualified bytes to zero. The common
ranking pass therefore selects the top four/three score bands (or top one in
league 7), with ties at any cutoff adding all tied rows. These are static
selection rules, not a guaranteed exact number of qualifiers. No positive
natural promotion capture exists in the available evidence; the observed
injected League B screen cannot verify the earned mode-1 qualification result.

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

## Remaining accounting and runtime questions

- The full original race event ledger, internal fields 0–2 and balances
  for each CPU. The [driven opening](MCR-15-PICKUPS.md) observes one
  pickup. This result table cannot establish every event recipient or
  the handling of simultaneous events.
- Natural original cancellation, local race settlement, repeated UI
  actions and end-to-end balances beyond race one.
- Natural confirmation of the static qualification results: no naturally
  earned promotion has been captured. Mode 5 leagues 0–6 use the inclusive
  points threshold alone; mode 1 and mode 5 league 7 use the ranking pass.
- The exact user-facing effect of local event `0x163` and the natural result of
  partial local qualification, though the static branch enters the shared
  transition when at least one mapped local seat qualifies.
- Natural confirmation of the promotion increment, league maximum, final outcome and all save/delete
  consequences for each completion and elimination branch.
- The [pickup evidence](MCR-15-PICKUPS.md) covers the opening collection.
  Simultaneous contacts and later respawns still need original comparisons.
- The exact balance mutations from Championship purchases and race awards
  across subsequent races.

The next evidence step is to capture additional finishes and cancellation
in mode 1 and local mode 5, with pre/post participant balances, all eight
result dwords and ordered event channels, then reconcile beginning balance +
each delta = final balance separately for credits and points. Prepared inputs around the mode-5
thresholds can test the static qualification branches but cannot establish
natural accounting or qualification. Include an independent original repeat
before treating a new runtime channel as a regression oracle.

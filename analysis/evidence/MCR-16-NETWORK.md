---
title: "LAN session and input observations"
summary: "Two isolated English DirectPlay instances, role-specific screens and the network input queue."
category: evidence
status: in-progress
tags:
  - network
  - multiplayer
  - evidence
---

# MCR-16 reference observations

The reference is [ADR-0001](../../docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md),
EXE SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
The [DirectPlay setup](FRONTEND-NETWORK.md) pins the four additional files.
All addresses below are RVAs. Use `objdump -d -M intel` with image base
`0x400000`. Resolve indirect slots against the local Wine
`windows/dplay.h` IDirectPlay4 declaration. No original packets are needed
by native players.

## Static findings

- The imports at `30e0e`, `30e76`, `310f3`, `31249`, `31283` and `314c6`
  lead to provider selection and object creation. Session enumeration
  uses slot `+34` at `31adc`, `31b7f` and `31f40` with callback `31980`.
  Host Create pushes 8 at `42446` before calling `31d40`. The descriptor
  receives the limit at `31e4c`. Open uses slot `+60` at `31e95` for
  creation and `32075` for Join. The host writes byte `+38` at `31ead`.
  `33090` reads that byte. CreatePlayer uses slot `+18` at `3215b`.
- Seat lookup `336b0` scans eight records with stride `0x48` and counts
  records whose bytes at `+78` and `+79` are both nonzero. A missing
  ordinal returns -1. Local input uses this lookup at `35632`.
  [Qualification](MCR-15-ACCOUNTING.md#network-seat-and-caption-branch)
  calls it at `19c9c` and `19cb3` and reaches `32450` at `19d45`.
  Removal checks both flags and uses GetMessageQueue and DestroyPlayer
  at `324ac` and `324c8`. Which captions appear on other peers needs
  runtime coverage.
- The non-host [emblem request](FRONTEND-EMBLEM.md#static-reading) from
  `2ec3d` reaches `365f0`. Instructions `36609..3661d` form
  `101 * index` and write bytes 3 at offset 1 and 1 at offset 0.
  In contrast, `35625..356f7` iterates four local ordinals and writes tag
  4, three command bytes and length 4 at `356cf..356ef`.
  The network worker checks the host byte at `35288`. Its host branch
  `35390` polls local controls, calls `33970`, queues data and sends
  through `339c0`. The client branch `352d0` polls and sends through
  `33880`. Calls at `338e6` and `33a00` use tags `65` and `66`.
  The sender reaches SendEx (slot `+c4`) at `33202`, flags `201`.
  Receive (slot `+64`, `328b6`) is drained at `32820`. Zero sender
  takes system handling. Application dispatch `32ac0` resolves sender and
  recipient, then indexes tables at `32fec` and `32fa4`. Tags `65` and
  `66` resolve to `32b8c` (host) and `32c09` (client) respectively.
- Network race entry `1f3d0` is called at `2226c` and `22dda`. It runs
  `201b0` once at `1f4f3` and in the loop at `1f6ed`. The signed
  remainder by four of coordinator tick `+16d4` gates input at
  `1f60a..1f61c`. On zero remainder, `1f62a` calls `480e0`. A false
  return at `1f680..1f682` repeats the poll before the next simulation
  step, with message pump `26870` and pause `1f960` still reachable.
  At `1f990` the network pause request passes zero to `35710`. The
  modal uses template `85` at `1fa44`. Control `51e` is checked on
  return. The host can call `35710` with one again at `1fa92`.
  `355b0` returns null on empty count `+cacc`. Otherwise it advances a
  six-bit ring cursor and returns a group of eight 101-byte records.
  The writer at `35440` selects host `+cc6c` or client `+cc70`.
  `48105..48166` checks the active byte, tag 4 and the `ff` sentinel,
  sign extends the three command bytes and calls `d2b0`. The sentinel
  follows a separate path at `4816d`. The loop reads the remaining
  group count through `36a60` and accounts for elapsed time at
  `1f68f..1f6e7`.

**Inference.** Both peers simulate. Input bundles are queued at four-tick
boundaries with a host distribution step. These instructions alone do not
establish exact tick agreement, RNG ownership, CPU scheduling or latency.

## Original screens

Private run IDs refer to `analysis/raw/runtime-traces/mcr03/followup/`.
The first manual run `20261215T035843Z-1839390` used two default Player
names and the ordinary uninstrumented driver. The named run
`20261215T040507Z-1846435` seeded disposable profiles. Both got to Main
on both peers after the host left. The first used forced Wine shutdown.
The second timed out waiting for the host desktop to vanish after Quit.
The game process had exited while Wine explorer and dplaysvr remained.
The driver now checks the application processes separately.

| Action | Host | Guest |
| --- | --- | --- |
| Multiplayer, TCP/IP, Ok | Empty list, Join dimmed | After host Create, a selected row and enabled Join |
| Guest joins | Guest name red, Kick beside it, join line, Ok dimmed | Ready enabled, mode buttons dimmed |
| Guest Ready | Guest name white and Ok enabled | Ready dimmed |
| Host Cancel then Yes | Exit question, then Main | Host quit notice, Ok to Main |

The two Player names were admitted in the manual pair. In the named pair
Echo occupied the first row and Alpha the second. The same profiles in
`20261215T040713Z-1848801` gave Alpha first and Echo second. The initial
screen checker failed by assuming Kick would be on row one. These samples
show why a fixed row cannot identify the guest. They do not explain the
ordering algorithm.

## Seed and simulation ownership

At `1917c` the clock import is GetTickCount (IAT RVA `5c088`). The
network flag at selector `+3024` sends the value through `19198` to
`33c50`. Its host test at `33c56` leads to the seed call `4ebf0` at
`33c64`, then a four-byte argument with application tag 9 through
`330e0` at `33c81`. The client path waits for byte `+473a` for up
to 600 iterations of Sleep(50), IAT RVA `5c074`. Receive dispatch
`32e89..32e95` seeds with the dword at payload +4 and sets that byte.
The seed function writes the stream at RVA `6f1ec` and resets the draw
counter at `6f1f0`. The generator at `4fcb0` reads and writes a
different word at `70c4c` and returns bits 16..30.

Both network loops call the common `201b0` step. It tests tick modulo
four at `20213..2022b`, tests mask 2 on participant flags
`+2af9c + 4*i` at `20244` and calls the
[CPU controller](MCR-14-CPU.md) at `20250` before the common car step
at `2027d`. The network branch does not replace this call with a
host-only simulation. Inference from the instructions is local CPU
computation on both peers from the host seed and distributed commands.
A pair without CPUs cannot verify that inference for a full grid.

## First two-car observation

Run `20261215T040959Z-1852812` was a manually gated pilot with separate
English profiles, the early LNP1 observer and direct key schedules.
It is evidence for the specific transitions below. It lacks the second
RNG stream and accounting counters of the final observer. Frame numbers
are local to this run and omit the `frame-` prefix.

| Action | Host | Guest |
| --- | --- | --- |
| Host Kick, No | Really kick Echo? then lobby, 91/93 | Still in lobby |
| Guest cycles its own emblem | Changed appearance, 96 | Changed appearance, 95 |
| Ready then host changes to Versus | Ok remains enabled, 99/101 | Ready stays dimmed, 102 |
| Ok | Versus Options with Medium, 4 laps, 6 computers and 10,000, 104 | Read-only with Cancel, 105 |
| Host changes sliders | 1 lap, 0 computers, 55,000, 112 | Mirrored 1 and 0, 110 |
| Independent purchases | Alpha buys Micro for 9,800 leaving 45,200, 119/122 | Echo buys Small for 10,000 leaving 45,000, 118/124 |
| Host Start first | 0x8A, Alpha Ready and Echo Chatting, Kick and Quit Game, 126 | Garage, 127 |
| Guest Start | Active course selector, 131 | Read-only course, Cancel enabled, 129 |
| Host Escape | 0x85, Surrender, Kick, dimmed Ok and Quit Game, 142 | Surrender, Ready and Leave Game, 144 |
| Guest Ready, host Ok | Ok enabled, 147, then driving, 149 | Ready dimmed, 146, then driving |
| Guest Escape and surrender, then host surrender | Both lines and disabled Surrender, 156 | Echo surrender line and disabled Surrender, 153 |
| Guest Ready, host Ok | Results, 161. Overall Rating, 169 | Results, 162. Garage before host leaves results, 166 |
| Guest Start first | Garage, 174, then active course, 176 | 0x8A, Alpha Chatting, Echo Ready, Leave Game, 173 |
| Rematch, guest Escape then Leave and Yes | Row reads Dropped, departure line and enabled Ok, 186 | Confirmation, 182, Main, 184 |
| Host Quit Game then Yes | Confirmation, 188, Main, 190 | Main |

The first Win32 Escape was used after XTest Escape failed to pause.
Both traces have an initial coordinator call at tick 0 followed by
loop ticks 0 through 8303 for round 1. All 8,305 sampled records agreed
bitwise on LNP1 shared fields. The guest made 344,642 failed input polls
and the host one. Wall time, poll counts and local requests are private.
The first paused samples stopped at host tick 6647 and guest tick 6655.
After the guest paused they had both reached 7695. No claim of same
wall-clock presentation follows from agreement at a common tick.

Countdown stage 3 appeared on tick 359. Both requested acceleration at
408. Host row 0 showed target 1 at 412 and guest row 1 at 416. Opposite
steering requested from tick 528 appeared as −1 and +1 on both peers
from 532 through 579. Both targets cleared at 580. After both surrendered,
the simulation advanced for another 608 records. Final places were
1 and 0 respectively, zero based. Echo earned 1,600 and 1,000 points,
Alpha 1,400 and 600. Both garages showed 46,600. The initial lateral
positions 0.177 and −0.021 swapped on the second launch. The second
race ended through Leave, with different trace lengths. It is excluded
from the complete race comparison.

The first automated lobby run with both observed Main exits was
`20261215T041724Z-1859078`. Both this run and the LNP1 pilot recorded
the separate forced Wine cleanup status 1. A later trial
`20261215T041930Z-1861353` lost its outer controller during options.
The driver continued with manual supervision through both exits and
prefix cleanup. The missing post-run hashes disqualify it as a repeat.

## Typed chat and Kick

Uninstrumented run `20261215T042651Z-1869280` clicked the guest edit
at (228,375), then sent Q, W and Enter as separate 80 ms Win32
scan-code holds to the guest. The focused foreground class was
AsphaltDuell each time. Clicking inserted an empty `Echo>` line
(guest 95). The guest field showed lowercase q (97), then qw (99).
After Enter the field cleared and both peers displayed `Echo> qw`
under the empty line (guest 101, host 102). The thresholded caption
masks for that line matched. Host Kick reached Really kick Echo? (104).
Yes removed the guest and enabled host Ok (107). The guest received
You have been kicked by the host! (108), then Ok returned to Main (111).
The remaining host cancelled and confirmed. Both games exited through
Main. These observations extend [the earlier XTest experiments](FRONTEND-NETWORK.md).
Message size, character coverage, editing shortcuts and rate limits
remain open.

**Static context.** The lobby calls `362c0` at `2e934`. The five
controls 4ef, 4f0, 4f2, 4f3, 4f4 are loaded at `362cf..36318` from
`+cad5` with stride 71. At `3631a..3633d` the edit field 4e6 is
bound to a buffer at `+cc38` cleared with 12 dword stores and a
word store. The length argument is 50. The lobby passes local ordinal
zero through `336b0` to `36350` at `2ed63..2ed77`. The same ordinal
is visible at `18619..1862d` and `346fc..34710`. By contrast, the
garage passes a field at `+8fa8` at `1cbf2..1cbff`. At `36359`
a missing seat (−1) returns. The host test at `3637e` selects a
buffer at `+cc70` or `+cc6c`. The stores from `363a3..36447`
combine the name returned at `363b5`, delimiter at RVA `64020`
(greater-than and space), and edit text. They store a length byte
equal to the string length plus two and clear the 50 bytes at
`3644a..36451`. The refresh at `36580` loops over the same five
labels and calls virtual slot +10 at `365dd`. These are storage
bounds. Maximum accepted keystrokes and multi-seat attribution in each
screen remain unverified.

## First natural race

The feedback pilot in `20261215T042326Z-1865837` used keyboard commands
alone on A1, one lap, zero CPUs. The guest launched later and owned
row 0 (resource 280), the host row 1 (266). The first place publication
was guest tick 3184, then host tick 3185. Both peers recorded lap 1 for
each driver. On the two results screens (host 121, guest 122) Echo
received 200 extras plus 1,600 rank credits and 1,000 points. Alpha
received 200 plus 1,400 and 600 points. Both proceeded to rating and
the next race. The pilot observer LNP2 SHA-256 was
`41dc5cf4931ac0fe83d3f95c120ab80b956bd57163f3a0b999108b6a85d6fd15`.
All 3,785 first-round records through loop tick 3783 agreed on the
sampled fields. LNP2 omitted the selector RNG, its counter and two
completion counters. These exploratory captures do not supply a final
LNP3 repeat.

## LNP3 natural finish and independent repeat

Both runs used the same paired observer
`d09eafa395f71fa06c1753c6e424491162ad024f91868da199fae9dfc8823d1e`
on the pinned media. Source base was `9b00e19` with this change in
progress. The [reproduction commands](../../docs/QA-HARNESS.md#paired-original-lan-observations)
are the `finish --capture inputs` route and the two forms of `lan_ticks`.
The schema is `mcr.lan.original-ticks.v3`. Each row compares every
shared field bit for bit. Each pair also compares thresholded standings
regions on results and rating. Private inputs, wall times, poll counts
and interrupted round two remain outside the equality claim.

| First race | A | B |
| --- | --- | --- |
| Run under followup | `20261215T043235Z-1875503` | `20261215T043739Z-1880040` |
| Matching rows, including init | 3,911 of 3,911 | 3,828 of 3,828 |
| Last tick | 3,909 | 3,826 |
| Host and guest elapsed ms | 41,362 and 42,260 | 37,670 and 38,122 |
| Host and guest failed input polls | 4,370 and 15,773 | 3,920 and 14,996 |
| Inferred initial selector seed | 547744084 | 548021306 |
| Selector draws at init and exit | 68 and 68 | 60 and 60 |
| Host and guest first throttle | 416 and 592 | 420 and 588 |
| Host and guest place publication | 3008 and 3311 | 3004 and 3228 |
| Rank, extras, total, points for Alpha | 1600, 0, 1600, 1000 | 1600, 200, 1800, 1000 |
| Rank, extras, total, points for Echo | 1400, 0, 1400, 600 | 1400, 100, 1500, 600 |
| Results screens | host 141, guest 142 | host 118, guest 119 |

Both games crossed the finish, showed matching standings within each
run, reached the next start, handled guest Leave and host Quit, and
exited through Main. Server cleanup returned 1 separately. Neither
game wrote the other peer's pilot file. The guest went through rating
and into the garage while the host remained on results. The two
drivers retained the same models, rows and places in A and B.

**Independent comparison failed exact equality.** At row 1, tick 0, the
first differing field was `rng`, `0xf88df2fb` versus `0x625c9841`
(XOR `0x9ad16aba`). No numeric tolerance. Reversing the verified
selector LCG through the recorded draw count plus its initial step
yields the seeds above. The host's live time seed, independent feedback
inputs and variable queue timing preclude assuming identical streams.
The two runs also differ in extras. The pilot and monitor do not set
the clock or write simulation state. These experiments support comparing
at committed ticks inside a session and freezing an explicit seed for
native replay.

A prior cold launch `20261215T042946Z-1872558` exceeded the window
deadline under build load. A later pause experiment
`20261215T044213Z-1885011` resumed successfully but damage shortened
the HUD health fill past the initial detector. The controller timed
out and forced cleanup. Neither run qualifies. The revised LAP detector
checks the fixed HUD border, excludes menu overlays and distinguished
all accepted screenshots in A, B and the interrupted trial, including
the damaged health bar at host frame 136.

## Opposite turns, departures and seat counts

The same LNP3 observer and media as A and B supplied the first two
rows. Both were the `versus --capture inputs` route. Let tick 0
denote the first loop step. Local requests began at 408 for throttle
and 528 for opposite turns. Steering signs below are −1 for host,
+1 for guest. The script pauses from both sides, resumes, surrenders,
advances each peer separately, starts again and leaves mid-race.

| Run | First throttle, host / guest | First steer, host / guest | Both places published | Matching rows |
| --- | --- | --- | --- | --- |
| `20261215T044636Z-1889434` | 412 / 416 | 532 / 544 | 1848 | 2449 of 2449 |
| `20261215T045508Z-1898979` | 412 / 416 | 528 / 536 | 1744 | 2345 of 2345 |

The complete first rounds had matching results and rating masks
within each pair. The independent repeat failed exact equality at
initial `rng` (`f9ec1770` vs `c0552d94`, XOR `39b93ae4`).
`20261215T045021Z-1893622` missed a final confirmation and lacks
post-run verification. A retry now requires reobserving the same
dialog. The uninstrumented `20261215T045854Z-1903885` followed the
same screen sequence. This control does not measure timing overhead.
`withdraw --capture inputs`, `20261215T050810Z-1916340`, has 2445
matching rows and both matching masks. The guest reached the garage
and left while the host was still reading results.

The uninstrumented Kick repeat was `20261215T050152Z-1907724`.
Lobby runs with 1 + 1, 2 + 1 and 4 + 4 local seats were
`20261215T050321Z-1909651`, `20261215T050453Z-1911922` and
`20261215T050628Z-1914197`. The last shows all eight names on both
sides (host 45, guest 44). Only the host sees four live Kick buttons
and four red remote names before Ready. This proves admission for
these arrangements, leaving overflow and three original computers open.

## Mixed grid and render cadence

In `mixed --capture inputs`, run `20261215T051107Z-1919830`, two
humans and six computers drove on A1. Exact peer agreement **failed**
on 1922 of 2405 rows. The first failure, row 484 at tick 482, was
`effects_rng` (`b738ab16` vs `8df9fef2`, XOR `3ac155e4`).
The full per-field comparison shows zero errors elsewhere, including
all eight sets of command bytes, car, lap and accounting probes, the
selector stream, and both screen masks. This is compatible with the
local CPU call identified above. It is not proof of equal internal
controller state.

At 481 both effects streams were `b738ab16`. At 482 the guest had
advanced exactly 60 applications of the verified LCG at `4fcb0` and
the host zero. At 483 each advanced 61 from its own previous state.
Render submission at `1f739` follows conditional branches `1f723`
and `1f72c`. It leads through `215de`, `20ec3` and the three draws
per sample at `bfda..c036`. See [the sampled emission loop](MCR-15-VIEWS.md#emission-and-sorting).
A rendered boost plume on just one side is consistent with a gap
of 60. The observer does not count renders or identify draw callers,
so this explanation remains an inference. The comparison reports
every differing field even if effects diverge first.

In the independent mixed repeat `20261215T052948Z-1938392` (same
LNP3 observer), 1983 of 2473 rows failed, again only `effects_rng`.
At tick 489 the host held `f4c99fd7` and the guest had advanced
120 draws to `4995272f` (XOR `bd5cb8f8`). Both results and rating
masks matched within this pair. Between the two runs the first
failure is the live seed stream at initialization (`c2ffff74`
versus `e5670021`, XOR `2798ff55`). The CPU resources, positions
and outcome also differ across runs. This precludes using agreement
between independently seeded races as an acceptance criterion.

## Surrender and classification

On the same pinned executable, coordinator initialization at
`1ecea..1ecf8` passes `+414c8` to `47ed0`, which retains it at
input object `+54` (`47f08`). After the special command branch
`4816d..48198`, an active row has taken 1,000,000 damage with
source −1 (`ef00`, signed upper check at `ef16`, subtraction at
`ef70`). Even an inactive row gets car byte `+b0a` and its array
entry set to one. At activation expiry `84bc..84d2` reloads the
timer to 1000 when that byte is set.

The network loop calls `233f0` at `1f633` immediately after polling
and **before** the coordinator step at `1f6ed`. The routine scans
the flags in ascending participant order. For each flagged,
unclassified driver it searches downwards from participant count
minus one for a free place (`2341b..23438`), clears availability,
increments total and (unless controller bit 2 is set) human counts,
clears the flag and sets the car's finish lock (`2343a..23462`).
This uses the opposite end of the same place table as
[normal classification](MCR-14-RESULTS.md#lap-finish-classification-and-place-assignment).

In the second mixed pair, both peers at tick 1871 showed active
human rows with 32 and 60 health, unclassified and unlocked. At
1872 both were inactive, locked and classified 7 and 6 with signed
health −999968 and −999940. Both remained inactive through 2471.
A computer still finished in place 0 at 2445. This supports the
static order and 600 inclusive steps. The trace does not observe
the intermediate request bytes or a mid-activation surrender.

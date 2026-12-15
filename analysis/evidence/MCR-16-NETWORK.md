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

## Versus replay and quarter-turn velocity

The LNP3 step hook returns from `201b0`. Normal classification runs
after that boundary through `1f868` → `21320`. Thus the matching native
projection uses the previous place and timer with **this** tick's lap
and rank. Surrender follows the earlier, separate path above. The
replayer reads the observed throttle, steer and button targets at
four-tick boundaries, identifies 266 and 280 by the vehicle resource,
and recovers the host seed by inverting the counted selector draws.
It supplies commands to two native games, with no position, timer,
effect seed or settlement writes.

Original runs `20261215T043235Z-1875503` and `20261215T043739Z-1880040`
gave 3,911 and 3,828 samples on A1. Initial native replays **failed**
strict comparison at ticks 416 and 420 respectively. In both cases
the first difference was row 0 VX `bda2caf4f7355555` against
`bda2caf4f734899a` (XOR `1dccf`). There were 1,073 and 638 mismatching
samples, all planar velocity, with maximum absolute errors
`8.12312041042387e-21` and `1.0164395367051604e-20`. Both results
and rating text masks agreed in each pair. Every mismatching sample
had yaw 1.570796327, 3.141592654 or 4.712388981.

**Instructions.** The movement wrapper at `852d` calls `8590`.
The neutral-steer snap at `8982..8a50` uses 6.283185308 for the
return conversion. `8a56..8a86` calls the cosine and sine helpers
(`52800` and `52750`), multiplies by cosine of pitch and stores
QWORD forward X and Y at +750 and +758. The helpers execute FCOS
at `52832` and FSIN at `52782`. At `8eda..8f06` the grip branch
multiplies by +848, divides by +8b8, multiplies by +750 and adds to
+738. The first forward impulse from rest is 5/120.

**Independent arithmetic check.** For an input of 1.570796327 on
this x86-64 machine, FCOS produced `-0xe.1837b968p-36`. Library
cosine of the same extended value gave `-0xe.1837b9676733ae9p-36`.
Storing as binary64 and multiplying by the impulse reproduced both
first differing words exactly. The FCOS residual implies a reduction
constant equal to `0x3243f6a8885a308d3 / 2^65`. Subtracting the
binary64 high part then the remainder `0x1.1a6p-54` before rotating
the quadrant also recovered the small FSIN and FCOS components at
the next two snapped axes. This is a portable model for the snapped
quarter turns only. Unrelated angles and initialization routines
retain their previous fidelity limits. The asset-free
`test_lan_quarter_turn_heading` covers the three observed axes.

## Waiting panel and dropped drivers

In the first A1 run, a comparison of frame 113 in RGB565 against the
pinned DAT's full-screen images 140 through 157 gave 42.149% equal
pixels for 150, including the visible sky and race lights outside
the dialog. The next candidate was 148 at 5.868%. The waiting panel
covers much of the screen. Resource 150 is the inferred backdrop.
The lobby join notice was absent from options, garage and waiting
(frames 93, 109, 113). Mixed repeat frames 95 and 104 show the six
computer names and emblems, with empty statuses in both 0x8A and 0x85.

Exploratory Championship pair `20261215T110229Z-2050457` showed
Medium on both screens (82, 83). The guest saw the host's Easy
change with dimmed controls (85, 86). Each had 11,500. Buying Micro
and Small left 1,700 and 1,500. Both garage panels displayed 0,
1,400 and League A (94, 96). The first host Start left the guest
shopping (98–100). The guest's Start launched A1 directly with six
computers. The guest paused. After both surrendered, the host saw
both rows Ready and both surrender messages (116). Alpha earned
400 in seventh, Echo 200 in eighth, both zero points (119, 120).
Both saw the same rating (122, 124). Guest Start before host left
rating showed Statistics for the host (129), then Chatting after
the host advanced (133). The host then saw 2,100 credits (134).

On A2 the host clicked Kick and confirmed (142). The guest saw
the kick notice and reached Main (145, 147). On the host the
driver name changed to Dropped and the status and emblem were
empty. The chat said Echo had left, also seen on a lobby Kick.
After the host surrendered and resumed, both human rows were
inactive and classified in the final 600 samples. Dropped still
received eighth place and a 200-credit row (151) with no emblem
in the rating (153). The host reached the next garage with 2,500
(156) and Main (160). Both games stayed in their sandbox. The
guest had entered the attract movie before final Quit, causing a
timeout and forced cleanup. This run is exploratory evidence only.

## Timed Fun modes on the original pair

These six LNP3 sessions all used two human drivers, world 41,
the one-minute limit and opposite turns in the first command
sequence. The host chose the variant and limit. The client saw the
settings with no active selector. Micro and Small left balances of
200 and 0. The host waited after Start while the guest could still
shop. The guest advanced from the rating first and waited while the
host read its rating. Once the host advanced both saw the course
selector again, with no intervening garage. Both entered the second
arena, paused, left and returned to Main. No computer control or
computer selector was visible in this route.

| Variant | Run | Inferred host seed | Selector draws at setup → last | First two resources |
| --- | --- | ---: | --- | --- |
| Deathmatch | `20261215T055659Z-1963660` | 552795593 | 116 → 116 | 280, 266 |
| Deathmatch | `20261215T060238Z-1968188` | 553139086 | 164 → 164 | 266, 280 |
| Capture | `20261215T060805Z-1973093` | 553430617 | 137 → 141 | 280, 266 |
| Capture | `20261215T061229Z-1976280` | 553665326 | 121 → 121 | 280, 266 |
| Keep | `20261215T054647Z-1954559` | 552155784 | 82 → 82 | 266, 280 |
| Keep | `20261215T055146Z-1959334` | 552461109 | 69 → 69 | 280, 266 |

Within each pair all 8,160 records (initialization plus ticks 0
through 8,158) and results and rating masks agreed. Each ended
with finish count 2 and timer 1. Both scores were zero, with places
0 and 1 in participant order. These runs cover timed expiry and
tied scoring only. The live seeds, vehicle assignment and input
delivery times can differ between runs.

The strict cross-run check `lan_ticks --repeat` failed on the
initial selector word for all three variants. Deathmatch gave
`10ee299c` versus `29d4a8cd`, Capture `55378cc3` versus
`c48afed0`, Keep `60b8270d` versus `e297508b`. Each had
8,160 differing samples. The text masks also differed for
Deathmatch and Keep. The different resource order is visible
in those tied standings.

## Championship pair and independent repeat

`lan_original championship --capture inputs` used the same LNP3 observer
and default arrow schedules as the two-car pair. Capture sources were
based on `3fa9425a216f92d43e2b5c47e60f3802ee8c3eb3` with the Championship
scenario added. Both accepted runs reached Main, then Quit on both
desktops. The launcher status was 1 after the runner confirmed that
both game processes had exited. An earlier attempt
`20261215T111146Z-2058282` timed out matching a cursor-over Ok mask
against an idle button. Frame 162 supplied a separate idle caption
gate. That attempt has no passing manifest.

| Isolated run | Inferred selector seed | Setup draws | A1 resource order for the humans | First published places | Peer equality |
| --- | ---: | ---: | --- | ---: | --- |
| `20261215T111758Z-2063293` | 572051957 | 222 | 280, 266 | 856 | 1,457 / 1,457 |
| `20261215T112320Z-2068574` | 572364890 | 227 | 266, 280 | 1,000 | 1,601 / 1,601 |

Both used Easy, 11,500 credits, Micro for Alpha, Small for Echo
and six CPU drivers. During an eight-second guest delay the host
remained in 0x8A and neither observer saw an initialization step.
After launch the guest opened 0x85. Both players surrendered there
before resuming. Both captures showed no new steps under the panel.
Participant rows 0 and 1 took zero-based places 7 and 6 respectively
on the same tick in each run. Results and rating masks matched
between peers. In the second run the host's Alpha was eighth for 200
credits and the guest's Echo seventh for 400 (frame 130).
The guest advanced before the host. On A2 the host kicked the
guest and then surrendered. The host's results included Dropped
in seventh for 400 and Alpha in eighth for 200 (156). The host
advanced to the garage while the guest held the kick notice.
A2 after Kick is a single-machine observation.

For `mcr.lan.original-ticks.v3`, strict A1 repeat equality fails
on the initial RNG word at row 1, tick 0 (`93c5007a` versus
`17c7aa1e`, XOR `8402aa64`). No numerical tolerance. A1 selected
stream SHA-256, host then guest, in table order, including local
clocks and input fields excluded from the shared comparison:

```text
5a366b650ef318ccd5a9eb1cdbaca6a6ca0f1934018ef589a66929e0af71ab3f
12e3b2ef216bd21cdfa7b99e81013cd5212234163ad04c67ea4ac1f68603cc32
35319cc80f5b5eb91b1e98cc509249649f56a7783cb2233750d47f6a95c7e823
758c0e0037449237e24ea3f5890e48f1c514405631a3757ffb159083f58169e1
```

## Two local drivers and a third on the guest

Exploratory pair `20261215T112922Z-2073538` used two local drivers on
the host and one on the guest. Each entered the garage independently.
Pressing Start as Alpha opened Bravo's vehicle selector, then the host
waited while Echo finished shopping. The host had two 640 × 220 views
(frame 114) and the guest one full view (115). Both host views remained
after Bravo surrendered (125). The button dimmed on that visit (120),
then disappeared when the panel was opened again (127). The results
showed Bravo eighth, Alpha seventh and Echo sixth. The prior chat
was gone in the next garage (145). Clicking the empty chat field on
Bravo's turn sent a line from Bravo to the guest (150). It was still
visible on the host's course screen (155) and guest pause screen
behind “Host has quit the game!” (164).

`seats --seats 21 --capture inputs` reproduces this route. Initial
capture `20261215T113910Z-2081528` ordered Echo, Alpha, Bravo before
the five computer opponents, as opposed to Alpha, Bravo, Echo in
the exploration. Host frame 107 has Kick in row one and Surrender
in rows two and three. On tick 984 Bravo held place 7 (zero based).
At tick 1736 Echo received place 6 and Alpha place 5. This is
consistent with ascending participant order in the simultaneous
[surrender scan](#surrender-and-classification). Both screens agree
on results and rating. Strict LNP3 agreement **failed** on 1,851
of 2,337 observations, first at tick 485, with the effects generator
`e0c43d9e` against `e89f9772` (XOR `085baaec`). No other sampled
field differed. This is the same category of discrepancy as the
[mixed grid](#mixed-grid-and-render-cadence). Seed 573317449 was
inferred. SHA-256 of the first race streams, host then guest, was
`f9d81eb4db8a93cfa44545065376a620d7f84a2aac4d8d4111f9a4721d3415ec`
and `45469d2c28d7768d997416f85cf0dc25a703ede16be99840156dd45608e3e260`.
The observer supplied arrow keys for each peer's first seat. This
does not measure Bravo's steering or loadout button bindings.

The independent repeat `20261215T114934Z-2089808` observed Bravo
receiving place 7 at tick 692. Alpha and Echo received places 6 and
5 at 1444. The two masks agreed within this pair. The strict failure
was again confined to effects RNG (1,562 of 2,045 records, first
at tick 482, zero against `c99857f4`). The repeat seed was 573900476.
The two host captures first differed at initialization in the selector
stream (`1da82436` vs `9094b84c`). Driver order and end panels
differed. A repeat under live clocks establishes the behavior of the
controls, without deterministic equality across launches. The repeat
host and guest first-round streams were
`3e31f488127e7cc2c29ef07c886e0527d6a726be1e2bcf5507cce432e9aeac5c`
and `0aed7eb10028ba9d6170ee9a207c2a8f66433cc3dbf969fdf6ae29e23a55e51a`.

## Strict Versus replays after the quarter-turn change

Replayed [natural finish A and B](#lnp3-natural-finish-and-independent-repeat)
with `mcr.lan.cross.v1` and two native Linux x86-64 release executables.
The native builds used base `3fa9425` and the source digest
`6c0b49038badae4746fee784f1c6d5617cc7ad9cfa2e0bc22c8eb824c7be5424`
from `lan_application.source_digest`. The GCC 16.2.1 executable was
`ee1ea7058024ff08bb2f18f07e4b3c286bde6b5fdae6bdfbdfde9334d789fe0b`.
Clang 23.1.5 was
`7f65d5101c8ffad6937d56829ce6dabdc0de5c386f4ca840d38b4ed3e173c84e`.

| Capture | Replay directory suffix | Host and guest | Frames drawn | Exact LNP3 observations including init | Native contacts and collections | Awards in row order |
| --- | --- | --- | --- | --- | --- | --- |
| A | `20261215T115048.535313Z-replay` | Clang and GCC | 491 and 482 | 3,911 / 3,911 | 1 and 2 | 1,600 / 1,000 and 1,400 / 600 |
| B | `20261215T114943.093179Z-replay` | GCC and Clang | 472 and 395 | 3,828 / 3,828 | 1 and 3 | 1,800 / 1,000 and 1,500 / 600 |

No differing fields or bits, maximum absolute error zero. All eight
results and rating region comparisons passed. The native peers agreed
on every MCRJ1 shared record and both ledgers. In B they recorded
definition 5 for rows 0, 0 and 1 at ticks 1233, 1910 and 3021,
then damage to 1 from 0 and to 0 from 1 at tick 3308. LNP3 observes
health, command targets, per-driver counters and attribution, without
the native collision callback list. These replays ran with accelerated
clocks. They test state, input delivery and standings, with no claim
about response times, unobserved fields or live driving.

SHA-256 of delivered command scripts, host then guest, and native
shared journal digest, in table order.

```text
A 12f3fa661eaf29397628e7c974681f5cb340e0fca85504080f992dfdf8dd85c9
  69dd8e9421fd5212ff93e3acfc3da8f9d6782078f9667bc18a44bf9a56ef99f6
  780093cd5d59c08e0a5d37e47fae9a8f76bea6125e01f864bbe28a4d42c5b848
B a6b6f2d4a609fe24d202f5362f3dc53dcaf25487c97bfe6902c21437e0be95c0
  126a882af628160076ead9184c1523f00b6adec83af6e8eca14debae35aceda0
  ce874613ed4ced2439888220cbb913d5b44af4b2bf34be08025cfccfc4ef4480
```

## Four local drivers on each computer

`seats --seats 44 --capture inputs` exercised eight humans on two
machines with the same LNP3 observer, pinned media and base `3fa9425`.
Both `20261215T120000Z-2100534` (frames 120, 121) and
`20261215T141335Z-2216984` (113, 114) showed four separate views on
each display. Four Surrender buttons on each side covered the eight
rows without overlap. After all eight surrenders, each game assigned
places 7 down to 0 in row order on one tick, 1080 or 864 respectively.
Results and rating masks agreed between the two participants in each
run. Both passed the second course launch, host pause, host quit and
guest notice checks, then both windows closed via Main.

For `mcr.lan.original-ticks.v3`, strict shared agreement within each
first race passed all 1,681 and 1,465 samples respectively. Maximum
error zero. Inferred seeds were 574536939 and 582538631. The strict
repeat between launches failed immediately on RNG, row 1 at tick 0,
`b813268a` vs `84544332` (XOR `3c4765b8`, second against first).
Resources, starting grid and duration also differed. First race
stream SHA-256 values, host then guest in chronological order:

```text
6aa63591dd039512444cd0ad9f83cc2b64eb019442d36056cc99fabb8d66af4e
94cbd5a67cc352bdc9dd0f1a7e8ba71bf8f6939965f2b0f0e5c46d490a95d656
0948fe56a355710aac8c10413de4e0796d04f1bf2c48387a497e558bbe09c56d
cd8ca7ee0f5c118915cad95a9f29d67b11a1398bdd419986ccb299ba31eb4ed7
```

Three incomplete attempts earn no coverage. In `2110389` the host
advanced to tick 1471 while the guest remained on the pause panel at
819 despite the Ready and Ok actions. Runs `2119383` and `2132339`
reached the host's exit confirmation during the rematch and timed out
on the pressed Yes image. Increasing dwell for one conditional retry
did not eliminate that failure. The successful repeat used no
concurrent builds. A cause for the intermittent Wine behavior remains
unverified. These captures do not establish how DirectPlay handles a
third computer or a ninth participant.

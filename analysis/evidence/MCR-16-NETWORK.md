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

## Arena replay investigations

**Stationary contact.** A replay of timed Deathmatch
`20261215T060238Z-1968188` first disagreed at step 805 in driver
zero's X velocity, original `8000000000000000` vs native
`0000000000000000`. The other differing fields were Y and Z
velocity, all with zero absolute error. This still failed strict
comparison on 7,354 of 8,160 samples.

In the barrier response called at `20344`, `9e18..30` multiplies
the X velocity and normal, negates the product with FCHS, subtracts
the Y product with FSUBP, then scales and stores a float. At
`9e34..54` it subtracts the products in the other axis, scales and
stores a float **before** reversing the sign. The recombination at
`9e58..92` rounds both results to float before writing doubles.
The earlier native expressions reversed a sum and interchanged
subtraction operands. They yield a different sign for some exact
zeros. The native contact pass now follows the two negations in
order. The synthetic stationary wall probe in
`tests/simulation/original_physics_test.cpp` checks both signs.

**Deathmatch table.** The timed results panel also failed its
mask comparison on both machines. It lacked the second participant's
column. The [accounting path](MCR-15-ACCOUNTING.md#shared-race-row-construction-for-selectors-1-5-and-6)
negates the destruction matrix diagonal at `1b27a` and excludes it
from fields 0 and 1. The caller at `19e13..47` passes pointers to
the order, matrix and result rows, retained at `4479c..af`.
`44e62..7c` formats one numbered heading per participant. The
`45104..13c` loop uses **both** axes of the sorted order to read
`matrix[8 * attacker + victim]`. At `4513e..17a` it adds the signed
diagonal back to the sum of the first two result fields. The
[prepared solo evidence](FUN-MODE-RULE-STATIC.md#deathmatch-results-matrix-and-self-destruction)
distinguishes this signed Total from the score. The native standings
now carry those cells through to the panel and settlement digest.
The session tests cover a nontrivial permutation and a negative
self cell.

## Fun objectives and the runout boundary

**Projection.** LNP3 alone contains score, health, lifecycle, controls
and the destruction matrix. The separate, opt-in `objectives` build
also writes LNF2 with each corresponding row. Its SHA-256 is
`73eca860385946185debb5dbc0217f362d07e3f4ba81f86badb2480abc8ab497`.
The ordinary paired observer still hashes to
`d09eafa395f71fa06c1753c6e424491162ad024f91868da199fae9dfc8823d1e`.
Both use the same three checked callers. The added projection is a
read-only sample at the coordinator return, before the network loop's
finish test. It does not set RNG, scores, positions, time or damage.
The driving harness sends keyboard bits only. The clocks, placement
of flags and delivery times are live.

The pilot `2229979` reached a natural point and the end table. It
timed out looking for the unequipped HUD at the left edge of the
health bar, which is different with an item fitted. The route now
checks both edges and every purchase. The first complete trials
`2235981` and `2241542` used experimental LNF1
(`eb7c33b1724bf16d93d424347383ad3dd01ff68b8ddf05088a52e766591b4d98`).
They **failed** the original-peer check on all 1,177 and 1,190 rows,
first at `flag_x` (row 1, XOR `1005e`). LNP3 agreed. The failures
were in the three flag coordinates and the Keep timer in Deathmatch.

**Instruction check.** At `22d57..5f`, variant zero jumps to
`22dbf` (owner = -1) and skips flag allocation and the three stores
at `23126..48`. Only a Keep pickup initializes the active countdown
at `207f6..20820`. The [mode rules](FUN-MODE-RULE-STATIC.md#flag-modes-variants-1-and-2)
describe its decrement and reset. LNF2 writes zero without consulting
the unused position storage in Deathmatch or the inactive timer.
It checks every owner and all coordinates in the flag modes, including
a moving carrier. At `20989..9b4`, a nonnegative owner selects the
vehicle at `+234b8 + 0xbb8 * owner`. `ed70..edae` tests activity
and signed face, then converts three consecutive doubles starting at
`+6f8` to floats at `+41444`. The native arena uses those coordinates
for its map and retains the last position during a lost contact.
Sprite frame selection and occlusion remain approximate.

**First score replay.** In `20261215T143206Z-2246837`, tick 580
credited Alpha, incremented row 0 column 1 and deactivated Echo.
Both locks were zero and the timer was 600. At 581 both locks were set,
both places were published and the timer was 599. Echo was active
again at 700. The first native attempt agreed on those fields, every
LNF2 sample and both end masks, but failed at 581, car 0 X
`401716e7510a9630` vs `401716c179b7de7f` (XOR `2628bd484f`).
The native step had allowed one extra motion before consuming the
lock. After the sampled return, `1f868` calls `21320` and writes
`+23f8b + row * 0xbb8` (vehicle `+ad3`) at `2147e` on exact
score equality or `214d4` for a negative signed timer. The lock
already clears input at `8515..21` and adds drag at `8cdd..8d05`
in the next step. The arena now sets that lock before motion.
`lan-fun` keeps the accelerator held across expiry to check it.

Release replay `20261215T145326.278785Z-replay` against `2246837`
then matched all 1,181 steps in both projections, including the
previously failing bit pattern. All four Results and Rating row masks
matched. `20261215T143528Z-2251886` is a failed attempt at an
independent repeat. The turn ended after 60 delivered steps, the shots
missed and neither peer reached Results within the bound.

**Independent repeat.** `20261215T145317Z-2268955` put Alpha second.
The peers agreed on 1,194 LNP3/LNF2 samples and both end masks. The
win occurred at tick 593. Strict repeat against `2246837` **failed**
at the initial RNG word `73d16ca1` vs `fa6adbac`, XOR `89bbb70d`.
LNF2 first differed in length (1,194 vs 1,181).

## Pickup counters and result columns

**Observed failure.** The one-minute Capture replay
`20261215T145730.234254Z-replay` against `1973093` differed only in
car 1's repair statistic at tick 558 onward, 7,601 samples of 8,160.
LNP3 read `+990 = 0`. Native reported 1 (XOR 1). Health and RNG agreed.
The two Rating masks matched. The two Results masks failed. The
next run `20261215T145847.687029Z-replay` was incomplete.
A reader and caller loaded on opposite sides of a test edit
disagreed over the `first_check` argument. No mixed-version result
is used as acceptance.

**Static.** The [item dispatch](MCR-13-PICKUP-REPLACEMENT.md#1-static-audit-static)
passes event 4 for repair and 5 for ammunition. The caller at
`22d08..12` passes the variant at `+368` to `ecf0`, which stores it
at vehicle `+aec`. At `eb50..61` the incremented selector chooses
a target through `ecd8`. Only the circuit branch at `eb68`
increments `+980 + 4 * event` (`eb6c..74`). In Deathmatch, events
4 and 5 reach `ec1a..4d`, updating the combo and 180-tick timer.
The two flag variants enter at `ec58` and `ec80`. Both store 1
to the combo at `ecc6`. The timer uses three times the 120 Hz
clock divided by two, with CDQ, subtraction and SAR for signed
truncation. The native event now keeps the statistics separate
from the banner, including on repeat contacts.

**Presentation.** Dialog `0x7c` has 50-pixel controls at X 213, 263,
313, 363 and 413 (header IDs `477`–`47a` and `47c`). Original
`1973093`, host frame 164, places Rank, Player and Points on the
first, third and fifth. The native player and points centers were
five pixels left. The entire header from 213 through 462 is shaded.
In Deathmatch, original `2246837` retains background plates for the
other six unused victim columns. Native now paints those controls too.
The comparator checks bright text in the row bands and excludes plate
colors, the pointer and the rest of the screen.

**Scope of contention tests.** The native `lan-fun` fixture makes
two eligible cars touch a single flag, repair and ammunition in
one object pass. Only the first receives them. With that car inactive
the second gets all three. Another test retires the current Keep
carrier, drives the second to the new flag and checks the first
periodic point. Those synthetic checks do not establish that these
exact simultaneous overlaps occurred in the paired original games.

## Capture score observations

The LNF2 controller used the face graph from the local arena and
each player's own LNP3 car pose. Each keyboard steered to the ground
flag. The carrier then drove to the midpoint of the first capture
segment. Neither script set position, score, ownership or RNG.

| Original pair | Seed inferred | First owner | Tick acquired → scored | Shared samples |
| --- | ---: | --- | --- | ---: |
| `20261215T145642Z-2275092` | 585127321 | Alpha, row 1 | 1340 → 1853 | 2,454 |
| `20261215T150339Z-2286205` | 585547711 | Echo, row 1 | 3204 → 9243 | 9,844 |

Both pairs completed a rematch launch, guest leave and host quit.
Within each pair all LNP3 and LNF2 samples and both end masks
matched. New ground coordinates appeared at the scoring tick. The
independent repeat against the first run failed immediately on
`e2ec3579` vs `b57b5b5b` (RNG XOR `57976e22`) and `c0700000` vs
`40340000` (flag X XOR `80440000`). Launches do not produce fixed
positions or durations.

Original `20261215T150000Z-2280806` also reached a second arena.
The guest's frame 113 shows the Leave confirmation. Frame 115,
after Yes, reads “Server timed out, connection lost!” over the
confirmation and the paused table. The driver failed waiting for
Main. The timing cause is unknown. This is an incomplete run,
excluded from the comparison.

## Keep score observations

Both original runs used a score limit of one in the menu. In Keep
that means ten points. Alpha (resource 266, row 1) held the flag all
the way to expiry. Both peers matched on every LNP3 and LNF2 field
and end-panel mask within each pair.

| Pair | Seed inferred | First point | Second | Tenth | Lock first visible | Last step | Samples |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `20261215T150827Z-2293277` | 585833270 | 1873 | 2113 | 4041 | 4042 | 4640 | 4,642 |
| `20261215T151216Z-2298824` | 586055617 | 2652 | 2892 | 4820 | 4821 | 5419 | 5,421 |

The counter read 239 on pickup. A further 240 updates earned
point two and left the counter at 240. Later points came every
241 updates. The counter stayed at 240 during the last 599 steps.
The independent repeat first differed at initialization on RNG
`1af96d83` vs `cb900ff4` (XOR `d1696277`) and flag Y `c0870000`
vs `3f700000` (XOR `fff70000`). The comparison includes the
unequal lengths.

## Steering, rank and place on a capture

First divergence against pair `2275092` was car 1 at tick 706.
The yaw word was identical, as was X velocity. Y velocity was
`bfc2b0b180b15d51` in the original and `bfc2b0b180b15d52` in
the native replay (XOR 3, absolute error 2.7755575615628914e-17).
At `90c8..de` the code calls `52800` and `52750` and stores two
QWORDs. At `90f6..9102` it multiplies by the signed speed. An
independent x87 arithmetic probe on yaw `0x1.842f73a1ec65ap+1`
reproduced the FSIN at `52782`. The extended result was
`0xd.e9355f5f5f92bffp-7`, one step below the library result
`0xd.e9355f5f5f92cp-7`. Rounding the former to binary64 before
multiplying by `-0x1.57f379ef95142p+0` gives the observed bits.
The portable implementation extends the earlier two-part quadrant
reduction to steered headings. This tests the captured range only.

Two more records differed. On tick 1853 the original still gave
the carrier rank 1 even as the winning score appeared. On 1854
its rank was 0 but place was 1. At `206fb..20756` the coordinator
indexes the negated score by previous rank (`+41018`) before
handling the flag at `2077e..209c5`. At `20a10..36` strictly
better pairs are exchanged, with the JLE at `20a18` skipping equal
keys. A third car can reverse two tied rows. `20a88` publishes
zero-based ranks. After the observer returns, `1f868` calls
`21320`. The finish path at `2147e..214e6` sets the lock and
copies these ranks to `+41038`. This repeats on runout updates.
The native HUD, end report, place projection and shared checks now
use this order. With both changes the comparison passed all 2,454
samples and all four end masks on Linux x86-64.

## Per-seat delivery

LNP3 shows the command targets after motion. It cannot distinguish
a new command with unchanged values from a seat with no record.
In Capture pair `2286205`, replaying every observed target as a
new command first differed at tick 1428 in guest X
(`bffd66b1bf2a3b2b` vs `bffd66f57906116e`). The car was off-road
and throttle decayed on each step. The replay failed to finish.
The first Keep comparison against `2293277` differed at 1688 during
a spin in guest X (`3fde4bc027380c28` vs `3fde4bdd00182a4b`).
Pair `2298824` first differed at tick 2540 in guest X
(`4017a38d154bf38c` vs `4017a38582ea66d4`). The latter differed
on 2,880 of 5,421 records. Both Keep replays still matched the
complete objective stream and end masks. No tolerance was added.

At `354ec..35502` a single nonempty tag-4 record sets a group flag.
At `3551e..3553f` that flag admits the group. For every participant
`48105..48166` tests length and tag before calling `d2b0`. Missing
rows do not refresh smoothed controls. The network cadence is
different from the offline six-tick input path. In particular the
throttle multiplier at `861b` and spin scaling at `8803..66`
operate on the stored throttle between refreshes.

The read-only LND1 addition observes the return of `355b0` at
`480ea` and records the delivered and retired bitmaps for each
dequeued group. It does not log payloads. Writes occur after
the queue lock is released. Observer SHA-256
`443a65a14775961256188facebb2440886cb7d07e4e2348592c7a94a274d0b8a`.
The older LNP3-only and LNP3/LNF2 builds retain their earlier hashes.
Both roles in `20261215T160601Z-2350825` reached a second match.
Among 610 first-match windows the host saw 560 both-seat and 50
host-only groups. Guest rematch Leave again showed the server
timeout (frame 168). This is an incomplete run. Subsequent LND1
experiments use host Quit in the rematch with a separate guest
notice gate. Original group omissions in the two earlier Keep runs
remain an inference because those runs lack LND1.

A second failed exit, `20261215T161021Z-2357550`, used host Pause
and host Quit. Even after the second press the host image stayed
on the highlighted Yes at frames 178 through 208. In
`20261215T161654Z-2364112` the controller process stopped during the
first Capture race. Reattaching for guest Pause, host Quit and both
Main exits succeeded. The changed inputs disqualify that run.
`20261215T162605Z-2372813` reached the rematch but stalled on host
confirmation despite the other player opening the pause panel.
The cause of these original exit stalls remains unverified.

### Scored matches with command presence

These observations used the delivery observer above, base
`ba227e37599c34542b7e5a94ba0bb825587ae944`, guest Pause on the
second match, host Quit and guest dismissal. Both applications had
to exit via Main before the runner shut the Wine servers down.
For each accepted run the two original peers are compared first.
The following native comparison uses the original selector seed,
both local input scripts and the same participant order. Every
dequeued window is checked, including windows with identical input
values and a different presence mask. No numerical allowance.

The Keep pair `20261215T170247Z-2406304` contains 4,151 synchronized
observations. Keep `2369164` and this pair both had the guest as
participant zero. Of 1,038 deliveries in the latter, 91 were host-only.
The two launches first differ at tick 0 in the selector RNG
(`4a4a4177` versus `d313dd1f`, XOR `99599c68`), in the flag X word
(`bfb40000` versus `c0520000`, XOR `7fe60000`) and at tick 32 in
delivery (2 versus 3). No claim of strict repeat equality.

Capture `20261215T170711Z-2412691` exceeded the 210-second results
deadline. The pilot had possession but oscillated near a corner.
Both processes were still in the first match at tick 22,155. The
runner performed forced cleanup (Wine status 1). Excluded.

### Last bit of the heading during a slide

The first native Keep replay of `2406304` differed at tick 1336 in
participant zero's X velocity (`3fbd61018ecfe247` in the original
versus `3fbd61018ecfe249`, XOR `e`). Only X velocity differed, on
40 records. Maximum error was 1.1102230246251565e-16. All LND1,
LNF2 and panel comparisons passed. The prior yaw and both velocity
components agreed exactly. This failure persisted with the portable
quarter-turn reduction used at the previous checkpoint.

At RVA `91f0`, `FUN_00408590` calls `52800` with yaw. After the
pitch cosine the FMULP at `9200` and FSTP QWORD at `9202` publish
forward X. At `9271..927d` the game multiplies that value by the
drive increment and adds the post-drag velocity. The lateral
contribution at `9352..935e` precedes the final writeback. For
the shared yaw `0x1.128f08c1eca5cp+1`, a standalone Linux x86-64
probe of FCOS (opcode D9 FF at `52832`) returned
`-0x8.b0c6712d4080cp-4`. Both the library and reduced forms
returned `-0x8.b0c6712d4080bffp-4`. The former is exactly on
a binary64 tie. The two stores produce `-0x1.1618ce25a8102p-1`
and `-0x1.1618ce25a8101p-1` respectively.

The asset-free test `test_lan_sliding_heading` starts from the
tick 1335 velocity and yaw, model 1 on a flat plane. An inferred
wheelbase `0x1.383cf4p-3` reproduces the single-precision radius
`0x1.63ca68p-1`. Changing just the heading calculation in the probe
reproduced both velocity words. Replaying the original through two
test binaries with that change agreed on all 4,151 records, 1,038
delivery groups and four panels. The test binary SHA-256 was
`8137a957e0b2aa5dafb635cb91d9f996875104f3cbad5b4ae10ad08ebe806c5f`.
The native path now uses the separate FCOS and FSIN instructions
where GNU-style x87 extended precision is available. This is
evidence for the tested Intel processor. The portable reduction
remains available on other targets. Neither other processors nor
different floating-point libraries have been certified for LAN play.

### Scored flag repeats

In `20261215T171352Z-2422019` and `20261215T171825Z-2428457` the
host was participant zero. It took the flag on ticks 1956 and 1188
respectively. The score went to 1 and the carrier cleared on ticks
4150 and 1844. Runout started one tick later. The two games reached
the next launch, guest pause, host quit and Main exits in both runs.
LNP3, LNF2 and LND1 agree exactly within each pair. As with Keep,
the independent starts are different. Comparing the later capture
to the earlier, first differences occur at tick 0 in RNG
(`c00a9d0e` vs `5c726dde`, XOR `9c78f0d0`) and flag X (`3f700000`
vs `c0960000`, XOR `ffe60000`). The largest absolute differences
in flag X/Y/Z are 9.690258502960205, 10.12765121459961 and 0.
The first differing delivery is at 12 (1 vs 3).

| Mode and original | Inferred seed | LNP3 and LNF2 records | LND1 groups | Host only | First score | Winning score |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Keep 2369164 | 590265517 | 4541 | 1135 | 84 | 1772 | 3940 |
| Keep 2406304 | 592733485 | 4151 | 1038 | 91 | 1382 | 3550 |
| Capture 2422019 | 593398416 | 4751 | 1188 | 98 | 4150 | 4150 |
| Capture 2428457 | 593675708 | 2445 | 611 | 56 | 1844 | 1844 |

LNP3 log SHA-256 values from `mcr.lan.original-ticks.v3` identify
the exact inputs. Host and guest logs include local clock values.

| Pair | Host | Guest |
| --- | --- | --- |
| 2369164 | `840ccb5a3d88630d1ab38c7794d92508f1080ae5876dac60f41f1d25f825f078` | `49cecb64acf503b111cbf197b528a325ca75ad9136696c341dea52d21b2ba9bb` |
| 2406304 | `9b7d1b2d386252c30aff8ed1b5552d3aafef12a09159b55da5c791e13d22bfe8` | `ca9a4241bae25f446c3dff0b70c94e71bf7b16819fe094a111c80110387d1073` |
| 2422019 | `ce6f7d0a75df2be77d3b2f4be851206ce918708a5fa0afae2e3b9396e6560e53` | `a394d3242aac4ff2b6a8e1af55498441172328500c3d4cadd939d0f2cfbc5565` |
| 2428457 | `3cdfa1ef5de017ac421f67f1154df670bf61fe93d1b61ec78b1276060c740879` | `022db2a8711e265789f08651543b38e33b6999c70b33dc06f55130c5d8f77e65` |

Against Release GCC SHA-256
`e287dff789218ae944dac73e2ad9edcd6226bf8e0db835d7754b27e2f9eee486`
at engine source digest
`d84be4da1fd7536e3bda0ddf405cb84b34ba15427fa8462c162cde5095e05a19`
on base `ba227e37599c34542b7e5a94ba0bb825587ae944`, each of the
four native replays passed with zero differing bits on the shared
projection. LNF2 agreed on every row including flag location
(maximum absolute error 0 for X, Y and Z). LND1 agreed for every
group. Both end panels matched for both peers per run. This covers
15,888 records and 3,972 groups, using each original match's own
delivered input. It does not establish equality of successive starts
or measure real-time latency. The earlier three failures without
delivery records remain unresolved.

## Championship first league and elimination

Exploratory pair `20261215T172530Z-2437999` (revision `ba227e37`,
`--capture inputs`) repeated the A1 retirement route for ten
consecutive Easy races: the guest paused at the first lap, both
drivers selected Surrender and the guest resumed. The pair finished
courses A1–A5 twice with six CPU drivers. `lan_ticks --round N` found
exact peer agreement on every shared field for rounds 2–10 (13,265
observations), with equal results and rating masks on both peers in
each round. The verifier rejects round 1 of this run (`incomplete
two-car settlement`) because its scenario label, `first_league`, is
not one it recognizes; round 1 is outside the count.

After the tenth Overall Rating each peer showed `0x91` (*GAME OVER*,
“You haven't qualified!”) naming only its own local driver: Echo on
the guest (frame 462), Alpha on the host (frame 467). “Really bad!”
returned each game to Main (475, 479). No session notice appeared.

Static reading of the post-race body (see the
[accounting note](MCR-15-ACCOUNTING.md#network-seat-and-caption-branch)):
when no mapped local seat qualifies, the body reaches `0x419d97`. A
host first calls `0x433df0(2)`. Both roles then call `0x432180`,
which calls `IDirectPlay4::Close` (vtable `+0x10`) when the manager's
session flag is set and frees the provider state (`0x430ec0`). A peer
that keeps at least one qualifying seat instead formats localized
caption `0x163` (`"%s could not qualify!"`, record `0x4697a0`) for
each unqualified human row, adds it to the chat (`0x4359f0`) and
removes that seat through `0x432450`.

The certified `lan_original league --capture inputs` repeat
`20261215T191929Z-2549549` followed the same route. `lan_ticks --round N`
found exact peer agreement in all ten rounds: 15,378 observations
(1,461, 1,577, 1,481, 1,577, 1,533, 1,517, 1,533, 1,549, 1,597 and
1,553), with equal results and rating masks. The effects stream
(`effects_rng`) starts at zero after the fresh process start and each
round continues from the previous round's last value (`0xcd6f19ea`
after round 1, `0xdd29442e` after round 10). Neither game resets it
between races.

### One peer qualifies

Pairs `20261215T181821Z-2505043` and `20261215T184742Z-2524235` used
the same route, except that the host drove A1, A2 and A1 again
(races 1, 2 and 6) with a waypoint pilot while the guest surrendered
every race. Both finished league A on Easy with Alpha 2,100 points
(sixth) and Echo 0 (eighth), equal on both ratings (frames 395, 397).

- **Guest (no qualifying seat).** Overall Rating OK led directly to
  Game Over naming Echo (394, 403). “Really bad!” returned to Main
  (2524235 frame 405). No network notice appeared.
- **Host (qualifying seat).** Overall Rating OK led to New League
  (“Qualified for a new league!”, “Next league: League B”, 399).
  The host was not shown a Game Over for the remote driver. Its OK
  opened the League B game menu with 7,300 credits, 0 points and
  1,600 needed. The chat panel contained exactly one line, “Echo
  could not qualify!” (2524235 frame 400). It was unchanged after
  the guest reached Main (404): no “has left the game!” line
  appeared for the departed peer.
- Between earlier races the host game menu chat was empty (358),
  although surrender lines had been shown on the race panel.

The runs are consistent with the static branch: the remote seat is
removed before the guest closes its session, so the departure adds
no message. Pair `20261215T183500Z-2516286` attempted the reverse
(guest driving races 1 and 6, host surrendering), but the guest
pilot finished seventh both times and both peers saw Game Over. The
[host elimination](#host-fails-to-qualify) was recorded later.

**Native consequence.** The earlier native spectator mode has no
original counterpart and is removed. After the agreed settlement a
guest with no remaining seat closes its session and shows Results,
Overall Rating and Game Over locally, then Main. Peers that keep a
seat post `0x163` and replace the departed seats with CPUs.

### Host fails to qualify

Pair `20261215T224049Z-2648733` (15 December) reversed the roles on
the same route and media. The guest bought the default Micro and drove
A1, A2, A1 and A2 (races 1, 2, 6 and 7) with a waypoint pilot,
finishing fifth, fourth, first and fifth. The host surrendered every
race. After race 10 both ratings showed Echo (guest) on 1,700 points,
above the 1,600 threshold, and Alpha (host) on 0 (host frame 0609,
guest 0611).

- Both peers showed the race 10 Results and then their Overall
  Rating. The guest waited on its Rating.
- The host's Rating OK changed **both** screens to Game Over with
  “You haven't qualified!” and only “Alpha” (host 0613, guest 0614).
  The guest's change happened without guest input. Neither peer showed
  a notice or a qualification screen for Echo.
- The host's “Really bad!” returned **both** peers to Main together
  (host 0623, guest 0624). The guest showed no notice; it was still
  on Main in later frames (0626, 0629).

These guest frames were later found to repeat the host's image (see
the shared-display artifact below): the barrier analysis places the
host's session close before any Results, and the guest window ignored
every click in this run (its first Results OK, two Game Over clicks and
Quit on Main). Scripted shutdown then timed out waiting for the guest to
exit. The runner cleaned up the processes and prefixes.

**Follow-up attempts (16 December).** Five more bounded pairs tried
to bring a qualified guest to that Game Over and press its
“Really bad!” before the host's, logging each attempt with a frame.
None reached the test:

- `20261216T032614Z-2752786` and `20261216T034303Z-2761957`: the
  guest drove four and six races and finished league A on 1,200 and
  1,000 points, below 1,600. In the first, with both humans
  eliminated, the host's Rating OK did not move the waiting guest; it
  stayed on Overall Rating for over 60 s. This is the terminal route,
  not the one under test.
- `20261216T040417Z-2771498`, `20261216T042549Z-2779383` and
  `20261216T044733Z-2787789`: the guest drove eight races, but the
  diagnostic script removed the pilot file as soon as the guest
  finished race 10. The QA observer then ends the process by design
  (`ExitProcess(83)`), so the guest window disappeared. The third run
  also used a transient observer with a doubled frame budget; the
  tracked header was restored and is unchanged.
- `20261216T050843Z-2795143`: with the pilot file kept, both peers'
  last rows are race 10 tick 13,501 (eight finishers, timer 1). The
  guest's frame then stayed identical for 600 s until the runner's
  30-minute cap. The barrier analysis below explains it: the guest
  was waiting in stage 3.

**Static route at the end of the league (16 December).** Disassembly
of the pinned executable explains the guest-first question without
relying on screenshots. `FUN_00419580` runs the following after the race
10 points and qualifier block, on every peer:

1. `0x433df0(1)` at `0x419cd5`.
2. BL is set when any of this machine's four local seats (`0x4336b0`)
   holds a qualifying row (`0x419c8b..cc6`). It is per machine, not
   league-wide.
3. With BL, for each unqualified human row: chat `0x163`
   (“%s could not qualify!”) and `0x432450(row)`. Then `0x433df0(2)`
   and `0x433df0(3)` (`0x419d7d`, `0x419d90`).
4. Without BL: a host calls `0x433df0(2)` only (`0x419db9`), then every
   such peer calls `0x432180` (IDirectPlay4 `Close`) and `0x435220`,
   which stops the network thread. Results, Overall Rating and Game
   Over follow only after this block.

`FUN_00433df0(stage)` is a blocking barrier that pumps no window
messages. The host writes `+0x48ad[i] = stage` for its local players,
polls every 100 ms (`Sleep`, `0x45c074`) until every in-use player
reports that stage, then broadcasts message `0xd` (`0x4333a0`). A guest
clears `+0x48ac` and sends message `0xc` with the stage for each local
player every 100 ms until `+0x48ac` becomes non-zero. The network
thread (`0x435260`, guest branch `0x4352d0` → `0x433250` → pump
`0x432820`) dispatches messages through `FUN_00432ac0`: the type byte
indexes the byte table at `0x432fec`, so type `0xc` reaches
`0x432e6e` (stores the stage report) and type `0xd` reaches
`0x432e7d`. That store, `+0x48ac = 1`, is the only one in the
executable that sets the flag (the other two references are the
barrier's own clear and test), and the barrier at `0x433e5b` is the only
sender of type `0xd`. The guest loop has no timeout and does not check
the session.

When the host's seats all fail and a guest seat qualifies, the host
therefore leaves after stage 2 and closes its session, while the guest
enters stage 3 and waits for a release that no peer will send. The
original guest never reaches its Results, Overall Rating or Game Over;
its main thread stays in the barrier until the process is killed.

**Shared-display artifact.** In the one-display pairs above, both Wine
desktops overlap on one Xvfb. A raised guest window whose thread does
not repaint keeps the pixels of the host window that was on top, so
guest screenshots repeated the host's screens. This explains the
“guest follows the host” frames in `20261215T224049Z-2648733` and the
ignored guest clicks: Results, Game Over and Main in those guest frames
were the host's images. The QA harness now offers `--split-displays`,
which gives each peer its own Xvfb.

**Split-display confirmation.** Diagnostic pairs `win12`–`win21`
(16 December) were spent on harness limits: on one display the guest's
screenshots repeated the host's image or froze while the host had
focus, and with two displays (`--split-displays`) two llvmpipe pools
starved the DirectPlay keepalive (“Server timed out”) until each was
limited to two threads. Two runs stopped at a race start that left the
guest on the in-race panel (“Chatting”); the next script could press
Ready! there but did not need to.

Pair `20261216T135803Z-2985770` (`--split-displays`, one seat each)
then played all ten races of league A. Both race loops stopped at race
10 tick 13,803. The host's Overall Rating showed Echo (guest) fourth on
3,200 points and Alpha (host) last on 0 (host frame 0346). The host
then went through Results, Overall Rating, Game Over “Alpha” (0350) and
Main (0366). After each host step, after three guest clicks (Really
bad!, Results OK, screen centre) and every 10 s for 60 s after the
host reached Main, the guest frame was pixel-identical to its final
race 10 frame (0343 to 0383). The guest's game process stayed alive and
sleeping, using about 0.4 s of CPU in those two minutes. Static and
observed behaviour agree: an original guest whose host is eliminated
cannot leave first or follow; it hangs in barrier 3.

**Native consequence** ([D-51](../../docs/DEVIATIONS.md)). Native play
does not reproduce the hang. A host whose seats all fail a non-final
league keeps the session through its Results and Overall Rating. Its
Rating OK (`Op::advance`) moves every peer to phase `ending`; each
guest, on any screen of the next league, shows Game Over naming the
host's newly removed drivers, the dialog the original guest code would
reach after stage 3. From there each peer's own OK returns it to Main
with no notice: a guest sends Bye `left`, the host Bye `eliminated`.
A host that leaves or is lost first ends the guest's session under the
same Game Over, which stays up without a notice until the guest's OK.
The original guest would continue to New League after that dialog
(its seat qualified), which is impossible without a host; native
guests return to Main. Native run
`20261216T054315.526545Z-promotion` (`--host-out`, rules 5) showed the
guest's Game Over matching the original “Alpha” notice mask. With the
current rule, native run `20261216T150255.536604Z-promotion` (two
release applications, `--host-out`) showed the guest's own OK bring it
to Main with no notice while the host stayed on Game Over; the host's
OK then brought it to Main, and neither peer kept a socket.
`lan-championship` covers guest-first, host-first and host-lost
endings.

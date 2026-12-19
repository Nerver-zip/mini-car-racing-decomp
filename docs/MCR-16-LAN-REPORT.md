---
title: "MCR-16 native LAN multiplayer"
summary: "Linux play instructions, protocol choices, validation matrix and limits of the original comparisons."
category: tracking
status: in-progress
tags:
  - mcr-16
  - multiplayer
  - report
---

# Native LAN multiplayer

The base is `9b00e19979c9fd64a98ce0546357915c045b7a5d`. This branch
adds native-to-native Linux play. The [design decision](decisions/0003-NATIVE-LAN.md)
and [wire specification](../formats/NATIVE-LAN.md) describe the boundary
for future ports. The [reference observations](../analysis/evidence/MCR-16-NETWORK.md)
use two copies of the pinned game on isolated loopback. DirectPlay
interoperability is outside this protocol.

## Play on two Linux machines

1. Build the same revision on both machines. Follow the
   [local data instructions](DEVELOPMENT.md#run-with-local-game-data) on each.
   Use a trusted IPv4 LAN where the machines can exchange subnet broadcasts
   on UDP 45816 and connect to the host's advertised TCP port.
   There is no authentication or encryption. For two instances on one
   machine, select loopback and use distinct profiles.
2. Launch `./build/release/mini-car-racing`. Give each local driver a
   name and check the bindings in Controls, especially when several
   people share a keyboard.
3. On both machines open Multiplayer, select the local drivers and
   choose TCP/IP. Press Ok. Check the interface and address shown above
   the session list. Click the interface to change it.
4. One player clicks Create. The other selects that game and clicks Join.
   Confirm the names and emblems. The host chooses Versus. The visiting
   player clicks Ready! after any changes. The host clicks Ok, chooses
   laps, difficulty, computer count and budget, then confirms.
5. Buy a car and equipment on each machine. Press Start for each local
   driver in turn. The first machine waits for the others. The host
   selects the course. Each machine shows its own drivers' views.
6. Escape opens the panel for everyone. Use the message field to chat,
   Return to send, and Surrender to retire a driver. Guests click Ready!
   before the host resumes with Ok. Leaving disconnects all drivers on
   that machine. Host quit ends the game for everyone.
7. After the race inspect Race results and Overall Rating. Press Ok on
   each panel. Spend the new balance or press Start to race again. Quit
   and confirm to return to Main.

For **Fun modes**, choose Fun in the lobby. The host picks Deathmatch,
Capture the Flag or Keep the Flag, sets a time or score limit and chooses
a budget. There are no CPU cars. Buy equipment for Deathmatch before
starting. Use the assigned fire keys to score eliminations. In Capture,
pick up the flag and return it to base. In Keep, holding the flag earns
points and each unit of the limit means ten points. The next match
goes directly to arena selection after both ratings are dismissed.

For **Championship**, the host chooses Championship and a difficulty.
Every driver starts League A with 11,500 credits against CPU drivers
that fill the eight places. Each machine shops for its own drivers
between races; the menu shows each driver's credits, points, the points
needed and the league. After the tenth race of a league, a driver below
the threshold is out. The other machines see “NAME could not qualify!”
in the chat and race a CPU in that place. A machine with no driver left
shows its Results, Rating and Game Over and returns to Main. If that
machine is the host, its Rating OK ends the game for everyone: each
machine shows Game Over with the host's drivers, then Main. Winning the Moon league
plays the ending on every machine. Network progress is not written to
the local Championship saves.

## How to verify the results

Follow the [headless and application commands](QA-HARNESS.md#native-lan-checks).
Private manifests identify the exact executables, local media and input
journals. A native agreement check compares peers receiving the same
committed commands. An original repeat checks a second capture with its
own clock and seed. The cross-game replay compares a single original
capture to native runs using those delivered commands. None of these
is a claim of unrestricted gameplay equivalence.

| Stage | Participants and link | Result |
| --- | --- | --- |
| Portable session and codec, `3fa9425` | Independent C++ sessions over byte buffers and a fake clock | Passed admission, revisions, stale actions, disconnect, settlement, rematch, teardown and fixtures |
| Original baseline, `3fa9425` | Two Wine desktops on private loopback | Two A1 finishes with 3,911 and 3,828 records per role, plus lobby, pause, leave and mixed grids. [Scope and exceptions](../analysis/evidence/MCR-16-NETWORK.md#lnp3-natural-finish-and-independent-repeat) |

## Live Versus

All runs below used Linux x86-64, a Release game per peer and 60
versus 31 requested frames per second. Games had separate disposable
profiles and X servers. GCC 16.2.1 hosted Clang 23.1.5 clients. The
source digest covers build configuration and engine inputs relative
to base `3fa9425`. See the [per-tick replay evidence](../analysis/evidence/MCR-16-NETWORK.md#strict-versus-replays-after-the-quarter-turn-change)
for build hashes and a separate test with Clang hosting GCC.

The first four rows used `20261215T115322.445090Z-suite-versus`,
tree `6c0b49038badae4746fee784f1c6d5617cc7ad9cfa2e0bc22c8eb824c7be5424`.
Each finished A1 using real keyboard inputs, checked every credit and
point, inherited the grid by finishing position, paused from each side,
sent chat, lost and restored focus, retired and settled again. The
first row returned to Time Trial on each machine. In that first finish,
Echo (Small) earned 1,800 credits and 1,000 points. Alpha (Micro)
earned 1,400 and 600. The second row reversed both profiles and links.

The remaining rows used `20261215T121327.458385Z-suite-seats`,
tree `7667a72f6b9833d812268f3f38b918705e03404da336cdc6d9755f4e52683977`,
host `cf86b761002f5074c0267b1e8738d15ca434ea3ca409432c11976aaf387e258e`
and guests `3530f05f5884d965d31cd50dd1d75bb141fb34cdaea1e67aad20274d86b766e4`.
These included per-seat key combinations, two synchronized pauses and
retirements. This suite also passed the lobby-only case with Ready
invalidation, emblem changes, Kick, rejoin and role reversal.

Times are milliseconds. Sample length is a full uninterrupted first race
or the live interval before the first pause for the multi-seat grids.
Rate is the minimum across peers. Delays are worst peer p95 command age
at consumption. Sent bytes are the sum of application sends for the
session, including menus and rematches. Quit measures closing all games
after reaching Main. The [predefined limits](QA-HARNESS.md#native-timing-limits)
apply separately to every peer.

| Row | Human seats + CPUs | Link | Sample ticks | Hz | Delay | Sent bytes | Quit |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| first | 1+1, 0 | loopback | 3,899 | 119.14 | 74.078 | 238,503 | 823 |
| swap | 1+1, 0 | impaired veth | 4,022 | 119.52 | 57.249 | 242,246 | 906 |
| one-cpu | 1+1, 1 | veth | 3,826 | 120.06 | 59.781 | 233,921 | 887 |
| mixed | 1+1, 6 | veth | 3,914 | 119.65 | 72.755 | 237,653 | 939 |
| split | 2+1, 5 | veth | 740 | 120.22 | 58.163 | 72,037 | 759 |
| eight | 4+4, 0 | impaired veth | 700 | 119.30 | 80.881 | 82,042 | 925 |
| three | 2+1+2, 3 | loopback | 856 | 119.65 | 64.051 | 167,396 | 1,504 |

The first A1 race included two collections. The mixed grid had 358
contacts, eight collections and a rematch on course index 1. Split and
three also used course 1. Maximum recorded application send backlog
was 579 bytes. At most two command windows and five outbound messages
were queued. The independent socket test also rehosted and then ran
a slow 4+4 pair with reversed interfaces over the impaired link.

### Admission and compaction

Two fresh three-process loopback trials with identical profile names
and emblem requests passed in `20261215T122729.249261Z-suite-admission`.
With 4+4 already admitted the ninth driver remained in the browser and
could join after one peer left. With 4+2+2 Ready, the middle machine
left. Both remaining windows showed the same six drivers, preserved
the last two drivers' identities and local seat numbers and required
a fresh Ready. The portable test also submits a ninth driver directly
to the host and checks refusal. This exercises native admission policy.
Original captures are limited to two computers.

These checks used source digest
`ef344c5bdef9ab393139b6390ad1df1af2b597d177b7a393e23acdc41f5bedb5`
and GCC executable
`16e6bba5d6bd9b5387869967fa6a78dbd4adc540f58ef0ff19c5bcae4fb62174`.

### Investigation of slow split screens

The initial 4+4 trial timed out. Repeating in isolation produced about
9 steps per second. Two CPU samples of the host attributed 34–35% to
car composition and 29–30% to debris resolve. The renderer now bounds
the multisample resolve to pixels touched by each object. The loop
keeps overdue steps and drains committed windows before showing Pause.
An earlier trial paused at 600 on one machine and 599 on the other.
The eight-driver gate now requires identical pause boundaries and
observed 700 and 828. This uses the real clock.

The asset-free bounds test compares full-surface and bounded resolves.
The [local four-driver](../analysis/evidence/MCR-15-SMOKE.md) Medium
Championship check preserved the before/after images byte for byte at
0, 360 and 480. Each comparison to the original also had zero different
RGB565 pixels out of 307,200. Broader visual equivalence is unverified.

### Loss and recovery

All 32 cases passed in `20261215T122000.003061Z-suite-recovery` with
the same GCC binary and source as Admission. These are accelerated
veth trials, with real timeout clocks. Each row includes a normal
departure, SIGKILL and SIGSTOP for each role, plus Kick where marked.
At the two barriers the driver waited before loading or voting,
continuing to process events. Normal departure there used the private
window close event. Elsewhere the player used the game UI.

| Point | Guest leaves or disappears | Host leaves or disappears | Silent guest / host, ms |
| --- | --- | --- | --- |
| Lobby incl. Kick | Host can start with compacted roster | Notice | 9,699 / 9,691 |
| Garage | Host sees Dropped rows | Notice | 9,963 / 9,967 |
| Loading | Notice | Notice | 44,907 / 44,988 |
| Race incl. Kick | Host sees Dropped in pause, resumes and settles | Notice | 10,016 / 10,057 |
| Before settlement vote | Notice | Notice | 9,872 / 9,882 |

Notice closes the streams and leads back to Main. Only the surviving
host's resumed race earned a receipt. The harness checked the absence
of other awards and unchanged save slots. It then created a fresh game
on the survivor without restarting it and verified Join and Ready with
a different session ID. Interrupted processes were replaced as needed.
A silent process was killed only after the survivor made its decision.
These checks do not cover loss between the final commit and delivery
of its last byte to every peer.

## Live Fun modes

All eight rows of `20261215T164934.299578Z-suite-fun` passed on the
same pair of Release executables. The GCC host and engine inputs match
the [Fun replay comparisons](#fun-replay-comparisons). The Clang guest
was `209966abb2015897f5deddb4714a1f2e290b5548a896ac6f70bbd7b1e83926fe`.
Each game ran on a private display with its own keyboard pilot and
profile. These runs requested 60 and 31 fps. Every row checked scoring,
expiry, both results and rating, another launch, independent turns,
a guest pause, surrender and another settlement, then host exit and
guest dismissal. All used one seat per machine except split (2+1).
No computers took part.

The timing columns follow [live Versus](#live-versus). Scores list
participants in setup order. Wait is the longest single command wait
in milliseconds. Handoff uses the first 2,136 ticks before pause for
timing, including the first point. It ran to tick count 8,159.

| Row | Link | Scores | Sample ticks | Hz | Delay | Wait | Sent bytes | Quit |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Deathmatch score | veth | 1–0 | 1,187 | 120.00 | 48.996 | 8.833 | 114,539 | 791 |
| Deathmatch minute | loopback | 1–0 | 8,159 | 120.00 | 49.059 | 7.812 | 412,212 | 822 |
| Capture score | veth | 0–1 | 4,096 | 120.02 | 48.220 | 15.531 | 237,938 | 759 |
| Capture minute | loopback | 0–1 | 8,159 | 120.01 | 50.377 | 7.223 | 413,540 | 889 |
| Keep score | impaired veth | 0–10 | 4,816 | 120.06 | 51.251 | 44.285 | 268,080 | 792 |
| Keep minute | loopback | 0–23 | 8,159 | 120.01 | 48.888 | 7.936 | 410,748 | 888 |
| Keep handoff | veth | 15–1 | 2,136 | 120.40 | 48.846 | 7.819 | 413,869 | 823 |
| Keep split | veth | 0–0–24 | 8,159 | 120.01 | 53.123 | 12.295 | 413,857 | 888 |

The guest acquired the flag at tick 2,048 in handoff, surrendered at
the shared pause and released the flag at 2,137. The host scored
at 3,949. Timed Capture included five pickups and three contacts.
The split case had 52 contacts. Across these runs the maximum send
backlog was 263 bytes. The peers queued at most two command windows
and four outbound messages in the measured races.

In loopback run `20261215T170233.216626Z-incompatible`, a guest
from the preceding rules version
(`16e6bba5d6bd9b5387869967fa6a78dbd4adc540f58ef0ff19c5bcae4fb62174`)
discovered the new host, displayed “Different simulation versions.”
and disabled Join. Neither a connection attempt nor a lobby event
occurred on that guest. The host retained its only driver and both
games exited normally.

## Fun replay comparisons

Using base `ba227e37599c34542b7e5a94ba0bb825587ae944`, engine input hash
`9b269170b5679298bec4ef5ea10624b06b6df9f62be3f3fb5ae1de78e965203b`
and GCC Release `3eebb2e9c72448b0ea885bb7eb8515f8aa4ca0847fb3ebf234fb6bb18b0b972d`,
two native applications replayed the delivered targets from a single
two-seat Wine match per case. Each accepted comparison requires exact
bits and four matching results and rating text masks. The
[delivery evidence](../analysis/evidence/MCR-16-NETWORK.md#per-seat-delivery)
explains why targets alone can be insufficient.

| Captures | Scope | Result |
| --- | --- | --- |
| One minute, two independent runs in each Fun mode | LNP3, 8,160 observations per run | All six exact. No scoring in these matches |
| Scored Deathmatch | LNP3 and LNF2 | 1,181 and 1,194 exact |
| Scored Capture, original `2275092` | LNP3 and LNF2 | 2,454 exact |
| Scored Capture `2286205`, Keep `2293277` and `2298824` | LNP3 and LNF2 without delivery bits | Failed at ticks 1,428, 1,688 and 2,540. The Capture replay did not finish |
| Versus A1 regression | LNP3 | 3,911 and 3,828 exact |

After [reproducing a last-bit velocity difference](../analysis/evidence/MCR-16-NETWORK.md#last-bit-of-the-heading-during-a-slide),
the same base with engine input hash
`d84be4da1fd7536e3bda0ddf405cb84b34ba15427fa8462c162cde5095e05a19`
and GCC Release `e287dff789218ae944dac73e2ad9edcd6226bf8e0db835d7754b27e2f9eee486`
passed the following [delivery comparisons](../analysis/evidence/MCR-16-NETWORK.md#scored-flag-repeats).
Each row requires exact state, flag position, ownership, scores,
delivery masks and both panels on each peer.

| Scored mode | Original pairs | Observations | Four-tick groups |
| --- | --- | ---: | ---: |
| Keep the Flag | 2369164 and 2406304 | 4,541 and 4,151 | 1,135 and 1,038 |
| Capture the Flag | 2422019 and 2428457 | 4,751 and 2,445 | 1,188 and 611 |

With that last build I also repeated all six timed Fun comparisons,
the two scored Deathmatches, Capture 2275092 and the two A1 Versus
regressions. All 15 accepted runs together match on 77,416 LNP3 rows
and 60 end-panel text masks. The separate runs without enough input
evidence remain failed.

The replay clock is accelerated. Live application measurements use
independent driver inputs. The exact replay counts apply to each
capture separately. Independent Wine starts change seed, row order
or both.

## Live Championship

The Championship rows used `20261216T001010.557635Z-suite-championship`
with engine input hash
`1c82d1eec541fc7d3f5dcccd4c61faba3df7a8fb2413265af63a2a360c50d2be`
and GCC Release `cb29237cb5389a3d46709bd8f24210115929e0a8c8db87bfb1803b7c17366e6a`
for every peer. Each row bought a car per human seat, raced, checked both
panels and every credit and point balance, then started the next league
race. A guest pause, chat, surrender and another settlement followed.
The columns follow [live Versus](#live-versus). Sample ticks cover the
whole first race on one seat per machine and the uninterrupted opening
of the multi-seat grids.

| Row | Human seats + CPUs | Link | Sample ticks | Hz | Delay | Sent bytes | Quit |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| first | 1+1, 6 | veth | 11,728 | 119.98 | 57.892 | 564,488 | 1,202 |
| swap | 1+1, 6 | impaired veth | 11,578 | 119.96 | 54.629 | 558,031 | 896 |
| eight | 4+4, 0 | veth | 728 | 117.92 | 73.739 | 142,924 | 1,046 |
| three | 2+1+2, 3 | loopback | 800 | 119.95 | 69.822 | 279,748 | 1,165 |

The first two rows finished A1 with 1,393 and 1,323 contacts. The
longest single command wait was 167 ms, in the eight-seat opening. The
maximum send backlog was 579 bytes and at most two command windows and
five messages were queued. The loss row retired both drivers in ten
races, saw Game Over on each machine and returned to Main with no open
sockets; closing took 823 ms.

Three promotion campaigns used keyboard journals that retire one driver
in every race of league A. The first two ran twelve races.
`20261215T233722.569717Z-promotion` (1+1) eliminated the guest after
the tenth race. That guest showed Results, Rating, Game Over with its
own name and Main with no sockets. The host continued alone in league B
with only “Echo could not qualify!” in the chat, matching the
[original elimination](../analysis/evidence/MCR-16-NETWORK.md#one-peer-qualifies).
The 2+1 campaign `20261215T234516.824041Z-promotion` on loopback kept the
guest and one host seat in league B and bought an upgrade before
race 11. In `20261215T235357.828141Z-promotion` (`--host-out`, 1+1) only
the guest qualified. Both windows reached Overall Rating; the host's OK
put both on Game Over naming Alpha, the guest with no notice, and both
returned to Main with no sockets. This follows the
[original host elimination](../analysis/evidence/MCR-16-NETWORK.md#host-fails-to-qualify)
In `20261216T054315.526545Z-promotion` (rules 5) the guest's Game Over
matched the original “Alpha” mask. The original guest never reaches
that screen: its host closes before Results and leaves it blocked in a
barrier. Native peers therefore each leave Game Over on their own OK:
in `20261216T150255.536604Z-promotion` the guest left first with no
notice, then the host, and no socket remained
([D-51](DEVIATIONS.md)).

`20261216T001951.549130Z-season` played the whole Championship on the
same tree: 80 races from League A to Moon, with 1+1 seats on the
virtual LAN and a keyboard journal that wins every race. Both humans
qualified in each league. After race 80 each machine played the
complete ending film (2,079 frames, none dropped) and returned to Main.
Peers sent 58,026,106 application bytes in total. Closing both games
took 905 ms.

## Championship comparisons

The certified original league `20261215T191929Z-2549549` produced ten
rounds. Native applications at 17 and 11 frames per second replayed
the delivered commands and matched all 15,378 observations exactly,
with all 40 results and rating masks equal. The first run of that
replay failed from round 2 on the effects stream: the original
continues it across races and the native race began each round at
zero. Each network round now continues the stream ([D-53](DEVIATIONS.md)).
On the final tree, both earlier A1 Championship captures (1,457 and
1,601 observations) and the 15 Versus and Fun replays (77,416 rows,
60 panels) remain exact.

## Local checks

On the final tree, dev passed 304 and core passed 295 tests, including
applicable local assets. Both skipped `native-race-projection-local-capture`
for absent historical blobs. Core disables its media playback asset
test. Python discovery passed 430 of 431, skipping the missing
historical viewer and capture. The synthetic oracle passed all 27
cases. Release built. The documentation, audit and frontend transition
checks passed. The 559 transitions comprise 458 observed, 19 static,
14 inferred and 68 unobserved. None of the skipped cases earned
coverage.

The unfiltered offline `oracle-suite --profile certification` on
`build/core` of the final tree completed and passed all 148 required
cases in 1,466 seconds, with no invalid or diverged case:
`status=PASS`, `certified=true`. An earlier run found the Moon ending
cases invalid because their local original frames were gone. Both
Moon originals and their repeats were [recorded again](../analysis/evidence/MCR-15-ENDING.md#recording-again-on-15-december)
with the same pinned League H files; `championship-league-moon-win`
and `championship-league-moon-loss` now pass with the other 58
Championship cases.

## Two physical machines

On 16 December the same release binary (`8ed3cd27…`) ran on two
physical hosts on the owner's home Wi-Fi: a laptop
(`wlo1`, 192.168.15.6) and a homelab host whose peer ran in a disposable
Arch Linux container on an ipvlan L2 address (192.168.15.240). Each
peer had its own private Xvfb display, and only the game's own discovery
broadcast and TCP crossed the network. Ping RTT was 2–10 ms during
the runs; earlier spot checks showed spikes up to 280 ms. The
unmodified two-window scenarios drove both applications. A local
wrapper kept outside the repository forwarded the remote worker's
commands over SSH and copied its files back. The container, network,
image and copied files were removed afterwards and their absence
verified.

| Run | Case | Result | Live race timing (host / guest) |
| --- | --- | --- | --- |
| `20261216T062251.076079Z-versus` | Versus with rematch, pause, chat, focus loss, retire and departure notice | PASS | 120.0 / 119.9 Hz, p95 input 60 / 50 ms, longest wait 98 / 130 ms |
| `20261216T062439.360454Z-fun` | Deathmatch to a score, two rounds | PASS | 120.3 / 120.1 Hz, p95 47 / 50 ms, longest wait 43 / 61 ms |
| `20261216T062545.626946Z-championship` | Championship: shop, two races, Results, Rating, pause and retire, notice | PASS | 118.7 / 118.6 Hz, p95 57 / 53 ms, longest wait 285 / 265 ms |

Every run agreed on every shared journal record. The timed races met
the ordinary limits. The rematches contain pauses and are not timed
(82–99 Hz including the panels). Three earlier attempts failed in the
wrapper, not the game: the host-side process could not drop its
capability bounding set outside a user namespace, the pilot route was
not copied to the remote peer, and a check read the remote journal
before the local copy refreshed. With the route missing, the remote
race still ran at 119.6 Hz for 19,080 ticks until the harness timeout.

## Platform coverage

Other operating systems and build families are unverified.
Before enabling another build family, run both directions with discovery,
chat, ready, independent controls, agreement every tick, awards, a rematch
and clean teardown. Reject incompatible versions, rules or data before
launch. A different compiler on the same Linux CPU only exercises part
of that gate.

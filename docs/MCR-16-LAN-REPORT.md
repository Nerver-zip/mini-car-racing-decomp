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
   [local data instructions](../README.md#run-with-local-game-data) on each.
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

## Local checks through live Versus

Dev passed 301 and core passed 292 tests, including applicable local
assets. Both skipped `native-race-projection-local-capture` for absent
historical blobs. Core disables its media playback asset test. Python
discovery passed 421 of 422, skipping the missing historical viewer
and capture. The synthetic oracle passed all 27 cases. Release built.
The documentation, audit and frontend transition checks passed. The
559 transitions comprise 458 observed, 19 static, 14 inferred and
68 unobserved. None of the skipped cases earned coverage.

## Platform coverage

The physical-machine pair and other operating systems are unverified.
Before enabling another build family, run both directions with discovery,
chat, ready, independent controls, agreement every tick, awards, a rematch
and clean teardown. Reject incompatible versions, rules or data before
launch. A different compiler on the same Linux CPU only exercises part
of that gate.

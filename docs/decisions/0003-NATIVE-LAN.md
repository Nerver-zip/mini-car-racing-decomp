---
title: "ADR-0003 — Native LAN sessions"
summary: "Boundaries for native peer identity, synchronization, authority, and release validation."
category: decision
status: current
tags:
  - adr
  - network
  - multiplayer
---

# ADR-0003 — Native LAN sessions

Proposed for MCR-16 on 2026-12-15. The first platform is Linux. The
[reference observations](../../analysis/evidence/MCR-16-NETWORK.md)
describe two copies of the original. The policies below are native
design choices.

## Constraints from the pair

- Admission order can change with identical profiles. A driver name can
  occur on both sides. The position on the starting grid changes again
  for a rematch. Keep identity independent of all three.
- Local purchases and dismissing results proceed at different times.
  The first player to enter the garage can already request another race
  while a peer is still reading the previous result.
- Each side consumes four ticks per command set and can wait for input.
  The host distributes the selector seed. The peers can stop on different
  ticks during a pause and still agree on every step of a complete race.
- The host has control of mode, options and course. The client can see
  these choices, change its own emblem and request readiness. In the
  observed pair a mode change retained Ready.

## Native policy

The hosting player runs a session authority in the ordinary application.
The same portable session model also runs on each client. A connection
owns a peer identity and its admitted local seats. A roster entry binds
a participant to its peer and original seat ordinal. Profile slots, keys,
viewports and menu focus stay local. Starting slots are separately
permuted. An opponent can only be a computer if the shared roster says so.

Circuit races and arenas share vehicle storage and one ordered contact
pass. Each race type owns its scoring and end conditions. An arena
has human rows only. It can change the flag owner, replace a pickup
or respawn a destroyed car while preserving the driver's seat. Results
use a single order for both axes of the Deathmatch table. Continue the
gameplay RNG between matches. Local sound and drawing never advance it.

Publish the whole small roster on changes. Bind Ready to the visible
revision. Invalidate it when the participant list, an emblem or the game
mode changes. Lock the mode when shopping starts. Reuse the garage
operations on the authority to compute prices, loadouts and balances.
Record Ready and Start per peer, after its last local turn. Wait for all
admitted players before allowing course selection or launching a
Championship round. Keep read-only views, pause and chat responsive.

Use input lockstep on validated simulation targets. Use an ordered
stream per client and one canonical group of game commands for a future
window of four 120 Hz updates. An incomplete window blocks simulation.
Check the frozen launch before green, then compare shared state and
ordered events separately from rendering, audio, camera and input
devices. Gate settlement on agreement. Increment the round on
each launch and use a fresh generation for a new host session. Reject
earlier messages. A mismatch stops play before any account update.

Both Linux x86-64 compilers reproduced two original A1 input streams
[exactly within the paired projection](../../analysis/evidence/MCR-16-NETWORK.md#strict-versus-replays-after-the-quarter-turn-change).
Live races also met the [latency bounds](../QA-HARNESS.md#native-timing-limits)
on loopback and an impaired Ethernet pair. These results support using
the same TCP connections in the lobby and the race. This avoids a
second handshake and a separate reliability mechanism. A lost TCP
segment can delay subsequent commands. Measure that delay and keep the
timeout and queue limits independent of frame rate.

Exact replication is sensitive to rounding. A scored Keep the Flag
match [isolated a one-bit velocity difference](../../analysis/evidence/MCR-16-NETWORK.md#last-bit-of-the-heading-during-a-slide)
in the heading calculation. Use the extended x87 cosine and sine
on the verified target. The portable heading calculation on another
processor needs its own repeat, including sliding and steering, before
we can claim compatibility. Keep checking every committed tick.

A network Championship keeps the offline ledger, shopping and
qualification and agrees on every human's balance, points and active
flag in the settlement vote. Follow the [original elimination branch](../../analysis/evidence/MCR-16-NETWORK.md#one-peer-qualifies):
a guest whose last driver fails to qualify leaves after the agreed
settlement and reads its own results and Game Over offline. Survivors
see the localized notice and race the replacement CPU. An eliminated
host stays through its Overall Rating, which puts every guest on Game
Over with the host's drivers; each peer then leaves Game Over on its
own OK, where the original strands a qualified guest in a barrier
([host elimination](../../analysis/evidence/MCR-16-NETWORK.md#host-fails-to-qualify), [D-51](../DEVIATIONS.md)). Nobody watches
a race without a driver. The cosmetic stream is part of the compared
state, so every effect that draws from it runs on simulation ticks,
never on composed frames ([D-52](../DEVIATIONS.md)).

Distribute no new windows during a pause. Let each machine finish all
published windows before opening its panel. The observed original can
pause on different ticks. This native rule keeps the panel backgrounds
at the same simulation instant and resolves a final-window race with
the vote barrier.

Use short UDP discovery queries with unicast replies and expiry. Use a
bounded reliable byte stream for control traffic. Keep stream framing,
compatibility checks and commands portable, with nonblocking operating
system services behind adapters. Open endpoints on entry into LAN play
and close them on exit. Keep DirectPlay confined to authorized local
reference captures. No host migration, public directory, external relay
or dedicated server is planned.

---
title: "ADR-0003 — Native LAN sessions"
summary: "Boundaries for native peer identity, synchronization, authority, and release validation."
category: decision
status: in-progress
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

## Proposed native policy

The hosting player runs a session authority in the ordinary application.
The same portable session model also runs on each client. A connection
owns a peer identity and its admitted local seats. A roster entry binds
a participant to its peer and original seat ordinal. Profile slots, keys,
viewports and menu focus stay local. Starting slots are separately
permuted. An opponent can only be a computer if the shared roster says so.

Publish the whole small roster on changes. Bind Ready to the visible
revision. Invalidate it when the participant list, an emblem or the game
mode changes. Lock the mode when shopping starts. Reuse the garage
operations on the authority to compute prices, loadouts and balances.
Record Ready and Start per peer, after its last local turn. Wait for all
admitted players before allowing course selection or launching a
Championship round. Keep read-only views, pause and chat responsive.

Prefer input lockstep on a validated simulation target. Use an ordered
stream per client and one canonical group of game commands for a future
window of four 120 Hz updates. An incomplete window blocks simulation.
Check the frozen launch before green, then compare shared state and
ordered events separately from rendering, audio, camera and input
devices. Gate settlement on agreement. Advance the generation before
another race. Reject messages from earlier generations. A persistent
mismatch must stop the race and explain the error. The decision to ship
lockstep requires replay, compiler, live peer and impairment evidence.

Use short UDP discovery queries with unicast replies and expiry. Use a
bounded reliable byte stream for control traffic. Keep stream framing,
compatibility checks and commands portable, with nonblocking operating
system services behind adapters. Open endpoints on entry into LAN play
and close them on exit. Keep DirectPlay confined to authorized local
reference captures. No host migration, public directory, external relay
or dedicated server is planned.

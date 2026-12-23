---
title: "Native LAN protocol v4"
summary: "Native game commands, bounded framing, peer lifetime, the host race clock, late and missing commands, guest prediction and result agreement."
category: specification
status: in-progress
tags:
  - network
  - formats
  - multiplayer
---

# Native LAN protocol v4

This protocol is for native ports of the game. The
[reference pair](../analysis/evidence/MCR-16-NETWORK.md) motivated
the design in [ADR-0003](../docs/decisions/0003-NATIVE-LAN.md).
DirectPlay has a different format. Treat the LAN as a trusted group of
players. Checks detect corruption, incompatible data and divergence.
Traffic has no encryption or identity authentication.

## Envelope

All integers use little endian. Signed values use two's complement.
A Boolean is a single byte, 0 or 1. Enumerations are u8, numbered from
zero in declaration order in [protocol.hpp](../include/mcr/lan/protocol.hpp).
A string is u8 length followed by that many bytes of scalar UTF-8.
Reject control characters, line and paragraph separators, overlong
encodings, surrogates, directional overrides and malformed sequences.
Counts are u8. No alignment, implicit lengths or trailing bytes.
The [independent fixtures](../tests/lan/lan_protocol_test.cpp) include a
UTF-8 Hello, a full analog input window and every invalid command field.

| Offset | Width | Field |
| --- | --- | --- |
| 0 | 4 | ASCII MCRL |
| 4 | 2 | Discovery version 1 on UDP, session protocol version 4 on TCP (3 before the host race clock, 2 since MCR-18, 1 before) |
| 6 | 2 | Total frame length, 30 through 2,048 bytes inclusive |
| 8 | 1 | Kind from the table below |
| 9 | 1 | Reserved zero |
| 10 | 8 | Session generation, nonzero except discovery query |
| 18 | 4 | Race generation, zero until first load, increment on each new launch |
| 22 | 4 | Sender, host 1, Hello and discovery query 0 |
| 26 | 4 | Sequence, starts at 1 per direction per TCP connection, 0 on UDP |

UDP carries one complete discovery frame. TCP frames run back to back.
An incomplete TCP frame stays pending. A framing error ends the
connection. Input buffered by the stream reader cannot exceed 16 KiB.
The host binds sender identity to the connection that sent Hello. A
public peer number stays unique within a session. The guest learns it
from the first State. The host checks generation, sequence, ownership and
phase before applying commands. Stale requests cannot change a new round.
A participant number identifies a driver independently of the connection,
local seat ordinal, label, original profile slot and current grid position.

| Kind | Name | Body in order |
| --- | --- | --- |
| 1 | Hello | Compatibility, u64 arithmetic fingerprint, game version string, count 1 through 4, seats |
| 2 | State | u32 recipient, Room |
| 3 | Request | u32 revision, u8 operation, u32 driver, u8 value, u8 category, text up to 49 bytes |
| 4 | Loaded | u64 frozen setup digest |
| 5 | Input | u32 first tick divisible by 4, eight commands of u8 flags, i16 steering, i16 throttle |
| 6 | Bundle | Input, u8 retirement mask by participant, u8 substitution mask by participant |
| 7 | Check | u32 first tick, four u64 shared state digests |
| 8 | Vote | u32 end of last window, u64 settlement digest |
| 9 | Bye | Nonzero reason |
| 10 | Ping | Empty |
| 11 | Query | u32 nonce |
| 12 | Listing | u32 nonce, Compatibility, host name, mode, u8 humans, u16 TCP port, u16 session protocol version |

## Compatibility limits

TCP sessions use protocol version 4. No earlier protocol can join or host a
version 4 session and there is no fallback: a version 3 peer would wait for
every command and could not play a substituted one. The stream reader refuses a frame with another version as
incompatible. UDP discovery remains version 1, so the browser still lists a
session of another protocol and shows "Older game version (network 2)" or
"Newer game version (network N)" instead of joining. Protocol 4 is a
native-to-native format. It makes no claim of compatibility with earlier
native LAN releases or with the original game's DirectPlay sessions.

Players must also run the same game release. Hello carries the exact
`game_version()` string (for example `0.4.0`): 1 through 32 bytes of ASCII
letters, digits, `.`, `+` and `-`. The host compares it before rules,
features, content and arithmetic, and refuses any difference with Bye
reason `version`: "The other computer runs a different game version." The
guest shows that reason in the joining dialog before the lobby, so no race,
garage or results state is shared. A Listing carries no release, so two
builds of the same protocol but different releases are listed normally and
refused at Join. The build revision (commit) is not compared: it is
diagnostic, and two packages of one release interoperate.

Compatibility is u32 rules, u32 feature bits and u64 game content
fingerprint. Rules version 2 adds Fun matches to the original native
Versus rules and requires synchronized windows (bit 0, named lockstep). Rules version 3 adds the
network Championship. Rules version 4 adds Bye `eliminated` for a host
that fails to qualify. Rules version 5 moves every peer to phase
`ending` at that host's Rating OK, before the Bye. Rules version 6
(MCR-18) replaces the C library's elementary functions in the shared
simulation with the [deterministic math](../include/mcr/simulation/deterministic_math.hpp),
which changes rounding relative to version 5. Rules version 7 computes the
remaining extended-precision steps with the [shared 64-bit-significand
arithmetic](../include/mcr/simulation/extended.hpp) on every processor. Rules version 8
puts a car that is lost off the road before its first line back on the
[last road face](../analysis/evidence/ROUTE-PROGRESS.md#what-changed). Match data and
rules exactly before admission. The receiver checks required feature bits.

Hello appends the u64 arithmetic fingerprint, then the game version string,
after the Compatibility block. The fingerprint is `dmath::arithmetic_fingerprint()`, FNV-1a 64 over the
simulation's own results for a fixed set of double, float and long double
operations, as a LAN race computes them. It has one value,
`038a607b89472361`, on Intel, AMD and ARM64
([evidence](../analysis/evidence/LAN-PORTABILITY.md)).
The host refuses a different value with `rules` ("Different simulation
versions."), so a build that would round any simulated operation
differently is still refused before the race. The Listing keeps the version-one layout without the fingerprint,
so builds of either protocol still list each other and report a different
protocol version. The fingerprint identifies arithmetic only: OS,
processor model, executable, file locations and input bindings stay private.
A seat contains a nonblank name up to 16 bytes, then u8 emblem 0 through 12.
The host assigns a free emblem if two requests conflict.

### Linux and Windows transport

The browser binds an ephemeral socket on the selected IPv4 address.
It sends to that interface's subnet broadcast address on UDP 45816
every 600 ms. A lobby answers by unicast. The response must match
the query nonce and port, incoming interface and subnet. The address
comes from the datagram source. A reply to the same computer can use
the Linux local route. The directory retains at most 16 listings
and expires entries after 2,400 ms. The lobby binds its UDP listener
to the broadcast address and its TCP listener to the selected unicast
address. The advertised TCP port is normally ephemeral.

Windows (MCR-18) uses the same endpoint over Winsock 2. Interfaces come
from GetAdaptersAddresses (operational IPv4, excluding PPP and tunnel
adapters). The UDP listener binds the wildcard address on 45816 and
filters by the IP_PKTINFO arrival interface and subnet, because Windows
does not deliver broadcasts to a socket bound to the broadcast address.
On loopback the browser queries both 127.255.255.255 and the local
address. Connection-reset reports on UDP are disabled (SIO_UDP_CONNRESET).
Nonblocking connect completes through select(). A first Create or Join
triggers the Windows Defender Firewall prompt; allow Private networks.

The connection deadline is five seconds. Sockets are nonblocking and
use TCP_NODELAY. One pump handles up to 16 datagrams, four accepts
and 64 received frames per stream. At most 12 connections can occupy
the listener's stream table, including incomplete handshakes. Pending
output is capped at 64 KiB per stream. The content field is FNV-1a 64
over all DAT bytes in file order. It is computed on first entry to
TCP/IP and cached for that application process. A display name can
be identical on multiple machines. The host clears lobby history at
options. The UI uses the original single-byte font with substitution
for unavailable glyphs. Names and chat use length-bounded UTF-8 on
the wire. The client can send an empty line when selecting the field.

## Room and requests

A Room begins with u32 revision, u32 seed, mode, u8 difficulty (0 through
2), u8 laps (1 through 8), u8 computers, u8 money slider (0 through
100), u8 limit (1 through 100), Boolean timed limit and u8 course ordinal.
Modes are Championship, Versus, Deathmatch, Capture and Keep. Course
ordinals cover 35 circuits or 11 arenas. Only Versus accepts an explicit
CPU count. Championship fills a grid internally. Three lists follow.

1. Up to eight peers, each with u32 ID, phase, Boolean ready and Boolean
   connected. First peer is the host.
2. One through eight human drivers in increasing participant order. Each
   contains u32 ID, u32 peer, u8 seat (0 through 3), seat identity,
   Boolean active, Boolean surrendered, i32 credits, i32 points and
   Boolean has car. If present the car contains u8 model, motor, armor,
   tires, then six pairs of u8 cell and level for front 1 through 3,
   rear, special and extra. The authority replays the garage operations
   to calculate balances.
3. Up to five chat lines. The host prefixes a driver's name, greater-than
   sign and space, for a maximum of 67 bytes per line.

Operations 0 through 11 are Ready, cycle emblem, chat, buy car, buy
item, upgrade, sell, swap, Start, pause, surrender and advance. The
driver is mandatory for emblem changes and purchases. Chat defaults to
seat zero. Surrender without a driver applies to all of the sender's
seats. The value selects the model, category cell, installed slot or
swap button. Only buy item uses category. Unused fields are zero or
empty. Mode, options, course, kick, resume and launch are host actions.
Changing roster, emblem or mode invalidates Ready. Changing to a new
options panel and entering the garage each advance the revision.
The host owns all subsequent State publications. Shopping and reading
the results advance independently per peer.

## Race and cancellation

Game tick zero begins each new race. The simulation clock runs at 120 Hz.
One game command covers four consecutive ticks. Each peer offers its
commands two windows ahead of the tick on its screen. A peer supplies
non-empty commands only for its own live human rows. The host issues one
ordered Bundle per window, when the window is due (next section). A pause follows the last published window on each stream. Drain those
windows with their original retirement masks before displaying the panel.
A finish in that prefix takes precedence over the pause. Commands for dropped and surrendered drivers are
retired explicitly in new windows.

### Host clock

The host's session owns the race clock. A network thread runs it, so
neither the host's window nor its picture rate can delay a window. The
clock starts with the first window for which every peer sent an Input, or
one second after the countdown at the latest, and stops during a pause.
Window *t* is due 4 ms after its first tick. After an interruption of the
host the clock makes up at most 240 ticks (two seconds); the rest is lost
time for everyone.

At the due time the host publishes the window with what it has:

| Input of a peer | Command in the Bundle |
| --- | --- |
| Arrived for this window | Unchanged. |
| Arrived late, after its own window | Merged into the next Bundle: the newest axes, and every action of the late windows, so that no shot is lost. The peer's rows are marked in the substitution mask. |
| Missing for up to 8 windows (267 ms) | The last axes with no action, marked. |
| Missing for longer | Neutral, marked. The car rolls out, and drives on when commands return. |

The host never publishes while every peer, itself included, has been silent
for eight windows. A peer checks each unmarked row of its own against what
it sent and ends the session on a difference. The race that counts is the
sequence of Bundles: every peer plays it completely and its four digests
per window are compared as before, so a substitution cannot cause a
divergence.

A peer that lags plays queued windows at once: it is never skipped ahead.
The host drops a guest that is 1,200 confirmed ticks (ten seconds) behind,
with the existing timeout reason.

### Guest prediction

A guest that has no window 16 ms after it was needed goes on without it. It
copies the confirmed race into a second one and drives that with its own
commands and the last known axes of the others, for at most 240 ticks.
Input keeps being sampled and sent for the ticks on the screen. The
confirmed race waits; nothing predicted is committed, digested, scored or
saved. Drawing a guess leaves everything the confirmed race reads alone, the
skid marks included, because a full list draws from its random stream. When
windows arrive the confirmed race plays them. If a guess was
wrong, the second race is worked out again from there. The cars then glide
to their corrected places within 250 ms in the picture only; a car more than
1.5 units away was put back on the course and is shown there at once. After
240 ticks the picture stands still until the host answers or times out. The
host needs no prediction, since its own clock publishes every window.

A pause discards commands more than two windows past the last published one
on both sides, so that no guess from before the pause steers after it.

A session driven without the clock (the scripted replays and the portable
session tests) waits for every command, as protocol 3 did.

### Commands

Each row of an Input or Bundle is five bytes: u8 flags, i16 steering and
i16 throttle, little endian. Flags bits 0 through 4 are the three front
channels, extra and rear actions. Bit 7 is retain. Bits 5 and 6 must be
zero. Steering is negative left and positive right. Throttle is positive
forward and negative brake or reverse. Both axes are integers in
[-1024, 1024]; the receiver rejects any other value as a framing error,
which ends the connection. An Input frame is 30 + 4 + 8 × 5 = 74 bytes and
a Bundle 76 bytes.

Retain (flags `0x80` with zero actions and zero axes) keeps the previously
latched controls for one window. Any other combination with bit 7 is
invalid. Reference replays use this command when a verified original queue
group omits a human seat. This lets throttle decay, for example on an oil
patch. The live sender always transmits a fresh sample. The host never
synthesizes a retain command for a missing one. An empty command (all zero) releases all
controls. A peer supplies non-empty commands only for its own live human
rows.

**Quantization.** The sender resolves each local seat with the same code
as offline Enhanced and Classic play (`resolve_player_vehicle_input`):
keyboard bindings and, when that player's `gamepad` feature is on, the
assigned controller. Per-player `steering` and `pedals` features decide
whether that controller contributes proportional values or thresholded
digital directions, exactly as offline. Opposing pedals and keys resolve
before transmission, so the wire carries their net value. The resolved
floats are then quantized by `lan::quantize`: non-finite values become 0,
values clamp to [-1, 1], and `std::round(value × 1024)` rounds half away
from zero. The step is 1/1024 (about 0.001); a digital key maps to exactly
0 or ±1024, so a keyboard driver's command is bit-identical to the
protocol 2 key mask decoded by the previous release. Controller weapon
buttons pass as the same action bits as their keys.

**Application.** Every peer, the sender included, applies the transmitted
integers, never its local float sample: `lan::controls` divides each axis
by 1024. The divisor is a power of two, so every value is exactly
representable in binary32 and identical on every processor; the earlier
arithmetic fingerprint still guards the simulation. The value of a window
applies to all four of its ticks and changes only at the window boundary.
A local change inside a window is seen at the next sample, never
interpolated. The simulation receives the same `OriginalVehicleInput`
structure as offline play, so the race rules see analog values exactly as
the offline Enhanced experience produces them. Commands enter the
settlement and Check digests as flags, steering and throttle.

**Timing.** The local seat is sampled once per window when its Input is
offered, at most two windows ahead of the tick on the screen. Input
devices, bindings and Enhanced preferences stay private to each computer
and are never negotiated: a keyboard driver, a digital controller and an
analog controller can share a race. A disconnected controller contributes
nothing, and lost focus clears the keyboard and controller state, as offline.

**Journal.** `MCR_LAN_JOURNAL` writes `MCRJ2`: I and W lines carry three
integers per row (flags, steering, throttle) instead of one mask. `MCRJ3`
(protocol 4) adds the substitution mask after the retirement mask of a W
line. The [journal checker](../analysis/qa_harness/lan_journal.py) reads all
three.

Digests use FNV-1a 64 over explicit little-endian fields. Floating point
values are represented by IEEE binary32 or binary64 bits. Strings in
digests carry a u32 byte length. No padding, camera, audio or private UI.
The host compares Loaded before countdown, the four Check values in
tick order, and every Vote before accepting settlement. A different
state, tick or proposed ledger terminates the round without new awards.
Credit and point balances in the results State are checked against the
client's local proposal. A new race resets the window queues and votes.
The cosmetic effects stream (`FUN_0044fcb0`) starts at zero for each
new session and continues from one race to the next, as in a freshly
started original process. Its end value is part of every settlement
digest.

For arenas, all drivers are humans. A player selects the limit type
and the host confirms an integer value in 1..100. In time mode, use
7,200 ticks per minute, decrement on green and end below zero. In score
mode multiply the value by ten for Keep the Flag. The other two modes
use the value directly. Detect exact equality. A collective surrender
also ends a match. The first step after expiry locks input. Publish
Results after the runout counter reaches one.

A new arena starts from the shared gameplay generator carried from the
preceding match. The arena check includes the current limit, countdown,
expiry, flag location, carrier, hold counter, each participant's score
and retirement, event timers, the destruction matrix, ranks and places.
Start from the previous rank order. Sort by descending score using
pair exchanges for strictly higher scores. Sample these keys after
eliminations and before flag awards. During runout each place reflects
the previous step's rank. Both modes of
play also compare vehicle, inventory, course object, collision and
projectile state. The Fun vote includes the sorted rows and the signed
Deathmatch cells in display order. Add the match scores to cumulative
points once. After Rating the peer waits for the others at the course
selector. The host picks a new arena with the existing purchases.

A network Championship places the human drivers in participant order
on rows 0 through n−1 and fills the remaining rows with CPU drivers of
the selected difficulty, seeded from the Room seed. Round r uses league
⌊r/10⌋ and race r mod 10 of the offline course table. Each peer shops
only for its own seats. The settlement adds every human's credits,
points and active flag, the shared outcome and the complete CPU
roster to the ledger digest. A peer does not save Championship
progress to its local profiles.

After the tenth race of a league the host and guests clear the chat.
For each human who was active and is not any more, every peer posts
“NAME could not qualify!”. The next league replaces those rows with
CPU drivers. A guest that keeps no active seat leaves after accepting
the settlement (Bye `left`). It reads Results, Rating and Game Over
locally, then returns to Main. A host in that position stays through
Results and Overall Rating. Its Rating OK (`advance`) moves every peer to
`ending`, from `rating`, `garage` or `waiting`. Each guest shows Game
Over naming the host's drivers that the settlement removed. Each
peer's own OK there returns it to Main with no notice: a guest sends
Bye `left`, the host Bye `eliminated` (reason 19). A session that ends
under that Game Over (host Bye, closed link or receive timeout) leaves
the screen up without a notice until the peer's OK
([D-51](../docs/DEVIATIONS.md)). A departure adds no
“has left the game!” line for drivers that are already inactive. The
last league, or a league in which no human qualifies, makes the
settlement terminal: after Rating every peer closes and shows its
ending or Game Over locally. No peer watches a race in which it has
no driver.

Heartbeat interval is 500 ms. Ten seconds of silence or lack of racing
progress triggers a timeout. If a guest's last packet trails the last
commit by up to one heartbeat, the racing host waits for the individual
silence deadline (at most 500 ms more) to retire just that guest. A live
but stalled connection cannot extend the deadline indefinitely.
Loading allows 45 seconds. A waiting menu
or a paused round continues exchanging heartbeats. Leaving the lobby
removes all seats belonging to the connection. After shopping begins,
a disconnected peer keeps its row identities. Driver commands retire
and a running race pauses. A departure during load or pending settlement
aborts the round. Host departure ends the session. No seat transfer,
late join, reconnection or migration.

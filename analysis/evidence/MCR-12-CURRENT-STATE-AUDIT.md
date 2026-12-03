---
title: "MCR-12 current-state audit"
summary: "Initial MCR-12 baseline audit at b7eedecc; dated observations are superseded by the current handoff."
category: evidence
status: historical
tags:
  - evidence
  - fun-modes
---

# MCR-12 initial current-state audit

Audited 2026-12-03 at head `b7eedecca21fd789ab5c4c6cc3faa4d8b4b12174`, PR #22 (Draft). The pinned executable SHA-256 is `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; DAT SHA-256 is `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.

| Mechanic | Original runtime | Static evidence | Native baseline and remaining comparison |
|---|---|---|---|
| Launch and tracks | One-player CTF reached track 8 and displayed `PTS: 0`. | Selectors 7, 8, 9 select the variants; eleven tracks map to worlds 41-51. | All 33 combinations have native launch and return smoke coverage; original runtime coverage remains narrow. |
| Flag placement and RNG | No original position or repeated spawn sequence captured. | Type-11 placement uses a sampled candidate set and participant-distance checks. RNG state and sequence remain open. | Candidate generation uses a fixed local seed and has known collector differences. Counts, ordering, layer and chosen position are not compared to the original. |
| Capture the Flag | No pickup, crossing, score, relocation or loss observed. | Contact and capture paths and replacement are identified; reviewed crossing code did not show a direction gate. | Native contact, crossing and scoring fixtures pass, but event guards and transitions have not been compared with original runtime. |
| Keep the Flag | No possession or scoring transition observed. | Static code indicates a pickup point and a point every 241 carrier updates, subject to finish guards. | Native fixtures exercise this cadence; countdown, loss, transfer and finish ordering remain unverified. |
| Deathmatch and ammunition | No original combat, elimination or Ammo Up event captured. | Damage and scoring paths are partially mapped; attribution and penalty conditions remain open. Resource 234 is an Ammo Up banner, not evidence of pickup semantics. | Scoring skeleton exists; weapon, ammunition replenishment and combat gameplay remain incomplete. |
| Limits and results | No Fun limit completion or result observed. | Score and timer completion paths are identified; ranking and visible result routing remain open. | Native state and rule tests exist; timer origin, ties, result presentation and return are not verified. |
| HUD, pause and exit | Initial CTF score is visible; Fun pause, exit and feedback are not observed. Championship observations do not establish Fun behavior. | HUD assets and some shared code are identified. | Native diagnostic HUD and generic pause/result flows are not verified against Fun. |

Run `20261203T060048Z-900639` reached CTF and showed the initial HUD, but later captures were black. Their cause is unknown; black frames alone do not show whether simulation stopped. The existing broad memory helper includes writes and dumps whole writable regions, so a narrow read-only observer is needed.

The 33-session matrix and objective fixtures are native regression coverage, not original parity. Prior recorded results were 80 CTest passes and one skip in dev, 73 passes, one skip and one disabled in core, and 208 Python passes with two skips. These are historical results, not new runs for this audit.

Next: diagnose capture and record bounded original state transitions, then compare flag placement and interactions, combat and ammunition, limits, results, and Fun-specific pause and exit. Label any injected state separately from naturally occurring gameplay. Supporting evidence: `FUN-MODE-RULE-STATIC.md`, `FUN-TRACK-WORLD-MAPPING.md`, `FRONTEND-POSTRACE.md`, `MCR-10-RACE-LIFECYCLE.md`, and `MCR-11-1-HUD-FULL-FRAME.md`.

---
title: "MCR-12 Fun pause and cancellation"
summary: "Original solo Deathmatch and prepared-possession Keep pause and cancellation routes."
category: evidence
status: current
tags:
  - fun-modes
  - pause
  - frontend
---

# Fun pause and cancellation

On 2026-12-04, the canonical executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
was run with the isolated headless runner. Run
`analysis/raw/runtime-traces/mcr03/followup/20261205T002957Z-3684286/`
passed its Xvfb/Xauthority isolation smoke test. The driven route selected
Multiplayer Splitscreen, Fun-Modes and Deathmatch, with one player, and a
Fun track. Images and input log are ignored local evidence.

During active play, Escape opened a Pause box containing only **Cancel race**
and **Ok** (`paused.png`). Clicking Ok returned to the race (`resumed.png`).
A second Escape followed by Cancel race led to **Race results** with the
player's zero score (`cancelled.png`), then Ok led to **Overall Rating**
(`after_results.png`), and its Ok returned to **Fun tracks**
(`after_rating.png`). There was no confirmation between clicking Cancel race
and the sampled result. A subsequent Cancel at the track selector did show
**Really exit game?** (`before_course.png`), a distinct operation. The
runner exited 143 after the driver's explicit isolated Wine shutdown; the
captures precede shutdown. No score or game-state injection was used.

The native Fun pause now uses the observed two-button layout, and cancellation
preserves the current one-player score for the existing results and rating
route. Applying this layout and route to CTF is inferred from the shared frontend,
not independently observed. Countdown, destruction, completed matches, sound,
multiple participants and subsequent session cleanup remain unverified against
the original. The separate native R reset shortcut is not evidence of an original
pause-menu restart command.

Native integration regression: with canonical local assets,
`xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py --mode capture --track-count 1 --objective-fixture`
passed. The prepared objective fixture scores through native contact and
crossing, then checks that cancellation publishes a positive score and goes
through both result panels to the same selected track. This is a native
regression, not an original CTF comparison.

## Keep cancellation with prepared possession

Run `20261205T004252Z-3702561` selected one-player Keep with a ten-point
limit. Its ignored `fun_state.bin` contains 570 post-update rows; the pinned
shim reports race type 2, world 41 and variant 2. The explicitly enabled
`FUN_PREPARE_PICKUP=1` moved car XYZ to the flag just before the original
contact update. It did not write the carrier or score. At tick 499 the carrier
was -1 and score 0; at tick 500 the original contact path set carrier 0 and
score 1, still present in the last row at tick 569. The injected position means
this is a prepared possession, not a natural approach.

After Escape during this possession, `pause_real.png` shows the two-button
Pause dialog. Clicking Cancel race produced `results_real.png`: the original
Race results panel displays Player and 1 point. `rating_real.png` shows 1 on
Overall Rating; its Ok returned to Fun tracks (`return_real.png`). Thus this
one nonzero Keep sample preserves the point through both screens. No other
score, objective transfer, or return-state cleanup is established. The driver
explicitly stopped its isolated Wine session after these captures; the wrapper
reported exit status 1. Post-run executable and DAT hashes matched the
canonical repository and read-only mounted files.

Native follow-up: `xvfb-run -a python3 analysis/scripts/mcr-fun-frontend-smoke.py
--mode keep --track-count 1 --objective-fixture` passed, including a positive
score at cancellation and both result-panel transitions. The fixture also
prepares contact; it does not independently compare every rendered value with
the original capture.


## Capture the Flag pause and cancellation

Isolated world-41 CTF run `20261206T212313Z-2091750` (canonical executable
`75df2508...`, zero state injection, profile restored to `f3e2723dd2...`)
entered active play, pressed Escape (`pause.png`, SHA-256
`c2fe89dea2dc83c63afef48e341a1a1434da241928c0fd43ebbed2de047fac1d`, showing the
two-button **Pause** dialog with **Cancel race** and **Ok**), clicked **Cancel
race** -> **Race results** (`results.png`, SHA-256
`fc9087369bd5f4be67a75ea0fffe4f44848854e0f493be1adce4ed9ab055b2ec`, `1. race`,
`Player`, `0`), clicked **Ok** -> **Overall Rating** (`rating.png`, SHA-256
`a22a913812e97430fed9b5f17468d576421d9158855b764c606e26128b1e0b7a`), and clicked
**Ok** -> **Fun tracks** selector (`selector.png`, SHA-256
`caf2bd9057a1b89d572d8ee7d121588b140570708c119abc30a8c12acc64327f`), then
re-launched Match 2 cleanly.

## Countdown Escape and cancellation

Isolated world-41 CTF run `20261206T223221Z-2175561` (`mcr12-countdown-esc`,
canonical `75df2508...`, zero state injection, profile restored to
`f3e2723dd2...`) pressed Escape during the pre-green countdown (`293` telemetry
records, `0` post-green sim ticks). `orig-countdown-esc.png` (SHA-256
`ab76bd4da73c079d7904dd429e6717f52c4bd3cb8f887d35043a3fafb7769d0f`) confirms
the two-button **Pause** dialog (**Cancel race**, **Ok**) opens during countdown
and freezes simulation; clicking **Cancel race** routes cleanly through
**Race results** (`1. race`, `Player`, `0`) -> **Overall Rating** -> **Fun
tracks**, matching native `native_original_drive_loop.cpp`. Carrier-destruction
Esc and multiplayer cancellation remain unverified.

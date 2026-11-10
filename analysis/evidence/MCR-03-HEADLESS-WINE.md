---
title: "Isolated Headless Wine Runtime Evidence"
summary: "Records the isolated Wine/Xvfb/Bubblewrap runner, its safety checks, DAT read traces and the controlled input sequences used to reach later game screens."
category: evidence
status: current
tags:
  - wine
  - headless
  - runtime
  - isolation
---

# Evidence: isolated headless Wine runtime

- Date: 2026-10-31 local time
- Game EXE SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- DAT SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Environment: Wine 11.21, Bubblewrap 0.13.1, Xvfb and xauth on Arch Linux

## Isolation and smoke test

The default runner starts Xvfb inside a Bubblewrap network, PID and IPC
namespace with a private `/tmp` and masked `/run/user`. The environment is
cleared before the private `DISPLAY` and `XAUTHORITY` are set. Xvfb receives a
new cookie before it starts; it listens without TCP. The host's X11 socket,
Wayland socket, graphical authentication, and `/dev/input` are not exposed.
The dedicated prefix and per-run directory are the only writable host-backed
paths; a lock prevents concurrent runner use of that prefix. Other system and
mounted-media paths outside `/home` remain visible read-only.

The smoke test opened the 1024×768×24 virtual display from inside Bubblewrap,
confirmed a client without the cookie was rejected, and observed `:99` in a
Wine `cmd` process. It sent one virtual key and one virtual mouse click to a
Tk test window using the installed libXtst; both were received. The test ran
before the game and did not address host input devices. Its local ignored log
is `analysis/raw/runtime-traces/mcr03/followup/20261101T021730Z-639460/smoke.log`.
The game session repeats its X11 and authority checks before launching Wine;
the same directory contains `game-display-check.log` for that check. Each
display check automatically captures `smoke.png` from the private Xvfb display,
independent of the gameplay screenshot setting; it never captures the host
desktop.

The installed `xvfb-run` was available, but its local implementation starts
Xvfb before adding the authority cookie. A negative authentication check
showed an unauthenticated client could connect in that configuration. The
runner instead creates the authority file first and launches Xvfb itself. A
failed smoke test stops before the game and never selects host mode.

Explicit host mode was checked against a separate Xvfb server inside another
isolated Bubblewrap environment: its X11 connection probe succeeded and the
bounded run reached its timeout. No host desktop was opened or captured.
Wayland host-mode rendering was not exercised.

## Controlled game observation

The 40-second run used a Wine virtual desktop of 640×480 inside Xvfb. The
trace recorded `CreateFileW` opening `Y:\\datfile.dat`, successful reads,
DirectDraw enumeration including 640×480×16, `SetDisplayMode`, and surface
creation. A screenshot taken at 25 seconds shows the game's trailer in the
virtual display. That run sent no input to the game.

A follow-up run at
`analysis/raw/runtime-traces/mcr03/followup/20261101T032701Z-656941/` sent one
virtual `Return` to the focused game window at 15 seconds to skip the trailer,
then captured the virtual display at 20 seconds. The screenshot shows the
game's main menu in its initial driver-setup state (`Fahrer`), a rendered track
scene, and a `Bitte einen Fahrer erstellen!` dialog. The maintainer confirms
that the startup trailer precedes the main menu and skipping it reaches that
menu. This capture does not establish the rest of the menu flow or gameplay.
No driver was created. The run reached the deadline and returned timeout
status `124`; EXE and DAT hashes matched before and after. An additional
bounded capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T033814Z-663822/` showed
the same driver panel with substantial black rendering areas. That broader
syscall trace reached its 16 MiB cap before useful DAT read details, so its
truncated `file-access.log.gz` is not used to identify resource IDs.

After these runs, the isolated runner smoke test passed again at
`analysis/raw/runtime-traces/mcr03/followup/20261101T034504Z-666540/`,
including the Return-helper event against its own Tk test window.

Local ignored evidence is under
`analysis/raw/runtime-traces/mcr03/followup/20261101T021730Z-639460/`,
including `smoke.log`, `wine.log`, `file-access.log.gz`, `hash-checks.txt`, and
the automatic `smoke.png`. Optional gameplay capture writes `screen.png` only
when `MCR03_CAPTURE_SCREEN=1` (disabled by default). Both images come from the
private virtual display and remain untracked under the ignored run directory.
Wine also logged Vulkan device enumeration and DirectPlay provider errors;
their impact is unverified. The trailer capture does not establish controls,
sound, timing, or gameplay compatibility.

A later isolated menu capture at
`analysis/raw/runtime-traces/mcr03/followup/20261101T135443Z-718628/screen.png`
shows the Asphalt Duell title screen with `Einzelspieler`, `Mehrspieler`,
`Fahrer`, `Optionen`, `Info`, and `Beenden`. Its scheduled trailer key was not
delivered because no window had focus, so that image confirms the main-menu
appearance but does not independently verify the skip input.

Subsequent private Xvfb captures record the driver list, the single-player
setup, and the car picker. `20261101T135829Z-720630/screen.png` shows the
picker description `Micro`; `20261101T140149Z-721594/screen.png` follows one
right-arrow click at `(530, 373)` and shows `Kleinwagen`. The click helper
reports the focused X11 window and coordinates. Static Ghidra analysis in the
[MCR-04 evidence note](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md#visible-vehicle-choice-to-model-row)
maps these descriptions to model rows 0 and 1 and default DAT IDs 266 and
279. The screenshots do not read live selection memory or establish the exact
variant stored for either choice.

The captured timed sequence can be reproduced from a read-only ISO mount with
the runner below. The first eight clicks reach the picker; the later capture
adds one right-arrow click. Delays are seconds from launching the game, and
the duplicate clicks allow each menu transition to settle. This sequence was
observed in the 640×480 Wine desktop inside the private 1024×768 Xvfb display;
different startup timing may require adjusting the delays.

```sh
MCR03_TIMEOUT_SECONDS=60 MCR03_CAPTURE_DELAY_SECONDS=42 MCR03_CAPTURE_SCREEN=1 \
  bash analysis/scripts/run-mcr03-wine.sh \
    --click-after 5 82 110 --click-after 7 82 110 \
    --click-after 13 82 398 --click-after 15 82 398 \
    --click-after 22 530 410 --click-after 24 530 410 \
    --click-after 27 443 449 --click-after 29 443 449 \
    --click-after 37 530 373 '/path/to/read-only/ISO mount'
```

The first eight actions were also captured separately with
`MCR03_CAPTURE_DELAY_SECONDS=35`, producing the `Micro` state. The nine-action
sequence above produced `Kleinwagen`. The per-action click logs and screenshots
are local ignored artifacts under their run directories.

The focus-targeted Return helper passed its Xvfb/Tk smoke test in
`20261101T141226Z-723211/`. A later game run
`20261101T141231Z-723336/` logged a focused window and a Return at 15 seconds,
but the 22-second capture still shows a trailer scene. That run is not used
as evidence that this particular input skipped the trailer. Runtime timing
and input delivery can vary; the earlier 15-to-20-second run above is the
captured transition used here.

A previous direct Xvfb run exposed only 1024×768 DirectDraw modes and yielded
a black frame. Wine's virtual desktop supplied 640×480 modes and produced the
observed intro image. This is an environment-specific observation, not a claim
that all Wine/Xvfb configurations render correctly.

## Reproduction and future interaction

See [the workflow](../../docs/WORKFLOW.md#3-dynamic-reference-observation-isolated-environment)
for smoke, headless capture, and explicit host-mode commands. The headless
runner caps each diagnostic stream at 16 MiB while continuing to drain it.
Its screenshot client connects only to the private X server. XTEST and Xlib
support the bounded `--skip-trailer-after SECONDS` Return input and
`--click-after SECONDS X Y` pointer actions. The input smoke test verifies
keyboard, Return, and mouse events against its own virtual test window.
Multiple `--click-after` actions can be scheduled in one run. The recorded
input logs show the menu navigation, and the final click at `(530, 373)` on the
private display changes the visible description from `Micro` to
`Kleinwagen`. The static label-to-row and row-to-ID correlation is documented
in the [MCR-04 evidence note](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md#visible-vehicle-choice-to-model-row).
`xdotool`, `xwininfo`, and `xdpyinfo` were unavailable on this host. No
additional tools were installed.

## 2026-11-02 update: scheduled picker pose series

The headless runner now accepts repeated `--capture-at SECONDS` arguments and
writes named frames under the ignored run directory. The new actions remain
inside the bubblewrapped private Xvfb display; the isolation smoke runs before
the game, and repository plus read-only mounted hashes are checked before and
after launch.

Run `20261102T044346Z-980451/` used the pinned ISO and passed the isolation
smoke. All nine scheduled clicks were delivered, including the right-arrow
selection at 47 seconds. `screen.png` and `picker-53s.png` through
`picker-56s.png` show the picker label `Kleinwagen` and five different
turntable poses from one run. The bounded process ended at the expected
58-second timeout with status 124; pre/post EXE and DAT hashes matched the
canonical values. The screenshots, Wine log, input logs, and hash checks stay
under `analysis/raw/runtime-traces/mcr03/followup/20261102T044346Z-980451/`.
This series confirms pose changes over time but does not read the live angle,
selected DAT ID, or variant from process memory.

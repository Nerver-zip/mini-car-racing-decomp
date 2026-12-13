---
title: "Frontend multiplayer, Versus and Fun-mode routes"
summary: "Headless captures of the multiplayer entry, network selection, split screen, Versus and Fun-mode options and the screens they lead to, with an edge table and unreached dialogs."
category: evidence
status: current
tags:
  - frontend
  - multiplayer
  - state-machine
  - evidence
---

# Multiplayer, Versus and Fun-mode frontend routes

## Provenance and method

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`), canonical media at `/mnt/asphalt`.
- `analysis/scripts/run-mcr03-wine.sh`, headless Xvfb, network unshared, timed
  `--move-after`/`--click-after`/`--capture-at`. The pointer skips the intro.
- Starting profile: one driver, `Player`. `AsphaltDuell.ini` was restored from
  the pre-run copy after each run (final SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`).
- Twelve game runs. Local, ignored captures and `manifest.json` (screen,
  template, input sequence, run id) are in
  `analysis/raw/qa-harness/frontend-explore/`.
- "Observed" means a capture a few seconds after the input. Intermediate
  frames, keyboard input, sounds and persistence were not examined. Template
  ids are assigned by matching captured layout and text against the
  [dialog templates](../../formats/ASPHALT-DUELL-DIALOGS.md) (inferred, not
  traced at run time).

| Run | Run id | Subject |
| --- | --- | --- |
| r1 | `20261127T213650Z-1412934` | network combo, TCP/IP, Ok |
| r2 | `20261127T213849Z-1414628` | TCP/IP Ok, long wait, second Ok |
| r3 | `20261127T214116Z-1417516` | mistimed (intro still running); not used |
| r4 | `20261127T214322Z-1437967` | TCP/IP Ok then Cancel; `+dplay` log |
| r5 | `20261127T214622Z-1441173` | Versus options and prompt; `+dplay` control log |
| r6 | `20261127T214902Z-1445921` | all Versus options controls but Medium |
| r7 | `20261127T215216Z-1454098` | all Fun-mode controls but Ok |
| r8 | `20261127T215608Z-1473004` | Versus Ok onward |
| r9 | `20261127T215848Z-1476303` | Fun-mode Ok onward |
| r10 | `20261127T220133Z-1478807` | second driver, emblems, split-screen Cancel |
| r11 | `20261127T220441Z-1483064` | two local players, Versus, game-menu Options |
| r12 | `20261127T220832Z-1498874` | two-player car purchase order |

Later work reached the network screens with native DirectPlay:
[network evidence](FRONTEND-NETWORK.md). The TCP/IP observations below apply to
Wine's builtin DirectPlay only.

## Screens reached

Coordinates below are the 640x480 click points that were used.

### Multiplayer entry (`0x67`)

Reached by Main menu > Multiplayer (82,155). Controls: four Local Players
combos, `Network Connection` combo, `Cancel`, `Ok`.

- Defaults: `Player`, three `<No Player>`, `No network`.
- Network combo (80,313): drops `No network` and `TCP/IP` only. Choosing
  `TCP/IP` (80,347) updates the field.
- `Ok` with `TCP/IP` (82,401): **no visible change** in captures up to 27 s
  later; a second `Ok` also changed nothing. No address dialog appeared.
- `Cancel` (82,366) after that: Main menu. Re-entering shows `No network`.
- Second player combo (80,168), with two drivers: rows `Player`, `Player`,
  `<No Player>`. The third row left `<No Player>`; the second row (80,194)
  selected the second driver. Combos 1, 3 and 4 were not opened.
- `Ok` with `No network`: Split screen.

Adding the second driver (Drivers > New Driver > name `Done!` > Controls `Ok` >
Drivers `Done!`) accepted the pre-filled duplicate name `Player`. A Win32
SendInput `b` did not change the name field.

### Why only TCP/IP is listed

Observed in the Wine log of r5, which never selected a network type: DirectPlay
reports `Unable to load service provider` for
`{44EAA760-CB68-11CF-9C4E-00A0C905425E}` (registry name: Modem Connection) and
`{0F1D6860-88D9-11CF-9C4E-00A0C905425E}` (Serial Connection). Inferred: the game
omits providers that fail to initialize, so modem (`0x6D`) and serial (`0x71`)
cannot be selected in this environment.

r4, which pressed `Ok` with TCP/IP, has one extra line absent from r5:
`DPL_CreateCompoundAddress Ansi GUIDs used for unicode interface`. Inferred:
`Ok` reaches DirectPlay address creation and the flow stops there without a
message. The cause is **unverified**.

Static leads from `objdump` (not traced at run time, not a reconstruction):

- RVA `0x305F0` loads template `0x67` (`push 0x67` at RVA `0x3060C`), then calls
  RVA `0x508B0` and RVA `0x420A0`.
- RVA `0x508B0` pushes `0x6B` (RVA `0x508E6`) to an indirect call.
- RVA `0x50910` branches on a value returned by RVA `0x31400`: value 2 pushes
  `0x6D` (RVA `0x509C6`), value 3 pushes `0x71` (RVA `0x50943`).
- RVA `0x420A0` pushes `0x80` (RVA `0x420BC`), the session list.

### Split screen (`0x73`)

Controls: four emblem positions, `Championship` (default), `Versus-Mode`,
`Fun-Modes`, `Ok`, `Cancel`. Names of the selected players are listed.

- Emblem of player 1 (286,99): image changes. Player 2's position (220,134):
  no change when empty; changes the image with two players.
- `Versus-Mode` (319,412) and `Fun-Modes` (531,412): move the selection mark.
- `Ok` (444,449): Versus options or Fun-mode options. (`Championship` + `Ok` is
  in the [investigation note](FRONTEND-INVESTIGATION.md).)
- `Cancel` (568,449): `Really exit game?` box. `No` returns here with the
  changed emblem retained. `Yes` was not tried in these runs (see below).

### Versus options (`0x7E`)

Title `Versus Options`, label `Difficulty`; `Easy`, `Medium` (default), `Hard`;
sliders `Laps`, `Computer`, `Money`; `Ok`, `Cancel`. The template's chat
controls are not visible locally.

| Input | Observed |
| --- | --- |
| `Easy` (320,100), `Hard` (320,161) | mark moves |
| `Medium` | not clicked |
| Defaults | Laps 4, Computer 7 (one player) or 6 (two), Money 10000 |
| Laps slider at x=386 / x=486 (y=201) | 1 / 8 |
| Computer slider at x=386 (y=234) | 0 |
| Money slider at x=386 / x=486 (y=267) | 11000 / 162000 |
| `Cancel` (394,300) | `Really exit game?`; `No` keeps the edited values; `Yes` goes to Main menu |
| `Ok` (231,300) | `Choose your car` |

The slider extremes are the values at those click points. Whether they are the
exact limits was not tested by dragging.

### Fun-mode options (`0x79`)

Title `Funmode`, label `Options`; `Deathmatch` (default), `Capture the Flag!`,
`Keep the Flag!`; `Limit` with `Score` (default) or `Minutes`; limit and
`Money` sliders; `Ok`, `Cancel`.

| Input | Observed |
| --- | --- |
| Three game types (320, 97 / 127 / 157) | mark moves |
| `Minutes` (199,225) / `Score` (199,194) | mark moves; unit text `Minutes` / `Points` |
| Defaults | limit 10, Money 10000 |
| Limit slider at x=555 (y=212) | 100 |
| Money slider at x=555 (y=259) | 160000 |
| `Cancel` (393,302) | `Really exit game?`; `No` keeps values; `Yes` goes to Main menu |
| `Ok` (245,302) | `Choose your car` |

Slider minimums and the Minutes range after moving the slider were not tested.

### Car selector, game menu and exit box after Versus or Fun

- `Choose your car` (`0x78`): `Old car 0`, `Money 10000`, Micro at 9800, `<`,
  `>`, `Buy car`, `Cancel`. Only `Buy car` (439,432) was tried.
- With one player `Buy car` opens `Gamemenu` (`0xC3`) with `Credits 200 $`, a
  `?` course picture and `Start`, `Upgrade`, `Select car`, `Options`,
  `Controls`, `Quit`. Unlike the Championship capture, the rows under Credits
  are blank. Versus and Fun looked the same here.
- `Options` (439,432) opens the options panel (`0xDB`: Car Graphics, Realistic
  car shadow, Sound-Volume, `Cancel`, `Done!`). None of these was tried.
- `Quit` (604,444): `Really exit game?`; `No` returns to the game menu. `Yes`
  not tried here.
- Two players, Versus: player 1 buys a car and gets a game menu. `Start`
  (55,440) there opens `Choose your car` for player 2 (the second `Player`
  driver, a differently coloured car). `Buy car` opens player 2's game menu.
  `Start` from that second menu was not tried.

## Split-screen and Championship-options exits

Run B of the [investigation note](FRONTEND-INVESTIGATION.md)
(`20261128T192858Z-2668939`), one driver, No network:

- Split screen, Championship, `Ok` opens Championship options (`0x89`). With
  `Hard` selected, `Cancel` (391,295) shows `Really exit game?`; `No` returns
  with `Hard` kept; `Cancel` then `Yes` opens the main menu.
- Split screen `Cancel` then `Yes` opens the main menu (also run g8 of the
  [garage routes](FRONTEND-GARAGE-ROUTES.md)).

Native: both routes follow this (scenario `frontend-multiplayer-exit`). The
network-lobby Championship case remains inferred.

## Options dialog writes and slider arithmetic

Static, from `objdump` of the pinned executable (SHA-256 above); not traced at
run time.

- RVA `0x4d800` (Versus open): checks control `0x4df` (Medium), stores laps 4,
  computer `8 - players`, money 10000 (`0x2710`); sliders are set to laps `3/7`,
  computer `value/(8 - players)` and money `0/100`.
- RVA `0x180e0` (Fun open): checks `0x436` (Deathmatch), reads the stored limit
  kind and limit, stores money 10000; sliders are limit `(limit - 1)/99` and
  money `0/100`. Inferred: the limit and its kind survive reopening.
- RVA `0x4dae0` and `0x183b0` (handlers): laps and limit are slider value + 1.
  Money is 10000 plus `1000 v` for `v <= 50`, else `2000 v - 50000` (RVA
  `0x4dc9f`, `0x1858f`). Each slider is then reset to the value, so the handle
  snaps.
- RVA `0x461e0` (set): handle offset `(width - 48) * value / max`, integer
  division. RVA `0x46260` (get): x87 `offset / (width - 48) * max`, truncated.
- RVA `0x462d0` (pointer): offset 0 below x=23 of the control, `width - 48`
  above x=`width - 24`, otherwise `x - 23`. At x=`width - 24` the offset is
  `width - 47`, which explains Versus money 162000 against Fun money 160000.

## Edges

| From | Action | To | Status |
| --- | --- | --- | --- |
| Main menu | Multiplayer | `0x67` | observed |
| `0x67` | network combo, `TCP/IP` | `0x67`, TCP/IP shown | observed |
| `0x67` | `Ok`, TCP/IP | `0x67`, unchanged | observed (Wine) |
| `0x67` | `Cancel` (after TCP/IP `Ok`) | Main menu | observed |
| `0x67` | second player combo, row | `0x67`, selection | observed |
| `0x67` | `Ok`, No network | `0x73` | observed |
| `0x67` | players 1, 3, 4 combos | selection | unverified |
| `0x67` | `Ok`, TCP/IP | `0x6B` / `0x80` | unverified (static lead only) |
| `0x73` | emblem, player 1 or 2 | `0x73`, new image | observed |
| `0x73` | Versus-Mode or Fun-Modes | `0x73`, selection | observed |
| `0x73` | `Ok`, Versus | `0x7E` | observed |
| `0x73` | `Ok`, Fun | `0x79` | observed |
| `0x73` | `Cancel` | exit box | observed |
| exit box (split) | `No` | `0x73` | observed |
| exit box (split) | `Yes` | Main menu | observed |
| `0x73` | `Ok`, Championship | `0x89` | observed |
| `0x89` (from split) | `Cancel` | exit box | observed |
| exit box (`0x89`) | `No` / `Yes` | `0x89` / Main menu | observed |
| `0x73` | Championship radio; emblems 3, 4 | unknown | unverified |
| `0x7E` | difficulty radios, sliders | `0x7E` | observed (not Medium) |
| `0x7E` | `Cancel` | exit box | observed |
| `0x79` | type and limit radios, sliders | `0x79` | observed |
| `0x79` | `Cancel` | exit box | observed |
| exit box (options) | `No` | same options screen | observed (both) |
| exit box (options) | `Yes` | Main menu | observed (both) |
| `0x7E` | `Ok` | `0x78` | observed |
| `0x79` | `Ok` | `0x78` | observed |
| `0x78` | `Buy car` | `0xC3` | observed (Versus and Fun, one player) |
| `0x78` | `<`, `>`, `Cancel` | unknown | unverified |
| `0xC3` | `Options` | `0xDB` | observed (two-player Versus) |
| `0xC3` | `Quit` | exit box | observed |
| exit box (menu) | `No` | `0xC3` | observed |
| exit box (menu) | `Yes` | unknown | unverified |
| `0xC3` (player 1 of 2) | `Start` | `0x78`, player 2 | observed |
| `0xC3` (last or only player) | `Start` | race | unverified |
| `0xC3` | `Upgrade`, `Select car`, `Controls` | unknown | unverified |
| `0xDB` | its seven controls | unknown | unverified |

## Coverage

A control counts as exercised if it was activated at least once on that screen
in any run above. Combos count once each.

| Screen | Visible controls | Exercised |
| --- | --- | --- |
| `0x67` | 7 | 4 (player 2 combo, network combo, Cancel, Ok) |
| `0x73` | 9 (4 emblem positions counted) | 6 |
| `0x7E` | 8 | 7 |
| `0x79` | 9 | 9 |
| `0xD1` exit box | 2 | 2 |
| `0x78` | 4 | 1 |
| `0xC3` | 6 | 3 (Start, Options, Quit) |
| Total | 45 | 32 |

The `0xDB` panel (7 controls, none exercised) is excluded from the total
because it is covered elsewhere for the Championship menu.

## Not reached

| Template | Reason |
| --- | --- |
| `0x6B` TCP/IP address | `Ok` with TCP/IP showed nothing under this Wine DirectPlay |
| `0x6D` modem, `0x71` serial | provider not offered (initialization fails) |
| `0x80` sessions, `0x82` lobby, `0x85`/`0x8A` panels | require a working DirectPlay connection |
| `0x91` not qualified, `0x93` new league | not attempted here; later captured ([post-race evidence](FRONTEND-POSTRACE.md)) |

Local players 1 to 4, the second-player turns and the screen after the last
`Start` were captured later ([local players](FRONTEND-LOCAL-PLAYERS.md)); the
`unverified` rows above for them are superseded.

This table is the state of the builtin DirectPlay runs. The owner later
approved native DirectPlay; see [network evidence](FRONTEND-NETWORK.md).

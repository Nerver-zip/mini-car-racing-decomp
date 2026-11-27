---
title: "Frontend control coverage"
summary: "Generated behaviour coverage of every actionable control in the 33 frontend dialog templates, with original and native status."
category: tracking
status: current
tags:
  - frontend
  - coverage
---

# Frontend control coverage

Generated from [the curated input](../analysis/frontend_controls.json) by
`analysis/scripts/mcr_frontend_control_inventory.py`; do not edit by hand.
Run it with `--check` to verify this file. Gap FE-15 in
[FRONTEND-GAPS.md](FRONTEND-GAPS.md); templates are described in
[the dialog specification](../formats/ASPHALT-DUELL-DIALOGS.md). Executable
SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.

## Denominator and statuses

One entry per (template id, control id) for every button, check box or radio,
slider, combo, list box and edit field. Static text, plates and panels are not
counted. A control shared by several contexts counts once.

- Original `observed`: activated at least once in a recorded capture or trace,
  with its outcome noted. Seeing the control is not enough. `static`: behaviour
  known only from instructions. `unobserved`: neither.
- Native `implemented`: the native control performs the modelled action.
  `partial`: unresolved, restricted or inferred in some context, or without
  effect. `absent`: no native control.

Neither status claims pixel, timing, sound or behavioural parity, and
`observed` does not mean every context or value was observed.

## Totals

| Measure | All template controls | Without local-play chat inputs |
| --- | --- | --- |
| Original observed | 105/212 | 105/207 |
| Original static only | 0/212 | 0/207 |
| Original unobserved | 107/212 | 102/207 |
| Native implemented | 79/212 | 79/207 |
| Native partial | 28/212 | 28/207 |
| Native absent | 105/212 | 100/207 |
| Observed and implemented | 76/212 | 76/207 |

## Per template

| Template | Purpose | Controls | Observed | Static | Unobserved | Implemented | Partial | Absent |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `0x65` | Two-button race pause | 2 | 1/2 | 0/2 | 1/2 | 0/2 | 2/2 | 0/2 |
| `0x67` | Multiplayer entry | 7 | 4/7 | 0/7 | 3/7 | 1/7 | 1/7 | 5/7 |
| `0x69` | Drivers | 5 | 5/5 | 0/5 | 0/5 | 5/5 | 0/5 | 0/5 |
| `0x6B` | TCP/IP address | 3 | 0/3 | 0/3 | 3/3 | 0/3 | 0/3 | 3/3 |
| `0x6D` | Modem | 4 | 0/4 | 0/4 | 4/4 | 0/4 | 0/4 | 4/4 |
| `0x71` | Serial port | 3 | 0/3 | 0/3 | 3/3 | 0/3 | 0/3 | 3/3 |
| `0x73` | Split screen | 9 | 6/9 | 0/9 | 3/9 | 5/9 | 0/9 | 4/9 |
| `0x74` | Car upgrade / garage | 29 | 9/29 | 0/29 | 20/29 | 4/29 | 5/29 | 20/29 |
| `0x78` | Car purchase / selector | 4 | 4/4 | 0/4 | 0/4 | 0/4 | 4/4 | 0/4 |
| `0x79` | Fun-mode options | 10 | 9/10 | 0/10 | 1/10 | 9/10 | 0/10 | 1/10 |
| `0x7A` | Course select | 8 | 7/8 | 0/8 | 1/8 | 7/8 | 0/8 | 1/8 |
| `0x7C` | Race results | 1 | 1/1 | 0/1 | 0/1 | 0/1 | 1/1 | 0/1 |
| `0x7E` | Versus options | 9 | 7/9 | 0/9 | 2/9 | 8/9 | 0/9 | 1/9 |
| `0x80` | Network sessions | 4 | 0/4 | 0/4 | 4/4 | 0/4 | 0/4 | 4/4 |
| `0x82` | Network lobby | 23 | 0/23 | 0/23 | 23/23 | 0/23 | 0/23 | 23/23 |
| `0x85` | In-race network panel | 20 | 0/20 | 0/20 | 20/20 | 0/20 | 0/20 | 20/20 |
| `0x87` | Overall rating | 1 | 1/1 | 0/1 | 0/1 | 0/1 | 1/1 | 0/1 |
| `0x89` | Championship options | 6 | 4/6 | 0/6 | 2/6 | 4/6 | 1/6 | 1/6 |
| `0x8A` | Network status panel | 10 | 0/10 | 0/10 | 10/10 | 0/10 | 0/10 | 10/10 |
| `0x8C` | Single-player setup | 6 | 4/6 | 0/6 | 2/6 | 4/6 | 1/6 | 1/6 |
| `0x8F` | Race pause | 3 | 3/3 | 0/3 | 0/3 | 3/3 | 0/3 | 0/3 |
| `0x91` | Not qualified | 1 | 0/1 | 0/1 | 1/1 | 0/1 | 0/1 | 1/1 |
| `0x93` | New league | 1 | 0/1 | 0/1 | 1/1 | 0/1 | 0/1 | 1/1 |
| `0xC3` | Championship game menu | 7 | 6/7 | 0/7 | 1/7 | 2/7 | 4/7 | 1/7 |
| `0xC9` | Main menu | 6 | 6/6 | 0/6 | 0/6 | 6/6 | 0/6 | 0/6 |
| `0xCB` | Empty template | 0 | - | - | - | - | - | - |
| `0xCF` | Controls | 12 | 12/12 | 0/12 | 0/12 | 11/12 | 1/12 | 0/12 |
| `0xD1` | Yes/No box | 2 | 2/2 | 0/2 | 0/2 | 1/2 | 1/2 | 0/2 |
| `0xD2` | Message box | 1 | 1/1 | 0/1 | 0/1 | 1/1 | 0/1 | 0/1 |
| `0xD4` | Driver picker | 3 | 3/3 | 0/3 | 0/3 | 3/3 | 0/3 | 0/3 |
| `0xD6` | Driver name | 3 | 3/3 | 0/3 | 0/3 | 2/3 | 1/3 | 0/3 |
| `0xDB` | Options | 8 | 6/8 | 0/8 | 2/8 | 2/8 | 5/8 | 1/8 |
| `0xDE` | About | 1 | 1/1 | 0/1 | 0/1 | 1/1 | 0/1 | 0/1 |

## Unobserved controls

- `0x65` Two-button race pause: Ok (`0x1`).
- `0x67` Multiplayer entry: Local player 1 (`0x42B`), Local player 3 (`0x42D`), Local player 4 (`0x42E`).
- `0x6B` TCP/IP address: Address (`0x431`), Cancel (`0x2`), Ok (`0x1`).
- `0x6D` Modem: Phone number (`0x431`), Modem (`0x432`), Cancel (`0x2`), Ok (`0x1`).
- `0x71` Serial port: COM port (`0x432`), Cancel (`0x2`), Ok (`0x1`).
- `0x73` Split screen: Player 3 emblem (`0x43B`), Player 4 emblem (`0x43C`), Championship (`0x436`).
- `0x74` Car upgrade / garage: Swap 1 (`0x44F`), Swap 2 (`0x450`), Front slot 2 (`0x453`), Front slot 3 (`0x454`), Back slot (`0x458`), Motor slot (`0x45A`), Armor slot (`0x45B`), Tire slot 2 (`0x45E`), Tire slot 3 (`0x45F`), Tire slot 4 (`0x460`), Special slot (`0x466`), Extra slot (`0x468`), Item list cell 2 (`0x46B`), Item list cell 3 (`0x46C`), Item list cell 4 (`0x46D`), Item list cell 5 (`0x46E`), Item list cell 6 (`0x46F`), Item list cell 7 (`0x470`), Item list cell 8 (`0x471`), Item list cell 9 (`0x472`).
- `0x79` Fun-mode options: Chat input (`0x4E6`).
- `0x7A` Course select: Chat input (`0x4E6`).
- `0x7E` Versus options: Medium (`0x4DF`), Chat input (`0x4E6`).
- `0x80` Network sessions: Cancel (`0x2`), Join (`0x4E2`), Create (`0x4E4`), Session list (`0x4E5`).
- `0x82` Network lobby: Player 1 emblem (`0x439`), Player 2 emblem (`0x43A`), Player 3 emblem (`0x43B`), Player 4 emblem (`0x43C`), Player 5 emblem (`0x43D`), Player 6 emblem (`0x43E`), Player 7 emblem (`0x43F`), Player 8 emblem (`0x440`), Kick player 1 (`0x4E7`), Kick player 2 (`0x4E8`), Kick player 3 (`0x4E9`), Kick player 4 (`0x4EA`), Kick player 5 (`0x4EB`), Kick player 6 (`0x4EC`), Kick player 7 (`0x4ED`), Kick player 8 (`0x4EE`), Game type 1 (`0x436`), Game type 2 (`0x437`), Game type 3 (`0x438`), Ready (`0x576`), Ok (`0x1`), Cancel (`0x2`), Chat input (`0x4E6`).
- `0x85` In-race network panel: Continue (`0x1`), Leave Game (`0x51E`), Chat input (`0x4E6`), Kick player 1 (`0x4E7`), Kick player 2 (`0x4E8`), Kick player 3 (`0x4E9`), Kick player 4 (`0x4EA`), Kick player 5 (`0x4EB`), Kick player 6 (`0x4EC`), Kick player 7 (`0x4ED`), Kick player 8 (`0x4EE`), Surrender 1 (`0x506`), Surrender 2 (`0x509`), Surrender 3 (`0x50C`), Surrender 4 (`0x50F`), Surrender 5 (`0x512`), Surrender 6 (`0x515`), Surrender 7 (`0x518`), Surrender 8 (`0x51B`), Continue (second) (`0x576`).
- `0x89` Championship options: Medium (`0x4DF`), Chat input (`0x4E6`).
- `0x8A` Network status panel: Leave Game (`0x51E`), Kick player 1 (`0x4E7`), Kick player 2 (`0x4E8`), Kick player 3 (`0x4E9`), Kick player 4 (`0x4EA`), Kick player 5 (`0x4EB`), Kick player 6 (`0x4EC`), Kick player 7 (`0x4ED`), Kick player 8 (`0x4EE`), Chat input (`0x4E6`).
- `0x8C` Single-player setup: Player emblem (`0x439`), Load Championship (`0x437`).
- `0x91` Not qualified: Acknowledge (`0x1`).
- `0x93` New league: Ok (`0x1`).
- `0xC3` Championship game menu: Chat input (`0x4E6`).
- `0xDB` Options: Good (`0x514`), Hidden check box (`0x442`).

## Static-only controls

None.

## What the denominator excludes

- Keyboard routes (focus movement, Enter, Escape, slider keys) and pointer
  states (hover, press, drag).
- State-dependent edges: the same control in another mode, profile or
  selection, enabled and disabled variants, individual combo or list rows,
  slider values and confirmation outcomes per calling screen.
- Run-time visibility: controls the game hides, shows or overlaps at run time
  are not modelled. Template controls are counted even when hidden; the second
  totals column only removes chat inputs not shown in local play (inferred
  from local captures and the native composition).
- Anything not in an `RT_DIALOG` template: the launcher, intro skip input,
  race controls and controls created in code.

It is therefore a control denominator, not an exhaustive behaviour-edge
inventory; the [state graph](FRONTEND-STATE-GRAPH.md) retains the edges.

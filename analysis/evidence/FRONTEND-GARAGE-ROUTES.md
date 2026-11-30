---
title: "Frontend garage, car selector and game-menu routes"
summary: "Headless captures of the garage for all eight car models, item names and prices, upgrade and sale rules, all eight selector previews, game-menu routes and exit-box outcomes."
category: evidence
status: current
tags:
  - frontend
  - garage
  - state-machine
  - evidence
---

# Garage, car selector and game-menu routes

## Provenance and method

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English (`/s:0`), canonical media at `/mnt/asphalt`.
- `analysis/scripts/run-mcr03-wine.sh`, headless Xvfb, network unshared, timed
  `--click-after`/`--capture-at`. The method follows the
  [multiplayer routes note](FRONTEND-MULTIPLAYER-ROUTES.md).
- One driver. `AsphaltDuell.ini` was restored from a pre-run copy before and
  after every run; final SHA-256
  `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
- Nine game runs. Local, ignored captures (640x480 crops) and `manifest.json`
  (run id, click and capture time, input sequence per capture id) are in
  `analysis/raw/qa-harness/frontend-garage/`.
- To afford every car, most garage runs used Versus mode with the Money slider
  at 162000. Whether any Championship garage rule differs was not tested beyond
  the g7 checks below.
- "Observed" means a capture two or three seconds after the input. Intermediate
  frames, keyboard input, sounds and persistence were not examined.

| Run | Run id | Subject |
| --- | --- | --- |
| g1 | `20261128T082041Z-1904004` | Versus selector: eight cars, wrap, Cancel No/Yes |
| g2 | `20261128T082425Z-1908187` | Van garage: every list cell, upgrades, swaps, sales |
| g3 | `20261128T082902Z-1913419` | garage, models 0 to 3; game-menu Select car |
| g4 | `20261128T083301Z-1917795` | garage, models 4 to 7; remaining items |
| g5 | `20261128T083721Z-1922713` | insufficient funds in garage and selector (clicks after the selector box were swallowed) |
| g6 | `20261128T084155Z-1927190` | Versus game menu, Controls, Options, Quit; Championship Quit |
| g7 | `20261128T084606Z-1931045` | Championship and Time Trial selectors: eight cars |
| g8 | `20261128T085046Z-1935309` | player combos, split screen, setup emblem and exit boxes |
| g9 | `20261128T085347Z-1938232` | upgrade price ladders, front slots 2 and 3 |

Model index below is the order shown by the selector, which matches the
[static vehicle tables](../../include/mcr/app/frontend_vehicle_tables.hpp).

## Car selector (`0x78`)

`>` from Micro steps through the models in this order and wraps to Micro; `<`
from Micro goes to Stallion. Observed in Versus, Championship and Time Trial.

| Model | Description line (observed text) | Price | Front weapons |
| --- | --- | --- | --- |
| 0 | `Micro, small and slow car, but excellent acceleration!` | 9800 | 1 |
| 1 | `Small car, fast, but bad wheels.` | 10000 | 1 |
| 2 | `Streetcruiser, bad acceleration, bad wheels, but fast...` | 15000 | 2 |
| 3 | `Pickup, for the offroad fan.` | 20000 | 3 |
| 4 | `Van. If you want more weapons...` | 27000 | 3 |
| 5 | `Multi. All you wanna do!` | 40000 | 2 |
| 6 | `Meloreas. The future is now.` | 52000 | 2 |
| 7 | `Stallion. A little bit to fast...` | 64000 | 2 |

The trailing dots are read from the captures; their exact count is unverified.

Preview captures (all eight models):

| Mode | Models 0, 1 to 7 | Wrap and `<` |
| --- | --- | --- |
| Versus (money 162000) | `g1-car-initial`, `g1-right1` .. `g1-right7` | `g1-right8`, `g1-left1` |
| Championship Easy (11500) | `g7-ch-car0` .. `g7-ch-car7` | `g7-ch-wrap`, `g7-ch-left` |
| Time Trial | `g7-tt-car0` .. `g7-tt-car7` | `g7-tt-wrap`, `g7-tt-left` |

- The previews rotate, so each capture has its own angle; use the click and
  capture times in the manifest. The livery is the first player's yellow one.
- Time Trial shows `---` as the price and blank money rows.
- First selector, `Cancel`: `Really exit game?`. `No` keeps the shown car
  (Versus, Championship, Time Trial). `Yes` goes to Main menu (Versus and Time
  Trial here; Championship in the
  [investigation note](FRONTEND-INVESTIGATION.md)). Reopening Versus options
  afterwards showed the default Money 10000.
- Championship with 11500: `Buy car` on model 1 opens the game menu with 1500
  credits (`g7-ch-menu`).

### Selector opened from the game menu

- It opens on the owned car, with `Old car`, `Money`, `Total money`, and
  `Buy car` dimmed for that model (`g3-c0-selectcar`, `g7-ch-selectcar`).
- `Cancel` returns to the game menu without an exit box (Versus and
  Championship).
- `>` to a model costing more than `Total money` leaves `Buy car` looking
  enabled. Clicking it shows `Not enough money!` with `Ok`
  (`g6-selectcar-buy-poor`). The box blocks clicks outside it. `Ok` returns to
  the selector.
- Buying another model replaces the car; the new car's garage is empty and
  unupgraded.

`Old car` values observed fit
`3/4 * car price + 1/2 * money spent on its installed upgrades` for all eight
models in g3/g4 and the Micro or model 1 in g5/g7 (inferred from these
captures; the routine is given [below](#prices-trade-in-swap-and-sounds-from-the-instructions)). Examples: 7350 for a bare Micro, 7875 for model 1
with one 750 Laser, 55100 for the Stallion with 5000 + 2000 + 2500 + 1200 +
3500 of upgrades.

## Garage (`0x74`)

Reached by game menu > `Upgrade`. `Ok` (596,456) returns to the game menu;
reopening keeps the installed items.

### Slots per model

| Model | Front slots | Swap buttons | Back | Bottom slots (Special, Extra) | Capture |
| --- | --- | --- | --- | --- | --- |
| 0 | 1 | 0 | 1 | Extra position only | `g3-c0-garage` |
| 1 | 1 | 0 | 1 | 2 | `g3-c1-garage` |
| 2 | 2 | 1 | 1 | 2 | `g3-c2-garage` |
| 3 | 3 | 2 | 1 | 2 | `g3-c3-garage` |
| 4 | 3 | 2 | 1 | 2 | `g4-c4-garage` |
| 5 | 2 | 1 | 1 | 2 | `g4-c5-garage` |
| 6 | 2 | 1 | 1 | 2 | `g4-c6-garage` |
| 7 | 2 | 1 | 1 | 2 | `g4-c7-garage` |

Every model also has one motor, one armor and four tire slots. The blueprint
drawing differs between models. Defense and Special strips are in
`g3-cK-defense` / `-special` (K = 0 to 3) and `g4-cK-...` (K = 4 to 7).

### Items

List cells left to right. A click on a cell writes its description and price on
the bottom line, also when it cannot be bought.

| Tab | Cell | Description line (observed) | Price | Capture |
| --- | --- | --- | --- | --- |
| Weapons | 1 | `Laser, cheap weapon with big hit zone!` | 750 | `g2-weap1` |
| Weapons | 2 | `Standard machinegun, low damage, high fire rate!` | 1200 | `g2-weap2` |
| Weapons | 3 | `Missile, takes any slope, high damage at low cost!` | 1000 | `g2-weap3` |
| Weapons | 4 | `Plasma, medium damage, bounces from the boundary!` | 1100 | `g2-weap4` |
| Weapons | 5 | `Disruptor, medium damage, goes through cars!` | 1200 | `g4-c7-weap-item5` |
| Weapons | 6 | `EMP-Missile, low damage, but affects electronics!` | 3000 | `g2-weap6` |
| Weapons | 7 | `Swarmer, six mini-missiles per shot!` | 3500 | `g2-weap7` |
| Weapons | 8 | `Homing missile, easy handling!` | 4000 | `g2-weap8` |
| Weapons | 9 | `Quantumtorpedo, takes slopes and bounces, high damage!` | 3500 | `g4-c7-weap-item9` |
| Defense | 1 | `Standard mine, be first - stay first!` | 1500 | `g2-def1` |
| Defense | 2 | `Oil, let your opponents show their driving skill!` | 1200 | `g2-def2` |
| Defense | 3 | `Glue, adds extra traction for your co-drivers!` | 1200 | `g2-def3` |
| Defense | 4 | `EMP-Mine, low damage, but affects electronics!` | 2500 | `g2-def4` |
| Defense | 5 | `Clustermine, drops several explosive pods!` | 3500 | `g4-c6-def-item5` |
| Special | 1 | `Ram-Booster, more collision damage for your opponents!` | 3300 | `g2-spec1` |
| Special | 2 | `Active armor, neutralizes one hit per lap!` | 4000 | `g2-spec2` |
| Special | 3 | `Jumpjets, providing the decisive leap!` | 1000 | `g3-c2-spec-item3` |
| Special | 4 | `Nitro, gives you some extra acceleration!` | 2000 first level | `g2-spec4`, `g9-nitro` |

- The price appears as `(N Credits)`. Defense cells 6 to 9 and Special cells 5
  to 9 are empty; Defense 6 and Special 5 were clicked with no visible effect.
- A cell the model cannot mount is dimmed and shows
  `Not available for this car!`. Mean cell brightness in the 24 per-model
  captures matches the static availability table in all 144 cells.
- Active armor was only clicked with the Special slot already filled in these
  runs; its purchase was observed later (below).

### Buying, upgrading and limits

- The garage accepts a purchase on entry without clicking `Buy`
  (`g2-nomode-item1`): buy is the initial mode.
- Clicking an available cell installs the item in a free matching slot.
  Clicking the Laser cell again while it was installed raised it one level.
  With no suitable free slot, other cells only show their text: no charge and
  no box, even with too little money (`g7-ch-poor-mg`).
- Clicking an installed slot in buy mode raises it one level. Level bars have
  five segments. At five the line reads `No more upgrades available!`.
- After a slot upgrade the line shows the price of the **next** level
  (`Upgrading for N Credits!` for weapons, mines and Nitro).

| Part | Line | Charges observed, level by level |
| --- | --- | --- |
| Motor | `Upgrade engine! (N Credits)` | 5000, 6000, 7000, 8000, 9000 |
| Armor | `Additional armor for the defensive driver! (N Credits)` | 2000, 2500, 3000, 3500, 4000 |
| Tires (all four together) | `Upgrade tires! (N Credits)` | 2500, 3000, 3500, 4000, 4500 |
| Nitro | cell, then `Upgrading for N Credits!` | 2000, 2500, 3000, 3500, 4000 |
| Machinegun | `Upgrading for 1200 Credits!` | 1200 for each of five levels |
| Standard mine | `Upgrading for 1500 Credits!` | 1500 for each of five levels |

Motor, armor and tire first-level charges were the same on all eight models.
Ram-Booster and Jumpjet level ladders were not tested at runtime (see below).

### Buy-mode click on the Special slot

Run `20261128T193455Z-2677124` (same executable and runner, `--drive`; Versus
money 162000, model 2; captures in
`analysis/raw/qa-harness/frontend-gaps/runC/`):

- A click on the empty slot changes nothing and the line stays blank.
- With Ram-Booster installed, two clicks leave credits (143700) and the slot
  unchanged; the line reads `No upgrades possible!`, as on hover.
- After selling it (145350), Active armor was bought for 4000 (141350). A click
  on that slot likewise changes nothing and shows the same line.

Native: `garage_upgrade_slot` returns the line without a change (scenario
`frontend-garage-special-click`, `frontend_garage` tests). Because the pointer
is over the slot, hover already writes the same line, so a separate write by the
click is not distinguishable.

### Selling

- `Sell`, then a filled slot, removes **one level** and refunds half the price
  of that level (examples: machinegun 600, Missile 500, mine 750,
  Ram-Booster 1650, Nitro level 1 1000, tire level 5 2250, motor level 5 4500).
- After a sale the line may read `You'll get N Credits, if you sell it!`, where
  N matched the next level's refund.
- No visible change when selling a stock tire or motor or an empty slot.

### Swap and money box

- With three front slots, the first swap button exchanges front slots 1 and 2
  and the second exchanges 2 and 3; the line reads `Swap weapons!`
  (`g2-swap1`, `g2-swap2`). The single button of two-slot cars was not clicked.
- With 200 credits, an item with a free slot, motor, armor and tire each show
  `Not enough money!` with `Ok` over the garage, with the price on the bottom
  line (`g5-poor-item`, `-motor`, `-armor`, `-tire`). `Ok` returns.

## Game menu (`0xC3`)

| Context | Rows | Capture |
| --- | --- | --- |
| Versus | `Credits` only | `g6-menu` |
| Single Player Championship, Easy | `Credits`, `Points`, `Rank` `1/1.race`, `League A` | `g7-ch-menu` |
| Split-screen Championship, Medium | `Credits`, `Points`, `Needed` 1800, `League A` | `g6-champ-menu` |

| Input (Versus unless noted) | Observed |
| --- | --- |
| `Upgrade` | garage |
| `Select car` | selector as above |
| `Controls` | `Configuration for <driver>` with default bindings |
| Controls `Cancel`, `Ok` | game menu; no bindings were changed first |
| `Options` | panel `0xDB` |
| `Normal`, `Good`, `Excellent` | mark moves |
| `Realistic car shadow` | mark toggles on |
| `Done!` | game menu; reopening shows the changed marks |
| Options `Cancel` | game menu |
| `Quit` then `Yes` | Main menu (Versus, g6; both Championship contexts, g6 and g7) |

## Other controls and exit-box outcomes (g6, g8)

| Screen | Input | Observed |
| --- | --- | --- |
| Multiplayer entry | player combos 1, 3, 4 | list with the driver and `<No Player>`; an outside click closes it |
| Split screen | `Championship` after `Versus-Mode` | mark returns |
| Split screen | empty emblem positions | no change |
| Split screen | `Cancel`, `Yes` | Main menu |
| Single Player setup | emblem, twice | image changes on each click |
| Single Player setup | `Load Championship` (dimmed) | no change |
| Single Player setup | `Cancel`, `Yes` | Main menu |
| Championship options | `Easy`, `Medium` | mark moves |
| Versus options | `Easy`, `Medium` | mark moves |

## Not reached or unverified

Later runs cover several of these; see
[post-race evidence](FRONTEND-POSTRACE.md).

- Network dialogs, race results, not-qualified and new-league screens, and the
  two-button race pause.
- `Start` from the Versus game menu; a two-player garage.
- Enabled `Load Championship` (no saved championship in this profile), emblem
  positions of absent players, chat inputs and the hidden options check box.
- Runtime observation of the single swap button of two-slot cars and of the
  Jumpjet ladder beyond one level (both settled statically above).
- Hover text, pressed states, animation timing and sounds.

## Prices, trade-in, swap and sounds from the instructions

Static reading of the same executable (`objdump -d -M intel`; VAs, image base
`0x400000`). No new game run; none of the items marked "static only" below was
observed.

- **Weapons** `0x44f080(weapon id, level)` and **mines** `0x44f1b0(id, level)`
  index tables that hold one price at all five levels. By list cell, through
  the order `4,0,3,2,8,6,5,1,7` (stored at `0x448918..0x448956`), weapons are
  750, 1200, 1000, 1100, 1200, 3000, 3500, 4000, 3500; mines 1500, 1200, 1200,
  2500, 3500.
- Parts and Extra: tires `0x44f240`, motor `0x44f280`, armor `0x44f2c0`,
  Jumpjets/Nitro `0x44f300`, Special `0x44f360`. They agree with the ladders
  above; Jumpjets are 1000 at each level (static only).
- **Trade-in** `0x402460`: `trunc(price(model) * 0.75)` (`0x44f770`, double
  `0x45c348`) plus `spent / 2` truncated toward zero, where `0x44fce0` sums the
  price of every installed level of every slot. No car gives 0.
- **Swap** `0x448e8c..0x448fe4`: returns when the model has fewer than two
  front slots (`0x44bcf0`), else exchanges the first two (item and level) and
  restarts both frame counters. No sound is requested. The single button of
  two-slot cars therefore swaps like the first button of three-slot cars
  (static only).
- **Selling** `0x44aae0`: every slot refunds `price(level - 1) / 2` truncated.
- **Sounds** `0x44aae0` and the list handler: every successful purchase or
  upgrade requests 194 (`0x44974a`, `0x44b58e`, `0x44b7bf`), every sale 195
  (`0x44b091`, `0x44b2d0`, `0x44b47f`, `0x44b6be`, `0x44b8cb`). The
  not-enough-money branch (box `0x3fb`) and the maximum-level branch request
  neither. Native chooses 194/195 from the sign of the money change, which
  gives the same requests. Not recorded as audio for slot upgrades.
- **Description line** `0x44a580`: list cells ignore Buy/Sell mode; slots give
  the next level (Buy) or the refund (Sell) as native does. A list cell naming
  the installed Jumpjets or Nitro shows the next level's price and, at level
  five, `No more upgrades available!`; weapon and mine cells always show the
  description with the price. Native showed the base-price description for a
  full Extra cell; corrected (`garage_buy_item`, test).

### Observed 2026-11-29

Run `20261130T012122Z-774114`, model 2, money **state-injected**:

- Cell purchases and a slot upgrade queued 194, sales 195.
- The single swap button exchanged the two front weapons with their levels,
  queuing nothing.
- Jumpjets cost 1000 at each of five levels. The purchase that filled them
  showed `No more upgrades available!` at once; a sixth cell click charged and
  queued nothing. Native showed the item description after that purchase;
  corrected. Nitro was not bought.

## Native comparison

The scenarios `frontend-parity-garage*` replay the click sequences of runs g2,
g3, g4, g5, g6, g7 and g9 (g5 up to the selector box). In a replay of those
sequences the garage money box and description line matched the originals
except where the pointer covered the line (and `g7-ch-poor-ok`, which led to
the blank-click rule below). Comparing frames also showed (observed from the
captures, no routine traced):

- Swap buttons are DAT 124 (16x20), every non-black pixel matching at (59,153)
  and (59,217).
- The Special slot has no level bar; the Extra slot has one.
- The game menu keeps the opening button focused after the garage, a cancelled
  selector, Options and Controls; the selector keeps `Cancel` focused after
  `No`.
- A Time Trial selector opened after a Championship shows the Micro.
- The description line was blank after a click on empty garage space (the
  clearing event is **inferred**).

Remaining differences in those replays are the pointer and rotating previews.
Item animation counters are fitted per capture (see
[animation](FRONTEND-ANIMATION.md)).

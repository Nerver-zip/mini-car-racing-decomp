---
title: "Frontend investigation"
summary: "Reference observations and outstanding coverage for the original intro and frontend."
category: evidence
status: in-progress
tags:
  - frontend
  - runtime
---

# Frontend investigation

## Measured native skin and scene work

On executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00402df0` (RVA `0x2df0`, instructions `0x402e0b..0x402ef3`) loads raw DAT
111, 112 and 113. `FUN_004458a0` (RVA `0x458a0`) reads the chosen RGB565
buffer at `0x4459a5`; `0x445981..0x445a5f` copies five pixels at each side
of each 112-pixel source row, and `0x445a61..0x445afe` samples the 102-pixel
middle. Its x87 expression multiplies by -102 and `0x451f30` truncates toward
zero. DAT 111 and 113 each contain 112x23 RGB888 pixels. Native converts them
to RGB565 and uses the five-pixel edge and integer interior sampling. This
implements only the ordinary unpressed and the captured dark button states;
pressed, disabled, focus behavior and other widget branches remain open.

For the English Main capture `20261126T191049Z-358870/picker-50s.ppm.png`
and native `20261127T142552.393461Z/frontend-1.bmp`, the six rectangles at
`x=7`, `y=100,143,186,229,272,401`, size 150x23, each match all 3,450
RGB565 pixels. Eight-bit screenshots can differ by one channel level due to
display expansion. These are idle, aligned samples; they do not verify other
states or widths. Native uses DAT 111 on the first five buttons and DAT 113
on Quit, based on this reference, and makes provisional choices elsewhere.

### Drivers list frame and rows

The inventory identifies `0x00446c00..0x0044726f` as code outside a Ghidra
function. On the pinned executable, `0x446d61..0x446ef3` copies four 5x5
corners from the 200x20 RGB888 DAT 114 skin. `0x446ef5..0x4470dc` samples
the top and bottom strips from 190 interior pixels, and the side strips from
200 pixels, with x87 truncation. The observed Drivers list is at (7,110),
158x187; the native helper is covered by `frontend-skin`. Selected rows use
RGB565 red `0xa000`; observed rows are 148x16 starting at (12,115), with the
separator on the next row.

In original `20261126T204235Z-518204/picker-55s.png` and native
`20261127T145227.498569Z/drivers.bmp`, the (0,72,205,375) panel region has
76,753/76,875 equal RGB565 pixels. All 122 unequal pixels are within the
original pointer footprint (x=81..98, y=199..219). This is one selected-driver
state; other rows, multiple profiles, focus, and input are not covered by this
visual comparison. The picker (frame 158x173 at (7,123)) compares original
`20261126T191248Z-364924/picker-55s.ppm.png` against native
`20261127T145313.349932Z/driver_picker.bmp`: 76,757/76,875 RGB565 pixels
agree in the same region; the 118 differences are in the original pointer. The DAT source and reference images remain local-only.

### Course selector artwork

`0x445768..0x4457f6` loads DAT 120 and 121 as special button artwork.
For the captured course selector, the native uses decoded DAT 120 at
(357,224), (426,224), (485,224), and (554,224), each 57x31. Original
`20261127T143952Z-1162144/picker-128s.ppm` versus native
`20261127T145515.318438Z/streetcruiser_course.bmp` matches all 10,070 RGB565
pixels in (350,220,265,38), including all four arrow labels. Pressed and hover
states remain unverified.

For the normal seven-league path, `FUN_00404f70` (RVA `0x4f70`)
resets the stage field to zero on the previous-league branch at
`0x405066..0x40508a` and the next-league branch at `0x40510b..0x405156`.
The field reset precedes clamping, so a league-boundary action also resets a
nonzero stage. Native now follows this instruction order; a frontend-navigation
regression checks both directions and both boundaries. The nonstandard mode
branch and the random-generator sequence remain outside this claim.

The first selected course's landscape is DAT 103, a 256x128 type-1 image,
and the animated overlay is DAT 52. `FUN_0044ed90` and `FUN_0044edc0` select
landscape and overlay IDs from the static selector table; the normal 35
course entries select DAT 52..86 and DAT 103..108. The code gap at
`0x4053f1..0x4054c6` loads the overlay and calls `FUN_0043fe50` (RVA
`0x3fe50`) to blend it. The sprite structure and instruction-level blend are
specified in [course previews](../../formats/ASPHALT-DUELL-COURSE-PREVIEW.md).

Original `20261127T143952Z-1162144/picker-128s.ppm` versus native
`20261127T150123.733523Z/streetcruiser_course.bmp`, with diagnostic phase 52,
matches all 32,768 RGB565 pixels of (354,87,256,128). The phase was fitted to
this reference frame; it does not verify real-time cadence or clock alignment.
All 35 sprite and six background payloads load through the native scenario,
but other course images and the 50 ms candidate timing remain unverified.

### Options checkboxes and button geometry

The instruction block `0x00446370..0x004467c5` is an inventory code gap on
this binary. Its `0x4466e8..0x446739` copies one of the 12x12 halves of
DAT 118 at control position +6,+6. `0x44673b..0x44679e` calls
`FUN_0043f9a0` (RVA `0x3f9a0`) in mode 0 for the first, unselected image,
and mode 3 for the second, selected image. The mode-0 instructions
`0x43f9fd..0x43fa35` shift all RGB565 channels down two bits; mode 3 at
`0x43fc1e..0x43fc4f` halves red and blue while retaining green. The native
checkbox filter is covered by `frontend-skin` and consumes the original DAT,
not pixels copied from a screenshot.

The English Options reference has 170-pixel-wide controls at y=115, 143, 171,
and 216. Original `20261127T014436Z-789785/picker-50s.png` versus native
`20261127T144855.120214Z/options.bmp` matches all 21,250 RGB565 pixels in
(7,114,170,125), including the four checkbox states and labels. This only
establishes the captured default state, not all focus and pressed states.

### Options volume slider

The inventory marks `0x00445fa0..0x004461db` as code outside a Ghidra
function, so its entry is an observed instruction sequence, not a claimed
function discovery. For the pinned executable, `0x445ff5..0x446113` copies
24-pixel left and right edges from DAT 116, samples a 141-pixel middle from a
189x25 RGB565 conversion, and `0x446119..0x446169` draws the DAT 117 handle
as 9x25 pixels. The English Options capture establishes a 170x25 control at
(7,303); `0x4456..` resource loading establishes DAT 116 and 117 as 189x25
and 9x25 RGB888 images. The native track uses the sampled-width rule; the
handle position formula is currently inferred from the full-volume capture.

Against original `20261127T014436Z-789785/picker-50s.png`, native
`20261127T144511.983078Z/options.bmp` matches 4,250/4,250 RGB565 pixels
in that rectangle, with RGB mean absolute error 0.195. Low volume and pointer focus were then compared: original
`20261127T014436Z-789785/picker-66s.ppm` versus native
`20261127T144641.523081Z/low_volume.bmp` matches 4,138/4,250 RGB565 pixels;
all 112 remaining differences are inside the original pointer footprint
(x=21..35, y=316..327). Intermediate positions and dragging remain unverified. The screenshot comparison is local-only:

```sh
python3 analysis/scripts/compare_frontend_frames.py \
  analysis/raw/runtime-traces/mcr03/followup/20261127T014436Z-789785/picker-50s.png \
  analysis/raw/qa-harness/frontend-scenarios/frontend-main-panels/20261127T144511.983078Z/options.bmp \
  --region 7 303 170 25
```

English Time Trial run `20261127T143952Z-1162144` showed Streetcruiser
selected at 119 seconds; clicking Buy at 122 led to course selection at 128
and 136 seconds. The original profile was restored after this isolated run.
Only Micro and Streetcruiser purchases are directly observed; other Time Trial
car purchases remain unresolved. The model selection survives the native
transition but has not yet been verified through a full race.

`FUN_0043ef30` (RVA `0x3ef30`, `0x43ef52..0x43ef61`) sums bitmap width and
spacing. The corresponding text loop `0x43f040..0x43f067` advances by that
sum; `FUN_0043f080` (RVA `0x3f080`) places pixels at the pen position and
blends each RGB565 mask using coverage divided by 15 (`0x43f181..0x43f23e`).
Native frontend text uses these operations; button shadow and centering are
matched to the sampled English Main capture and remain to be traced for all
widgets. The race pause text still uses its separate RGBA path.

`FUN_00447870` (RVA `0x47870`) reads the 604x42 RGB888 DAT 110 window skin.
The top and bottom strips at `0x4478c9..0x44790a` and
`0x447985..0x4479cc`, and right strip at `0x44790c..0x447979`, are implemented
for the sampled left-hand screens. The interior RGB565 channel shifts are an
inference from the captured Main panel, not yet tied to an original routine.
The full Main comparison has 307,021/307,200 equal RGB565 pixels and RGB MAE
0.178. The 179 unequal RGB565 pixels lie in the original pointer area, absent
from the native capture. This is one idle state, not a parity claim for other
input or animation states. Reproduce with:

```sh
python3 analysis/scripts/compare_frontend_frames.py \
  analysis/raw/runtime-traces/mcr03/followup/20261126T191049Z-358870/picker-50s.ppm.png \
  analysis/raw/qa-harness/frontend-scenarios/frontend-main-panels/20261127T143245.266001Z/main.bmp
```

The 640x480 resources 140, 141, 142, 143, 144, 145, 146, 148, 149, 152,
and 182 match large unoccluded portions of English Main, About, Drivers,
Options/driver picker, Multiplayer, Single Player, split-screen, course
selector, Championship menu, car selector, and garage captures respectively.
Resource 151 is a candidate for Overall Rating, with heavy overlays. These
assignments do not verify overlays, animation, selection state or input.
The active gap queue is [FRONTEND-GAPS.md](../../docs/FRONTEND-GAPS.md).

## Candidate frontend scene images

The English Main menu builder `FUN_0042df30` (RVA `0x2df30`) requests DAT
resource 140 (`0x8c`). In the pinned DAT, resources 140-144 are type-1 640×480
payloads and resource 153 is a 126×79 payload. An inferred palette/run decoder
produces the scene compositions, including the Asphalt Duell logo, road, cars,
and explosion in resource 140. Resource 141 contains an ACON DESIGN / ASPHALT
DUELL image; 142 shows a rear vehicle view; 143 shows cars on a corner; 144
shows a start grid. These latter visual descriptions are content observations;
their route assignments are not established solely by their appearance.

For resource 140, the corrected inferred layout starts its palette at byte 22,
not byte 24. All 307,200 pixels are encoded; the former layout skipped one
palette entry and one run. On English Main capture
`20261126T191049Z-358870`, the decoded background at x=190..629, y=0..479
has mean absolute RGB error 0.514 and 99.915% of pixels within one level in
each channel. The comparison includes the captured pointer and does not prove
exact presentation. No x86 image-decoding routine has yet been located.
See the [inferred image payload format](../../formats/ASPHALT-DUELL-FRONTEND-IMAGE.md)
for per-resource counts and safety bounds. Captures remain evidence and are
not used as native background artwork.

- Investigation date: 2026-11-26 to 2026-11-27.
- Reference: Asphalt Duell executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`; DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Parent boundary: PR #18 head `e387112390d27482a63169fba9d7bce3bba21641`.
- Relevant original routines and resource identities: documented in the observations below; most frontend paths remain unlocated.

## Reference language

English isolated run `20261127T143108Z-1153805`, with the disposable Player
fixture, reached the Time Trial vehicle selector after the captured driver
picker and Single Player setup. Its 106-second frame shows Micro; clicks on
the right arrow at 110 and 116 seconds show the second car at 113 and
Streetcruiser at 119. A left click at 122 returns to the second car by 125.
Cancel at 128 opens `Really exit game?` by 132. No or Yes was not clicked;
other cars, wrap behavior and buying a non-default car were not observed in
that run.
The sampled native arrow transitions now work. The shared picker callback at
`0x401ea0` wraps its eight rows, as traced in the existing
[picker evidence](MCR-06-VEHICLE-APPEARANCE.md); native follows that rule.
The prompt outcomes are inferred from the earlier Championship flow, not
verified for Time Trial. The isolated runner reached
its bounded timeout; its smoke and post-run hashes are in the ignored run
directory.

English run `20261127T143453Z-1157602` repeated the Time Trial route and
clicked the right arrow eight times. Checkpoints show rows 0 through 7 and the
eighth click returns to Micro. Buying Micro then reached the course selector.
This confirms wrapping in this Time Trial context, but did not test a
nondefault purchase. The runner reached its configured timeout, passed its
isolation smoke, and recorded post-run hashes under the ignored run directory.

The native picker now uses the existing `NativeRenderer` scanline preview and
picker camera in `NativeVehiclePreview`. It loads candidate variant 8, advances
the angle by 2 degrees per assumed 50 ms step and renders into the frontend
preview rectangle. That candidate is supported by the separate picker-camera
investigation, but this integration has not yet been compared to frame-locked
original angles. The variant, placement, lighting, visibility, update rate and
pixels are not claimed as faithful. Named native scenario
`analysis/qa_harness/scenarios/frontend-time-trial-vehicle.json` exercises
the observed first three rows and cancel prompt in the actual frontend.

The owner selected English as the standard on 2026-11-26. Prior German captures
below remain historical observations and must not supply English UI text. The
pinned launcher (`StartUp.exe` SHA-256
`710d228bef1c5e6b2273d5526754fff62986f35fc8a1386695205f6852b3355e`) selects
`/s:0` or `/s:1` at VA `0x401aba..0x401ad2` before `CreateProcessA`. The pinned
game's `0x44ff96..0x44ffce` consumes the selected digit and applies the language
bank.

The launcher GUI was exercised in isolated Wine. Run
`20261126T204810Z-521737` shows the launcher with `Deutsch` displayed in its
language combo in `screen.png` (the earlier six-second capture was still
black). Run `20261126T205056Z-524120` opened the combo; `picker-25s.ppm` shows
the `English` and `Deutsch` options. Run `20261126T205221Z-525137` selected
`English`, then clicked `Start`. `picker-29s.ppm` shows the English launcher
labels with English selected. The Wine trace records
`CreateProcessInternalW app L"AsphaltDuell.exe" cmdline L"Y:\\ /s:0"` and the
subsequent game process; `picker-45s.ppm` shows the intro. EXE and DAT hashes
matched after the bounded run. This directly verifies the English launcher
selection and process argument.

Run `20261126T205704Z-527977` repeated the launcher selection and captured
intro scenes at 85, 100, 110, and 115 seconds. The run ended at its 120-second
bound before the main menu appeared. A separate direct `/s:0` run,
`20261126T191049Z-358870`, captured the English `Single Player`, `Multiplayer`,
`Drivers`, `Options`, `About`, and `Quit` main menu at 50 seconds. Its EXE/DAT
hashes also matched. `MCR03_GAME_LANGUAGE=english` remains the runner default
for direct game observations; the launcher entrypoint supports the actual
language-selection route. The native app and all further state/audio
comparisons must use the English reference.

The launcher also exposes `DirectX 6.0`, `Instructions` / `Anleitung`, and
`Cancel` / `Abbrechen`. These routes remain unresolved; the DirectX action was
not activated because it may execute an installer. English launcher startup
is verified, while natural intro completion on that path remains open.

Run `20261126T214800Z-556908` exercised the English main-menu `Quit` route
after the intro was skipped by a pointer click. The Main menu was visible at
44 and 46 seconds; the Quit button was clicked at (80, 413) at 47 seconds.
Twenty captures at 100 ms intervals began at 46 seconds. The later frames
showed the Quit button under the pointer and then a black display; no dialog
was visible in the sampled frames. The isolated Wine entrypoint exited with
status 0 before its 55-second bound. This is evidence that Quit closes the
application directly, with the limitation that a very brief intermediate
dialog could fall between captures. The post-run hashes for the pinned EXE and
DAT matched. Raw captures and logs remain under
`analysis/raw/runtime-traces/mcr03/followup/20261126T214800Z-556908/`.

Reproduce the English launcher selection from the repository root with the
canonical ISO mounted read-only at `/mnt/asphalt`:

```sh
MCR03_TIMEOUT_SECONDS=55 \
MCR03_CAPTURE_SCREEN=1 \
MCR03_CAPTURE_DELAY_SECONDS=40 \
bash analysis/scripts/run-mcr03-wine.sh \
  --launcher \
  --click-after 20 280 420 \
  --click-after 27 165 437 \
  --click-after 32 436 232 \
  --capture-at 29 \
  --capture-at 35 \
  --capture-at 45 \
  /mnt/asphalt
```

The clicks open the language combo, select its `English` row, and activate
`Start`; the captures record the selected launcher, transition, and intro.
This schedule was observed in the pinned isolated environment. The raw frames,
Wine trace, smoke log, and hash checks stay under ignored
`analysis/raw/runtime-traces/mcr03/followup/20261126T205221Z-525137/`.

Run `20261126T191248Z-364924` repeated the Time Trial route with `/s:0` and
the disposable `Player` profile. Its captured English screens show:

| State | Original English text observed |
| --- | --- |
| Driver selection | `Choose driver:`, `Player`, `<Empty>`, `Cancel`, `Ok` |
| Single-player setup | `Single Player`, `New Championship`, `Load Championship`, `Time Trial`, `Ok`, `Cancel` |
| Vehicle selector | `Choose your car`, `Buy car`, `Cancel`; `Micro, small and slow car, but excellent acceleration!` |
| Course selector | `Select a course`, `League A`, `Best Driver:`, `Best Time:`, `Random`, `Ok`, `Cancel` |
| Race pause | `Pause`, `Start again`, `Cancel race`, `Ok` |

The gated Win32 Escape opened `Pause` and the click on `Cancel race` returned
to `Select a course` by the 158-second capture. The interval immediately after
the click was not sampled, so a transient confirmation is not ruled out.
The English action is labelled `Cancel race`; the goal's required Esc-then-Quit
route refers to this observed cancellation action. The run ended at its bounded
185-second timeout with matching post-run hashes. The launcher GUI was not run.

Run `20261127T015625Z-798247` followed the English Single Player route, selected
`New Championship` at (100, 410), and pressed `Ok` at (440, 448). The setup
panel showed New Championship selected at 68 seconds; captures at 76 and 84
show `Championship Options` with Medium selected. The profile remained
byte-identical to its disposable fixture, and pinned EXE/DAT hashes matched.
The run reached its 92-second bound; Wine entrypoint status 124 reflects the
planned timeout. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T015625Z-798247/`.

Run `20261127T021508Z-811904` followed the English Single Player New
Championship route into `Championship Options`. Medium was selected at 69;
the 74-second capture shows Easy after clicking it, and the 78-second capture
shows Hard after changing selection. Easy was selected again before `Ok` at
83. Captures at 90 and 100 show the Championship `Choose your car` panel for
Player: Old car 0, Money 11500, Total money 11500, and the Micro priced at
9800. The vehicle controls and Buy/Cancel routes were not activated. Pinned
EXE/DAT hashes matched. The run reached its 110-second bound (Wine status
124). The profile differed from fixture hash
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` at bytes
`0x09` (`01` to `00`), `0x0b` (`ff` to `00`), and `0x3ad` (`ff` to `08`);
these fields and the cause remain unresolved. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T021508Z-811904/`.

Run `20261127T022644Z-818831` followed the same English route, selected Easy,
and accepted it to reach the Championship car selector. The initial Micro was
priced at 9800 with 11500 funds. One right-arrow click changed the preview to
the next car, priced at 10000 and described as `Small car, fast, but bad
wheels.`; another right showed Streetcruiser at 15000; left returned to the
10000 car. Clicking `Buy car` then opened `Gamemenü`; its capture shows
`Credits 1500 $`, Points 0, Rank 1/1.race, and League A. This records the
displayed balance after purchasing the 10000 car, without assigning meaning to
other profile bytes. Pinned EXE/DAT hashes matched. The run reached its
150-second bound (Wine status 124); the profile changed from fixture hash
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`, and the
changed fields remain unidentified. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T022644Z-818831/`.

Run `20261127T023107Z-822112` clicked `Cancel` on the same selector; the
118-second frame shows `Really exit game?` over the car panel. The runner was
terminated during timeout cleanup with exit 143 and an X11 `BadWindow` error,
so this partial run did not produce post-run hash checks. Run
`20261127T023459Z-824473` repeated the route from the disposable fixture:
`No` at (402, 299) returned to the car selector by 130 seconds; a second
`Cancel` followed by `Yes` at (230, 299) returned to Main by 154 seconds. The
process remained active through the 170-second bound. Pinned EXE/DAT hashes
matched in the completed run. Its profile changed from the fixture hash above
to `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`; the
fields and cause remain unknown. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T023459Z-824473/`.

Run `20261127T024318Z-829087` confirmed that the Single Player New
Championship `Start` action reaches a League A race: the 140-second capture is
the loading screen and the 150- and 158-second captures show the active race.
The race-start-gated Escape helper did not send input; it reported
`race-start gate timed out before green lamps were followed by two dark
frames`, and the runner returned status 1. This helper result is not evidence
that Escape is ignored by the game.

Run `20261127T024939Z-832760` repeated the route with fixed-time Win32 input.
After buying the 10000 car, `Gamemenü` showed 1500 credits; `Start` at (55,
441) entered the League A race. The 108-second capture shows the start grid;
118 shows Lap 1, Player in 8th. Win32 Escape at 120 seconds sent scan code
`0x01` with successful key-down/up, and the 128-second capture shows `Pause`
with `Cancel race` and `Ok`. Clicking `Cancel race` at (320, 261) at 130 led
to `Race results` by 134; its table lists Player in 8th with Rank 200, Total
200, and Points 0. `Ok` at (320, 388) at 140 opened `Overall Rating` by 144;
`Ok` at (320, 385) at 160 returned to `Gamemenü` by 164 in the same process.
The returned menu displays 1700 credits, Points 0, Rank `7/2.race`, and
League A. The visible credit/rank changes are recorded without assigning the
cause or restart persistence. The immediate interval after `Cancel race`
remains unsampled. Pinned EXE/DAT hashes matched; the process reached its
195-second bound (Wine status 124). Its profile changed from fixture hash
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`; changed
fields remain unidentified. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T024939Z-832760/`.

Run `20261127T025748Z-837150` followed the English Time Trial route from a
disposable profile. Win32 Escape opened `Pause` by 128 seconds; its visible
actions were `Start again`, `Cancel race`, and `Ok`. Clicking `Start again` at
(320, 226) at 135 seconds returned to the same course's start grid by 140,
with the displayed race clock near zero. A second race-start-gated Win32
Escape succeeded (61 green-lamp pixels followed by dark frames and advancing
HUD time) and reopened Pause by 150. Clicking `Ok` at (320, 295) at 165
returned to the active race by 168, and the displayed clock advanced in the
174- and 180-second captures. These frames establish the visible retry and
resume transitions; they do not establish complete simulation or audio reset
behavior. The interval after `Cancel race`, course-selection retention, and
the objective's separate `Quit` wording remain to be resolved. Pinned EXE/DAT
hashes matched. The process reached its 190-second bound (Wine status 124); the
profile changed from disposable fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`, with
changed fields and cause unknown. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T025748Z-837150/`.

Run `20261127T030831Z-842630` continued through the English Single Player New
Championship route, bought the 10000 car, and reached `Gamemenü` with 1500
credits. Clicking its `Options` button at (390, 441) at 103 seconds opened a
panel by the 110-second capture. The panel displays `Car Graphics` choices
`Normal`, `Good`, and `Excellent`, `Realistic car shadow`, `Sound-Volume`,
`Cancel`, and `Done!`. This confirms the game-menu Options destination and
visible controls; this run did not test the return route or option effects.
The run reached its 135-second bound (Wine status 124), and the
pinned EXE/DAT hashes matched. The dedicated prefix profile began and ended
with SHA-256
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`; it was
restored byte-for-byte after the run. Captures and click logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T030831Z-842630/`.

Run `20261127T031225Z-844612` repeated the route from the same disposable
profile. `Done!` on the game-menu Options panel at (90, 391) returned to
`Gamemenü` by 135 seconds. Clicking the game-menu `Quit` at (605, 441) at 138
showed `Really exit game?` with `Yes` and `No` by 140. The 145-second capture
shows `Gamemenü` again, but no input was sent in that interval; the prompt's
dismissal cause is not established by this run alone. The earlier click at
103 did not show an Options panel in the 110- or 116-second captures; a
second click at 120 opened it by 127. This leaves the first click's cause
unknown. The run reached its 150-second bound (Wine status 124); pinned
EXE/DAT hashes matched, and the dedicated profile SHA-256
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e` was
restored byte-for-byte. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T031225Z-844612/`.

Run `20261127T031730Z-847183` followed the same English route. In the game
menu Options panel, `Cancel` at (90, 357) at 118 seconds returned to
`Gamemenü` by 122. Reopening Options at 125 and clicking `Done!` at (90, 391)
at 135 also returned to `Gamemenü` by 142. `Quit` at (605, 441) at 145
opened `Really exit game?` by 147. Clicking `No` at (395, 299) at 149
returned to `Gamemenü` by 151. A second `Quit` at 153 reopened the prompt;
clicking `Yes` at (230, 299) at 156 returned to Main by 158, and Main
remained visible at 162 while the process stayed active through its 168-second
bound. This establishes both game-menu Quit outcomes in one process. It does
not establish a separate `Quit` action inside the sampled race Pause menu.
Pinned EXE/DAT hashes matched, the run timed out with status 124, and the
dedicated profile was restored to SHA-256
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
Captures and click logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T031730Z-847183/`.

Run `20261127T032448Z-850597` continued from `Gamemenü`. Clicking `Controls`
at (500, 441) at 107 seconds opened `Configuration for Player` by 114;
clicking its `Cancel` at (454, 408) at 120 returned to `Gamemenü` by 126.
Clicking `Select car` at (270, 441) at 132 opened `Choose your car` by 140.
The panel showed Old car 0 at 7500, Money 1500, Total money 9000, the
10000 `Small car, fast, but bad wheels.` selection, a disabled `Buy car`, and
`Cancel`. The 148-second capture showed only the preview car against black;
the visual change's cause is unknown. The run reached its 150-second bound
(Wine status 124); pinned EXE/DAT hashes matched, and the dedicated profile
was restored to SHA-256
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.

Run `20261127T032851Z-852554` repeated the route. `Select car` again showed
the same chooser by 138 seconds. Its UI was absent in the 140-second capture,
which still showed the preview car. The scheduled `Cancel` click at (560,
432) at 141 was followed by `Gamemenü` at 143, 148, and 155. This observes
the return route; exact UI state at click time and retained car selection
remain uncertain. Pinned EXE/DAT hashes matched, the run timed out with status
124, and the prefix profile was restored to the same SHA-256 above. Captures
and click logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T032448Z-850597/` and
`analysis/raw/runtime-traces/mcr03/followup/20261127T032851Z-852554/`.

Run `20261127T020300Z-802141` followed Cancel from the Single Player
Championship Options panel. The 80-second capture shows `Really exit game?`
over the panel. Clicking `No` at (393, 299) returned to Championship Options
by 86. A second Cancel reopened the confirmation; `Yes` at (232, 299) led to
the Main menu in the 98-second capture. The process remained active through
the 100-second bound, so this evidence establishes the Main-menu destination,
not process termination. Pinned EXE/DAT hashes matched. The profile changed
from fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` at bytes
`0x09` (`01` to `00`), `0x0b` (`ff` to `00`), and `0x3ad` (`ff` to `08`); the
fields and cause are unresolved. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T020300Z-802141/`.

Run `20261127T015250Z-795747` explored the English driver picker from the
disposable Player fixture. It entered Single Player at 48 seconds, clicked the
first `<Empty>` row at (80, 153) at 54, and captured the moved red highlight at
56. Clicking `Ok` at (80, 398) at 60 left the picker open with the empty row
selected in the 66-second capture. `Cancel` at (80, 353) returned to Main by
86. The final Quit closed the application with Wine entrypoint status 0. The
profile changed only byte `0x09` (`01` to `00`) relative to the fixture; that
field's meaning and the cause are unresolved. Pinned EXE/DAT hashes matched.
Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T015250Z-795747/`.

Run `20261127T020653Z-805591` captured the English Single Player setup after
selecting Player. Its Cancel button at (550, 448) opened `Really exit game?`
by the 72-second capture. The Yes/No outcomes from this setup context were not
tested in this run. Clicking the unlabeled profile image at (235, 158) was
followed by a different displayed image at 64 seconds; because there was no
immediate capture and the image may animate, the input-to-image relationship
is unresolved. The disposable profile remained byte-identical to its fixture;
pinned EXE/DAT hashes matched. The run reached its 100-second bound. Captures
and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T020653Z-805591/`.

Run `20261127T021048Z-809119` followed No and Yes from the setup Cancel
confirmation. After opening the setup, the pointer clicked the profile image
at (235, 158); the first 100 ms burst frame showed a different image, which
remained through the burst. The effect of clicking versus hovering is not
separated. Setup Cancel opened `Really exit game?`; `No` at (393, 299)
returned to the same setup, and a second Cancel followed by `Yes` at
(232, 299) returned to Main by 90 seconds. The process remained active through
the 100-second bound. The disposable profile remained byte-identical to its
fixture; pinned EXE/DAT hashes matched. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T021048Z-809119/`.

Run `20261126T192029Z-378731` clicked `About` on the English main menu. The
55- and 60-second captures show an AEON Design / Asphalt Duell credits panel
and an `Ok` button. The button and its destination were not tested in that
run. The run timed out at 70 seconds with matching post-run media hashes.

Run `20261126T192235Z-384864` clicked `About`, then `Ok` at (320,441); the
67-second capture shows the main menu. It then clicked `Multiplayer` at
(80,154). The 80- and 85-second captures show `Local Players:` with four
selectors (`Player` and three `<No Player>`), `Network Connection:` with
`No network`, and `Cancel` / `Ok`. The run timed out at 95
seconds with matching post-run hashes.

Run `20261126T192510Z-391287` clicked `Multiplayer`, then `Ok` at (80,398)
with that default selection. Its 80-second capture shows `Multiplayer
Splitscreen`, one `Player`, `Championship` selected, `Versus-Mode`,
`Fun-Modes`, `Ok` and `Cancel`. The panel's controls and selector choices,
network-dependent branches and other destinations remain unexplored. The run
timed out at 90 seconds with matching post-run media hashes.

Run `20261126T192748Z-395600` followed the same path and clicked `Ok` at
(440,448) with `Championship` selected. The 80-second capture shows
`Championship Options`, with `Easy`, `Medium` selected, `Hard`, `Ok` and
`Cancel`. Difficulty changes and the destinations of the two buttons have
not been tested in this run. The run timed out at 105 seconds with matching
post-run EXE and DAT hashes.

Run `20261126T193008Z-397871` repeated that route and clicked `Ok` at
(245,296) with Medium selected. The 94-second capture shows `Choose your car`
for `Player`, initially `Micro`, with the `Buy car` and `Cancel` controls.
This does not establish the following route or equivalence to the
single-player car selection.

Run `20261126T193406Z-404032` clicked `Buy car` at (440,431) at 96 seconds.
The 102-second capture `analysis/raw/runtime-traces/mcr03/followup/20261126T193406Z-404032/picker-102s.ppm`
shows a `Gamemenü` screen for `Player`: `Credits 1700 $`, `Points 0`,
`Needed 1800`, `League A`, a course preview, and `Start`, `Upgrade`,
`Select car`, `Options`, `Controls`, `Quit`. The preceding car picker showed
the Micro price 9800 and 11,500 money, so the displayed credit change is
consistent with the purchase; profile bytes were not compared. None of these
six buttons has a verified destination yet. The run timed out at 120 seconds
with matching post-run EXE and DAT hashes.

Run `20261126T193744Z-413429` repeated the path and clicked `Start` at
(60,441) at 108 seconds. The 120-, 132- and 145-second frames show an active
League A race with lap 1, position 8th and changing course scenery. Thus the
Championship game-menu Start destination is an original race. The attempted
race-start-gated Escape helper failed while reacquiring a stable X11 window
during the loading transition (`race-start-key-input-7.log`: no window
remained under the pointer); it did not send Escape. The runner returned
status 1 for that helper error, although later scheduled captures succeeded.
This run therefore establishes race entry, not the Championship pause route.

Run `20261126T194145Z-425872` repeated the same race. XTEST Escape at 120
seconds left the active race visible at 128 and 140 seconds. This does not
establish that the original ignores that X11 event; the earlier Time Trial
observation also required a Win32 scan code.

Run `20261126T195014Z-444596` used the bounded `--win32-key-hold-after`
option to send Escape at 120 seconds. Its log records scan code `0x01`,
successful key-down/up, and foreground window class/title `AsphaltDuell`.
The 128-second capture shows English `Pause` with `Cancel race` and `Ok`.
Clicking `Cancel race` at (320,261) at 135 seconds leads to `Race results` by
the 140-second capture. It lists `1. race`, Player in 8th place, and
`Kills`, `Accidents`, `Extras`, `Rank`, `Total`, and `Points`. The interval
after the click was not captured continuously, so a brief confirmation remains
possible. The bounded run timed out with matching post-run EXE and DAT hashes;
the Win32 input and click both logged success.
The captured frames are `analysis/raw/runtime-traces/mcr03/followup/20261126T195014Z-444596/picker-128s.ppm`
and `analysis/raw/runtime-traces/mcr03/followup/20261126T195014Z-444596/picker-140s.ppm`.

Run `20261126T195429Z-451873` clicked `Ok` on `Race results` at (320,388)
at 145 seconds. Its 160-second capture shows `Overall Rating`, `Ranking after
10 races`, League A, a ranked points table and another `Ok`. That button was
not tested in this run. It timed out at 165 seconds with matching post-run
EXE and DAT hashes. The capture is
`analysis/raw/runtime-traces/mcr03/followup/20261126T195429Z-451873/picker-160s.ppm`.

Run `20261126T195921Z-457975` repeated the route and clicked `Ok` on Overall
Rating at (320,385) at 168 seconds. Its 172-second capture returns to
`Gamemenü` with `Credits 1900 $`, `Points 0`, `Needed 1800`, League A and a
different course preview. The updated profile fields were not read back, and
restart persistence is unverified. The run timed out at 185 seconds with
matching post-run EXE and DAT hashes. The capture is
`analysis/raw/runtime-traces/mcr03/followup/20261126T195921Z-457975/picker-172s.ppm`.

Run `20261126T200357Z-466141` clicked `Upgrade` on `Gamemenü` at (170,441)
at 108 seconds. The 120-second frame shows a garage-style panel for Player
with `1700 $`, component slots, `Buy`, `Sell`, category tabs `Weapons`,
`Defense`, `Special`, and `Ok`. Tab and slot behavior, transactions, and the
Ok destination remain unexplored. The run timed out at 125 seconds with
matching post-run EXE and DAT hashes. Capture:
`analysis/raw/runtime-traces/mcr03/followup/20261126T200357Z-466141/picker-120s.ppm`.

Run `20261126T200728Z-471716` repeated the bounded English Championship route
and opened `Upgrade`. At 120 seconds the garage shows the default Weapons
item strip. Clicking `Defense` at (463,358) changed the strip by the 128-second
capture; clicking `Special` at (570,358) changed it again by the 135-second
capture. Clicking `Ok` at (596,456) returned to `Gamemenü` by 145 seconds.
This establishes all three tabs as visible, selectable garage states and the
Ok return route. It does not identify the displayed items, slot selection,
purchase or sale effects, or any confirmation. The bounded run ended at its
155-second timeout; the isolation smoke passed and the repository and mounted
EXE/DAT hashes matched afterward. Captures are
`analysis/raw/runtime-traces/mcr03/followup/20261126T200728Z-471716/picker-120s.ppm`,
`.../picker-128s.ppm`, `.../picker-135s.ppm`, and `.../picker-145s.ppm`.

Run `20261126T201242Z-484327` opened the same English garage and clicked the
visible tire slot at (184,104). By the 120-second capture the game displayed
`Upgrade tires! (2500 Credits)` and a `Not enough money!` dialog over the
garage, while Player had `1700 $`. This observes the insufficient-funds gate
for that slot. A click on the background `Buy` button at (40,342) while the
dialog was open did not dismiss it; the dialog remained visible at 145
seconds. Its `Ok` action and the Buy/Sell routes with the dialog closed remain
unresolved. The bounded run timed out at 155 seconds, with matching repository
and mounted EXE/DAT hashes. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T201242Z-484327/picker-120s.ppm`,
`.../picker-125s.ppm`, `.../picker-135s.ppm`, and `.../picker-145s.ppm`.

Run `20261126T201709Z-501697` repeated that path, clicked the dialog's `Ok` at
(320,294) at 135 seconds, and captured the garage without the dialog at 140.
Clicking `Buy` at (40,342) at 145 seconds left the same garage visibly on
screen at 150 and 160 seconds. That confirms the dialog dismissal destination
and the absence of an immediate visible Buy transition; it does not reveal a
hidden selection-mode change or an item transaction. The run timed out at 180
seconds, and repository/mounted EXE and DAT hashes matched afterward.
Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T201709Z-501697/picker-140s.ppm`,
`.../picker-150s.ppm`, and `.../picker-160s.ppm`.

Run `20261126T202056Z-504527` opened the English garage, clicked `Buy` at
(40,342), then selected the first Weapons item at (43,395). The 130-second
frame shows its description, `Laser, cheap weapon with big hit zone! (750
Credits)`. By 140 seconds that Laser occupies an empty component slot and the
balance has changed from `1700 $` to `950 $`. This is an observed affordable
purchase/install route. Clicking `Sell` at (102,342) left the same Laser
installed with `950 $` at both 160 and 170 seconds; the slot-selection step
and any sale/refund remain untested. The bounded run timed out at 180 seconds,
with repository and mounted EXE/DAT hashes matching afterward. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T202056Z-504527/picker-125s.ppm`,
`.../picker-130s.ppm`, `.../picker-140s.ppm`, `.../picker-160s.ppm`, and
`.../picker-170s.ppm`.

Run `20261126T202541Z-507480` repeated the 750-credit Laser purchase, clicked
`Sell` at (102,342), then clicked the occupied Laser slot at (112,128). At
160 seconds it remained installed with `950 $`; by 170 seconds the slot was
empty and credits showed `1325 $`, a 375-credit refund. This observes the
two-step sale route for that component. Other component resale values and
confirmation behavior remain unknown. The bounded run timed out at 190
seconds, with repository and mounted EXE/DAT hashes matching afterward.
Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T202541Z-507480/picker-160s.ppm`,
`.../picker-170s.ppm`, and `.../picker-175s.ppm`.

Run `20261126T202952Z-510577` opened the English `Options` panel from Main.
Its 52-second capture shows `Car Graphics` (`Normal`, `Good`, `Excellent`),
`Realistic car shadow`, `Sound-Volume`, `Cancel`, and `Done!`; `Good` is
selected. Clicking `Done!` at (80,392) returns to Main by 65 seconds. Clicking
`Drivers` at (80,198) opens a panel showing Player, seven `<Empty>` rows,
`New Driver`, `Controls`, `Delete`, and `Done!` by 75 seconds. Those four
Drivers actions remain untested in this run. The bounded run
timed out at 100 seconds; isolation smoke passed and repository/mounted EXE and
DAT hashes matched afterward. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T202952Z-510577/picker-52s.ppm`,
`.../picker-65s.ppm`, `.../picker-75s.ppm`, and `.../picker-85s.ppm`.

Run `20261127T014145Z-787990` followed the English Main → Options route, then
clicked `Cancel` at (80, 358). The 52-second capture shows the Options panel;
60- and 65-second captures show Main, confirming the Cancel destination. The
disposable profile was restored to fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` before
the run and remained byte-identical afterward. No setting was changed, so
effects and persistence remain untested. The run reached its 75-second bound;
the isolated runner returned 124 as expected. Pinned EXE/DAT hashes matched
afterward. Captures are in
`analysis/raw/runtime-traces/mcr03/followup/20261127T014145Z-787990/`.

Run `20261127T014436Z-789785` exercised the English Options controls and both
button destinations. The panel was open at 50 seconds with `Good`, realistic
shadow off, and the volume slider near maximum. Clicking Normal at 52 and
Excellent at 56 changed the selected graphics indicator; clicking the shadow
control at 60 enabled its indicator; clicking the slider at (20, 315) at 64
moved its thumb near minimum. Captures at 54, 58, 62, and 66 record these
states. Clicking Cancel at 68 returned to Main by 72. Reopening Options at 74
showed the prior Good, shadow-off, near-maximum state at 78, so Cancel discarded
the changed controls. The run then accepted Good with Done, reopened Options,
and captured the same baseline at 95; because Done did not commit a changed
value in this sequence, persistence of changed values remains open. Quit
returned a clean Wine entrypoint status 0. Pinned EXE/DAT hashes matched. The
profile changed only byte `0x09` (`01` to `00`) from fixture hash
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d`; the
field meaning and cause are unresolved, so it is not attributed to an Options
action. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T014436Z-789785/`.

Run `20261127T014821Z-791941` checked the English Options `Done!` path with
changed values. Starting from the restored Player fixture, it selected
Excellent graphics at 52 seconds, enabled realistic shadow at 56, and moved
the volume slider near minimum at 60. `Done!` at 64 returned to Main by 70.
Options was reopened at 74; the 78-second capture retained Excellent, shadow
on, and low volume. This verifies same-process retention after Done, but not
application-restart persistence or the settings' effects on rendering/audio.
The panel was closed with Done and the application with Quit; Wine exited with
status 0. Pinned EXE/DAT hashes matched. The profile differed from its fixture
at bytes `0x00` (`01` to `02`), `0x04` (`01` to `02`), `0x09` (`01` to `00`),
and `0x0a` (`64` to `00`); these fields remain unidentified and are not
assigned meanings here. Captures and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T014821Z-791941/`.

Run `20261126T203255Z-512428` clicked `Drivers` at (80,198) and `New Driver`
at (80,315). The 65- and 75-second captures show a `Driver's name:` editor
with `Player` prefilled and `Cancel` / `Done!` buttons. Text editing, the two
buttons, and whether the route creates or configures a profile remain
unverified. The bounded run timed out at 95 seconds, with repository and
mounted EXE/DAT hashes matching afterward. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T203255Z-512428/picker-55s.ppm`,
`.../picker-65s.ppm`, and `.../picker-75s.ppm`.

Run `20261126T203549Z-514283` repeated `Drivers` / `New Driver` and clicked
`Done!` in the name editor at (80,412). By 80 seconds the screen is
`Configuration for Player`; it lists Throttle/UP, Left/LEFT, Right/RIGHT,
Brake/DOWN, Extra/SPACE, Rear Weapon/L ALT, Front Weapon 1/LCTRL, Front Weapon
2/LSHIFT, Front Weapon 3/CAPS, and `Ok`, `Default`, `Cancel`. The 90-second
capture shows the same screen. No binding or configuration button was used,
and profile writes/persistence were not read. The bounded run timed out at 100
seconds; repository and mounted EXE/DAT hashes matched afterward. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T203549Z-514283/picker-80s.ppm`
and `.../picker-90s.ppm`.

Run `20261126T203913Z-516130` repeated the name-editor route, clicked
configuration `Ok` at (95,408), then clicked Drivers `Done!` at (80,416). By
95 seconds the Drivers list contains a second `Player` row selected in red and
six `<Empty>` rows, so this bounded flow accepts a duplicate default name.
By 105 seconds `Done!` returns to the English main menu. The profile file was
not compared after the run, so persistence across restart is unknown. The
bounded run timed out at 120 seconds; repository and mounted EXE/DAT hashes
matched afterward. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T203913Z-516130/picker-95s.ppm`,
`.../picker-105s.ppm`, and `.../picker-110s.ppm`.

Run `20261126T204235Z-518204` opened Drivers, clicked `Controls` at (80,345),
and clicked configuration `Cancel` at (445,408). The 65-second frame shows
`Configuration for Player`; the 82-second frame shows the Drivers list again,
and `Done!` at (80,416) returns to Main by 90 seconds. This observes
Controls-to-configuration and Cancel-to-Drivers in English. The disposable
profile was not compared in this run. Hash-pinned EXE/DAT verification passed.

Run `20261126T210439Z-532246` repeated the English Controls/Cancel route and
clicked Drivers `Delete` at (80,378). The 92-second capture shows
`Really delete driver?` with `Yes` and `No`. This run establishes the dialog
but did not choose an answer. The bounded run timed out and the pinned EXE/DAT
hashes matched afterward.

Run `20261126T210819Z-536159` chose `No` at (400,300); the 72-second capture
shows Drivers with Player retained. It then reopened Delete and chose `Yes`
at (230,300). The 90-second capture shows all eight rows as `<Empty>` with
`Please create your first driver!` over the Drivers panel and an `Ok` button.
The disposable profile still matched its fixture at timeout, so this capture
does not establish a persisted deletion.

Run `20261126T211052Z-537456` chose the prompt's `Ok` at (320,292). At 82
seconds, the first-driver name editor shows `Player`, a disabled `Cancel`, and
`Done!`. A later capture was black; no route is inferred from that frame.

Run `20261126T211425Z-539335` repeated the deletion and prompt route, clicked
the first-driver `Done!` at (80,412), then configuration `Ok` at (95,408).
Captures at 82, 90, and 97 seconds show the name editor, `Configuration for
Player`, and Main respectively. Thus, the bounded first-driver flow reached
Main after accepting configuration; the interval between the click and Main
was not sampled. The profile changed from fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`fc5898b41a64768eb7a73fb438c3359f0394ac5a56f90923650254d7499ae15e`; a byte
comparison shows only offset `0x0a` changed (`01` to `00`). Its field meaning
is not established. The bounded run timed out at 105 seconds; repository and
mounted EXE/DAT hashes matched afterward. Restore the disposable prefix from
`analysis/raw/frontend-profiles/player-after-configuration.ini` before
subsequent profile experiments. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T211425Z-539335/picker-82s.ppm`,
`.../picker-90s.ppm`, and `.../picker-97s.ppm`.

Run `20261126T212425Z-544039` used the disposable existing Player profile and
Win32 `SendInput` to try distinct keys on each of the nine configuration
buttons. The captures show changed values for Throttle (`W`), Left (`A`),
Right (`D`), Rear Weapon (`Q`), Front Weapon 2 (`2`), and Front Weapon 3
(`3`); one combined action/capture interval leaves the Brake and Extra
assignment attribution uncertain. A separate bounded run resolves Brake
below. Clicking `Default` restored the displayed default set; clicking
`Cancel` returned to Drivers, then `Done!` returned to Main. The profile hash
was identical to its fixture after the run. The Wine entrypoint reached its
145-second bound; its main capture is at 140 seconds. Reproduction used
`--click-after` at 70/75/80/85/90/95/100/105/110 seconds for Throttle, Left,
Right, Brake, Extra, Rear Weapon, and the three Front Weapon buttons; each
button was followed by a 200 ms Win32 key hold (`W/A/D/S/E/Q/1/2/3`) one
second later. `Default`, `Cancel`, and Drivers `Done!` were clicked at
114/120/125 seconds. Captures are under
`analysis/raw/runtime-traces/mcr03/followup/20261126T212425Z-544039/`.

Run `20261126T213003Z-547108` isolated the Brake button. Clicking it at
(186,245) and sending `S` at 72 seconds changed the displayed binding from
`DOWN` to `S` by 73 seconds. Clicking `Default` at (270,408) restored `DOWN`
by 83 seconds; clicking `Cancel` at (445,408) returned to Drivers by 91
seconds. The disposable profile remained identical to its fixture, and
repository/mounted EXE/DAT hashes matched after the configured 100-second
bound. Captures: `picker-68s.ppm`, `picker-73s.ppm`, `picker-76s.ppm`,
`picker-83s.ppm`, and `picker-91s.ppm` in that run directory.

Run `20261126T213413Z-549041` tested the New Driver editor and its subsequent
configuration. Clicking the name editor's `Cancel` at (80,378) returned to
Drivers with the original single Player row at 79 seconds. Reopening New
Driver and clicking `Done!` opened `Configuration for Player` by 94 seconds.
Sending `E` after clicking `Extra` changed its displayed binding from `SPACE`
to `E` by 101 seconds. Sending `1` after clicking `Front Weapon 1` changed its
displayed binding; its narrow one-character rendering is visually ambiguous
between `1` and `I`. Clicking `Default` at 110 seconds restored all original
bindings by 113 seconds. Clicking configuration `Cancel` at 115 seconds
returned to Drivers with a second `Player` row selected by 119 seconds, then
`Done!` returned to Main by 128 seconds. Thus both configuration `Ok` and
`Cancel` after New Driver commit the new default Player row in the observed
flow. The profile changed from fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`ff2e5548d684652a3674c0885b7fc637c0f704d8c6f833fc0ec63bf5bb4cf795`. A byte
comparison found changes at header byte `0x09`, a new `Player` string at
record base `0x614`, and fields through `0x68d`; their meanings are not
decoded. Restore the fixture before subsequent profile experiments. The
attempt to edit the name with Backspace did not reach the game because the
isolated key helper rejected that X11 name before SendInput. After the
workaround, name editing still needs a clean capture. The run exited 1 because
of that failed helper action; repository/mounted EXE and DAT hashes matched.
Captures are under
`analysis/raw/runtime-traces/mcr03/followup/20261126T213413Z-549041/`.

Run `20261126T213921Z-551760` rechecked text entry with the expanded Win32
helper. It sent Backspace and then `X`; the 78-second capture shows
`PlayerX`, so appending a character is observed but deletion is not established
by that sequence. Clicking the name editor's `Cancel` returned to Drivers by
84 seconds, and the profile remained identical to the fixture. Both key
events were accepted by the isolated SendInput helper, and repository/mounted
EXE/DAT hashes matched after the 95-second bound.

Run `20261126T214230Z-553655` repeated the route from a clean fixture, typed
`X`, and captured `PlayerX` in the name editor at 70 seconds. `Done!` opened
`Configuration for PlayerX` by 78 seconds. Configuration `Ok` at (95,408)
created a selected `PlayerX` row in Drivers by 88 seconds; Drivers `Done!`
returned to Main by 98 seconds. The profile changed from fixture SHA-256
`b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d` to
`c6380cb1acc882881d8e836f0b9d95d79b569a4443e82cd8c3fe955a4a65825b`.
Comparing bytes shows ASCII `PlayerX` at offset `0x614`; the header and
additional record bytes also changed through `0x68d`, with their field
meanings unresolved. The bounded run reached its 105-second timeout with
repository and mounted EXE/DAT hashes matching. Captures:
`analysis/raw/runtime-traces/mcr03/followup/20261126T214230Z-553655/picker-70s.ppm`,
`.../picker-78s.ppm`, `.../picker-88s.ppm`, and `.../picker-98s.ppm`.

Run `20261127T035917Z-866928` used the isolated English runner and the
`lap_c0_finish_full.json` Time Trial scenario. The scheduled menu route was
Single Player, Player, Time Trial, Micro, League A, then Start; the capture
point was the final ten race ticks. The game ran at 640x480 in the private
1024x768x24 Xvfb display. The recorded scenario file contains the tick-indexed
input sequence; global settings were not snapshotted. The pre-run and post-run
repository and mounted EXE/DAT hashes matched the canonical values, the
isolation smoke passed, and the entrypoint exited 0. Telemetry classified the run as
`valid_drive` with no false start. The first record with
`completed_laps=1` is simulation tick 3228 / game tick 3588, with
`crossed_start=1`; the configured run then recorded through tick 3467. The
last full-frame capture still shows the race scene, with the car stationary,
and not a results or return screen. This supports the UML edge to lap
completion, but the post-finish presentation and return destination remain
uncaptured. Raw evidence is under
`analysis/raw/qa-harness/frontend-tt-finish-20261127/` and
`analysis/raw/runtime-traces/mcr03/followup/20261127T035917Z-866928/`.

Reproduce the bounded capture from the repository root with the canonical ISO
mounted read-only:

```sh
MCR03_GAME_LANGUAGE=english \
python3 analysis/scripts/mcr_qa_harness.py capture-original \
  --scenario analysis/qa_harness/scenarios/lap_c0_finish_full.json \
  --iso /mnt/asphalt \
  --out-dir analysis/raw/qa-harness/frontend-tt-finish-recheck
```

The run used the persistent dedicated Wine prefix at
`analysis/raw/wine-mcr03`, not a clean prefix. The profile was not hashed
before launch, so its initial state cannot be stated; its current post-run
hash is `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`.
The timestamp predates this run, but that is not a substitute for a recorded
pre-run snapshot. Do not infer profile persistence or record-update behavior
from this capture.

English course-selector run `20261127T040938Z-871809` entered Time Trial through
Single Player, selected Micro and League A, then sampled the course arrows and
Random. Double-left and single-left left the display on League A; single-right
changed the preview within League A; double-right displayed League B; Random
displayed League F. These captures establish visible selection changes only:
course IDs, the full range, wrapping, and Random's selection rule remain
unknown. Cancel opened `Really exit game?`. This run did not resolve either
prompt button; the later black frame at 166 seconds is not evidence of an
outcome. The isolation smoke passed and the canonical EXE/DAT hashes matched
before and after. The runner reached its planned 180-second bound with status
124. Raw frames and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T040938Z-871809/`.

English course-selector run `20261127T041558Z-874813` repeated the same setup,
opened `Really exit game?` with Cancel at 129 seconds, then clicked `No` at
(397, 299) at 133 seconds. The 126-second capture shows League A before
Cancel; 132 seconds shows the prompt; the 139- and 145-second captures show
the prompt closed and the League A course selector remained open. This is the
observed No destination for this context. The isolation smoke passed; post-run EXE/DAT
hashes match the canonical values. The runner reached its planned 150-second
bound with status 124. The profile was not snapshotted before this run; its
post-run SHA-256 `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`
matches the value recorded after the previous route run, but a pre-run
comparison was not captured. Raw frames and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T041558Z-874813/`.

English course-selector run `20261127T041943Z-877170` clicked `Yes` at (231,
299) after opening the Cancel prompt. At 126 seconds the League A selector is
visible and at 132 seconds the prompt is open; captures at 139 and 145 seconds
show the English Main menu. The original process remained active until the planned
150-second runner timeout (status 124). Thus this Yes route returns to Main;
it does not exit the process. The pre-run profile was copied to
`analysis/raw/frontend-profiles/course-selector-yes-pre-20261127.ini`; its
SHA-256 and the post-run `AsphaltDuell.ini` SHA-256 both equal
`f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`, so the
profile file was unchanged. Isolation smoke passed and canonical EXE/DAT
hashes matched. Raw frames and logs are under
`analysis/raw/runtime-traces/mcr03/followup/20261127T041943Z-877170/`.

## Driver name box and configuration `Cancel`

Executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, English
`/s:0`, headless `run-mcr03-wine.sh --drive`, network unshared. Run A
`20261128T191813Z-2656737` and run B `20261128T192858Z-2668939` each started
without a profile file; the dedicated prefix profile was restored afterwards
(SHA-256 `f3e2723dd2c24aef822917d66cbd1c6d00681f4d8e6ca0be746f7cef10bb324e`).
Local captures and input logs: `analysis/raw/qa-harness/frontend-gaps/`.

Static (`objdump`, not traced at run time):

- RVA `0x403e0` opens template `0xD6` and binds control `0x40B` to a buffer of
  `0x11` bytes (`0x440411..0x440423`).
- The `WM_CHAR` handler at RVA `0x290c0` accepts `0x20..0xFF` and 8. Backspace
  removes the last byte. A character is appended while the length is below 16
  and is removed again when the string width (RVA `0x3ef30`, font 0, the first
  registered `CGSYSTEMFONT8`) reaches the control width minus `0x1e`, that is
  120 pixels (`0x4291a0..0x4291b4`).
- The configuration `Cancel` handler at RVA `0x2c430` compares four `0x6c`-byte
  player records with the copies taken when it opened. When they differ it shows
  box `0xD1` with string `0x68` `Cancel changes?`; `0x590` (No) returns to the
  configuration and the other answer restores the copies and closes.

Observed:

- Backspace turns `Player` into `Playe` (Win32 `SendInput`). This supersedes the
  earlier run in which no deletion was seen; its cause was not established.
  XTEST key events did not reach the editor in run A, and the `SendInput` helper
  sends scan code 0 for lower-case key names, so keys were named in upper case.
- After clearing, nine `w` attempts, two more, seven `i`, one Backspace and six
  `i` left `wwwwwwwwiiiii` (119 pixels), shown in the configuration title and
  stored in the record. Eighteen `1` keys stored 16 characters (48 pixels).
- The name field shows only the glyphs that fit it (seven `w`), without the
  caret.
- First-run `Cancel` without a change opens the main menu; Drivers then lists
  the driver.
- With Throttle changed to `Q`, `Cancel` shows `Cancel changes?` in the
  first-run flow and from Drivers > `Controls`. `No` returns with `Q` kept.
  `Yes` leaves (main menu in the first run, Drivers from `Controls`); reopening
  `Controls` shows `UP`.

Native: `edit_frontend_driver_name`, `binding_cancel_confirmation`, scenarios
`frontend-name-box` and `frontend-controls-cancel`. The configuration title of
a new driver now shows the typed name. Unverified: non-ASCII input (native takes
ASCII only), key repeat, an empty name, Escape on these screens and the box
sounds (silent natively, **inferred** from the other `0xD1` boxes). Native
differences left: the name field is not clipped and keeps its caret, and a
rebound key is labelled by scan code rather than by name.

## Question and coverage

The complete screen graph, controls, guards, transitions, profile effects, and
sound events remain to be recovered. The prior [isolated runtime evidence](MCR-03-HEADLESS-WINE.md)
records a fresh-driver prompt, main-menu labels and a partial vehicle-picker
route. Those observations are leads, not a complete graph. The existing
[track inventory](MCR-07-TRACK-INVENTORY.md) does not establish the full UI.

| Area | Status | Remaining evidence |
| --- | --- | --- |
| Intro | Partially implemented | Native decoder covers the pinned entry, plays paired PCM, supports input skip and natural Main transition; original timing, masks, pixel parity and English natural-end behavior remain open |
| Main menu and every submenu | In progress | Native English UI covers mapped menu states; remaining recursive original controls, profile gates, and sound events |
| Profiles and settings | In progress | Non-ASCII name input and empty names, first-driver `Default`, deletion persistence semantics, actual setting effects, and restart persistence |
| Time Trial race entry and Esc menu | In progress | Native same-process Pause/cancel/re-entry smoke passes; original cancellation interval, retained state, sound, separate Quit wording, and course-selector prompt Yes destination remain open |
| Multiplayer/Championship mode entry | In progress | Player/network selectors, other modes/difficulties, garage sale/slot routes, game-menu car arrows/purchase, Controls Ok/binding edits, option effects, and remaining controls |
| Time Trial completion and re-entry | Partially mapped | One English original lap completion is recorded at simulation tick 3228; post-finish panel/return remain open; native cancel and second-session re-entry are verified |
| Native implementation and comparison | Partially implemented | English 640×480 frontend, all 3,650 entry-358 frames decoded, paired intro PCM, menu SFX, mapped menu transitions and same-process Time Trial route; profile persistence, Championship race backend and parity remain open |

## Acceptance status

This current tracking matrix uses `NOT VERIFIED` for missing
implementation and evidence. Unsupported gameplay boundaries are not yet
identified well enough to mark any criterion not applicable.

| Goal criterion | Status | Evidence or remaining work |
| --- | --- | --- |
| 1. Normal application entrypoint | PARTIALLY VERIFIED | `mini-car-racing` now starts with the English entry-358 intro and reaches the native 640×480 Main menu on skip or natural completion; the English launcher selection itself remains a separate original launcher step. |
| 2. Intro completion, skip and audio | PARTIALLY VERIFIED | The hash-gated asset test decodes all 3,650 frames and 183 PCM records; native playback, input skip and natural-end behavior are implemented. Original English lifecycle, exact synchronization, output masks and pixel parity remain open. |
| 3. Complete frontend graph and implementation | PARTIALLY VERIFIED | The [UML state map](../../docs/FRONTEND-STATE-GRAPH.md) covers each observed screen/control and keeps unknown destinations explicit. The native renderer/navigation implement the mapped menu paths; unknown original routes remain unresolved, and Championship race execution is an explicit unsupported boundary. |
| 4. Text, resources, layout, previews, transitions | PARTIALLY VERIFIED | Native English labels, DAT scenes, panels and transitions are implemented. The car model preview and original-pixel comparison are absent; several scene mappings are composition-based approximations. |
| 5. Driver, profile and settings persistence | NOT VERIFIED | Controls and delete confirmations are mapped; first-driver completion changed profile byte `0x0a`, but its meaning, remaining operations, and settings persistence are open. |
| 6. Mode, vehicle and course configuration | PARTIALLY VERIFIED | The mapped Time Trial/Championship vehicle paths, known prices, course arrows and Random are rendered and modeled. Full ranges, original course IDs and broader purchase rules remain open. |
| 7. Race entry, Esc, Quit, completion and re-entry | PARTIALLY VERIFIED | Native Time Trial launches, pauses, cancels and re-enters in one PID after intro skip; the local Xvfb smoke also returns from a second session. The original post-finish panel/return and Pause `Quit` wording remain unresolved. Championship Start still displays an unsupported-mode notice in native. |
| 8. Unsupported mode boundaries | PARTIALLY VERIFIED | Native Championship Start marks its current boundary with an unsupported-mode notice; other unobserved mode routes remain unresolved. |
| 9. Menu sound effects | PARTIALLY VERIFIED | Native menu focus/activation decode and play DAT 192/193; English original queue traces correlate those IDs. Native output waveform, timing/gain parity and the complete sound inventory remain open. |
| 10. Intro audio and menu music | PARTIALLY VERIFIED | Native intro playback decodes and plays each paired entry-358 PCM record. Menu music, device output and original gain/timing parity remain unverified. |
| 11. Parent spark and audio preservation | PARTIALLY VERIFIED | The complete `dev` and `core` suites pass, including the inherited race, spark and audio regressions; the parent branch head and Draft PR were not changed. |
| 12. Required full validation | PARTIALLY VERIFIED | `dev` passed 66/66 and `core` passed 60/60 scheduled tests. Both skipped only `native-race-projection-local-capture` because its private capture fixture is absent. Documentation and inventory checks pass. |
| 13. Provenance | VERIFIED | Original media, extracted DAT and generated frontend captures remain local/ignored; no proprietary visual was committed or uploaded. |
| 14. Child Draft PR and evidence | NOT REQUESTED | This continuation preserves the existing parent Draft PR; no child PR or publication was requested. |

### Native implementation and same-process smoke

The native frontend now loads English intro entry 358 from the hash-pinned
local DAT, decodes its 320x168 frames, plays the paired 22,050 Hz stereo
signed-16 PCM through SDL, and draws at 20 fps in the 640x480 window. A key or
mouse-button event advances to Main; natural end also advances to Main. The
native skip policy and 640x480 viewport are implementation choices; exact
original input timing, transform rounding and DirectDraw masks remain
unverified. The first captured native intro frame and menu from the smoke are
kept locally only.

On 2026-11-27, `msd-local-asset` decoded every one of the 3,650 entry-358
frames and decoded all 183 paired PCM chunks after validating the canonical
DAT hash. It passed in 52.04 seconds in core and 58.60 seconds in dev. Full
local validation completed with:

| Gate | Result |
| --- | --- |
| `cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure` | 66/66 scheduled tests; 65 passed, one private-capture fixture skipped; 138.51 s |
| `cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure` | 60/60 scheduled tests; 59 passed, one private-capture fixture skipped; 112.01 s |
| `python3 analysis/scripts/check_docs.py` | Passed |
| `python3 analysis/scripts/mcr_preservation_audit.py --check` | Passed; generated artifacts current |

The native UI smoke ran under private `xvfb-run` with `SDL_AUDIODRIVER=dummy` and
passed in PID `1113915`: it captured
the first intro frame, sent Escape to reach Main, then selected
Single Player/Player/Time Trial/Micro, entered the course, launched a race,
pressed Escape, cancelled to the selector, selected the next displayed course,
launched a second race, and cancelled again. Both race sessions and the return
to the frontend stayed in that PID. Captures remain ignored under
`analysis/raw/qa-harness/frontend-native/20261127T134458.721578Z/`.

The reproduction commands are:

```sh
cmake --build --preset dev --target mini-car-racing mcr_frontend_navigation_tests mcr_msd_decoder_tests mcr_msd_asset_tests
ctest --preset dev -R '^(frontend-navigation|asphalt-duell-msd-decoder|msd-local-asset)$' --output-on-failure
xvfb-run -a python3 analysis/scripts/mcr-native-frontend-smoke.py
```

This verifies full input decode coverage plus the native skip, navigation,
pause, cancel, course change and same-process re-entry route. It does not
compare original and native pixels, verify original audible output, or establish
profile persistence. A separate no-input Xvfb run played through all entry-358
records and reached Main in PID `1107572`; captures remain ignored under
`analysis/raw/qa-harness/frontend-native/20261127T133605.899453Z/`. Championship
Start remains an explicit unsupported-mode boundary. Read-only GitHub metadata
confirms PR #18 is still open as Draft at head
`e387112390d27482a63169fba9d7bce3bba21641`; the working changes and captures
remain local, with no commit, push, or new PR.

### Historical German-path observations

These labels are retained for provenance. The English captures above are the
standard, and each additional branch needs English reference evidence.

| Source and precondition | Observed action | Destination | Sound and persistence |
| --- | --- | --- | --- |
| Intro, no profile | Left click at (320,240) during sampled phase | Driver-creation prompt over `Fahrer:` panel | Unmeasured |
| Driver-creation prompt | Click `Ok` at (320,293) | `Name des Fahrer:` with default text `Player` | Unmeasured; no saved profile observed in this bounded run |
| Driver name editor, `Player` | Click `Fertig!` at (80,412) | `Konfiguration für Player` controls | Unmeasured; persistence unverified |
| Driver name editor | `Abbrechen`, text editing | Unexplored | Unmeasured |
| Player configuration | Binding buttons, `Ok`, `Standard`, `Abbrechen` | Unexplored | Unmeasured |
| Intro, disposable existing profile | Left click at (320,240) during sampled phase | Main menu | Unmeasured |
| Intro, disposable existing profile | No input | Main menu by 195 seconds in one Wine run | Unmeasured |
| Intro, no profile | No input | Driver-creation prompt by 195 seconds in one Wine run | Unmeasured |
| Main menu | Click `Optionen` at (80,239) | Options panel | Unmeasured |
| Main menu, disposable existing profile | Click `Einzelspieler` at (80,110) | `Fahrer wählen:` | Unmeasured |
| Main menu | `Mehrspieler`, `Fahrer`, `Info`, `Beenden` | Unexplored | Unmeasured |
| `Fahrer wählen:`, `Player` selected | Click `Ok` at (95,398) | `Einzelspieler` setup | Unmeasured |
| `Fahrer wählen:` | Driver rows, `Abbrechen` | Unexplored | Unmeasured |
| `Einzelspieler` setup | Click `Zeitfahren` then `Ok` | `Wähle Dein Auto` | Unmeasured |
| `Einzelspieler` setup | `Neue Meisterschaft`, `Meisterschaft laden`, `Abbrechen`, profile controls | Unexplored | Unmeasured |
| `Wähle Dein Auto`, `Micro` | Click `Auto kaufen` at (440,431) | `Wähle eine Strecke`, initially `Liga A` | Unmeasured |
| `Wähle Dein Auto` | Vehicle arrows, cancellation and other visible controls | Unexplored | Unmeasured |
| `Wähle eine Strecke`, initial `Liga A` | Click `Ok` at (440,449) | Active Time Trial observed | Unmeasured |
| `Wähle eine Strecke` | Four arrows, `Zufall`, `Abbrechen` | Unexplored | Unmeasured |
| Active Time Trial | Win32 Escape scan-code hold | `Pause` menu | Unmeasured |
| `Pause` | Click `Rennen abbrechen` at (320,261) | `Wähle eine Strecke`, `Liga A` | Unmeasured; intermediate confirmation not ruled out |
| `Pause` | `Rennen neu starten`, `Ok` | Unexplored | Unmeasured |
| Course selector after cancellation | Click `>` at (510,239), then `Ok` at (440,449) | Second active race with different course scenery | Exact IDs and sound unmeasured |
| Options panel | Rendering quality, shadow, volume, `Abbrechen`, `Fertig!` | Unexplored | Unmeasured |

## Menu sound observations

These observations used the German-language reference before the owner
selected English as the standard. They must be rechecked in English. The
opt-in `FRONTEND_AUDIO_TRACE=1` QA shim logs requests at the 42 verified
direct calls to `FUN_00443e10` outside race state; it cannot establish
silence for other audio paths. The inherited shim does not clear `g_in_race`
on race return, so this frontend trace covers only the period before the first
race and cannot inventory return or retry sounds. FILETIME and the isolated X11 helper's wall
timestamps relate queue requests to motion and button events. The shim log
confirms the pinned hooks were verified. Raw traces and recordings are local
under `analysis/raw/qa-harness/frontend-audio/` and are not published.

| State and action | Observed queue | Local mixed-output evidence | Limits |
| --- | --- | --- | --- |
| Main menu: move pointer onto `Optionen` | ID 192 at `0x447a0a`, approximately 0.82 ms after motion | Correlation 0.940 with DAT 192 | One mouse path; clock quantization and recorder latency; not a gain or timing match. |
| Move off the control and back to the same control | No request at the instrumented sites | Nominal one-second monitor window was silent | Other audio paths and focus state remain unverified. |
| Click `Optionen` with pointer already over it | ID 193 at `0x4473f5`, approximately 14 ms after press | Correlation 0.985 with DAT 193 | One transition; repeat, overlap and keyboard paths remain open. |
| Options: move pointer onto `Abbrechen` | ID 192 at `0x447a0a`, within 1 ms of motion | Correlation 0.940 with DAT 192 | One mouse path; request timestamp may precede motion timestamp by less than 1 ms due to clock resolution. |
| Click `Abbrechen` with pointer already over it | No request at the instrumented sites; main menu visible afterward | Nominal one-second monitor window was silent | Not proof of silence through every path; confirmation and other states remain open. |

The correlation uses a private PipeWire null sink, no host sound device or
system bus, 22,050 Hz stereo signed PCM monitor capture and the pinned raw
unsigned 8-bit DAT resources. Original audio queue keys are matched to the
cache by the static dataflow in [race audio evidence](MCR-11-2-RACE-AUDIO.md).
The recorder start was sampled before `parec` starts and is not aligned to its
first sample; the analysis searches a bounded window and cannot establish
sample timing, gain, exact waveform parity, or behavior on a real DirectSound
device. It reports two ID-193 correlations of 0.996 and 0.985, and two ID-192
correlations of 0.940. These are bounded original-output observations, not
native comparisons. With the local private capture present, reproduce with:

```sh
python3 analysis/scripts/analyze_frontend_audio.py \
  --dat extracted/asphalt-duell/datfile.dat \
  --raw analysis/raw/qa-harness/frontend-audio/motion.raw \
  --record-start-ns analysis/raw/qa-harness/frontend-audio/motion-record-start.txt \
  --events analysis/raw/qa-harness/frontend-audio/io-motion/frontend_audio_events.txt
```

### English recheck

Run `20261126T191649Z-372316` used `/s:0`, the disposable `Player` profile,
the same verified opt-in shim and isolated null-sink monitor. Motion onto
`Options` produced ID 192 at `0x447a0a` approximately 0.92 ms after motion;
moving off and back to that same control produced no request at the observed
sites. Clicking `Options` produced ID 193 at `0x4473f5` approximately 15.48 ms
after the press. Motion onto `Cancel` produced ID 192 within 1 ms; the
subsequent click returned to the main menu with no request at those sites.
The 77-second capture shows the English Options screen: `Car Graphics`,
`Normal`, `Good`, `Excellent`, `Realistic car shadow`, `Sound-Volume`,
`Cancel` and `Done!`. It does not establish other control behavior.

The corresponding local monitor windows correlate with DAT 193 at 0.999 and
0.977, and DAT 192 at 0.900 and 0.710. The recorder clock is not sample-aligned
and drift is visible, so offsets and silent-window conclusions cannot be
compared directly to event timestamps. No native playback comparison has been
performed. The run reached its 110-second timeout and post-run hashes matched.
Use the same correlation command above with `english.raw`,
`english-record-start.txt`, and `io-english/frontend_audio_events.txt` in
the same ignored directory.

## Observations

A disposable copy of the existing dedicated Wine prefix was used, with its
`AsphaltDuell.ini` moved aside before launch. The original prefix was not
modified. The runner's headless smoke passed on the copied prefix at
`analysis/raw/runtime-traces/mcr03/followup/20261126T151450Z-286913/`.

A no-input run with the same prefix used the command below and ended at its
80-second bound (exit 124). It used the runner's private Xvfb, 640×480 Wine
virtual desktop and read-only ISO. At 5 and 15 seconds the captured display was
black. At 30 seconds it showed a credits image; at 50 and 70 seconds it showed
racing imagery. The image content occupied x=160..479 and y=156..323 in the
1024×768 captured display at those later samples. These are capture-relative
wall-clock times, not established animation timestamps. The raw captures and
logs remain ignored at
`analysis/raw/runtime-traces/mcr03/followup/20261126T151502Z-287229/`.
Post-run repository and mounted executable and DAT hashes matched the pinned
values. The run did not reach an observed natural ending and did not capture
sound. It does not establish whether the intro is video or rendered.

A second no-input run (`20261126T151706Z-289092`) sampled 90, 120, 150
and 175 seconds. All four samples still show racing imagery in the same
320×168 rectangle. The game was stopped at the configured 185-second timeout;
the ending was not observed. Both repository and mounted EXE/DAT hashes again
matched after the run. These timings are specific to this Wine run and do not
establish the intended playback duration.

Run `20261126T160149Z-326295` restored the existing disposable profile and
sent no input. At 180 seconds the capture still shows intro imagery; at 195,
210, 225 and 240 seconds it shows the main menu. This brackets the natural
transition in this Wine environment between the first two samples; exact
timing, audio, and fresh-profile behavior remain unverified. The isolation
smoke passed, the run timed out at 245 seconds, and post-run EXE/DAT hashes
matched. The runner's default bounded limit was extended to 245 seconds and
scheduled capture limit to 240 seconds specifically to observe this path;
the safety tests cover both bounds and failed display isolation.

Run `20261126T160635Z-328675` removed the disposable profile before launch
and sent no input. Its 180-second capture shows intro imagery, and the 195-,
210-, 225- and 240-second captures show the `Bitte einen Fahrer erstellen!`
prompt. Thus the fresh-profile natural destination is observed within the
same sample interval; exact transition time and audio remain unmeasured. The
245-second run timed out as configured and post-run EXE/DAT hashes matched.

In a separate fresh-profile run (`20261126T152048Z-295908`), the helper
reported sending Return to the focused X11 window at 35 seconds. The 40- and
50-second captures still show intro imagery. This does not prove that Return
cannot skip: delivery to the X11 window does not prove consumption by the
game, and timing or input method may matter. The run ended at its 65-second
timeout; its post-run hashes matched. Skip handling remains unresolved.
An independent run (`20261126T152223Z-299223`) held Escape for 150 ms at
35 seconds on the focused X11 window; the 40- and 50-second samples likewise
show intro imagery. It ended at the 65-second timeout with matching hashes.
Neither result demonstrates whether the game consumed the event.

In run `20261126T152354Z-300500`, a left click at (320,240) at 35 seconds
was reported on the focused X11 window. At 40 seconds the driver prompt was
visible, and at 50 seconds the surrounding scene was rendered. The prompt
reads `Bitte einen Fahrer erstellen!` with an `Ok` button. Behind it the
`Fahrer:` panel shows an empty list and buttons `Neuer Fahrer`, `Steuerung`,
`Löschen`, and `Fertig!`. This demonstrates a click-to-prompt transition in
this run; the intermediate transition, click consumption and other skip
inputs remain unverified. The run timed out at 65 seconds and post-run hashes
matched. Coordinates refer to the private display, not proven UI hitboxes.

Run `20261126T152531Z-301695` repeated the click at 35 seconds and clicked
the prompt's `Ok` at (320,293) at 46 seconds. The 51-second capture shows a
`Name des Fahrer:` panel with `Player` in an active text field, a greyed
`Abbrechen` button and a `Fertig!` button. A subsequent click at (80,314)
did not visibly change the 62- or 70-second captures. The click targeted the
location of the earlier driver's `Neuer Fahrer` button, but that panel had
already changed after `Ok`; this run does not establish an action for it.
The timeout and post-run hash checks were as expected.

Run `20261126T152728Z-302925` repeated the first two clicks, then clicked
`Fertig!` at (80,412) at 58 seconds. At 65 and 75 seconds the screen reads
`Konfiguration für Player` and displays bindings for `Gas`, `Links`, `Rechts`,
`Bremse`, `Extra`, `Heck-Waffe`, and `Front-Waffe 1`, `2`, `3`; buttons
`Ok`, `Standard` and `Abbrechen` are visible. The displayed defaults include
arrow keys, `Leertaste`, `Alt`, `L-Strg`, `L-Umschalt` and `CAPS`. The
behavior of these controls and persistence remain untested. The run timed out
at 85 seconds with matching post-run hashes.

An attempted follow-up (`20261126T152929Z-304294`) did not reproduce the
assumed fresh-profile state: its file trace shows `AsphaltDuell.ini` already
present at startup and written during the run. The game exited before the
scheduled captures, and the final scheduled click reported no stable window;
runner status was 1. The preceding creation run could have produced the file,
but this trace alone does not identify the earlier write or prove which click
caused this exit. A copy of the resulting disposable profile is retained under
ignored `analysis/raw/frontend-profiles/` for existing-profile investigation.
Future fresh-profile runs must explicitly remove the disposable prefix's
profile before launch; an earlier absence check is not sufficient.

With the resulting disposable profile present, run
`20261126T153131Z-305755` clicked (320,240) at 35 seconds. The 50-second
capture shows the main menu, with the six entries in the order shown in the
table above. This is a separate profile state from the initial driver prompt;
the exact profile contents and selection state are not yet characterized.
The run reached its 60-second timeout and the media hashes matched afterward.

Run `20261126T153257Z-306765` used the disposable existing profile and clicked
`Optionen` at (80,239) after entering the main menu. At 55 and 60 seconds the
panel shows `Auto-Darstellung` choices `Normal`, `Gut`, `Ausgezeichnet`, a
`Realer Schatten` control, a `Lautstärke` slider, and `Abbrechen` / `Fertig!`.
`Gut` is visibly marked in this profile state. Their effects, cancellation,
persistence and sound are unmeasured. The run timed out at 70 seconds with
matching post-run media hashes.

Run `20261126T153648Z-309411` clicked `Einzelspieler` at (80,110) after
skipping the intro. The 55-second capture shows `Fahrer wählen:` with `Player`
selected in red, seven rows labelled `<Leer>`, and `Abbrechen` and `Ok`
buttons. This is the observed state with the disposable profile; selection,
empty-row behavior and both buttons remain to be tested. The run reached its
75-second timeout with matching post-run hashes.

Run `20261126T153830Z-310538` repeated that route and clicked the selected
driver's `Ok` at (95,398) at 60 seconds. The 68-second capture shows an
`Einzelspieler` screen with `Player`, `Liga`, `Geld`, a small graphic marked
`Drück mich!`, and the choices `Neue Meisterschaft`, `Meisterschaft laden`,
and `Zeitfahren`, followed by `Ok` and `Abbrechen`. `Neue Meisterschaft` is
marked in green and `Meisterschaft laden` is grey in this profile state.
The meaning and actions of the graphic, fields and mode choices remain
unverified. The run timed out at 85 seconds with matching post-run hashes.

Run `20261126T154029Z-311955` followed the same route, clicked `Zeitfahren`
at (530,410) at 72 seconds and `Ok` at (443,449) at 84 seconds. The
78-second capture shows `Zeitfahren` marked and the former selection cleared.
At 95 and 100 seconds `Wähle Dein Auto` shows a `Micro` preview, left/right
arrows, `Auto kaufen`, `Abbrechen`, attribute bars and weapon icons. The
description reads `Micro, kleines und langsames Auto, dafür gute Kurvenlage!`.
Control behavior and later states remain unverified. The run reached its
110-second timeout with matching post-run hashes.

Run `20261126T154319Z-314009` restored the disposable profile copy used for
the previous setup and repeated its path, then clicked `Auto kaufen` at
(440,431) at 100 seconds. The 108- and 120-second captures show `Wähle eine
Strecke`, `Liga A`, a preview, four arrows (`<<`, `<`, `>`, `>>`), `Zufall`,
`Bester Fahrer:`, `Beste Zeit:`, `Ok` and `Abbrechen`. The field values are
blank/dashes in this profile. The arrows, random selection, confirmation and
return behavior remain untested. The run timed out at 130 seconds with matching
post-run EXE/DAT hashes.

Run `20261126T154605Z-316227` restored the same disposable profile, repeated
the route and clicked the course selector's `Ok` at (440,449) at 115 seconds.
The race-start gate reported green lamps, subsequent dark frames and advancing
HUD clock before sending a 150 ms XTEST Escape to the focused window. The
140-, 160- and 175-second captures show the active race, with the clock
advancing and no visible menu. The helper confirms X11 delivery, not Win32 or
game consumption; this is not evidence that the original lacks an Esc menu.
The run reached its 185-second timeout and post-run hashes matched. A Win32
SendInput experiment is needed to test the input path independently.

In run `20261126T155009Z-318850`, the same route used a 500 ms Win32
SendInput Escape scan-code hold after the race-start gate. The helper reported
key-down and key-up success with the `AsphaltDuell` window foreground. The
140-, 160- and 175-second captures show `Pause` with buttons `Rennen neu
starten`, `Rennen abbrechen` and `Ok`. The displayed race clock reads
`00:12:80` in all three samples. The 640×480 images at 140 and 160 seconds
are byte-identical; this is a bounded visible pause observation, not a proof
of all simulation or audio suspension behavior. The run timed out at 185
seconds with matching post-run media hashes. At that point the actions and
destinations had not been tested.

Run `20261126T155352Z-320948` repeated the same restored-profile route and
Win32 Escape, then clicked `Rennen abbrechen` at (320,261) at 150 seconds.
The 158-second capture shows the `Wähle eine Strecke` screen with `Liga A`.
No confirmation is visible at that capture point; the interval immediately
after the click was not sampled and cannot rule one out. Retained selection,
sound, and starting another race remain unverified. The bounded run timed out
at 185 seconds with matching post-run media hashes.

Run `20261126T155738Z-323061` repeated the cancellation, then clicked the
single right arrow at (510,239) at 160 seconds and `Ok` at (440,449) at 170
seconds. The 155-second capture shows the returned course selector, the
165-second capture shows a different course preview, and the 180-second
capture shows an active race in a different environment with a running clock.
Both races occurred in one original process. This does not identify the two
course IDs, establish audio/reset behavior, or demonstrate native re-entry.
The run timed out at 185 seconds with matching post-run media hashes.

In the pinned archive, entries 358 and 359 begin with bytes `MSD0`; their
following little-endian words include 320 and 168, matching the sampled intro
rectangle dimensions. Their lengths are 103,088,754 and 60,231,870 bytes.
In no-input run `20261126T153443Z-308063`, the file trace records a seek to
entry 358's start at 12:35:10.564 and subsequent reads and seeks within its
extent while the 30- and 40-second captures show intro imagery. For example,
the trace seeks to 332,161,524 at 12:35:45.630. This associates entry 358 with
the observed startup playback; it does not establish the decoder, field
semantics, audio contents, or whether other resources also contribute. Entry
359's role remains unknown. The run timed out at 45 seconds with matching
post-run EXE and DAT hashes.

Static x86 evidence on the pinned executable: at VA `0x4502c2` (RVA
`0x502c2`), the caller pushes `0x166` (358) and calls `FUN_0044e580` at
`0x4502cd`, guarded by the zero test at `0x4502b0` / branch at `0x4502ba`.
`FUN_0044e580` (RVA `0x4e580`) forwards its first argument to archive selector
`FUN_0042c800` at `0x44e59e`, and reads 40 bytes through `FUN_0042c870` at
`0x44e61e`. The complete loader and playback routine, thread timing, return
behavior and all callers have not yet been reconstructed. The frame decoder
call path is partly mapped in the
[intro decoder evidence](FRONTEND-INTRO-DECODER.md).

The two entries also have matching bounded record framing: a 40-byte header,
then pairs of little-endian lengths followed by the second payload and first
payload, with a zero pair at the end. The pinned entry 358 has 183 nonterminal
records; entry 359 has 104. The second length is 88,200 in each nonterminal
record. The call and read ordering at `0x44e749..0x44e802` supports this
framing. `FUN_0044e880` passes entry 358's header values to `FUN_00443840`,
which constructs a 22,050 Hz, stereo, 16-bit PCM format; the second payload
is read into the sound buffer or skipped if unavailable. See the specification
for instruction locations. Audible playback, timing and the first payload's
codec semantics remain unresolved. The portable framing inspector and its
synthetic tests are described in [the MSD0 specification](../../formats/ASPHALT-DUELL-MSD.md);
the partial original decoder call path is documented separately in the
[intro decoder evidence](FRONTEND-INTRO-DECODER.md).

`FUN_0044e900` advances its frame pointer by a zero-extended `u16` at
`0x44eae1..0x44eaea`. Bounded scans of the two pinned A payload streams found
3,650 and 2,079 length-prefixed frames respectively. The header values and
the clock-based scheduling path at `0x44e98b..0x44ea2a` are consistent with
20 frames per second and groups of 20, with a shorter final group. This is
static framing and timing evidence, not decoded-frame or audiovisual parity.

## Reproduction

The historical captures below used the profile language rather than a
command-line override. Set `MCR03_GAME_LANGUAGE=profile` for those commands;
the runner now defaults to the owner's requested English standard. A fresh
profile uses the game's own default when no override is supplied.

To reproduce the English Time Trial course-arrow, Random, and Cancel prompt
capture, start from the same configured `Player` profile state and mount the
canonical ISO read-only. The original run used the persistent prefix profile
without a pre-run hash snapshot; its exact initial profile bytes are therefore
unknown.

```sh
cp -p analysis/raw/frontend-profiles/course-selector-yes-pre-20261127.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_GAME_LANGUAGE=english MCR03_TIMEOUT_SECONDS=180 \
MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=170 \
bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 60 \
  --click-after 76 82 110 --click-after 80 82 110 \
  --click-after 86 82 398 --click-after 94 530 410 \
  --click-after 100 443 449 --click-after 110 530 373 \
  --click-after 113 530 373 --click-after 120 438 432 \
  --click-after 129 386 237 --click-after 135 454 237 \
  --click-after 141 514 237 --click-after 147 580 237 \
  --click-after 153 482 271 --click-after 159 563 449 \
  --capture-at 126 --capture-at 132 --capture-at 138 --capture-at 144 \
  --capture-at 150 --capture-at 156 --capture-at 162 --capture-at 166 \
  /mnt/asphalt
```

The No and Yes prompt outcomes use the same setup through second 120. For No,
open Cancel at second 129 and click No at second 133:

```sh
cp -p analysis/raw/frontend-profiles/course-selector-yes-pre-20261127.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_GAME_LANGUAGE=english MCR03_TIMEOUT_SECONDS=150 \
MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=140 \
bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 60 \
  --click-after 76 82 110 --click-after 80 82 110 \
  --click-after 86 82 398 --click-after 94 530 410 \
  --click-after 100 443 449 --click-after 110 530 373 \
  --click-after 113 530 373 --click-after 120 438 432 \
  --click-after 129 563 449 --click-after 133 397 299 \
  --capture-at 126 --capture-at 132 --capture-at 139 --capture-at 145 \
  /mnt/asphalt
```

For Yes, use the same setup and capture points, with the final click at the
left-hand `Yes` button:

```sh
cp -p analysis/raw/frontend-profiles/course-selector-yes-pre-20261127.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_GAME_LANGUAGE=english MCR03_TIMEOUT_SECONDS=150 \
MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=140 \
bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 60 \
  --click-after 76 82 110 --click-after 80 82 110 \
  --click-after 86 82 398 --click-after 94 530 410 \
  --click-after 100 443 449 --click-after 110 530 373 \
  --click-after 113 530 373 --click-after 120 438 432 \
  --click-after 129 563 449 --click-after 133 231 299 \
  --capture-at 126 --capture-at 132 --capture-at 139 --capture-at 145 \
  /mnt/asphalt
```

For the English `About` observation, restore the disposable `Player` profile
and use the default language setting:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_GAME_LANGUAGE=english MCR03_TIMEOUT_SECONDS=70 MCR03_CAPTURE_SCREEN=1 \
  MCR03_CAPTURE_DELAY_SECONDS=60 bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 283 \
  --capture-at 43 --capture-at 55 --capture-at 60 /mnt/asphalt
```

To capture English Options, accept it with `Done!`, and open Drivers:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=100 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=95 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 239 \
  --click-after 60 80 392 --click-after 70 80 198 \
  --capture-at 52 --capture-at 58 --capture-at 65 --capture-at 75 \
  --capture-at 85 --capture-at 90 /mnt/asphalt
```

To open the English `New Driver` name editor from Drivers:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=95 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=90 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 198 \
  --click-after 60 80 315 --capture-at 55 --capture-at 65 \
  --capture-at 75 --capture-at 85 /mnt/asphalt
```

To follow `New Driver` through configuration and return to Main:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=120 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=115 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 198 \
  --click-after 60 80 315 --click-after 75 80 412 \
  --click-after 90 95 408 --click-after 100 80 416 \
  --capture-at 80 --capture-at 95 --capture-at 105 --capture-at 110 /mnt/asphalt
```

For the default offline multiplayer route, restore the same disposable profile:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=90 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=80 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 154 --click-after 60 80 398 \
  --capture-at 55 --capture-at 67 --capture-at 80 /mnt/asphalt
```

To reach the default Championship `Gamemenü` through its Micro purchase:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=120 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=110 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 154 --click-after 60 80 398 \
  --click-after 72 440 448 --click-after 84 245 296 --click-after 96 440 431 \
  --capture-at 90 --capture-at 102 --capture-at 110 /mnt/asphalt
```

To inspect the garage tabs and return to the Championship `Gamemenü`:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=155 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=150 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 154 --click-after 60 80 398 \
  --click-after 72 440 448 --click-after 84 245 296 --click-after 96 440 431 \
  --click-after 108 170 441 --click-after 122 463 358 \
  --click-after 130 570 358 --click-after 140 596 456 \
  --capture-at 115 --capture-at 120 --capture-at 128 --capture-at 135 \
  --capture-at 145 /mnt/asphalt
```

To start that League A race and capture its opening, restore the disposable
profile and add the Start click:

```sh
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=155 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=145 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 154 --click-after 60 80 398 \
  --click-after 72 440 448 --click-after 84 245 296 --click-after 96 440 431 \
  --click-after 108 60 441 --capture-at 120 --capture-at 132 --capture-at 145 \
  /mnt/asphalt
```

To open Pause in that race with the Win32 Escape scan code and sample the
post-cancel and overall-rating screens:

```sh
winegcc -o analysis/raw/mcr03-win32-sendinput.exe \
  analysis/scripts/mcr03-win32-sendinput.c -luser32
cp -a analysis/raw/frontend-profiles/player-after-configuration.ini \
  analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=180 \
  bash analysis/scripts/run-mcr03-wine.sh \
  --click-after 35 320 240 --click-after 48 80 154 --click-after 60 80 398 \
  --click-after 72 440 448 --click-after 84 245 296 --click-after 96 440 431 \
  --click-after 108 60 441 --win32-key-hold-after 120 Escape 500 \
  --click-after 135 320 261 --capture-at 120 --capture-at 128 --capture-at 140 \
  --click-after 145 320 388 --click-after 168 320 385 \
  --capture-at 150 --capture-at 160 --capture-at 172 --capture-at 180 \
  /mnt/asphalt
```

```sh
export MCR03_GAME_LANGUAGE=profile
MCR03_TIMEOUT_SECONDS=80 bash analysis/scripts/run-mcr03-wine.sh \
  --capture-at 5 --capture-at 15 --capture-at 30 --capture-at 50 \
  --capture-at 70 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=185 bash analysis/scripts/run-mcr03-wine.sh \
  --capture-at 90 --capture-at 120 --capture-at 150 --capture-at 175 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=245 bash analysis/scripts/run-mcr03-wine.sh \
  --capture-at 180 --capture-at 195 --capture-at 210 --capture-at 225 --capture-at 240 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=65 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=55 \
  bash analysis/scripts/run-mcr03-wine.sh --skip-trailer-after 35 \
  --capture-at 30 --capture-at 40 --capture-at 50 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=65 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=55 \
  bash analysis/scripts/run-mcr03-wine.sh --key-hold-after 35 Escape 150 \
  --capture-at 30 --capture-at 40 --capture-at 50 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=65 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=55 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --capture-at 30 --capture-at 40 --capture-at 50 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=80 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=70 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 46 320 293 --click-after 55 80 314 \
  --capture-at 43 --capture-at 51 --capture-at 62 --capture-at 70 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=85 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=75 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 46 320 293 --click-after 58 80 412 \
  --capture-at 53 --capture-at 65 --capture-at 75 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=60 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=50 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --capture-at 30 --capture-at 40 --capture-at 50 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=70 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=60 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 239 --capture-at 43 --capture-at 55 --capture-at 60 /mnt/asphalt
MCR03_TRACE_FILE_IO=1 MCR03_TIMEOUT_SECONDS=45 \
  bash analysis/scripts/run-mcr03-wine.sh --capture-at 30 --capture-at 40 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=75 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=65 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --capture-at 43 --capture-at 55 --capture-at 65 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=85 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=75 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 \
  --capture-at 55 --capture-at 68 --capture-at 75 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=110 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=100 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --capture-at 68 --capture-at 78 \
  --capture-at 95 --capture-at 100 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=130 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=120 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --click-after 100 440 431 \
  --capture-at 95 --capture-at 108 --capture-at 120 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=175 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --click-after 100 440 431 --click-after 115 440 449 \
  --key-hold-after-race-start 120 55 Escape 150 --capture-at 110 \
  --capture-at 140 --capture-at 160 --capture-at 175 /mnt/asphalt
winegcc -o analysis/raw/mcr03-win32-sendinput.exe analysis/scripts/mcr03-win32-sendinput.c -luser32
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=175 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --click-after 100 440 431 --click-after 115 440 449 \
  --win32-key-hold-after-race-start 120 55 Escape 500 --capture-at 110 \
  --capture-at 140 --capture-at 160 --capture-at 175 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=175 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --click-after 100 440 431 --click-after 115 440 449 \
  --win32-key-hold-after-race-start 120 55 Escape 500 --click-after 150 320 261 \
  --capture-at 140 --capture-at 158 --capture-at 175 /mnt/asphalt
MCR03_TIMEOUT_SECONDS=185 MCR03_CAPTURE_SCREEN=1 MCR03_CAPTURE_DELAY_SECONDS=180 \
  bash analysis/scripts/run-mcr03-wine.sh --click-after 35 320 240 \
  --click-after 48 80 110 --click-after 60 95 398 --click-after 72 530 410 \
  --click-after 84 443 449 --click-after 100 440 431 --click-after 115 440 449 \
  --win32-key-hold-after-race-start 120 55 Escape 500 --click-after 150 320 261 \
  --click-after 160 510 239 --click-after 170 440 449 \
  --capture-at 145 --capture-at 155 --capture-at 165 --capture-at 180 /mnt/asphalt
```

The isolated runner verifies its media and runs its own smoke check before
each launch. Use disposable profile state for further observations.

## Implementation and tests

None yet. No fidelity claim follows from the sampled reference images.

## Template composition of the English frontend

All frontend screens are now composed in software from the pinned executable's
RT_DIALOG rectangles, English caption table and DAT art; the rules and the
per-template status are in
[the dialog specification](../../formats/ASPHALT-DUELL-DIALOGS.md). No Wine run
was made; originals are the cached captures listed in
`analysis/qa_harness/frontend_references.json`.

Static evidence on SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`:

- Car selector setup stores icon order bytes `4,0,3,2,8,6,5,1,7` at
  `+0x1888` (VA `0x401b5e` onwards) and loads DAT 230/231/232. The paint path
  from VA `0x4027a0` calls `FUN_0044f380(model, category, id)` and darkens
  unavailable cells.
- `FUN_00440080` draws the gauges; `FUN_0044f730` and `FUN_0044f770` return
  front mounts and prices.
- VA `0x41c513` selects the game-menu line: mode value 1 formats `Rank`
  (`%d/%d. race`), otherwise `Needed`. The value is the game mode (1 is the
  single-player championship), not the difficulty
  ([saved championship](FRONTEND-LOAD-CHAMPIONSHIP.md)); the `Needed` captures
  came from the split screen.

Reproduce:

```bash
python3 analysis/scripts/dump_frontend_dialogs.py <AsphaltDuell.exe> --strings
for n in menus multiplayer single-player championship-second-car time-trial; do
  xvfb-run -a -s "-screen 0 640x480x24" python3 \
    analysis/scripts/mcr-frontend-scenario.py \
    analysis/qa_harness/scenarios/frontend-parity-$n.json
done
python3 analysis/scripts/mcr_frontend_parity.py
```

Remaining differences are the game pointer, uncontrolled preview animation
phases, the rotating 3D car, the setup car-texture choice of one run, and
race-viewer state in the two Time Trial race frames.

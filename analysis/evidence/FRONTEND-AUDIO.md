---
title: "Frontend, pause and finish-box audio"
summary: "Static and private-null-sink evidence on background music and dialog sounds in menus, race, pause and finish boxes."
category: evidence
status: current
tags:
  - frontend
  - audio
  - evidence
---

# Frontend, pause and finish-box audio

Reference executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`, DAT
SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
English (`/s:0`). Addresses are virtual addresses (image base `0x400000`).

## Conclusion

No background music was found in the menus, the race, the pause box or after
returning from a race. Soundtracks belong to the video player (intro, DAT 358;
a second video, DAT 359, whose audio was not run). The credits line `Music:
Rainer Nickel` is therefore **inferred** to refer to video soundtracks.

## Static (observed in the instructions)

- The only audio import is `DSOUND.dll`. There is no `WINMM` import and no
  `winmm`, MCI or media-file-name string, so no MCI, CD-audio or MIDI path was
  found. `LoadLibraryA` is imported; a dynamically assembled library name was
  not ruled out.
- `FUN_00443e10` (42 direct calls) stores loop byte 0 (`0x443e76`): every
  queued request is one-shot.
- `FUN_00443d40` stores a caller-supplied loop byte. Its six direct calls all
  pass 1 and are race code: vehicle loops `0x40c17a`, `0x40c1b4`, `0x40c1ee`,
  `0x40c228`, `0x40c262` (ids 380, 365, 370, 415, 417) and `0x41171e` (course
  object, variable id).
- The other looping `Play` is `0x443bbe` (flag 1), a streaming buffer driven by
  the video player (`FUN_0044e580` region). It is called with DAT 358
  (`0x4502cd`, `0x45047f`) and DAT 359 (`0x41a18b`, `0x41a1cc`). Channel `Play`
  calls at `0x4432af`, `0x443383`, `0x44347a`, `0x44380a` take the loop flag of
  the channel's record.
- Other frontend one-shots: 193 when a left-panel dialog appears (`0x4473f5`;
  not a button-activation sound, see "Per-interaction menu sounds"), 192 focus
  (`0x447a0a`), 194 after the Options volume slider (control 1071,
  `0x436e3f`), 194/195 in other widgets (`0x449755`, `0x44b2f1`..`0x44b8d6`),
  and 196/197 (about 7.4 and 7.7 s, non-looping) from the open method of two
  dialog classes (`0x41d646`, `0x41d863`) built in `FUN_004199e0`. The screens
  using 194..197 were not exercised here; 196/197 as end-of-championship
  stingers is **inferred**.

### Pause and finish boxes

- The pause box is built on the coordinator dialog at `+0x16e4` (templates 143
  or 101, `0x41fa9f`..`0x41fae8`). Its vtable is `0x45c288` (`0x41d9da`).
- The finish box (template 209, `0x4226a9`) uses the same vtable
  (`0x42269a`).
- In that vtable, slot `+0x1c` is `jmp 0x4298a0` (`0x403060`) instead of the
  sounding appearance routine `0x447390`, and slot `+0xb0` returns true without doing
  anything (`0x403080`) instead of the focus sound `0x4479f0`. So these boxes
  request no focus or appearance sound, and no queue call was found on their
  open path.
- Before the pause box, `0x41f970` calls `FUN_004436b0`, which stops every
  playing channel and marks it; `FUN_00443720` is called on the exits
  (`0x41fb36`, `0x41fb62`, `0x41fb82`, `0x41fbcc`).
- No equivalent stop was found before the finish box.

## Runtime (observed)

Private PipeWire null sink (no `/dev/snd`, no host sound server or system bus),
22,050 Hz stereo monitor capture, Xvfb runner, QA shim with
`FRONTEND_AUDIO_TRACE=1` and `AUDIO_TRACE=1`. "Silent" means every 100 ms
window is below -70 dBFS; the long intervals below are exact digital zero.

| Run | Context | Observation |
| --- | --- | --- |
| `20261127T155447Z-1229314` | intro, then idle main menu | Intro audio runs until a click skips it; ID 193 follows as the main menu appears. After that sound, the main menu is silent for about 65 s to the end of the capture, including one click on empty background. |
| `20261126T191649Z-372316` (earlier `english.raw`) | Options, then main menu | Silent for 22 s on Options and 47 s on the main menu after `Cancel`. |
| `20261127T154951Z-1225336` | driver picker, setup, vehicle and course selectors | Silent between the 192/193 blips; gaps up to about 11 s. |
| same | race, then Escape | Countdown 360/361 queued and race audio present. Output drops to zero when `Pause` opens. |
| same | pause box: pointer over `Cancel race`, then `Ok`; click `Cancel race` | No queue request and no sound. |
| same | course selector after `Cancel race` | Silent for about 60 s; no music, no resumed race loop. |
| `20261127T155835Z-1232676` | lap finish, box left open | `Best time! Race again?` visible. A steady signal at about -18.5 dBFS continues for about 24 s with the box open, until the process is stopped. New-record requests 422 stop at tick 3407. |

In run `20261127T155835Z-1232676` the scheduled `No` click landed before the box
opened and is not evidence about it. Run `20261127T185223Z-1242085` stayed in
the intro video and is discarded.

The steady finish-box signal is **inferred** to be a race loop (engine) left
playing; it was not attributed to a DAT resource.
| Run | Context | Observation |
| --- | --- | --- |
| `20261127T185737Z-1247001` | finish box open, then click `No` | Same steady signal (about -18.5 dBFS, about 14 s) while the box is open. Clicking `No` queued nothing and played no activation sound; output drops to exact zero and the course selector is silent to the end. |

In the pause box only `Cancel race` was clicked, and in the finish box only
`No`. Silence of `Start again`, `Ok` and `Yes` rests on the shared vtable.

## Per-interaction menu sounds

### Rule

- **193** is the slide-in sound of a left-panel dialog. It is queued once when
  such a dialog appears, never by a button as such. Templates: `0xC9` main
  menu, `0xD4` driver picker, `0x69` Drivers, `0xDB` Options, `0x67`
  multiplayer entry, `0xD6` driver name, `0xCF` Controls (observed); `0x6B`
  TCP/IP and `0x80` sessions (static, unverified at run time).
- It also plays when such a dialog opens as a child of another (name editor,
  Controls). Closing it (Cancel, OK/Done, Escape) is silent, and so is the
  parent that becomes visible again. Opening the same child again plays it again.
- All other observed screens appear silently: About `0xDE`, setup `0x8C`,
  vehicle `0x78`, course `0x7A`, Yes/No `0xD1`.
- **192** is queued when pointer motion reaches an enabled, non-static control
  other than the dialog's current focus. List and slider are single controls.
  Leaving a control keeps the focus, so returning to it is silent; so is moving
  onto a default-focused button (picker `Ok`).
- **192** is also queued on key-down (Up, Down, Left, Right, Tab, Space, Enter,
  Escape and a letter were observed), whether or not the focus moves. Enter then
  activates on key-up, so opening a panel with it gives 192 followed by 193.
  Static: this needs a focused control (`0x427356`..`0x427393`).
- Mouse clicks queue nothing of their own. The Options volume slider queues
  **194**. Yes/No boxes are silent for hover and click.

### Static basis

`0x447390` (slot `+0x1c`) is called at the start of the dialog run routine
(`0x427171`) and by `0x427220` (`0x42724d`), so it is an appearance routine,
not a close routine. It queues 193 only if field `+0x16ac` is nonzero.
`0x4294b0` sets that field; its nine callers are the initializers that load
templates `0xCF`, `0xC9`, `0x67`, `0xDB`, `0xD6`, `0x69`, `0x80`, `0xD4` and
`0x6B` (the template id is pushed to slot `+0x24` just before the call).

### Table

"Static" rows were not exercised. Where a click moved the pointer onto a new
control, its 192 preceded the click and is counted as motion, not as the click.

| Screen (template) | Interaction | IDs queued | Basis |
| --- | --- | --- | --- |
| Intro video | click to skip (main menu appears) | 193 | observed |
| Main `0xC9` | click Single Player / Multiplayer / Drivers / Options | 193 (child appears) | observed |
| Main `0xC9` | click About; click Quit (game exits, no box) | none | observed |
| Main `0xC9` | pointer onto a button / within / off / back | 192 / none / none / none | observed |
| Main `0xC9` | Up, Down, Left, Right, Tab, letter, Escape (Escape exits) | 192 | observed |
| Main `0xC9` | Enter on Single Player or Options | 192, then 193 | observed |
| Main `0xC9` | Enter on About | 192 | observed |
| About `0xDE` | open; `Ok` click | none | observed |
| About `0xDE` | Escape (screen stayed) | 192 | observed |
| Picker `0xD4` | row click; `Cancel` click; `Ok` ("Go for it") click | none | observed |
| Picker `0xD4` | pointer onto list or `Cancel`; onto default `Ok` | 192; none | observed |
| Picker `0xD4` | Up, Down; Escape (back to main) | 192 | observed |
| Setup `0x8C` | game-type radio, `Ok`, `Cancel` clicks | none | observed |
| Setup `0x8C` | pointer onto enabled control; disabled Load Championship | 192; none | observed |
| Setup `0x8C` | player skin button | not exercised | unverified |
| Vehicle `0x78` | `<`, `>`, Buy, Cancel clicks | none | observed |
| Vehicle `0x78` | pointer onto `<`, `>`, Buy | 192 (once per change of focus) | observed |
| Course `0x7A` | `<<`, `<`, `>`, `>>`, `Cancel` clicks | none | observed |
| Course `0x7A` | `Ok` (race start) | none | observed (run `20261127T154951Z-1225336`) |
| Options `0xDB` | open (also second time) | 193 | observed |
| Options `0xDB` | radio, checkbox, `Cancel`, `Done` clicks | none | observed |
| Options `0xDB` | slider click | 194 | observed |
| Options `0xDB` | pointer onto radio / checkbox / slider / button; within slider; static text | 192; none; none | observed |
| Options `0xDB` | Down, Space; Escape (back to main) | 192 | observed |
| Multiplayer `0x67` | open; `Cancel` click | 193; none | observed |
| Drivers `0x69` | open; row click; `Done` click | 193; none; none | observed |
| Drivers `0x69` | pointer onto list; another row; off and back | 192; none; none | observed |
| Drivers `0x69` | New Driver; Controls | 193 (child appears) | observed |
| Drivers `0x69` | Delete (box appears) | none | observed |
| Name `0xD6` | `Cancel` click | none | observed |
| Name `0xD6` | letter key | 192 | observed |
| Name `0xD6` | `Done` for a new driver (Controls appears) | 193 | observed |
| Controls `0xCF` | `Default`, `Ok`, `Cancel` clicks | none | observed |
| Controls `0xCF` | pointer onto `Default` | 192 | observed |
| Delete box `0xD1` | pointer onto Yes / No; click Yes / No | none | observed |
| Exit box `0xD1` (`Really exit game?`) | appears from setup, vehicle or course `Cancel`; pointer onto No; click No | none | observed |
| Exit box `0xD1` | click Yes (main menu appears) | 193 | observed (local edges) |
| `0xD1` boxes | keys | none | static (`0x403080`), unverified |
| TCP/IP `0x6B`, sessions `0x80` | open | 193 | static |
| Garage `0x74`, game menu `0xC3` | see [local edges](FRONTEND-LOCAL-EDGES.md#garage-and-game-menu-sounds) | 194 buy, 195 sale | observed and static |

No Quit Game box was seen on the main menu: `Quit` and Escape ended the process
directly. The only exit confirmation seen came from the single-player screens.

Not covered: message box `0xD2`, first-run driver flow, championship screens,
modem and serial templates, and any re-appearance of a panel after a finished
championship or network session. Only queue requests were traced here; see
"Audible output comparison" for recorded output.

### Runs

Same runner, shim (`config-interactive.txt`) and private null sink as below,
English, profile restored from `profile-before.ini` before and after each run.
Inputs were at least 4 s apart, with a screenshot after each; event `filetime`
was matched to the logged input wall clock. The driver scripts are local and
ignored under
`analysis/raw/qa-harness/fm/menu-sounds/` (`python3 runs.py snd1`, `show.py`,
`sheet.py`; paths inside assume the scripts' own directory for schedules).

| Run id (`20261127T...`) | Coverage |
| --- | --- |
| `193454Z-1274507` | main menu children and returns, Options widgets, About, Quit |
| `193812Z-1277496` | picker, setup, vehicle and course selectors, exit box |
| `194134Z-1280795` | main menu hover and keys |
| `194548Z-1283878` | Drivers, name editor, Controls, delete box |
| `194857Z-1286338`, `195743Z-1292725` | exit boxes, multiplayer entry |
| `200048Z-1294963` | Enter, keys in picker, Options and About |
| `200324Z-1297060` | pointer over list, slider and static text |

## Commands

The runner was the unmodified `analysis/scripts/run-mcr03-wine.sh`. A private
runtime was started with `bwrap --unshare-net --dev /dev --tmpfs /run/user`
running `pipewire`, `pipewire-pulse` and `wireplumber`, then `pactl
load-module module-null-sink sink_name=mcr_null`, marked with
`.mcr-private-null-sink` and mode 700. Its path must stay short enough for the
Unix socket limit. Helper scripts, configs, recordings and traces are local and
ignored under `analysis/raw/qa-harness/fm/` (`start-private-audio.sh`,
`run.sh NAME CONFIG TIMEOUT`, `energy.py NAME`). With `$B` as that directory:

```sh
# parec --device=mcr_null.monitor --raw --rate=22050 --format=s16le --channels=2 > $B/NAME.raw
export MCR03_AUDIO_RUNTIME_DIR=$B/runtime MCR03_GAME_LANGUAGE=english \
  MCR03_CAPTURE_SCREEN=1
# Idle main menu (MCR03_TIMEOUT_SECONDS=190, CAPTURE_DELAY=186)
bash analysis/scripts/run-mcr03-wine.sh --qa-shim-config $B/config-interactive.txt \
  --qa-io-dir $B/io-idle --click-after 125 80 239 --click-after 155 80 392 /mnt/asphalt
# Menu, race, pause, cancel (TIMEOUT=200, CAPTURE_DELAY=196)
bash analysis/scripts/run-mcr03-wine.sh --qa-shim-config $B/config-interactive.txt \
  --qa-io-dir $B/io-menu --skip-trailer-after 25 \
  --click-after 56 82 110 --click-after 60 82 110 --click-after 66 82 398 \
  --click-after 72 530 410 --click-after 78 443 449 --click-after 86 530 373 \
  --click-after 89 530 373 --click-after 95 438 432 --click-after 102 443 449 \
  --win32-key-hold-after 118 Escape 200 --move-after 124 320 226 \
  --move-after 128 320 261 --move-after 132 320 295 --click-after 140 320 261 /mnt/asphalt
# Finish box (TIMEOUT=262, CAPTURE_DELAY=258; run
# 20261127T155835Z-1232676 used one click at 225 instead); config is the
# lap_c0_finish_full batch inputs plus the two trace keys
bash analysis/scripts/run-mcr03-wine.sh --qa-shim-config $B/config-finish.txt \
  --qa-io-dir $B/io-finish --click-after 76 82 110 --click-after 80 82 110 \
  --click-after 86 82 398 --click-after 94 530 410 --click-after 100 443 449 \
  --click-after 110 530 373 --click-after 113 530 373 --click-after 120 438 432 \
  --click-after 129 443 449 --click-after 238 402 298 \
  --click-after 240 402 298 /mnt/asphalt
```

`config-interactive.txt` holds `MODE=interactive`, `PAUSE_AT_START=0`,
`EXIT_ON_DONE=0` and the two trace keys. The trailer-skip key had no visible
effect under the shim; the intro was ended by a click. The disposable profile
was restored afterwards.

## Native counterpart

The native frontend has no menu music. It follows the per-interaction rules
above through `frontend_panel_slides_in`, `frontend_pointer_focus_sounds` and
`frontend_screen_is_silent`: ID 193 when a panel opens, ID 192 on a pointer
move to a control that is not focused and on key presses, ID 194 on releasing
the volume slider or buying in the garage, 195 on a garage sale, nothing in the
garage on hover or keys, nothing on Yes/No boxes or on closing a panel.
`SdlAudioBackend::suspend`/`resume` freeze race voices while the native pause
box is open; the finish box leaves them running. Gains follow the volume law
below (`include/mcr/audio/original_volume.hpp`).

The same routine, `0x447390`, animates the panel: eleven steps `i = 0..10` at
position `trunc(i * 0.1 * W)`, each darkening the strip `[previous, position)`
of rows `75..442` (`0x43f9a0`, mode 4) and drawing the panel's span list offset
by `position - W` (`0x4296c0`) before a flip (**observed** in the
instructions). `W` and the compared frames are in the
[animation note](FRONTEND-ANIMATION.md). The native `compose_frontend_slide_frame` follows it at an
**inferred** 60 Hz.

## Race pause, cancel and re-entry, recorded

`mcr_frontend_audio_compare.py original|native|analyze --race --volume 100`
drives Time Trial with an idle car: race, `Escape`, `Ok`, `Escape`,
`Cancel race`, re-entry, `Escape`, `Cancel race`. Both sides record the private
null sink (native through SDL's PulseAudio driver, because the disk driver
truncates its file when the race viewer reopens the device). Menu effects 192
and 193 measure gain 0.95..1.00 on both, so the two chains agree. Observed:

| Interval | Original | Native |
| --- | --- | --- |
| Race to first pause | sound, 17.0 s | sound, 13.4 s |
| Resume to second pause | sound, 10.8 s | sound, 7.2 s |
| Each of the three pause windows sampled, selector included | digital zero | digital zero |
| Re-entry to third pause | sound, 15.8 s | sound, 12.6 s |
| Race level (RMS), before the race voice law | -17.0..-18.5 dBFS | -33.3..-33.4 dBFS |
| Race level (RMS), with the race voice law | -18.5..-18.6 dBFS | -18.4..-18.6 dBFS |

So both stop while paused, resume on `Ok`, stay silent after `Cancel race` and
start again on re-entry. Durations differ because the original's `Escape`
helper sends about 3.7 s after its scheduled time. The earlier 15 dB difference
came from the native 0.10 mix trim and linear volume bytes (see
[race voice level](#race-voice-level)). The second native row is a new native
recording against the same original recording. Nothing was compared by ear.

## Volume law and slider

### Static (observed in the instructions)

- `FUN_004429e0` fills a 256-entry table: `table[i] =
  trunc(1000*log2(i/255))` for `i = 255..1` (`0x442a1d`..`0x442a69`, constants
  `0x45c3f0` = 2, `0x45d810` = 0.1, `0x45d808` = 1/255, `0x45d800` = 100,
  truncating conversion `0x451f30`) and `table[0] = -10000`. The master byte
  starts at 100 (`0x442a7c`); `FUN_004435d0` rejects values above 100. Entries
  are passed to `IDirectSoundBuffer::SetVolume` (hundredths of a decibel).
- Video soundtrack: index `master*255/100`, applied once (`0x443b50`..`0x443b86`).
- Queued effect: the request stores `master*255/100` (`0x443ea5`..`0x443ecc`)
  and the channel applies `stored*master/100` (`0x4431fd`..`0x443252`), so the
  master counts twice. At 50 this is -20.17 dB against -10.05 dB for the video.
- Options slider `0x42f`: range 100, initial value the master (`0x436bf6`..
  `0x436c0e`). On button release the dialog calls slot `+0x80` (`0x427920`,
  `0x436df0`: read slider, set master, queue 194) before it moves the slider to
  the release point (`0x42795b`, `0x427c80`, `0x4462d0`). `Done` sets and
  saves the slider value (`0x436cb0`); `Cancel` restores the master it opened
  with (`0x436d80`).

## Screens not traced at run time (static)

Read with `objdump` from the instructions only; no queue trace or recording.
Addresses are virtual.

- 192 is the dialog slot `+0xb0` (`0x4479f0`, which queues it unconditionally),
  called for a hover onto another enabled non-static control (`0x4278b3`) and
  for a key with a focused control (`0x427393`). Its silent replacements
  (`0x403080`, `0x4298f0`) are used by the Yes/No box class (`0x45c288`), one
  other class (`0x45cbf4`) and the garage-type classes (`0x45cd64`,
  `0x45ced0`, `0x45cfb0`, `0x45d140`, `0x45d8e0`).
- The classes loading `0x89` (`0x45c7a4`), `0x7A` (`0x45cb3c`), the car
  selector (`0x45c1c4`), `0x7C` (`0x45ca84`), `0x87` (`0x45c9cc`), `0x91`
  (`0x45c914`), `0x93` (`0x45c85c`) and the game menu (`0x45ccac`) keep
  `0x4479f0`: hover and keys sound there.
- Only the nine left-panel initializers set the 193 field (`0x4294b0`), so
  setup, selector and post-race screens appear without it.
- `0x91` Not qualified queues 196 in its slot `+0x5c` (`0x41d5f0`); `0x93` New
  league queues 197 (`0x41d830`). Slot `+0x8c` of both (`0x41d670`) stops that
  voice before closing. No queue call was found for `0x7C` or `0x87`.
  Inferred: slot `+0x5c` runs when the dialog opens and `+0x8c` is its button.
- The emblem is an ordinary enabled control: hover queues 192; its click
  handler (RVA `0x2ec3d`) queues nothing.
- Observed later ([below](#observed-stingers-emblem-hover-and-garage-requests)):
  192 on emblem hover, 196 and 197 on opening, 196 stopping on leave.
- Native: `frontend_screen_stinger` plays and stops 196/197, and the emblem
  hover now sounds 192. Fun options, course and car selectors and championship
  setup already followed the rules. `frontend-postrace-new-league` asserts the
  requests (diagnostic route); nothing was compared by ear or recording.

### Observed: stingers, emblem hover and garage requests

2026-11-29, pinned EXE/DAT, English, headless runner (`--drive` with the QA
shim traces and a private null sink), run `20261130T012122Z-774114`. Money,
race counter and standings were **state-injected** in process memory; local
traces are in `analysis/raw/obs-20261129/`.

- Hovering the Single Player emblem queued one 192 (call `0x447a0a`).
- Not qualified queued 196 (call `0x41d646`); New league queued 197 (call
  `0x41d863`). The shim logged both in its race file.
- Leaving Not qualified about 1.5 s after it opened cut the output to exact
  zero about 1.2 s after the sound began, well short of its 7.5 s. The stop on
  leaving New league was not measured (that dialog was left after the sound
  had ended).
- Garage: cell purchases, a weapon slot upgrade and further Jumpjet cell
  purchases queued 194; selling a weapon and the Jumpjets queued 195. The
  two-slot swap and a click on a full Jumpjet cell queued nothing.

## Audible output comparison

Tool: `analysis/scripts/mcr_frontend_audio_compare.py`. Original: the headless
runner with `MCR03_AUDIO_RUNTIME_DIR` (private PipeWire, null sink only, no
`/dev/snd`), monitor recorded at 48 kHz; a half-scale tone through the same
path returned gain 0.9999. Native: SDL `disk` audio driver under `xvfb-run`
(32-bit float, 48 kHz). Both were given the same input plan with the profile
volume byte at 100 and at 50. Gains are least-squares fits against DAT PCM
(linear resampling for native, windowed sinc for Wine).

### Observed

| Measure | Volume 100 | Volume 50 |
| --- | --- | --- |
| Intro (DAT 358) gain, original / native | 1.0015 / 1.0000 | 0.3141 / 0.3144 |
| 193 gain, original / native | 0.998 / 1.000 | 0.097 / 0.098 |
| 194 gain, original / native | 0.999 / 1.000 | 0.097 / 0.098 |
| 192 gain, original / native | 0.946 / 1.000 | 0.092 / 0.098 |
| After the second slider click (194, 192) | 0.0079, 0.0075 / 0.0081 | same |

- Both sides produced the same 12 effects in the same order:
  `193 192 192 192 192 193 192 194 192 192 194 192`.
- Right/left gain is 1.000 for every effect; the intro is within 1% on both
  channels. Correlation was at least 0.998 for the intro, 193 and 194.
- The first slider click (x=60) left the level unchanged; the second (x=130)
  made value 24 audible, the position of the first click.
- A click on a control gives 192 from the pointer motion, then 193: 230 ms
  apart in the original, 192 ms native, both at volume 100.
- Original queue-trace times and recorded onsets agree within 50 ms.
- The intro stayed aligned with its start within 0 ms (original) and 51 ms
  (native) over the 4.5 to 13 s heard.

Before this change native used a linear `volume/255` gain (at 50: effects and
intro 0.502, so effects were 14 dB too loud), moved the slider on button press
with a 0..255 rounding scale, and stayed silent when the pointer returned to a
control after the keyboard had moved the focus. All three are fixed, with
`test_original_volume_and_focus_sound_rules`.

### Inferred

- 192 is 299 samples long and mostly high frequency; its lower gain and
  correlation (0.959) in the original are attributed to Wine's resampler.
- The 2 to 8% differences at 0.008 are near 16-bit quantization.
- Truncation in the slider's 0..100 value rests on one point (24; rounding
  would give 25, and the measured level excludes it).

### Unverified

- A real DirectSound device (resampling, mixing, latency).
- Absolute input-to-sound latency and the delay between intro audio and video.
  Onsets between separate inputs differ by up to 0.7 s from host scheduling
  (1.7 s for the Win32 key helper) and are not a timing comparison.
- Slider drag, keyboard slider steps, release outside the slider, and the
  championship Options panel.
- Race audio was compared as recordings only for an idle car at volume 100
  (above).

### Race voice level

Static (observed in the instructions):

- The mixer update `0x444260` runs `0x444300` (which calls `0x4440d0` for each
  record) before channel assignment (`0x4444a0`) and `0x443170`.
- `0x4440d0` returns the record's volume byte unchanged when the record has no
  coordinates. With coordinates it returns `byte * master / 100` at a listener,
  `((R - d) * byte / R) * master / 100` within radius `R` (`0x38000`, stored at
  `0x42000a`) and 0 beyond it.
- The channel then indexes the table with `byte * master / 100` (`0x4431fd`,
  `0x4432de`, `0x4433d9`). No other scale was found on this path; pan is 0 in
  the traced records.
- Listeners are the positions of the drivers listed at coordinator `+0x41000`
  (`0x41f25c..0x41f316`). **Inferred:** these are the local players, so the own
  car's loops and barrier sound are unattenuated.
- A queued request stores `master * 255 / 100` (`0x443ea5`). The loops set
  their byte through `0x443fc0` (`0x40c4bb`, `0x40c7a5`), and the barrier sound
  sets `ftol((s * 0.9 + 0.1) * 255)` (`0x409db2..0x409dd5`), where `s` is the
  collision damage strength.

So at master 100 an unattenuated voice plays at `table[byte]`. This replaces the
earlier statement that loops take the master once: positional voices pass
through `master / 100` in both `0x4440d0` and the channel (not measured at
another volume).

Observed in the recordings of run `race-original-100`, least squares against the
DAT PCM:

| Source | Byte | Predicted gain | Original | Native before | Native now |
| --- | --- | --- | --- | --- | --- |
| Countdown 360 (no coordinates) | 255 | 1.000 | 0.993..1.007 | 0.098..0.100 | 0.996..1.001 |
| Engine 370 at idle, 13,913 Hz | 104 | 0.2257 | 0.2247 | not fitted | not fitted |

The idle engine alone predicts -18.5 dBFS RMS (observed -18.5); the previous
native law predicts -33.3 dBFS (observed -33.3). The byte and rate come from the
original loop trace.

Native: `original_race_voice_gain` in `include/mcr/audio/original_volume.hpp`,
`barrier_sound_level` in the vehicle state, no mix trim.

Not covered then: distance attenuation ([added later](#distance-fading-barrier-and-skid-2026-11-30)), recorded barrier, destruction, skid and hazard
levels, other volume settings in a race, and clipping of loud overlaps.

Reproduce (about 10 minutes; needs `/mnt/asphalt` and numpy):

```sh
S=analysis/scripts/mcr_frontend_audio_compare.py
python3 $S original --volume 100 --volume 50
xvfb-run -a python3 $S native --volume 100 --volume 50
python3 $S analyze --volume 100 --volume 50
```

Captures and `report.json` stay in `analysis/raw/qa-harness/fa/`. The runner
was not modified; the dedicated prefix's `AsphaltDuell.ini` is restored after
each run.

## Not established

- Behaviour on a real DirectSound device, and mixing of overlapping voices.
- Audio of DAT 359 and of the 196/197 screens; multiplayer, championship
  screens; the multiplayer pause template 101.
- Runtime clicks on `Start again`, `Ok` and `Yes`.
- Which resource sounds behind the finish box, and whether it would stop by
  itself in a longer wait.
- The race mix was separated only for countdown and idle engine; the absence of in-race music
  rests on the static looping-call-site inventory (the variable course-object id
  at `0x41171e` was not enumerated) and silence once channels are stopped.

## Scripted crash and destruction, recorded (2026-11-30)

Pinned EXE/DAT, English, volume 100, private null sink on both sides.
`mcr_frontend_audio_compare.py original|native|analyze --scripted NAME` drives
the QA scenario's tick inputs: the original through the batch shim, native live
with `MCR_QA_INPUT_PACED=1`. The batch original ran at roughly 70 ticks per
second, so recordings are mapped to ticks piecewise linearly through the
one-shot onsets. Native requests are the traced ones (same ticks).

**Observed**, least-squares gain against DAT PCM:

| Request (tick, resource) | Original | Native |
| --- | --- | --- |
| Destruction (36, 364) | 0.999 | 1.000 |
| Countdown and green (119, 239, 359) | 0.992..1.003 | 0.991..1.001 |
| Barrier (795, 368) | 0.825 | 0.903 (+0.8 dB) |
| Barrier (867, 368), correlation about 0.12 | 0.070 | 0.066 (unreliable) |

Mix RMS in 60-tick windows, native minus original:

- `audio_c0_destruction`: -0.5..+0.8 dB for ticks 0..420. The window 420..480
  gives -7.0 dB; it lies next to the respawn engine restart (478) where the
  original's time mapping is extrapolated (**inferred** cause).
- `audio_c0_crash`: -1.2..+2.4 dB over ticks 0..1020 (largest at the green
  signal window 360); the original skid loop plays from tick 753 to 972 and
  those windows differ by -1.2..+1.5 dB.

**Unverified:** the 0.8 dB of the first barrier hit is not attributed (the
original's queued volume byte was not traced; the native strength formula uses
an unverified `nominal_speed` mapping; Wine resampling is another candidate).
Later results for fading, skid and the barrier are in the next section. Nothing was compared by ear.

## Distance fading, barrier and skid (2026-11-30)

**Instructions.** `0x4440d0` returns `(R - d) * byte / R` times `master / 100`,
`R = 0x38000` (`0x42000a`), 0 beyond it. Source and listener (driver position,
`0x41f29d..0x41f2f0`) pass through `0x444690`/`0x4446f0`, set up at
`0x41ec54..0x41ec80`: `u = (x cos a + y sin a + 30) * 65536`,
`v = 0.6 * (x sin a - y cos a + 30) * 65536`, `a = -pi/4`, truncated.

Native now applies this to the positional one-shots (barrier, destruction, oil,
glue), updated every simulation step from the car's position
(`original_attenuated_level`, test `frontend-navigation`). Local car loops are at
distance 0. Computer or remote cars do not exist natively.

**Barrier 0.8 dB.** The source stays at the impact while the car moves away.
From the original telemetry and DAT 368, level 240 (read back from the earlier
native gain) predicts a fitted gain of 0.905 without fading and 0.858 with it at
the 58 ticks/s measured between the green signal and the hit, 0.815 at 120.
Measured:

| | Original | Native before | Native now (three runs) |
| --- | --- | --- | --- |
| Barrier (795, 368) | 0.825 | 0.903 (+0.8 dB) | 0.801, 0.809 (-0.26, -0.17 dB) |

(two distinct values read over the runs). **Inferred:** the rest follows the
different recording tempo (the batch original runs below 120 ticks/s); the
model alone does not close it (0.858 predicted against 0.825). The original
volume byte itself was not traced.

**Respawn window.** The destruction run's ticks 420..480 window gave -7.0 dB
before, then +0.2 and -2.1 dB in two further native recordings against the same
original capture. All other windows stayed within 0.8 dB. The window lies past
the last timing anchor (tick 359), so its value depends on the extrapolated
mapping (**inferred**).

**Skid loop.** Isolated at the request level on `audio_c0_crash`: the original
loop trace (`audio_loops.txt`, id 365, record flags bit 0 clear) and the native
`MCR_AUDIO_LOOP_LOG` are active on the same 166 ticks (753..972 with gaps) with
the same volume byte on all 166, at 22,050 Hz. The recorded skid was not
separated from the mix.

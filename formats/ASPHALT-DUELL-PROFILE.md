---
title: "Asphalt Duell profile file and best-time table"
summary: "Layout of the 0x1a54-byte AsphaltDuell.ini profile buffer: options header, record holders and best times, driver records, bindings and saved championship, and the record update rule."
category: specification
status: current
tags:
  - format
  - profile
  - hud
  - time-trial
---

# Asphalt Duell profile file and best-time table

## Scope and evidence

This specification covers the persisted profile buffer loaded by
`FUN_0044fdf0` (RVA `0x4fdf0`) from
`%WindowsDirectory%\AsphaltDuell.ini`. The file is exactly `0x1a54` bytes and
the dword at `+0x1a50` must equal `2`; otherwise the loader rebuilds the
default buffer. The native decoder is
`mcr::formats::parse_asphalt_duell_profile`
(`include/mcr/formats/asphalt_duell_profile.hpp`).

Observed against the hash-pinned executable
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and the
ignored local prefix profile
`analysis/raw/wine-mcr03/drive_c/windows/AsphaltDuell.ini`
(SHA-256 recorded in the HUD evidence note).

## Buffer layout

| Offset | Size | Contents |
| --- | --- | --- |
| `0x0000` | `4` | Anti-aliasing radio group `0..2` (Options dialog `0xdb`, `0x436b60`/`0x436c20`); default `1`. |
| `0x0004` | `4` | Alpha-shadow checkbox: checked when the value is not `1`; default `1`. |
| `0x0008` | `1` | Default `1`. **Static**: read at `0x43ca3a`, `0x43ccbf`, `0x43d046`, where a nonzero value zeroes a destination row before drawing; no UI writer was found; purpose **unverified**. Native preserves it. |
| `0x0009` | `1` | Language byte, overwritten from the `/s:` launch argument (`0x44ff96..0x44ffc4`). |
| `0x000a` | `1` | Sound volume `0..100` (`0x436cc6`); default `100`. |
| `0x000b` | `4` | Four signed driver slots, `-1` for none: local players 1..4 of Multiplayer, the first also the single-player pilot (**observed**; written at VA `0x430b6c..0x430bae` and `0x4429a7`, [local players](../analysis/evidence/FRONTEND-LOCAL-PLAYERS.md)). Deleting a driver does not adjust them in `0x40200` (**static**). |
| `0x000f` | `1` | Not written by the default builder and no access was found (a search of the instructions after calls to the buffer getter, not proof); `0` in observed files; **inferred** padding. Native preserves it. |
| `0x0010` | `0x280` | Forty 16-byte record-holder names, one per course ID (only 35 courses exist). |
| `0x0290` | `0xa0` | Forty signed tick entries; course `N` is entry `160 + N` of the 200-dword table at `0x10`. Default `-1`. |
| `0x0330` | `0x1720` | Eight `0x2e4`-byte driver records. |
| `0x1a50` | `4` | Version dword, required to be `2`. |

## Driver records

| Record offset | Contents |
| --- | --- |
| `0x00` | NUL-terminated name, `0x11` bytes. An empty name marks the end of the list. |
| `0x11` | Nine 12-byte bindings `{4, DirectInput scan code, 1}`. A new record holds right, up, left, down, left Ctrl, left Shift, Caps Lock, Space, left Alt (`0xcd c8 cb d0 1d 2a 3a 39 38`). The constant `4` is **inferred** to select the keyboard. |
| `0x7d` | Driver emblem and car paint `0..12`; `0xff` (new record, `0x44030d`) means never chosen and loads as `8`. Written after a setup is confirmed ([emblem evidence](../analysis/evidence/FRONTEND-EMBLEM.md)). |
| `0x7e` | League of the saved championship, `1..7`; `0` means none (see below). |
| `0x7f..0x2e3` | Saved championship. |

Adding a driver takes the first empty record (`FUN_004402b0`) and the file is
rewritten when the record is saved (`0x440350`). Deleting zeroes the record and
moves later records down (`0x440200`, `0x440230`). The vacated record is zero in
every byte, `+0x7d` included, while a never-used record keeps `0xff` there
(**static** and **observed**, see below).

## Saved championship

One per driver record. Evidence: [load-championship note](../analysis/evidence/FRONTEND-LOAD-CHAMPIONSHIP.md).
The writer is RVA `0x1c130`, the reader RVA `0x1c220`; they copy the same
fields of the eight championship participants. Participant 0 is the human
driver. All values are little-endian.

| Record offset | Type | Contents |
| --- | --- | --- |
| `0x7e` | u8 | League `1..7` (`League B`..`League H`; the string of 7 is `Moon`). `0`: no save. |
| `0x7f` | u8 | Difficulty `0` Easy, `1` Medium, `2` Hard. |
| `0x80` | u32 | Cursor into the computer driver names, incremented per new opponent and wrapped before use at 64. |
| `0x84` | i32[8] | Money per participant. |
| `0xa4` | i32[8] | Computer driver name index; `-1` for the human. |
| `0xc4` | 8 x `0x40` | Car block per participant. |
| `0x2c4` | i32[8] | Start-slot index per participant, a permutation of `0..7` in the observed saves (**static** use). |

Car block, as sixteen i32 words:

| Word | Contents |
| --- | --- |
| 0 | Car model `0..7`. |
| 1 | Emblem and paint `0..12`. |
| 2 | Armor level. |
| 3 | Special slot: `-1` empty, `0` Ram-Booster, `1` Active armor. |
| 4 | Tire level. |
| 5 | Motor level. |
| 6..11 | Front mounts 1..3 as `{id, level}`. |
| 12..13 | Rear item `{id, level}`. |
| 14..15 | Extra `{id, level}`: id `0` Jumpjets, `1` Nitro. |

An empty `{id, level}` slot is `{-1, 0}`. Weapon ids are not list positions:
list cells `0..8` hold ids `4, 0, 3, 2, 8, 6, 5, 1, 7`. Rear item ids equal
their cells.

The race number, points and car damage are not stored. Native decodes every
field and refuses the whole save when one is out of range. This is a native
choice. The original tests only byte `0x7e`. The ranges used are league `<= 7`,
difficulty `<= 2`, cursor `<= 64`, money `>= 0`, name index `-1..63`, start slot
`0..7`, levels `0..5` and the IDs above, with one exception.

After loading a promotion the original can rebuild a CPU's rear purchase
queue from a lower counter than its installed level. For CPU rows 1–7
with a nonnegative name index, the maximum stored rear level by item ID
0–4 is **9, 6, 6, 9, 5** respectively. The count still occupies a single
32-bit word. The [restore observations](../analysis/evidence/MCR-15-RESTORE.md#rear-levels-after-a-restore)
and [prepared purchase tests](../analysis/evidence/MCR-15-ROSTER.md#prepared-shopping-comparison)
cover these bounds. Human rows keep the five-level limit.

## Record update

At `0x422530..0x422689` the finished time replaces the course entry when it is
smaller than the entry, or the entry is zero or negative. The holder field is
zeroed and receives sixteen bytes of the driver name. The two outcomes select
strings `0x7f` and `0x81`.

The in-memory base is `DAT_0046f1f8` (`FUN_0044ed20`). The table getter
`FUN_0044ed30` returns `DAT_0046f208`, i.e. base `+0x10`; the record getter
`FUN_0044ed40` returns `DAT_0046f528 + index * 0x2e4`, i.e. base `+0x330`.
The tick table therefore starts at file offset `0x10`, **not** at offset 0.
This was confirmed by `hud_dump.txt` from the retained `hud-valid-start` run:
`hud+0x368 = 0x00000f87 = 3975` centiseconds and
`hud+0x36c = 0`, while the local file's entry 160 at `0x10 + 160*4 = 0x290`
is `4770` ticks.

## Best-time lookup

`FUN_0041ac40` builds the race descriptor selector as
`10 * [owner+0x3054] + [owner+0x3058]`, where `+0x3054` is the league row and
`+0x3058` the stage slot. `FUN_00422290` copies that value to
`[coord+0x414b4]`, and `FUN_0043bc50` stores it at `hud+0x36c` and resolves
the tick entry with:

```text
tick_index = (selector / 10 + 0x20) * 5 + selector % 10
```

Division truncates toward zero. The ordinary selector table maps league row
`0..6` and stage slot `0..4` to course IDs `row * 5 + slot`, so course ID
`N` (`0..34`) uses selector `10 * (N / 5) + N % 5` and tick index
`160 + N`. For example:

| Course ID | Selector | Tick index |
| --- | --- | --- |
| 0 (A1) | 0 | 160 |
| 4 (A5) | 4 | 164 |
| 5 (B1) | 10 | 165 |
| 34 (G5) | 64 | 194 |

The two HUD fields are distinct: `hud+0x36c` holds the raw selector
(`0` for A1), while the lookup index is `160 + course_id`.

`FUN_0043bc50` rejects negative entries and writes
`hud+0x368 = entry * 100 / 120` (integer division, 120 ticks per second).
Entry `4770` therefore renders as `3975` centiseconds (`00:39:75`). A negative
entry means "no record"; `0` is a valid zero-length record in the original
check.

## Observed frontend write delta

In English run `20261126T213413Z-549041`, the disposable profile was copied
from `analysis/raw/frontend-profiles/player-after-configuration.ini`
(SHA-256 `b2b23e0e5b11316a9d55a5898b064d873144a6f7981799dd5b0a336b943ce49d`).
Opening `New Driver`, accepting the default name `Player`, and choosing
configuration `Cancel` returned to Drivers with a second Player row selected.
The resulting profile SHA-256 was
`ff2e5548d684652a3674c0885b7fc637c0f704d8c6f833fc0ec63bf5bb4cf795`.
Compared with the fixture, the first byte difference is header offset `0x09`;
the new record begins at `0x614` (`0x330 + 0x2e4`) and contains ASCII
`Player` at its first six bytes. Further bytes change through `0x68d` and
include default-control data, but their field layout and semantics have not
been recovered. This observation identifies a write path and a record
location; it is not a decoder for the record.

Follow-up English run `20261126T214230Z-553655` typed `X`, accepted
`Configuration for PlayerX`, and observed a selected `PlayerX` row in Drivers.
The resulting profile (SHA-256
`c6380cb1acc882881d8e836f0b9d95d79b569a4443e82cd8c3fe955a4a65825b`)
contains ASCII `PlayerX` at the same record offset `0x614`. The name therefore
occupies that record's beginning for at least this seven-byte example; the
record's remaining layout is unresolved.

## Native-written file loaded by the original

**Observed** 2026-11-29, headless Wine, pinned EXE/DAT. The native frontend
(scenario `frontend-profile-write`) started without a file, created `alpha`,
`bravo` and `charlie`, rebound three keys of `alpha` and three of `charlie`,
deleted `bravo`, set Excellent graphics, the shadow box and volume 0, chose an
emblem for `charlie` and set a course 0 record (SHA-256 of the file
`d3510728cf53e662da2e48f5f428d55118b40fef6e40fb5b8cdcb9cdb2767a58`).

- The original showed both drivers with `charlie` selected, the rebound keys,
  the three options, the emblem and the record `charlie` `00:26:91`.
- After the setup, vehicle and course screens the original had rewritten the
  file (modification time changed) with **no differing byte**.
- Deleting `alpha` in the original then left a record area equal to moving
  `charlie` down and zeroing the vacated record. Header byte `+0xb` stayed `1`,
  now an empty record. Native then stored `0`; it now keeps the index as the
  original does (profile tests). What the picker shows
  then was observed later ([below](#stored-pilot-on-an-empty-record)).
- One native error was corrected: native had written `0xff` at `+0x7d` of the
  vacated record.

The previous prefix profile was restored afterwards. This run did not exercise a promotion save.

## Native implementation

- `mcr::formats::parse_asphalt_duell_profile` validates the `0x1a54` size and
  version `2`, then copies the 200 signed entries.
- `asphalt_duell_profile_tick_index(selector)` reproduces the original
  formula, including C++ truncation toward zero.
- `asphalt_duell_profile_course_selector(course_id)` and
  `asphalt_duell_profile_course_tick(profile, course_id)` expose the
  league/stage mapping for course IDs `0..34`.
- `asphalt_duell_profile_best_centis(profile, course_id)` returns
  `std::nullopt` for negative entries and otherwise `entry * 100 / 120`.
- `mcr_race_viewer --profile <AsphaltDuell.ini>` loads the table and derives
  the best time for the selected `--course`; an explicit
  `--best-time-centis` overrides it.

The local A1 record was verified end-to-end: a native frame rendered with
`--profile` is byte-identical to one rendered with `--best-time-centis 3975`.
A synthetic profile with distinct entries at indices 160..194 was also
verified for courses 0, 4, 5 and 34; each profile-derived 640x480 frame is
byte-identical to the frame rendered with the expected explicit centisecond
value (1000, 1400, 1500 and 4400).

`mcr::formats::AsphaltDuellSaveFile` is the read-modify-write view used for
persistence. `has_championship`, `championship`, `set_championship` and `erase_championship` cover
the saved championship. It rebuilds the default buffer of `FUN_0044fdf0`, edits the fields
above and preserves every other byte. For each captured one-driver profile,
default records plus one added driver of the same name reproduce the whole
driver area (`0x330..0x1a53`) exactly, except byte `0x7d` where the capture had
completed a Time Trial setup.

## Limitations

- Header bytes `+0x8` and `+0xf` are preserved but not interpreted. The
  [snapshot encoder](../analysis/evidence/MCR-15-SETUP.md#save-adapter) validates the entire
  record before changing it. Automatic writes at promotion remain open.
- The mapping from the five non-direction bindings to named controls has not
  been verified against the original's control dispatch.
- The name editor keeps at most 16 characters, and only while the name is
  narrower than 120 pixels in the system font
  ([investigation](../analysis/evidence/FRONTEND-INVESTIGATION.md)); names are
  code page 1252 bytes ([below](#empty-and-non-ascii-names)).
- Only one populated course entry (A1) exists as captured asset evidence; the
  course-to-entry formula is derived from the pinned instructions.

## Stored pilot on an empty record

**Observed** 2026-11-30 (run `20261130T035535Z-967027`, same pinned EXE/DAT).
The original loaded a file written by native after deleting the driver before
the pilot (SHA-256
`3ed4a8a5421aed32da8f8407b3f0f20a7a04b66fe040f21d92772f3c99973940`; header
byte `+0xb` is `1`, an empty record; scenario `frontend-profile-empty-pilot`).
The picker highlighted that `<Empty>` row; `Ok` and `Enter` did nothing; other
empty rows could be highlighted and `Ok` still did nothing. Native used to fall
back to the first driver and now keeps the empty highlight. Its three picker
frames differ from the original in 194, 172 and 148 pixels, all inside the
pointer. This replaces the "unverified" fallback above.

**Observed** in the same run: `F1`, `F5`, `F10` and `F12` pressed during a
binding capture are ignored and the next letter binds. Native ignores `F1`..`F12`
(the other eight are inferred; scenario `frontend-binding-function-key`).

## Empty and non-ASCII names

**Static**: the name editor's `OK` (`0x4404e0`) saves the record without
testing the name (`0x440350`); `WM_CHAR` (`0x4290c0`) accepts bytes
`0x20..0xFF`.

**Observed** 2026-11-30 (run `20261130T051143Z-1052649`, same pinned EXE/DAT,
headless, no profile at start; the prefix profile was restored):

| Action | Original |
| --- | --- |
| First run, empty name, `Done!` | Configuration titled `Configuration for ` with all nine bindings `n/a`. |
| `Ok` there | Drivers list, all empty, under `Please create your first driver!`; `Ok` reopens the editor with `Player`. The record is all zero (`+0x7d` too); the four player slots stay `-1`. |
| `New Driver` with one driver, empty name, `Done!`, `Ok` | Same `n/a` configuration; back on Drivers with one driver; the second record is all zero. |
| Characters U+00E9, U+00DF, U+00FC, U+00C7, U+20AC, U+00FF, U+4E2D (Unicode `SendInput`) | Stored `e9 df fc c7 80 ff 3f` and shown in the editor, title and list (the byte `0x80` shows as a blank). |

Native: an empty name opens the `n/a` configuration, keeps no driver and zeroes
the first unused record; typed UTF-8 is converted to code page 1252 with `?`
for other characters; the title no longer falls back to another driver. Tests:
profile and navigation tests; scenarios `frontend-profile-empty-name` and
`frontend-profile-ansi-name`.

Compared at 8 levels of luminance: the two `n/a` configurations differ in 187
and 160 pixels (pointer), the stored non-ASCII name list in 180 (pointer; the
glyph rows are identical). The first-driver box after the empty first run previously differed on the
`Done!` button behind it: the original retains the button focus. On
2026-12-02 the native underlying focus was corrected. Comparing original
`b2.png` from the run above with the release scenario capture
`frontend-profile-empty-name/20261202T113453.103260Z/prompt_again.bmp`,
pixels over eight levels fell from 2,668 to 171; all 171 lie inside
`(96,409)-(115,430)`, the original pointer. Native QA captures omit the
pointer by default, while live presentation draws it. The scenario now checks
that the button region matches the startup prompt, preventing a focus
regression without proprietary assets. The final Drivers frame was not
compared (the native scenario stores a different first driver).

**Observed 2026-12-02:** on the first-run `n/a` configuration, unchanged
`Cancel` returns to the first-driver prompt. Reopening the editor and the
empty configuration retains the previous `Cancel` focus. `Default` fills
the bindings; `Cancel` then opens `Cancel changes?`, whose `Yes` returns
to the first-driver prompt with `Done!` focused underneath. Native focus
restoration was corrected for both returns. The 21 named checkpoints in
`frontend-empty-bindings-cancel-default` match the original within eight
color levels outside a 64×64 pointer area. Original:
`analysis/raw/runtime-traces/mcr03/followup/20261202T115759Z-3585833/`;
native:
`analysis/raw/qa-harness/frontend-scenarios/frontend-empty-bindings-cancel-default/20261202T115509.640595Z/`.
The original runner returned Wine status 1 after the driver's bounded
`wineserver -k` quit; the complete input log and screenshot sequence were
validated, but this is not evidence of a normal original-game exit.

On 2026-12-02, `Escape` from the unchanged empty-name configuration also
returned to the first-driver prompt. All 10 checkpoints of
`frontend-empty-bindings-escape` matched outside the 64×64 pointer area at
an eight-level threshold. Original run
`analysis/raw/runtime-traces/mcr03/followup/20261202T121435Z-3600501/`,
native run
`analysis/raw/qa-harness/frontend-scenarios/frontend-empty-bindings-escape/20261202T121617.206885Z/`.
The original runner reported Wine status 1 after the driver's bounded forced
quit; the input log and captures passed the walker checks, but normal
application exit was not established by this run.

An earlier attempt used X11 spelling `BackSpace` with a case-sensitive
Win32 helper that expects `Backspace`; its screenshots after that input are
not evidence of the empty-name path. The walker now translates key names and
rejects missing or failed input logs. Typing non-ASCII through a real
keyboard layout on either side remains unverified.

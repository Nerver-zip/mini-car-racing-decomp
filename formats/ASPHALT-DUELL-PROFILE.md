---
title: "Asphalt Duell profile file and best-time table"
summary: "Layout of the 0x1a54-byte AsphaltDuell.ini profile buffer, the 200-entry signed tick table at +0x10, the course-to-tick-index mapping, and the centisecond conversion used by the Time Trial HUD."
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
| `0x0000` | `0x10` | Four header dwords. The local file holds `1, 2, 589825, 16777215`; their meanings are **unverified**. |
| `0x0010` | `0x320` | 200 signed 32-bit tick entries (the best-time table). |
| `0x0330` | `0x1720` | Eight `0x2e4`-byte profile records. |
| `0x1a50` | `4` | Version dword, required to be `2`. |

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
record's remaining layout and name-length limits are unresolved.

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

## Limitations

- The four header dwords are retained but their meanings are unverified.
- Profile writes and the eight record payloads are not reconstructed; the
  native path only reads the tick table. The observed original write delta
  above does not establish the full record layout or update rules.
- Only the local profile's A1 entry (`160 = 4770`) exists as asset evidence;
  the course-to-index formula is derived from the pinned instructions and the
  selector table, not from 35 populated save records.

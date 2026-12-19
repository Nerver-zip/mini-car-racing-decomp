---
title: "Launcher, installation and updates"
summary: "What the desktop launcher does, where files live and who owns them, how each failure recovers, and how to uninstall."
category: guide
status: current
tags:
  - launcher
  - packaging
  - troubleshooting
---

# Launcher, installation and updates

Design reasons: [ADR-0004](decisions/0004-LAUNCHER.md). Making a release:
[RELEASING.md](RELEASING.md). File formats:
[packages](../formats/LAUNCHER-PACKAGES.md), [feed](../formats/LAUNCHER-FEED.md).

## For players

1. Download the setup program from the
   [latest release](https://github.com/Nerver-zip/mini-car-racing-decomp/releases/latest).
   On Windows run
   `MiniCarRacing-Setup-VERSION-windows-x86_64.exe`. On Linux unpack the
   `.tar.gz` and run the program inside.
2. Show where your Asphalt Duell files are. Any of these works:
   - the disc: insert it, and setup finds it;
   - an ISO image of the disc: press *Choose ISO image...* and pick the `.iso`
     file. Do not mount or unpack it;
   - a folder that holds `datfile.dat` and `AsphaltDuell.exe`: press *Choose
     folder...*.

   Both files are read, checked and copied. The source is never changed, and
   nothing on it is run.
3. Choose where to install. No administrator rights are needed. The default is
   `%LOCALAPPDATA%\Programs\Mini Car Racing` or `~/Games/Mini Car Racing`. A
   folder that already has other files gets a `Mini Car Racing` folder inside.
4. Press Play.

Once *Ready to race* appears, the disc can be ejected, and an image or
temporary copy of it moved or deleted. The game uses only its own copy in
`data/original` inside the installation. Keep that folder: deleting it means
importing from the disc or image again.

Windows may warn that the program is from an unknown publisher, because the
project has no code-signing certificate. Compare the published SHA-256 first.

A newer setup program updates an existing installation. It finds the copy in
`data/original`, checks it and does not ask for the disc again. It asks only
when that copy is damaged, or for another folder.

Coming from the portable MCR-18 package: choose that package's folder as the
source, since it holds both files under `data`. Drivers, records and
Championship saves are in the per-user folder, which both use, so they appear
at once. The old folder is left alone and can be deleted afterwards.

## Where things are

| Place | Contents | Owner |
| --- | --- | --- |
| `MiniCarRacing[.exe]` | Start program; shortcuts point here | application |
| `game/VERSION/`, `launcher/VERSION/` | Side-by-side versions, each with its `manifest.json` | application, replaceable |
| `packages/` | The exact package of each installed version, for repair without internet | application, replaceable |
| `data/original/` | The verified copy of the player's two files | **player's data**; only an import writes it |
| `installation.json`, `.bak` | Which version is active, previous or on trial | application |
| `trust.json` | Newest feed seen per channel, rotated keys | application |
| `staging/work-*`, `downloads/` | Unfinished work; disposable | application |
| `locks/` | Empty files that running programs lock | application |

Per user, in `%APPDATA%\mini-car-racing` or
`$XDG_DATA_HOME/mini-car-racing` (`~/.local/share/mini-car-racing`):

| File | Contents |
| --- | --- |
| `AsphaltDuell.ini` | Drivers, bindings, records, Championship saves. Only the game writes it |
| `AsphaltDuell.ini.schema` | Present only when a newer save layout is in use |
| `backups/` | Copies of the profile from before each version change; the newest ten |
| `display.cfg`, `display-last-good.cfg` | Picture settings |
| `launcher.json` | Launcher preferences and known installations |
| `cache/` | Fonts taken from the imported executable; rebuilt when missing |
| `logs/` | Local diagnostics without personal folder names |

## Picture settings

The launcher, `display.cfg` and the command line share one definition
(`include/mcr/app/display_settings.hpp`). A command-line option applies to that
run and wins over the file; the file wins over the defaults.

| Option | Values | Default |
| --- | --- | --- |
| `--monitor` | position from 0, or name | main monitor |
| `--display-mode` | `windowed`, `borderless` | `windowed` |
| `--resolution` | `WIDTHxHEIGHT` in pixels, 4:3 | 640x480 desktop points |
| `--scaling` | `fit`, `integer` | `fit` |
| `--filter` | `nearest`, `linear` | `nearest` |

The game always composes 640x480 and scales that once. Borderless keeps the
desktop's resolution. On 1920x1080, `fit` shows 1440x1080 at (240, 0) and
`integer` shows 1280x960 at (320, 60). Clicks in the bars are ignored. A
monitor that is gone, a window that does not fit and a mode that fails each
fall back to something visible and say so. A damaged `display.cfg` is reset.
When a start shows no picture, the launcher offers the last settings that did.

## Keyboard and controller

Everything works without a mouse. Arrow keys or the directional pad move the
focus, also between the tabs and the page; Tab goes through all controls. Enter,
Space or the lower face button presses.

## Updates

The launcher asks the feed once when it opens, unless turned off, and on
request. It shows version, date, size and notes. *Update now* downloads,
verifies, unpacks beside the running version, runs the new program once with
`--build-info`, backs up the profile and only then switches. *Later* hides the
offer until the next start. The stable channel is the default.

When an update has both parts, the launcher goes first: it switches, restarts
itself, and the new launcher then switches the game. If the new launcher fails
to open, the start program returns to the old one and the game stays as it was.

A launcher that was killed in the middle continues at the next start: the old
version stays selected until the new one is complete, and a verified download
is not fetched twice.

A running game holds a shared lock, also when started directly. Switching,
removing and repairing wait for it, so an online race is never disturbed.

A new version is on trial until its first picture. If it crashes before that,
or two starts in a row end without one (a power failure counts), the previous
version is selected again and the failed one is not offered any more. Cancelling a
slow start does not count. A crash after the first picture is reported but
keeps the version; *Versions* goes back by hand, also offline.

An older game refuses to open a profile with a newer `.schema`, and the launcher
refuses the switch first. Restoring an older backup makes the older version
usable; the saves it replaces are backed up before.

## Racing with friends

*Versions* shows the rules, protocol and arithmetic fingerprint of the selected
game. Both computers need the same three. Select the same version on both
first. Different processors can still give different fingerprints; the game then
refuses the race, because the two simulations would drift apart. The launcher
only displays this. The game's own handshake decides.

## When something is wrong

| What you see | What it means | What to do |
| --- | --- | --- |
| *Where did it go?* | The installation's drive or folder is missing | Connect it and try again, or show the new place |
| *Almost there* | Setup was interrupted | Run the setup program again with the same folder |
| *Repair it first* | A program file is missing or changed | *Repair now*; works offline |
| Game data needs repair | The copy of the originals is damaged | Repair, then insert the disc, or choose its image or the folder |
| *Not an ISO disc image* | The file is something else, or a BIN/CUE, NRG or MDF image | Choose the `.iso` file, the disc or the folder |
| *This disc image is incomplete* | The file ends before the two game files do | Copy it again, or make a new one from the disc |
| *This kind of disc image cannot be read here* | An unusual layout, for example without Joliet names | Open the image with the system, then choose the disc that appears |
| *No file chooser* | The Linux desktop has neither a portal nor Zenity | Type the path of the image or folder |
| A version does not work on this computer | Its first start failed | Nothing; the previous version is already selected |
| Updates: offline | The feed could not be reached | Play on |
| Update information out of date | The signed feed expired | Play on; the publisher must renew it |
| *Already open but does not answer* | Another launcher hangs | End it in the task manager, then start again |
| The launcher never opens | | Start `game/VERSION/mini-car-racing` directly, or run the setup program again with the same folder |

*Repair > Check everything* compares every file. Repair replaces program files
from `packages/`, downloads a package that is itself damaged, and asks for the
disc or its image only when the stored originals are damaged. It never writes
the profile.

To uninstall, turn off *Settings > Show in the applications menu*, then delete
the installation folder. Delete the per-user folder too only if the saves
should go.

## For developers

| Part | Where |
| --- | --- |
| Decisions, portable and headless | `src/launcher/*.cpp`, `include/mcr/launcher/` |
| Interface | `src/launcher/ui/`; draws `Model`, decides nothing |
| Start and setup program | `src/launcher/bootstrap.cpp` |
| Disc images | `src/launcher/iso9660.cpp` (portable, reads through `mcr::ByteReader`); `src/launcher/originals.cpp` picks the files |
| Files, locks, processes, menu entries | `src/platform/`; `file_reader_posix.cpp` and `file_reader_windows.cpp` read parts of a file |
| Producer tool | `tools/release.cpp` |
| Build rules | `cmake/Launcher.cmake` |
| Tests | `tests/launcher/` (`ctest -R launcher`) |

`MCR_UI_TRACE=FILE` makes the launcher write its visible controls and their
rectangles, which `analysis/qa_harness/launcher_desktop.py` uses to press them
on a private display. `MCR_NO_DIALOG=1` keeps the start program from opening a
message box. `mini-car-racing --check-data` opens every resource the game takes
from the player's files and prints where each came from.

Known limits: no screen-reader support (see ADR-0004); the interface is English
only; one launcher window per user.

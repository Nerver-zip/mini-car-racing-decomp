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

If you played the portable MCR-18 package, choose that package's folder as
the source. It holds both files under `data`. Your drivers, records and
Championship saves appear in **Classic** because it uses the same per-user
folder. Setup leaves the old package alone.

### More than one installation

Each folder is an installation of its own, and all of them use the same drivers
and settings of the user. They also share one entry in the applications menu, which
opens one of them.

| Where | Switched on | Switched off |
| --- | --- | --- |
| Setup, *Add to the applications menu* | The entry opens the new installation. If it opened another one, setup names it first | Nothing is added. The entry of another installation stays |
| *Settings > Show in the applications menu* | The entry opens the installation in use | Only the entry of the installation in use is removed |

An entry whose installation no longer exists counts as nobody's and is replaced
without a question. On Linux the launcher renews the icon of its own entry when an
update has removed the version that held it.

## Where things are

| Place | Contents | Owner |
| --- | --- | --- |
| `MiniCarRacing[.exe]` | Start program; shortcuts point here | application |
| `game/VERSION/`, `launcher/VERSION/` | Side-by-side versions, each with its `manifest.json` | application, replaceable |
| `assets/NAME/VERSION/` | [Pictures and other files](../formats/ASSET-PACKAGES.md) that a feature of the game reads, with versions of their own | application, replaceable |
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
| `AsphaltDuell.ini` | Classic drivers, key bindings, records and Championship saves |
| `AsphaltDuell.ini.schema` | Optional Classic save layout marker |
| `backups/` | The ten most recent Classic backups |
| `enhanced/AsphaltDuell.ini` | Separate Enhanced drivers, records and Championship saves (unused while Enhanced shares Classic progress) |
| `enhanced/AsphaltDuell.ini.schema` | Optional Enhanced save layout marker |
| `enhanced/backups/` | The ten most recent Enhanced backups, with their [World Tours](WORLD-TOUR.md) and [statistics](DRIVER-STATISTICS.md) |
| `display.cfg`, `display-last-good.cfg` | Picture settings |
| `launcher.json` | Launcher preferences and known installations |
| `enhancements.json` | Classic or Enhanced selection, the Enhanced save choice (`"progress"`) and enhancement choices |
| `enhanced-art/` | [Artwork made on this computer](GRAPHICS.md#files); can be removed and made again |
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
| `--resolution` | `WIDTHxHEIGHT` in pixels | 640x480 desktop points |
| `--scaling` | `fit`, `integer` | `fit` |
| `--filter` | `nearest`, `linear` | `nearest` |

Classic always composes 640x480 and scales that once. Enhanced can draw at the
size of the output and fill a wide one; see [the graphics guide](GRAPHICS.md). Borderless keeps the
desktop's resolution. On 1920x1080, Classic's `fit` shows 1440x1080 at (240, 0) and
`integer` shows 1280x960 at (320, 60). Clicks in the bars are ignored. A
monitor that is gone, a window that does not fit and a mode that fails each
fall back to something visible and say so. A damaged `display.cfg` is reset.
When a start shows no picture, the launcher offers the last settings that did.

## Keyboard and controller

Use the arrow keys or directional pad to move between the tabs and page
controls. Tab moves through all controls. Press Enter, Space or the bottom
face button to select an item.

Launcher navigation works in either experience. For controller input in
the game, choose **Experience > Enhanced** and turn on **Gamepad support**.
See [controller setup](ENHANCED.md) for bindings, calibration and vibration.

## Updates

The launcher asks the feed once when it opens, unless turned off, and on
request. It shows version, date and size. Release notes are read on GitHub: *What's
new* opens the release page of the offer in the system browser, and **Versions** keeps a
*Release notes* button for every version in the list, also the one in use, and for extra
content. The feed names and signs these pages (`notes_url`, `https` only; see
[RELEASING.md](RELEASING.md#every-release) for how the notes are made); the launcher
downloads nothing for them. *All release notes* opens the list of releases, also
without a feed. *Update now* downloads,
verifies, unpacks beside the running version, runs the new program once with
`--build-info` and backs up both existing profiles before switching the game.
*Later* hides the offer until the next start. The stable channel is the default.

When an update has both parts, the launcher switches and restarts first.
The game switches after the new launcher shows its first window. Setup
also waits for that window when the new game requires the new launcher.
If the new launcher fails to open, the start program returns to the old
one and the game stays as it was. **Versions** shows the minimum launcher
needed to use a downloaded game. Keep playing the current version or
run a newer setup program to meet that requirement.

Some features have a download of their own, such as the pictures of the
[World Tour](WORLD-TOUR.md), listed as *Championship Tour*. The launcher offers them as updates, also
without a new game, and lists the installed ones under **Versions > Extra content**.
Older ones are replaced, so close the game first. Without them the game runs and only
that feature is missing. The setup program already contains them.

Large extras come only when you ask for them. The 21 tracks of [Off the Road](EXPERIMENTAL-LEAGUE.md) have
a **Download** button beside their switch under **Experience**, and their pictures in high definition
have one under **Experience > Graphics and artwork**. The button names the size. Once they are there, newer versions come
with the updates. **Remove** is under **Versions > Extra content**.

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

The launcher checks the layout of the save that Play opens before switching
versions and before starting a game: the Classic save for Classic and for
Enhanced sharing Classic progress, otherwise the separate Enhanced save.
Every switch backs up both saves. If a newer save prevents a rollback,
select the intended experience and save choice, then open **Saves** to
restore a compatible backup. The launcher backs up the save in use first.
Only the game edits the contents of a save. See
[sharing Classic progress](ENHANCED.md#sharing-classic-progress).

### Updating from 0.3.0

The 0.3.0 launcher finds 0.4.0 in the stable feed and installs it without a
new setup program. Game 0.4.0 needs launcher 0.4.0, so the old launcher
switches to the new launcher first; the new launcher then switches the game
and backs up the Classic save. If launcher 0.4.0 fails to open, the start
program returns to 0.3.0 and the game stays as it was. The 0.3.0 installer
stores the game's description without its feature list. Launcher 0.4.0
restores that list once from the verified, retained package; a description
that differs in anything else is reported as damage for **Repair**. After
the update, Enhanced uses separate progress until you choose otherwise.
**Versions** still offers 0.3.0 for Classic.

Older games remain available for Classic. The launcher checks the installed
game manifest against that program's `--build-info` during installation.
If the version lacks Enhanced support, you can select **Use Classic** or
switch back to a game that supports Enhanced. Your Enhanced choices persist.

## Racing with friends

*Versions* shows the rules, protocol and arithmetic fingerprint of the selected
game. Both computers need the same three. Select the same version on both
first. Intel and AMD processors give the same fingerprint since protocol 4. If two
computers still differ, the game refuses the race, because the two simulations
would drift apart. The launcher
only displays this. The game's own handshake decides.

Classic and Enhanced can race together. LAN games carry proportional
steering and pedals for controller drivers whose analog switches are on, and
exact digital values for keyboards. Each computer's own switches and bindings
apply to its drivers. The game also compares its version at Join: a
computer with another game version is refused with "The other computer runs
a different game version."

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
| *A download of its own, not on this computer yet* under Experience | The tracks of Off the Road are optional | Select **Download** there. If it says that there is no download, the game version is newer than the published tracks: look again later |
| *World Tour is not installed!* in the game, *Not downloaded yet* under Experience | Its pictures are missing, for example after an update by an older launcher | Look for updates under **Versions**, or *Repair* |
| A version does not work on this computer | Its first start failed | Nothing; the previous version is already selected |
| Updates: offline | The feed could not be reached | Play on |
| Update information out of date | The signed feed expired | Play on; the publisher must renew it |
| *Already open but does not answer* | Another launcher hangs | End it in the task manager, then start again |
| The launcher never opens | | Start `game/VERSION/mini-car-racing` directly, or run the setup program again with the same folder |

*Repair > Check everything* compares every file. Repair replaces program files
from `packages/`, downloads a package that is itself damaged, and asks for the
disc or its image only when the stored originals are damaged. It leaves
both profiles alone.

To uninstall, turn off *Settings > Show in the applications menu*, then delete
the installation folder. The entry of [another
installation](#more-than-one-installation) stays. Delete the per-user folder too only if the saves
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
on a private display. Under it the launcher opens no browser or file manager:
it writes the address as an `opened` line instead. `MCR_NO_DIALOG=1` keeps the start program from opening a
message box. `mini-car-racing --check-data` opens every resource the game takes
from the player's files and prints where each came from.

Known limits: no screen-reader support (see ADR-0004); the interface is English
only; one launcher window per user.

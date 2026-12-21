---
title: "ADR-0004: Desktop launcher, installation and updates"
summary: "Why the launcher is a separate ImGui program with a stable start program, side-by-side versions, whole packages and a TUF-style signed feed."
category: decision
status: current
tags:
  - launcher
  - architecture
  - security
---

# ADR-0004: Desktop launcher, installation and updates

Milestone MCR-19. The player-facing behavior is in
[LAUNCHER.md](../LAUNCHER.md).

## Decisions

**A separate program.** `mini-car-racing-launcher` links Dear ImGui, libcurl,
miniz, Monocypher and nlohmann/json. The game and launcher share `mcr_core`
for data resolution, display settings and files. Since
[ADR-0005](0005-ENHANCED.md), that shared layer also uses nlohmann/json to
read and write controller preferences. Simulation code does not use it.

**Dear ImGui over SDL_Renderer, with our own controls.** One small library
covers both systems, keyboard and controller navigation, and scalable text, and
builds offline. Its cost is that it exposes no accessibility tree: screen
readers cannot read the window. Text size up to 200 %, high contrast, reduced
motion and a visible focus mark are provided; the game remains startable
without the launcher.

**A stable start program.** `MiniCarRacing` is small, links no graphics
library and only starts the active launcher version. It counts attempts of a
new launcher and returns to the previous one when no window appears. Windows
locks running programs, so neither the launcher nor the game is ever replaced
in place: each version has its own folder and a record names the active one.

**One record, written last.** `installation.json` is replaced in one durable
step after everything it names is in place, and copied to a backup. It can be
rebuilt from the retained packages. There is no journal: a crash leaves either
the old record, or unused files in `staging/`.

**Whole packages.** A component is about 4 to 5 MB compressed. Deltas would add
a second format and more failure modes to save seconds.

**Signed feed modeled on TUF, not the full framework.** One publisher and one
online role do not need snapshot and timestamp roles. Root rotation, expiry,
replay protection and thresholds are kept.
[LAUNCHER-FEED.md](../../formats/LAUNCHER-FEED.md) has the threat table.

**TLS from the platform on Windows, Mbed TLS on Linux.** Schannel uses the
Windows certificate store. The Linux package links Mbed TLS statically, since
distributions differ in OpenSSL versions, and reads the distribution's
certificate bundle.

**Data is copied, never linked.** The original files live in `data/original`,
outside every version folder. A hard link or a remembered source path would
break when the player deletes the source or unplugs the drive.

**Setup reads an ISO image itself, with a small reader of our own.** Mounting
differs per system, may need rights, and is a step players should not need.
Nothing in `third_party/` or the build reads disc images; libarchive or libcdio
would add a library, its license and its parser's attack surface to find two
files. `src/launcher/iso9660.cpp` is about 130 lines. It sees only a
`ByteReader` (size and byte ranges); Linux and Windows each implement that for
files, opened for reading only. An image then becomes two ranges, and the copy,
size check and hash check are the same as for a folder.

- *Observed:* the owner's image (volume `ASPHALTDUELL`, 2048-byte blocks) has
  Joliet names, UCS-2 level 1, and no Rock Ridge. Its primary names are cut
  (`ASPHAL~1.EXE`), so Joliet is needed and is preferred.
- *Accepted:* both files in the top folder, or in a `data` folder as in an
  MCR-18 package; without Joliet only when the primary names are whole. Bytes
  may be missing after the two files, since nothing else is used.
- *Limits:* no raw sectors (BIN/CUE, NRG, MDF), Rock Ridge, UDF, later
  sessions, block sizes other than 2048, or files in several extents or
  interleaved. Folders are limited to 1 MiB and descriptors to 64, so a hostile
  image cannot take much memory or time. Each limit gives a message.
- *Trust:* the canonical hashes decide, not the image's structure.

A chosen file that is not one of the two originals is read as an image.

**Updates need a choice.** The launcher checks and offers. It never installs on
its own, and never blocks Play.

**One launcher at a time, and a start never vanishes.** A second start asks the
first to come forward and ends only when it answered. A launcher that is
closing, or was killed while the system still writes its download, holds the
lock without answering; the second start then waits and takes over.

**The game draws its menus with OpenGL on every system.** The race draws into
the menu's window, and a window can have one graphics interface. SDL's default
on Windows, Direct3D, crashed at the first race under Wine. The launcher itself
keeps SDL's default, because it never shares its window.

**XInput2 is off on X11.** With SDL 3.4.22 and a click-to-focus window manager,
short clicks arrived twice (20 presses for 12 clicks under Openbox). Core X11
events are exact, and neither program uses touch or raw motion.

## Rejected

- SDL_GPU or OpenGL for the interface: the launcher must open on a machine
  where the game's OpenGL context fails.
- Squirrel, Velopack, AppImageUpdate, MSI: each covers one system or brings a
  runtime, and none imports the player's own files.
- A system service or an installer with administrator rights.
- Minisign files per artifact: they authenticate bytes, not freshness.

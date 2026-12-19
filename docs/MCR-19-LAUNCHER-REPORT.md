---
title: "MCR-19 launcher, installation and updates"
summary: "What was delivered, how each acceptance row was checked and where, how to repeat it, and what is unverified or left to the owner."
category: tracking
status: in-progress
tags:
  - mcr-19
  - launcher
  - packaging
  - report
---

# Launcher, installation and updates: results

MCR-19 gives players a setup program and a launcher for Windows and Linux. It
copies the two original files from the player's disc or its ISO image, and from then on neither
the disc, the checkout nor the internet is needed. Player behavior is in the
[launcher guide](LAUNCHER.md), reasons are in
[ADR-0004](decisions/0004-LAUNCHER.md), and making a release is in
[RELEASING.md](RELEASING.md).

The simulation did not change. No evidence, inventory or fidelity record
changed either.

## Where each result comes from

These words mean one thing each in this report.

| Word | Meaning |
| --- | --- |
| Linux | The shipped package on Linux, in a desktop container without network, compiler or checkout, or on the development machine with everything else hidden |
| Wine | The shipped Windows package under Wine 10.0 in such a container |
| Unit | CTest with synthetic files, on Linux |
| **Not run** | No result. The [checklist](#what-only-real-machines-can-show) has the steps |

Native Windows has **not run** for this milestone. Wine is not Windows: it has
no SmartScreen, antivirus, Explorer, real graphics driver or NTFS.

## Acceptance

| Row | Linux | Wine | Notes |
| --- | --- | --- | --- |
| **Fresh install**: folder with spaces and `é`, cancel and retry, too little space, read-only media, wrong pair, unrelated file in the target, missing drive | passed | passed | Real pointer and keys |
| The production setup program finds the mounted original disc by itself and installs from it | passed | not run | The owner's image, mounted read-only to stand in for a disc. Players do not need to mount an image; see the next row |
| **ISO image**: setup reads both files from the `.iso` itself, chosen in the system's file dialog; text, incomplete and altered images refused; repair from the image; image deleted, then offline play | passed | passed | [Details](#iso-images-in-setup). The real Windows file dialog has **not run** |
| Migration from the MCR-18 folder, with drivers and a saved Championship | passed | passed | Setup is killed four times on the way |
| Setup over an existing installation, without the disc | passed | passed | Asks for the disc only when the copy is damaged |
| **Source removal**: disc, setup program and download deleted, no network, other working directory, launcher and direct start | passed | passed | Open files are checked: none outside the installation |
| Full Time Trial and Versus races, results, two complete Championship races (one and two players), saved driver, Championship load, from the installed copy after update, rollback, repeated setup and repair | passed | not run | Checkout, disc, `/home` and network hidden; installation read-only |
| **Picture**: standard, 960x720, whole steps, borderless 1280x800, damaged settings, monitor gone; four corners, bars and *Quit* clicked in each | passed | passed | Also with a monitor at scale 2 on Wayland |
| Pause, results, split screen, keyboard and pointer routes in the game | passed | not run | [Scenario runner](QA-HARNESS.md) on the packaged game |
| Controller: tabs, pages, a setting and the start of the game | passed | not run | A virtual SDL gamepad. **No physical controller was used** |
| **Repair**: deleted cache, damaged program, damaged originals, read-only profile kept | passed | passed | Program repair works offline |
| **Updates**: find, put off, resume, switch, restart, go back, select again, launcher replaces itself, both together | passed | passed | Two real versions with different contents |
| Bad signature, altered bytes, wrong system, old feed, malformed and oversized archives | passed | passed | Archives: unit tests |
| Killed during installation and at 40 random moments of an update | passed | passed | The old or the new version always worked |
| Version that does not start, launcher that does not start | passed | passed | Both return by themselves |
| Running game during an update; locked programs | passed | passed | Switching waits for the game |
| **LAN** between installed copies on different screens: race, results, rematch, either system as host | passed | passed | Linux with Windows under Wine, both directions |
| LAN with other rules: refused, then the matching version selected and raced | passed | — | |
| **Later graphics**: larger synthetic menu picture, other output size, same clicks and game data, fallback to the original | passed | — | `visual-source`, `presentation`, `native-renderer-smoke` |

## Final round

All on commit `5953cd5`. *Main*, *hard* and *storm* use test releases built
from it, because the production build has no update service. *Production* uses
the candidate files below.

| Walkthrough | Ubuntu 24.04 | Debian 13 | Windows package, Wine 10.0 |
| --- | --- | --- | --- |
| Production: install, remove the source, play offline | X11 | Wayland | passed |
| Main: A to B and back, bad feeds, failed starts, repair | X11, Wayland | X11, Wayland | passed |
| Hard: migration, kills, pictures, setup again | X11, Wayland at scale 2 | Wayland | passed |
| Storm: 40 random kills of one update | X11, Wayland at scale 2 | Wayland | passed |
| Controller: virtual gamepad only | X11 | Wayland | not run |

Each listed desktop passed. Two results needed a second look:

- *Hard* at scale 2 first failed on a lost click. Sway 1.9 drops the frame
  event of some virtual movements, and SDL then applies the click at the old
  place. The harness now ends each movement itself. After that the same row
  passed twice and the storm once. A physical mouse moves in small steps and
  is not affected.
- One Time Trial from the installed copy ran into the scenario's redraw limit
  while another check used the whole processor. It passed five times out of five
  alone.

The `dev` (323 tests) and `core` (311 tests) presets passed on the same
sources; six tests in each skip for lack of local captures, and `core` disables one.
Seven launcher test programs built for Windows passed under Wine. LAN races
with the candidate's game programs passed with Windows and with Linux as host.
These ran on slightly older builds of this branch and were not repeated: the
refused LAN pairing, and the pause, split-screen and pointer scenarios. Since
then the game itself only changed how long it waits for a lock and how it names
a temporary file.

## ISO images in setup

Added after the final round, so the candidate downloads below do not have it.
Setup and *Repair* accept the `.iso` file itself: nothing is mounted or
unpacked. [ADR-0004](decisions/0004-LAUNCHER.md) has the reader's limits.

*Observed* on the owner's `Asphalt Duell.iso` (527 MB, not in the repository):
Joliet level 1, no Rock Ridge, 2048-byte blocks. `AsphaltDuell.exe` starts at
block 24816 and `datfile.dat` at 25067. Both imported files have the canonical
hashes, and the image's size and time did not change.

| Check | Result |
| --- | --- |
| `launcher-image` (CTest, synthetic images) | passed on Linux, with address and undefined-behavior sanitizers, and as a Windows program under Wine |
| `launcher-image-local-iso` (CTest, the owner's image; skips without it) | passed on Linux |
| Images that `genisoimage` (Joliet, with and without Rock Ridge) and `bsdtar` made from the two files | both files found |
| Packaged *main* suite, Ubuntu 24.04, X11 | passed, 55 checks |
| Packaged *image* suite, Ubuntu 24.04, X11, Zenity's dialog | passed, 13 checks |
| Packaged *image* suite, Windows package, Wine 10.0 with its own dialog | passed, 13 checks |
| `dev` and `core` presets | no failures in 325 and 314 tests; 13 skipped in each, and `core` disables one |
| Seven `state-oracle-local-cpu-*grid*` comparisons that CTest skipped because no disc was mounted at `/mnt/asphalt` | passed when run directly on the extracted `datfile.dat` |

A first parallel `dev` run failed `native-renderer-smoke`, because its private
X server did not start ("x11 not available"). The test passed three times alone
and in the complete second run.

The packages were test builds of these sources. The *image* suite works on a
copy of the owner's image and deletes it before the game plays.

Not verified: the file dialog of real Windows; the desktop portal dialogs of
GNOME and KDE; the *image* suite on Wayland; the *hard*, *storm* and
*production* suites on these sources.

```sh
docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=ubuntu:24.04 \
  -t mcr-desktop:24.04 packaging/docker   # now with Zenity
python3 analysis/qa_harness/launcher_e2e.py build/e2e/releases \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --iso "original/asphalt-duell/Asphalt Duell.iso" \
  --image mcr-desktop:24.04 --suite image --out build/e2e/image
```

## Candidate downloads

Built by `packaging/package.sh linux` and `windows` from commit `5953cd5`, in
`dist/mcr-19-5953cd5/` on the development machine. They are not published.
Later commits on the branch change documents and the test harness only.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `MiniCarRacing-Setup-0.2.0-windows-x86_64.exe` | 11,266,206 | `7387d769f2d928bc3c9a9c9d0b2f9393c61e3b850fa1c7eb848df31dca16c84c` |
| `MiniCarRacing-Setup-0.2.0-linux-x86_64.tar.gz` | 9,896,289 | `145aefa2ab0d64a237820f083e329463282be8cc45370433c8fe534578741f1d` |
| `launcher-0.1.0-windows-x86_64.zip` | 5,276,952 | `42b05fe376460a99e9fd5a5c91336c92e17a2602c7c610a0b0eaa53a886a0547` |
| `launcher-0.1.0-linux-x86_64.zip` | 5,319,208 | `1a9defd6458c0f2c0376a169e10d4b9170ce4b9eb22d549733e6afbfdcbf029c` |
| `game-0.2.0-windows-x86_64.zip` | 4,161,702 | `81c85970ac02d68162813acc8072dfb41e502e4d1dee6461e277a51fc933c53a` |
| `game-0.2.0-linux-x86_64.zip` | 3,862,858 | `453d6b6edda95005cc27f912ffb3f4886323b8f3c3b4ec160ebd1e454e048c5d` |

Players need only the setup file. The zip files are for the update service.

## Problems that only the packaged checks showed

| Problem | Fix |
| --- | --- |
| The Windows launcher could not read the start report while the game had it open, so each start looked failed | Readers share read, write and delete access |
| The Windows game mixed Direct3D menus and an OpenGL race in one window and crashed under Wine | Menus use OpenGL there too |
| Short clicks arrived twice on X11 with click-to-focus window managers | XInput2 is off |
| A new version could fail to install on Windows, because the program just checked was still closing | Moving a folder into place retries for a few seconds |
| A newer setup program asked for the disc again | It uses the installed copy |
| A start right after a killed launcher did nothing | The second start waits for an answer or takes over; the game waits for its lock |
| *Right* on a tab did nothing unless a control was at the same height, so a controller could hardly enter a page | Left and right cross between tabs and page |
| Choosing a folder froze the window while the disk was busy (2 seconds measured), and letters typed then were lost | Folders are checked in the background |
| Temporary files of a killed process could block a later one with the same process number | The next free name is used |

## Repeat it

```sh
for base in ubuntu:24.04 debian:13; do
  docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=$base \
    -t mcr-desktop:${base#*:} packaging/docker
done
docker build -f packaging/docker/desktop-test.Dockerfile --build-arg BASE=debian:13 \
  --build-arg WINE=1 -t mcr-desktop:wine packaging/docker

packaging/make-test-releases.sh build/e2e/releases linux
packaging/make-test-releases.sh build/e2e/releases windows
python3 analysis/qa_harness/launcher_e2e.py build/e2e/releases \
  --dat extracted/asphalt-duell/datfile.dat --exe original/asphalt-duell/AsphaltDuell.exe \
  --image mcr-desktop:24.04 --display x11 --suite main --out build/e2e/x11
```

Use `--suite hard` and `--suite storm` for the other two walkthroughs,
`--suite controller` for the virtual gamepad (Linux), `--suite production` for
the player downloads (put them in a folder named `a`),
`--display wayland` or `wayland-hidpi` for the other screens, and
`--image mcr-desktop:wine --windows` for the Windows package. The `main` suite
is the A to B and back demonstration: it installs 0.2.0, removes the source,
updates the launcher and the game, returns to 0.2.0 without a network and
selects 0.3.0 again, with the same profile throughout.

## What only real machines can show

Use a clean account. Compare the SHA-256 of the download first.

**Windows 10 or 11**

1. Run the setup program. Note what SmartScreen and the antivirus say.
2. Install from the disc into a folder with a space and an accent. Cancel once,
   then finish. Eject the disc and restart the computer. Install once more into
   another folder with *Choose ISO image...*, without mounting the image.
3. Start from the Start menu. Play a race with sound. Try borderless on a
   second monitor and at 150 % scaling. Click in the corners and the bars.
4. Plug in a controller. Move through the launcher with it, then play.
5. Race against a Linux computer, once as host and once as guest. Accept the
   firewall question. Rematch.
6. Delete `game\VERSION\SDL3.dll`, open *Repair* and repair it offline.

**Linux (Ubuntu 24.04 or newer, Debian 13)**: the same steps, with the desktop's
own session for step 3 and the menu entry instead of the Start menu.

## Left to the owner

- Create the production keys offline and put the root into the build
  ([RELEASING.md](RELEASING.md)). Until then a production launcher says that it
  knows no update service; a newer setup program updates the installation.
- Choose and test the HTTPS host for the feed. Only a local server was used.
- Decide on a Windows code-signing certificate. Without one, SmartScreen warns.
- Review and merge the pull request, then publish.

## Known limits

- Screen readers cannot read the launcher window; text size, contrast, reduced
  motion and full keyboard use are provided.
- Intel and AMD processors may refuse each other in a LAN race, as in MCR-18.
- Downloads are whole packages of 4 to 5 MB, without deltas.

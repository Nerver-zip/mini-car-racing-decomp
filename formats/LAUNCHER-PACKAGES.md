---
title: "Launcher packages and setup programs"
summary: "The component zip, its manifest, the appended setup bundle and what a client rejects."
category: specification
status: current
tags:
  - launcher
  - formats
  - packaging
---

# Launcher packages and setup programs

These formats are this project's own. Implementation:
`src/launcher/package.cpp`, `src/launcher/bundle.cpp`. Tests:
`launcher-package`.

## Component package

One zip holds one version of one component (`game` or `launcher`) for one
target (`linux-x86_64` or `windows-x86_64`). `manifest.json` lists every other
entry:

```json
{
  "format": 1,
  "component": "game",
  "version": "0.4.0",
  "revision": "1a2b3c4d5e6f",
  "target": "linux-x86_64",
  "min_launcher": "0.1.0",
  "profile_schema": 1,
  "features": ["gamepad", "steering", "pedals", "vibration", "classic-progress"],
  "lan": {"rules": 6, "protocol": 2},
  "files": [
    {"path": "mini-car-racing", "size": 5174096, "sha256": "...", "executable": true}
  ]
}
```

- `version` is SemVer and orders releases. `revision` is the commit and never
  takes part in ordering.
- `min_launcher` is the oldest launcher that can manage this version.
  The requirement applies to Play, offline selection and setup as well
  as updates. A launcher that failed its trial cannot satisfy it. When
  upgrading an existing installation, keep the old game selected until
  a required launcher has passed its first start.
- `profile_schema` is the newest save layout this game can open.
- `features` is optional for old packages. Its presence means the game
  understands the Enhanced profile and its listed stable feature identifiers.
  An absent field means Classic-only compatibility. Unknown identifiers are
  retained in installation metadata and ignored by this launcher's controls.
  The package producer copies the list from `--build-info`, and installation
  checks that the executable reports the same list. `classic-progress` is a
  launch capability rather than a player feature: the game accepts
  `--progress classic` with `--experience enhanced`. Launcher 0.3.0 rewrites
  the installed manifest without this field; launcher 0.4.0 restores it from
  the retained package after checking the recorded digest, only when the
  manifest differs in nothing else. An identifier `assets-NAME-LAYOUT` names an
  [asset package](ASSET-PACKAGES.md) that the game reads.
- `lan` mirrors what the program prints for `--build-info`. The arithmetic
  fingerprint is not here: it depends on the player's processor, so the
  launcher reads it from the installed program.

The project's own art comes in packages with the component `assets` and a somewhat
different manifest: see [ASSET-PACKAGES.md](ASSET-PACKAGES.md). The rules below apply
to them too, and they may hold no programs.

Entries are sorted and carry no time stamps, so equal inputs give equal bytes.

A client rejects the whole package when an entry is missing, unlisted,
repeated, equal to another but for upper and lower case, encrypted, a folder,
a link or any special file; when a name is absolute, holds `..`, `.`, a
backslash, a drive, a control or non-ASCII character, a reserved Windows device
name, or ends in a dot or space; when a file is also used as a folder; or when
a size or SHA-256 differs. Limits: 512 MiB per package, 2 GiB unpacked, 4096
files, 1 MiB manifest. Extraction goes to a new private folder that is removed
on any failure.

## Setup program

```text
start program | launcher package | game package | asset packages | index | trailer
```

The asset packages are exactly those that the game reads.

The index is JSON, `{"packages": [{"size": N, "sha256": "..."}, ...]}`, in file
order. The trailer is the index size as 8 little-endian bytes followed by the
16 bytes `8D "MCR-SETUP-1" 0D 0A 1A 0A`. A reader looks for the last trailer
within the final 64 KiB, so an Authenticode signature may follow. Each
package is hashed against the index before it is used. The hashes detect a
broken download; they do not authenticate it. A player authenticates a setup
program by its published checksum, or by a code signature once the owner has a
certificate.

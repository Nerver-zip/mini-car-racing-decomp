---
title: "Signed release feed"
summary: "Root and feed documents, signatures, channel files, and the checks a launcher makes before it believes them."
category: specification
status: current
tags:
  - launcher
  - formats
  - security
---

# Signed release feed

A small subset of [The Update Framework](https://theupdateframework.io/docs/metadata/):
its separation of root and online keys, versioned and expiring metadata, root
rotation and hash-pinned targets. Implementation: `src/launcher/trust.cpp`,
`src/launcher/updater.cpp`. Tests: `launcher-trust`, `launcher-update`.

## Site

```text
root/2.json           only after a key change; then 3.json, ...
stable.json
experimental.json     contains the stable releases too
packages/game-0.3.0-linux-x86_64.zip
packages/assets-championship-tour-1.0.0.zip
```

Any static HTTPS host can serve it. The launcher's build fixes the folder's
URL and the first root document; nothing a server sends can change either.

## Envelope

```json
{"type": "feed", "payload": "<base64>", "signatures": [{"key": "<id>", "sig": "<base64>"}]}
```

The signature is Ed25519 over the DSSE pre-authentication encoding
`DSSEv1 <len type> <type> <len payload> <payload>`, so a signature for one type
never fits another. A key's ID is the first 16 hexadecimal digits of the
SHA-256 of its 32 bytes. Base64 must be canonical.

## Root

`version`, `purpose` (`production` or `fixture`), `expires`, `keys` (hex) and
`roles.root` / `roles.feed`, each with key IDs and a threshold. Root *N+1* must
reach the threshold of root *N* and its own. A production launcher refuses a
fixture root, and a root never changes purpose.

## Feed

`format`, `channel`, `version`, `generated`, `expires` and `releases`. A release
has `component`, `version`, `target`, `channel` (where it first appeared),
`url` (a safe relative path, or absolute), `size`, `sha256`, `installed_size`,
`min_launcher`, `date`, `notes`, for a game `profile_schema`, `lan_rules` and
`lan_protocol`, and for a withdrawn version `revoked` with the reason. A game that
states `features` in its package has them here too, so that the launcher knows before
the download which asset packages the game reads.

`assets` (optional, launcher 0.4.0 and later) lists the
[asset packages](ASSET-PACKAGES.md). An entry has the fields of a release with the
component `assets` and the target `any`, and also `name`, `layout` and `title`. The
`url` of a published one is the file on its GitHub release, since the site of the feed is small. The
list is separate because launchers up to 0.4.0-beta.3 reject the whole feed if
`releases` holds an unknown component. They ignore unknown members.
`update-feed.py sign` refuses a feed whose games read a package that it does not offer, also an optional one.

`notes` is plain text, at most 20,000 bytes. Launchers up to 0.4.0-beta.3 show it with
the offer; later ones show only a button for the page. `notes_url`
(optional, launcher 0.4.0 and later) is the release page with the full notes.
It is empty or an `https://` address with a host, at most 2048 printable
ASCII characters without spaces, quotes, `<`, `>` or `\`; any other value
rejects the whole feed. The launcher hands it to the system browser only when
the player presses *What's new* or *Release notes*. Launchers before 0.4.0 ignore unknown fields,
so the field does not change what they accept.

## Threats and answers

| Threat | Answer |
| --- | --- |
| Altered feed or package, hostile mirror, captive portal | Signature over the feed; size and SHA-256 of the package from the feed |
| Old but genuine feed replayed to hide a fix | The highest accepted version and its hash are stored per channel in `trust.json`; lower versions, or another document with the same version, are refused |
| Feed frozen by someone who blocks updates | After `expires` nothing new is installed, and the interface says so |
| Stolen feed key | A new root, signed by the offline root key, replaces it; old feeds then fail |
| Stolen root key | Not recoverable by metadata; a new setup program is needed. Use a threshold above one if several people can hold keys |
| Stable player shown an experimental build | Rejected: channel is signed and checked per release |
| Package for another system | Target filtered in the feed, checked in the manifest, and proven by running `--build-info` |
| Endless or oversized download, slow peer | Body limited to the signed size; stall and connection timeouts; five redirects, all HTTPS |
| Test keys reaching players | `purpose` is signed, `MCR_FIXTURE_TRUST` is off by default, the window says TEST BUILD, and packaging refuses the combination |

Choosing a retained older game is not a replay: it uses the installed package
whose hash was verified when it arrived, or a release listed in the current
feed. A failed check never disables the installed game.

Losing `trust.json` loses only the replay memory for the next check. It cannot
add trust, because stored roots must chain from the built-in one again.

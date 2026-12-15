---
title: "Frontend network screens with native DirectPlay"
summary: "Headless, loopback-only captures of the TCP/IP session list, lobby, network options and in-race panels, and the sandbox changes needed to reach them."
category: evidence
status: current
tags:
  - frontend
  - multiplayer
  - network
  - evidence
---

# Network screens with native DirectPlay

## Provenance

- Executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
  DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`,
  English, canonical media at `/mnt/asphalt`.
- The owner approved native DirectPlay DLLs from that media for the isolated
  headless setup only. `DirectX/` files used (SHA-256 verified before and after
  installation): `dplayx.dll`
  `230a761372d6974d144aac75f77a01ee4aa970647221e8dd4b2c88d9331f692d`,
  `dplay.dll`
  `7f3978149dd401c33ab0cf34bf776d794005dccf8307cce5006710976c6df545`,
  `dpwsockx.dll`
  `bb0c9be765fe037874514a2c18b39ae56ada288c09eceafac8fb9bac6d081977`,
  `dplaysvr.exe`
  `5b1a5758c65a09ffbb1aa594e56b3e9c72cc904398a4d37cf1147961a3f4154c`.
  `dpmodemx.dll` was not part of the approval and was not installed.
- Captures and `manifest.json` (name, run id, SHA-256) plus each run's input
  list are local and ignored: `analysis/raw/qa-harness/frontend-network/`.
  Run directories were deleted after the captures were copied.
- The prefix started empty, so the only driver is the default `Player`.
- "Observed" means a capture some seconds after an input. Sounds, persistence
  and most intermediate frames were not examined.

## Environment

`run-mcr03-wine.sh --native-directplay` (headless and game entry point only)
uses the separate ignored prefix `analysis/raw/wine-mcr03-dplay`, installs the
four files into `syswow64` and overrides them as native. Defaults are unchanged.

Observed failures and what resolved them, in order:

1. Native DLLs alone: TCP/IP `Ok` reached `0x80`, then `Cannot connect to
   host!`. Cause (observed): the private namespace had no route for IPv4
   broadcast. A loopback default route is now added before bubblewrap, in a
   namespace created with `unshare`; the game holds no capabilities. The runner
   still requires `lo` to be the only interface.
2. Same message: `gethostbyname("mcr-sandbox")` failed in the Winsock trace
   (observed). The sandbox now has its own host name, `hosts` and
   `nsswitch.conf` (files only), and `/run/systemd` is masked so the host's
   resolver service is not reachable.
3. A new prefix needed a `c:` link and a separate creation step before the
   smoke check.

A second instance is possible: the game allows one per Wine server, so
`mcr-frontend-drive.py` (`spawn NAME`, `raise NAME`) runs it from a throwaway
prefix copy inside the same sandbox, removed by `quit`. A run ended with `quit`
reports a nonzero Wine status; this is the forced shutdown.

```bash
MCR03_TIMEOUT_SECONDS=900 analysis/scripts/run-mcr03-wine.sh \
  --native-directplay --drive /mnt/asphalt
# then append commands to <run directory>/drive.cmd
```

## Observed behaviour

| From | Action | Result |
| --- | --- | --- |
| `0x67` | network combo | list `No network`, `TCP/IP` only |
| `0x67` | `Ok`, TCP/IP | panel widens to `0x80`; after a few seconds the `Sessions:` caption; no address dialog |
| `0x80` | no session | list empty, `Join` dimmed |
| `0x80` | `Cancel` | `0x67`, TCP/IP still selected |
| Main menu | Multiplayer again | `0x67` with `No network` |
| `0x80` | `Create` (several seconds) | `0x82` lobby, title `Network`, own name and emblem |
| `0x80` | second instance searching | row `Player's game`, `Join` enabled |
| `0x82` host | own emblem | next emblem; kept in later sessions |
| `0x82` host | three mode buttons | selection moves |
| `0x82` host | chat field click | an empty `Player>` line is added |
| `0x82` host | `Cancel`, box `No` / `Yes` | lobby / Main menu (Yes seen from options) |
| `0x82` host alone | `Ok` | `0x89`, `0x7E` or `0x79`, each with a chat panel |
| network options | `Cancel` | `Really exit game?` (Versus, Fun) |
| network options | `Ok` | car selector (as local), then game menu with a chat panel |
| network Championship menu | `Start` | race, no course selector |
| network Versus menu | `Start` | course selector with a chat panel, then race |
| host, client joins | host lobby | join line, red client name, `Kick`, `Ok` dimmed |
| client lobby | | modes dimmed, `Ready!` instead of `Ok` |
| client | `Ready!` | host `Ok` enabled |
| client, host in options | | read-only options with `Cancel` only |
| host | lobby or race `Kick` | `Really kick Player?`; `Yes` |
| kicked client | | `You have been kicked by the host!`, `Ok` to Main menu |
| host | leaves a lobby with a client | client: `Host has quit the game!` |
| host `Start`, client not started | | `0x8A`: players, `Ready`/`Chatting`, `Kick`, `Quit Game` |
| race | Escape | `0x85`: host `Surrender`, `Ok`, `Quit Game`; client `Surrender`, `Ready!`, `Leave Game` |
| host `0x85` | `Surrender` | chat line `Player has surrendered!`, button dimmed |
| host `0x85`, client chatting | | `Ok` dimmed until the client is `Ready` |
| host `0x85` | `Quit Game` | box; `No` returns, `Yes` goes to Main menu |
| host `0x85`, race alone | `Surrender`, `Ok` | race ends: results, rating, game menu |

Typed characters did not reach the field in these earlier experiments.
The [MCR-16 pair](MCR-16-NETWORK.md#typed-chat-and-kick) subsequently
verified one lowercase message on both peers.

## Address, modem and serial dialogs

Static (`objdump`, not traced at run time): the objects for `0x6B` (vtable
`0x45d728`, template chosen at RVA `0x50910`, which can swap in `0x6D` or `0x71`)
are constructed and destroyed with the `0x67` object, but the only dialog run
after `Ok` (RVA `0x30c20`..`0x30cc0`) is the session list. A provider other
than the first in the GUID table at RVA `0x5e598` (IPX) passes the empty string
at `0x46f1a0` as address. Inferred: `0x6B`, `0x6D` and `0x71` cannot be reached
from this build's frontend, whatever providers are installed.

## Native reproduction before MCR-16

This section records the historical offline diagnostic and its comparisons.
For the live lobby, guest views, chat, race panel and timed captures see
[paired observations](MCR-16-NETWORK.md) and the
[Linux implementation](../../docs/MCR-16-LAN-REPORT.md).

`0x67` combo, `0x80`, `0x82` for a host alone, and the chat panels on options
and game menu are implemented. Native opens no socket: the session list is
always empty, `Join` is dimmed, `Create` opens a local lobby, chat is empty and
inert, and game-menu `Start` stops at the existing unsupported notice (the
network Versus course selector is therefore not reached).

`0x85` and `0x8A` are composed only on the diagnostic route
`MCR_FRONTEND_NETWORK_PANEL`, with rosters transcribed from captures. Only
`Quit Game`/`Leave Game` leads anywhere. The 16x16 player emblems are not drawn.

Not implemented: client views of lobby and options, session rows, join, ready,
kick, chat, the kick, host-quit and connection-failure boxes, lobby emblem
synchronisation and the slide into `0x80`.

Parity (`mcr_frontend_parity.py`, `net_*` rows, regions in the manifest):

- Sessions, network options and game menus differ in at most 0.4% of the frame.
- Lobby 1.2%: the original shows a persisted emblem other than the default
  ([emblem evidence](FRONTEND-EMBLEM.md)).
- Panels differ in about two thirds of the frame because the original lies over
  a race frame; the compared name plates, buttons and chat field differ in at
  most 0.3% of their region.

## Unverified

Joining with more than two instances, other kick slots and surrender buttons,
`0x8A` controls (not clicked), `Leave Game` from a client, status values other
than `Ready` and `Chatting`, Fun and Versus network races, the network
Championship options `Cancel` (native shows the exit box, inferred), the
default lobby focus beyond the captures and behaviour on a real network.

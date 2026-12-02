---
title: "Startup, Platform and Graphics Boundaries"
summary: "Static evidence for Win32/DirectDraw/DirectSound use, startup flow and the launcher versus game executable split."
category: evidence
status: current
tags:
  - platform
  - startup
  - directdraw
---

# Evidence: startup, platform and graphics boundaries

- Investigation date: 2026-10-31
- Game executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Launcher SHA-256: `710d228bef1c5e6b2273d5526754fff62986f35fc8a1386695205f6852b3355e`
- Tool: REA 6.8.0 / Ghidra 12.1.2
- Classification: API and call relationships observed; higher-level subsystem names
  are conservative interpretations

## REA/Ghidra capability status

The static workflow required for this milestone is operational on the
hash-pinned PE: REA opened the target with Ghidra 12.1.2, returned procedure
metadata and resolved callers, and produced pseudocode and instruction
listings. The entry-139 parser and surface-operation findings below were
obtained through those provider operations. The Ghidra provider does not declare
the generic `current_document` operation, and the bridge reports verification
against Ghidra 12.1.4; therefore this records working static-analysis and
decompilation capability, not universal coverage of every REA navigation tool.
The ephemeral analysis session was closed without a project snapshot.

## Startup and resource-loading path

The game's PE entry function at VA `0x45326e` (RVA `0x5326e`) calls
`FUN_0044fdf0` (VA `0x44fdf0`, RVA `0x4fdf0`). That function calls
`FUN_00425a10` (RVA `0x25a10`) for setup and then
`FUN_00450040` (VA `0x450040`, RVA `0x50040`), which contains a repeated state-processing
loop. `FUN_00425a10` calls the `datfile.dat` opener at RVA `0x2c5f0`, the
DirectSound initializer at RVA `0x42b50`, and the DirectDraw initializer at
RVA `0x40ef0`. Names remain Ghidra defaults unless supported by their observed
effects.

The disc's `Autorun.inf` names `StartUp.exe`. The launcher imports
`CreateProcessA`; `FUN_00401a0e` (launcher RVA `0x1a0e`) reads a `PatchPath`
value or builds an `AsphaltDuell.exe` fallback and passes the result to
`CreateProcessA`. This confirms the separate launcher/game roles statically.

The language choice is the launcher's: its strings offer `English` and
`Deutsch` and the arguments ` /s:0` and ` /s:1` (**static**). The game reads the
digit at `0x44ff96..0x44ffce`, stores `0` or `1` in profile byte `+0x9` and
applies that language bank; without the argument the stored byte is used
(**static**). Only the English launch was observed.

`FUN_00450040` requests a 640x480 display setup via `FUN_00440fd0`, configures
an RGB mask converter, then reads archive resource 139 and sends it to
`FUN_0043f2b0`. It then loops through functions including `FUN_00418c10`,
`FUN_00450260` and `FUN_00418da0`. It is a startup/state consumer candidate;
its visible resource does not prove that it is specifically a menu or the
whole racing loop. See the [entry-139 reader trace](DATFILE-READER.md) for the
payload structure and its remaining unknowns.

## Graphics and multimedia evidence

The game import table for this exact SHA contains 102 imports from seven
libraries: `KERNEL32.dll` (68), `USER32.dll` (26), `GDI32.dll` (2),
`DDRAW.dll` (1), `DINPUT.dll` (1), `DPLAYX.dll` (3 ordinal imports), and
`DSOUND.dll` (1). There are no delay imports. `DirectDrawCreate`,
`DirectInputCreateA` and `DirectSoundCreate` are imported by name.

- `FUN_00440ef0` calls `DirectDrawCreate`, then calls `QueryInterface` with the
  GUID at VA `0x45d9f8`. The bytes match `IID_IDirectDraw4`. It releases the
  original interface, calls the `IDirectDraw4` vtable slots at `+0x50`
  (`SetCooperativeLevel`) and `+0x2c` (`GetCaps`).
- `FUN_00440fd0` (RVA `0x40fd0`) calls vtable offsets `+0x54` and `+0x18` on that DirectDraw
  object. Their mapping to `SetDisplayMode` and `CreateSurface` matches the
  local IDirectDraw4 declaration in `/usr/include/wine/windows/ddraw.h`
  (lines 1693 and 1712); the call instructions are at VA `0x4410af` / RVA
  `0x410af` and VA `0x441118` / RVA `0x41118`.
  It then calls `GetPixelFormat` on an `IDirectDrawSurface4` through surface
  vtable slot `+0x54` at VA `0x441241` / RVA `0x41241`; the masks are retained
  for RGB channel conversion. The local header lists `GetPixelFormat` at line
  2382.
- Surface operations are observed, not only imported: `FUN_00441de0` (RVA
  `0x41de0`) calls `IDirectDrawSurface4::Blt` at VA `0x441e39` / RVA `0x41e39`
  (and retries at VA `0x441e6d` / RVA `0x41e6d`); `FUN_00441b60` (RVA
  `0x41b60`) calls `BltFast` at VA `0x441b8b` / RVA `0x41b8b`;
  `FUN_00441650` (RVA `0x41650`) calls `Flip` at VA `0x44165d` / RVA
  `0x4165d`. The slot mappings match the local header lines 2364, 2367 and
  2372. Surface-loss handling checks `IsLost` and calls `Restore` in
  `FUN_00441f40` (RVA `0x41f40`). These calls sit in surface
  initialization/recovery helpers; the complete frame renderer and blit
  content are still unmapped.
- `FUN_00442b50` calls `DirectSoundCreate` and initializes DirectSound state.
  `FUN_00442d00` selects a data resource and `FUN_00442e50` reads from the
  archive into a DirectSound buffer. This is a concrete archive-to-audio
  consumer path.
- DirectInput and DirectPlay DLL imports establish dependencies, not their
  complete runtime behavior. Input dispatch and DirectPlay use are not mapped
  in this milestone.

The import table has no Direct3D DLL or Direct3D API import. A 12-entry
`.rdata` GUID block at `0x45dcf8` through `0x45dda8` matches classic
`IDirect3D`, `IDirect3D2`, `IDirect3D3`, device and device-type IIDs from the
local Direct3D header. Ghidra reported no xrefs to any of the 12 addresses,
and its defined-string search found no `Direct3D` string. The only resolved
`LoadLibraryA` caller loads `user32.dll`; `GetProcAddress` callers resolve
`MessageBoxA`, `GetActiveWindow`, `GetLastActivePopup`, and
`IsProcessorFeaturePresent`. No dynamically loaded Direct3D module or API was
observed. The constants may be unused residue. This bounded static result
does not rule out dynamically constructed GUIDs or another indirect path.
DirectDraw surface setup, pixel-format lookup, `Blt`, `BltFast` and `Flip` are
confirmed. This supports a 2D surface-rendering path. Direct3D use remains
unconfirmed rather than disproven; the full frame-render path is still open.

## Preliminary subsystem map

| Area | Observed candidate | Status |
| --- | --- | --- |
| Startup | `entry` -> `FUN_0044fdf0` -> `FUN_00425a10` | Call path observed |
| Resource container | `FUN_0042c5f0`, `FUN_0042c800`, `FUN_0042c870`, `FUN_0042c9b0` | Table and reader behavior observed |
| Rendering | `FUN_00440ef0`, `FUN_00440fd0`, `FUN_00441de0`, `FUN_00441b60`, `FUN_00441650` | DirectDraw surfaces, pixel-format query, Blt/BltFast/Flip observed; full frame path incomplete |
| Audio | `FUN_00442b50`, `FUN_00442d00`, `FUN_00442e50` | DirectSound init and indexed-resource path observed |
| Input | `DINPUT.dll!DirectInputCreateA`, USER32 imports | Imported; call chain not mapped |
| Networking | `DPLAYX.dll` ordinal imports | Imported only; purpose unknown |
| Menu/state | `FUN_00450040`, resource 139, `FUN_0043f2b0` | State/resource candidate; semantic type unknown |
| Vehicle physics, collision, AI, track model | No function assigned in this pass | Unknown |
| Saves/configuration | Launcher reads `PatchPath`; game persistence not mapped | Partial / unknown |

## Architecture implications

Keep the 425-entry reader portable and independent of rendering. Put window,
input, audio, timing and graphics behind replaceable platform interfaces.
SDL3 remains a reasonable provisional window/input/audio adapter. Its 2D
renderer is now an evidence-supported first native trial because DirectDraw
surface copies and flips are confirmed; preserve a replaceable backend until
clipping, palette, lock and exact presentation behavior are traced. Do not
translate the presence of DirectX installer files into an engine requirement.

## REA evidence

Game imports: `ev_d02c26ef842b4ed3b1299d7c25666efa6d8a882279f145a2422c2ee916436625`.
Startup routine and caller/callee relationships: `ev_44c11e931e425164164ac0e82f585251228b231759aac2db7f623d2293551ca7`,
`ev_7886bd243082e4c92952b1aa70a7302886b73b98890a3cd24dfeb78f5c17e25f`,
`ev_01540ae5bc2cd726da8ba5a3b44289f908e9e162aef98f55aa61f85adf8e5c38`,
`ev_52eaabe4528603b6dbb181fab1f6b0ee2b49bdaab2c27783759c9211056a6e46`,
and call-site assembly `ev_a3557f96b8673aa927ebcbba9fe55f2b69b0016dae273905ecf750233944b063`.
DirectDraw creation `ev_ba17ad33e98160cec37fe41f2f0cbe77a04663141f6e6660c53298ff1abc6038`;
surface setup `ev_195d1694850944d333fef7f742b0188c8a6303e3592f3a8f3057a6058d55be6f`;
DirectDraw4 GUID bytes `ev_32da8361f3390b7e61db59c69f439aea77942b23934de0b6e1faaf8f0d5a0fff`.
DirectSound creation `ev_f2c259ca9ada35293c4936ab719c678212f90a1b8807a368e91f87d7a72f0ff9`;
audio archive consumer `ev_cd2812c50bd540bb71f93e7e074c62c70ed18b971e9f6fc46370960ea7c6ae92` /
`ev_d361f82147249ee28a1a0333c6061f10801e2ed822ed580882394c70c766f52b`.
DirectDraw surface-format setup: `ev_c4b6fc14bf92ab5017ec658503d769139cdeeaefd8f479c456fda175dec43eef` /
`ev_9ba055b1860d5e183349517a6294c58cf3053d75dbca4f054fe8caa68bdfe00c`.
Surface Blt, BltFast and Flip pseudocode and instruction listings:
`ev_43422c1bb97f603635e5466ea21a6ca0eb9b9a075666f40e8aa8f40548d1eb8b` /
`ev_11b551a041e637e77a2c3fa70267ecc1d119235fac7d2be2bd005e4199328c58`,
`ev_008043a9263ff20da0e8c19af5bbea9532b31b9779a444df1cff32b8fa7a425f` /
`ev_6c626f260a00a7db025b6820a3715575e8b75d437e5d61cdae6a5c223f1af651`,
and `ev_c8214edfc60ce5abd0ca7cd914ba004c4a49cf6a73a9055fe78229cfea576b4e` /
`ev_7b25f4098ad8eba22fb57f7e2e5580934d19b1ecc0a4e5c7eaac3b97fee5ba7e`.
Direct3D IID bytes and empty xref sets: `ev_9ad8d2d96fd0a19f75be68c44a789329feb29d11d739c56426a8f4d45c8d6db2` /
`ev_f223380a38cf188874ab3d1d1d6930eef3b2d6f1df5bedb0c46e36e7e2dfc32e`,
`ev_9ebde31cbbfdd5d528b283840c46e64be6b1a10bce32b72c5f939db21767517b` /
`ev_6b59d473317ff1d123db8683f2a945b36ed504a1fd8c239bc2c1f68ba5c5c204`,
and `ev_92a80615f643b6741e1575529aa4424c1a6e62976de4650888532f9f5574b54c` /
`ev_498489e8226ff31fa71e96a6707be65a65b829cfb2d3f2d06217df7d41e86ca8`.
The other nine empty xref results for the GUID block are `ev_1f07dd0f09bce2cf2f7be5b6faa025940a0d9fedd7b7e757f7582fc0e39b8762`,
`ev_08297e483f2f0fe01a40b9f972b208373be1b7cb600118f3888f343a6e56b4e2`,
`ev_10b14e72403fc25a8d080f14dc8cf77ebadae856e8bb7d3746d167f11125c41f`,
`ev_64160ee6d092160be075beb9e118cea0c44b59d34f9c4800957e138e24936fa8`,
`ev_66460086e114bd4d6718f4a3311971132374feccb9884539e4cb04b1ffcc3d89`,
`ev_44de8b231fa47c9e4709312a97b1c68fea56868df4f99f97971f338cc55e011f`,
`ev_3a49e348fbace28b65c1a590b2b576ee1685df8799019f5ee194e7a280a2e189`,
`ev_d9ac54135089c36ad684f95539202dabf5f43a1abc98942a9330aa2f67eaa0de`,
and `ev_712f4b8387381ff4bd35e2b7eb487160fb0c9f491cf19b4a73a9205e30d3603c`.
The empty defined-string search for `Direct3D` is `ev_0a149e0b97ddd6c50ecf86d671249f07080b92b5d5be413b78aabfc61f7a9414`.
Dynamic-loader caller relationships and code are `ev_38dc9117a48d2d32b684db0a84cf5b404329c1f166d92ce9f38422383f1b2615`,
`ev_4d61f5990c601f2325b6f666cee5fab652145fadf56c1b593b7db2299796fa73`,
`ev_9539ff648ab8123238dbc7a56de3b522f95c9624658ff1eae8fe7c95a979c7da`,
and `ev_a5634ec9bf272fb8d03a02c9b46e57bdcce4e2e5d5a8f225a77b0ebb2ea1190f`.

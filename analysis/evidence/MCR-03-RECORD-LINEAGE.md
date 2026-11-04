---
title: "MCR-03 Record Lineage and Consumer Tracing"
summary: "Traces how variable-step records flow from the archive to gameplay consumers; supports the record-chain specification."
category: evidence
status: current
tags:
  - records
  - lineage
  - mcr-03
---

# Evidence: MCR-03 record lineage and gameplay consumer tracing

- Investigation date: 2026-10-31
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Tool: REA 6.8.0, Ghidra 12.1.2
- Executable format: PE32 x86
- Image base: `0x400000`; addresses below give VA and RVA where useful
- Classification: machine-level copies and field accesses observed; game-role interpretations inferred or unresolved

## Question

Does the repeated 108-byte descriptor consumed by the mode handlers come
directly from a DAT resource, and which fields can be traced to downstream
consumers without assigning speculative track, vehicle, or physics meanings?

## Observations

### Record-buffer lineage

`FUN_0041ac40` (VA `0x41ac40`, RVA `0x1ac40`) calls
`FUN_0041eca0` (VA `0x41eca0`, RVA `0x1eca0`) at VA `0x41aca0`. The wrapper
passes the staging area at `this + 0x4107c` to `FUN_0043ab10` (RVA `0x3ab10`)
and stores the returned end pointer at `this + 0x16c0`. The 108-byte array is
separate: the dispatcher copies `0xd8` dwords (864 bytes, eight 108-byte
slots) from `EBP + 0x33a0` to its stack at VA `0x41ad55–0x41ad67`.
It separately copies eight dwords from `EBP + 0x337c` at
VA `0x41ad69–0x41ad7b`.

Before that copy, the dispatcher initializes eight stack records through
`FUN_0041b0f0` (RVA `0x1b0f0`) at call-site VA `0x41acf1`, using the same
0x6c-byte stride.
The subsequent copy from `EBP + 0x33a0` overwrites that initialized record
area, so the initializer does not explain the active records' origin.

The small decompilation of `FUN_0041b0f0` (VA `0x41b0f0`, RVA `0x1b0f0`)
shows default sentinel and zero writes through offset `+0x54`, then clears a
byte at `+0x58`. This identifies an initializer shape only; it does not give
those fields semantic names or prove a serialized layout. Its REA evidence ID
is `ev_70a3e0fa311046d86f87f589f573f9a1577968b31ef7e5f3706d58629e4d82a8`.

For the mode 1/5/6 path, `FUN_00421f10` is called at VA `0x41af0a`; the
864-byte record array is copied back to `EBP + 0x33a0` at
VA `0x41af0f–0x41af25`. For modes 7–9, `FUN_004229f0` is called at
VA `0x41af69` and the same-sized copy is written back at
VA `0x41af6e–0x41af84`. Mode 3 calls `FUN_00422290` at VA `0x41af94` with a
separate stack descriptor. The call arguments also include a count/header and
trailing metadata; the 864-byte copy itself is the eight repeated records.

The input to these consumers is therefore an in-memory copy of the existing
object field at `+0x33a0`, not a pointer directly into the DAT staging area.
The `FUN_0041eca0` loader path and the copied object field coexist in the same
dispatcher, but the observed references do not establish how, when, or from
which resource the object field was populated. This does not rule out an
indirect relationship to resources elsewhere in the state setup.

The caller inventory identifies `FUN_00419580` (RVA `0x19580`) as the only
resolved direct caller of `FUN_0041ac40`. Its instruction listing calls
`FUN_0041d020` (RVA `0x1d020`) at VA `0x4195f9`,
`FUN_0041cd70` (RVA `0x1cd70`) at VA `0x4196e4`, and
`FUN_0041ac40` at VA `0x419a66`. `FUN_0041cd70` walks eight 0x6c-stride
descriptors and checks sentinel values at offsets `+4` and `+0x0c` before
indirect dispatch.

### Record writers and state origin

Further instruction and caller tracing found several confirmed writers and
partial writers for the eight slots. This replaces the earlier unresolved
writer status; it does not establish that every state reaching the dispatcher
has the same origin.

`FUN_00450040` (VA `0x450040`, RVA `0x50040`) sets up a stack-backed state
object in its approximately `0x372c`-byte frame. At VA `0x45018d` it passes
`ESP + 0x30` to `FUN_00418c10` (RVA `0x18c10`), then calls
`FUN_00418da0` (RVA `0x18da0`) with that state object and separate arguments
at VA `0x4501c3–0x4501cd`. Although this caller also allocates a distinct
`0xd00000`-byte heap buffer, the `this + 0x33a0` records addressed by these
helpers lie inside the stack-backed state object, not in that heap buffer.

`FUN_00418c10` initializes eight `0x6c`-byte slots beginning at
`this + 0x33a0`, including zero and sentinel defaults. `FUN_00418da0` then
walks an input array of IDs and populates part of each slot: it writes the
input ID at `+4`, an index at `+0x10`, the `-1` sentinel at `+8`, and
the active byte at `+0`; for non-sentinel IDs it calls `FUN_004401b0` (RVA
`0x401b0`) and copies a descriptor string to `+0x58`. The corresponding
instruction sites include VAs `0x418eb8`, `0x418edc–0x418efb`, and the slot
initialization loop at `0x418cbd–0x418d52`.

The descriptor lookup is executable-resident. `FUN_004401b0` rejects IDs
above 7 and copies `0xb9` dwords from the descriptor returned by
`FUN_0044ed40` (RVA `0x4ed40`). That helper indexes a fixed table at
`0x46f528 + id * 0x2e4`; `objdump -h` places `0x46f528` in the PE `.data`
section. This is a direct EXE-table input to the observed setup path, not a
demonstrated read from the DAT staging buffer.

`FUN_00419000` (RVA `0x19000`) is another state transition. Its loop resets
each slot's `+4`, `+0`, `+0x10`, and `+0x58` fields at VAs
`0x4190eb–0x419104`, then sets `+8` to `-1` at `0x419113–0x41912e`.
It calls `FUN_0042e2b0` (RVA `0x2e2b0`), which resolves and writes `+0x10`
from the descriptor table, including a duplicate-resolution path. Depending
on object state, `FUN_00419000` also reaches the record constructor and bulk
update below.

`FUN_0041bfa0` (RVA `0x1bfa0`) is a direct record constructor used by
`FUN_00419000` and `FUN_00419580`. Its assembly computes each slot as
`base + slot * 0x6c` and writes multiple fields: defaults at `+0` and `+4`,
the candidate at `+8`, values including `+0x0c`, `+0x3c`, and `+0x40`,
sentinels/defaults through `+0x54`, an optional table index at `+0x10`, and a
static descriptor string at `+0x58`. It then calls `FUN_0041b4a0` (RVA
`0x1b4a0`) to postprocess record fields. Instruction anchors include
`0x41bfc2–0x41c00d` and `0x41c013–0x41c08a`.

`FUN_0041c220` (RVA `0x1c220`) is reached from `FUN_00419000` when the state
field at `+0x3034` is 2. It copies record data across the eight slots and
rebuilds their strings; the bulk copy is at VA `0x41c2c0–0x41c2d2`.
`FUN_00419580` also clears record bytes at VAs `0x41a283` and `0x41a297`
and calls `FUN_0041bfa0` at `0x4198c7`, `0x41a119`, and `0x41a4ee`. Ghidra's
decompiler restart warning limits pseudocode coverage for this large routine;
the instruction listing remains available. Direct caller results do not rule
out indirect call paths.

These writer paths establish concrete in-memory initialization and update
behavior. They do not show a direct copy from the staged loader area at
`this + 0x4107c` to the repeated `+0x33a0` array. The EXE table explains some
IDs and strings, but other state and indirect transitions remain unresolved;
an indirect resource relationship is not excluded.

### Consumer layout and field accesses

`FUN_00421f10` (VA `0x421f10`, RVA `0x21f10`) receives a count followed by
records at `param_1 + 4`. It advances by `0x1b` dwords (`0x6c` bytes) per
record and copies the count to object state. Its trailer reads are at byte
offsets 868, 872, and 876; its sidecar dword array begins at offset 880.
Those offsets are relative to the handler's count/header pointer.

| Record offset | Observed operation in the handler | Downstream path |
| ---: | --- | --- |
| `+0x04` | Sentinel checked against `-1` | Sets a per-record presence bit |
| `+0x08` | Nonnegative value passed as an index | `FUN_00403490` (RVA `0x3490`) looks up `&DAT_0046d000 + index * 0x38` through `FUN_0044f060` (RVA `0x4f060`) |
| `+0x0c`, `+0x10` | Pair passed as an index/value pair | `FUN_00407ce0` (RVA `0x7ce0`) looks up `&DAT_0046c8b0 + index * 0x1c` through `FUN_0044edf0` (RVA `0x4edf0`) |
| `+0x18` | Values 0 and 1 select output bytes | Two output flags are set conditionally |
| `+0x24/+0x28`, `+0x2c/+0x30`, `+0x34/+0x38` | Three pairs are read at 8-byte spacing | `FUN_0040cea0` (RVA `0xcea0`); each first value indexes an in-memory table at `this + 0x2dd6c`, stride `0x38` |
| `+0x3c`, `+0x40` | Pair passed to a helper; first value also indexes an in-memory table at `this + 0x3b714`, stride `0x20` | `FUN_0040cf30` (RVA `0xcf30`) |
| `+0x44`, `+0x48` | Two dwords copied to the output record | Output record construction |
| `+0x58` | Null-terminated string read | `FUN_0041fce0` copies it to the output object |

The `FUN_00403490` and `FUN_00407ce0` indices address static tables in the
executable; this call path does not resolve them as DAT resource IDs.
`FUN_0040cea0` writes a three-slot subrecord, and `FUN_0040cf30` writes a
four-field subrecord. Their argument and output offsets are observed, but the
game meanings of those values are not established. The role of record offset
`+0x00` is unresolved by this trace.

The output records use a 3000-byte (`0xbb8`) stride. The sidecar values passed
to `FUN_0041fce0` (RVA `0x1fce0`) index a float table at `this + 0x7ce0`; the
handler applies
`FCOS` and `FSIN` to the selected float and writes both results. This helper
also reads the string at record offset `+0x58` and calls `FUN_0043bc50` with
the staging base and output records. `FUN_0043bc50` converts float-derived
values with `__ftol`, calls `FUN_00441ed0` (RVA `0x41ed0`) with packed values,
and calls `FUN_0043f710` (RVA `0x3f710`) on a pointer-adjusted nested object.
A palette/color role is a plausible interpretation of the lookup pattern,
but is not proven by these operations alone. The string scan is null-terminated;
no length guard was demonstrated in this path, so it does not define a safe
serialized string bound.

### Mode differences

- Modes 1, 5, and 6 reach `FUN_00421f10`; it processes the repeated records
  and uses its trailer and sidecar layout described above.
- Modes 7–9 reach `FUN_004229f0` (RVA `0x229f0`); its record walk uses the
  same 108-byte stride and the same pair/helper pattern. Its sidecar starts at byte offset
  888 (`param_1 + 0xde`), with additional words before it at offsets 880 and
  884. It also uses metadata at offsets 868, 872, 876, and 884. The meanings
  of those words remain unresolved.
- Mode 3 reaches `FUN_00422290` (RVA `0x22290`) with a one-off stack
  descriptor. It sets the active count to one, reads the pair at `+0x0c/+0x10`, initializes the three
  `FUN_0040cea0` slots to sentinel/default values, and calls
  `FUN_0041fce0`. It is not evidence that mode 3 parses the same eight-record
  array in the same way.

### Wine CD-ROM guard and data-file access

Static analysis of `FUN_00425a10` (RVA `0x25a10`) shows the startup check.
When no command-line directory is supplied, it reads the current directory;
it then calls `GetDriveTypeA(NULL)`. If the result is not 5 (`DRIVE_CDROM`)
and the relevant state flag is clear, it displays string resource `0x15f`
and returns before calling the DAT opener. On the passing path,
`FUN_0042c5f0` (RVA `0x2c5f0`) appends `datfile.dat`, opens it for read with
`OPEN_EXISTING`, and reads archive entries. A loader failure mapped to code
`0x65` reaches the same string resource through `FUN_004266d0` (RVA
`0x266d0`).

**User-reported working procedure:** update a dedicated Wine prefix, expose
the game directory as `Y:`, register `Y:` as a CD-ROM drive, then launch the
launcher from that directory:

```sh
WINEPREFIX="$HOME/.wine-asphalt-duell" wineboot -u
ln -s "$HOME/Games/asphalt-duell" "$HOME/.wine-asphalt-duell/dosdevices/y:"
WINEPREFIX="$HOME/.wine-asphalt-duell" wine reg add 'HKLM\Software\Wine\Drives' \
  /v 'y:' /t REG_SZ /d cdrom /f
cd "$HOME/Games/asphalt-duell"
WINEPREFIX="$HOME/.wine-asphalt-duell" wine ./StartUp.exe
```

You report seeing the intro trailer after this launch and say skipping it
would show the game's main menu. This is user-reported runtime evidence; the
controlled replay did not capture either screen. Mapping the game directory
as a CD-ROM drive satisfies the observed drive-type check; it does not patch
the binary or skip the check.

In a separately authorized controlled replay, Wine 11.21 used a dedicated
prefix, a read-only ISO9660 bind, network isolation, and a 15-second timeout.
The runner mapped that read-only disc as `Y:`, registered its type as
`cdrom`, and launched `AsphaltDuell.exe` directly. Wine resolved the working
directory as `Y:\`; its trace shows `CreateFileW("Y:\\datfile.dat",
GENERIC_READ, OPEN_EXISTING)` obtaining a handle, followed by successful
`ReadFile` operations. This confirms progress past the CD-ROM gate and into
archive reads for that isolated direct launch. The process remained alive
until the timeout (`124`) and was then stopped with the dedicated prefix.

The controlled replay did not click through `StartUp.exe`, capture the game
window, or verify a menu, controls, or gameplay. Wine logged DirectPlay
service-provider initialization failures, as well as Wayland, Vulkan, and
exception-handler diagnostics whose impact was not determined. These are
separate from the successful DAT reads. The updated runner replay's `wine.log`
records `CreateFileW("Y:\\datfile.dat")`, a returned file handle, and repeated
`ReadFile` calls with `NtReadFile = SUCCESS`; it exited with timeout status
`124`. Post-run EXE and DAT hashes matched the pinned values. Its local logs
are ignored under
`analysis/raw/runtime-traces/mcr03/followup/20261101T011356Z-619651/`; no
proprietary data or runtime trace is part of the repository diff.

## Hypothesis / uncertainties

The structure behaves like an in-memory object or presentation descriptor:
it uses static lookup tables, per-object tables, sine/cosine transforms,
strings, and large output records. That is an inference from its consumers.
The trace does not establish a track, car, checkpoint, collision, surface,
vehicle-physics, or race-feature meaning for any record or resource ID.

The writer paths now show initialization, selected descriptor setup, reset,
record construction, and bulk updates. Some setup values and strings come
from a fixed table in the executable's `.data` section. They do not establish
whether other object state was previously populated from a DAT resource, and
no direct copy from the `FUN_0043ab10` staging area into `+0x33a0` was
observed. `FUN_00419580` has a Ghidra decompiler restart warning, and indirect
state calls remain unresolved; the writer inventory is therefore bounded,
not exhaustive. Track, vehicle, checkpoint, collision, surface, and physics
meanings remain unverified.

## REA/Ghidra status

The REA/Ghidra integration is **not fully operational across all provider
features**, but it is operational for the requested static analysis. The
pinned PE32/x86 image opened successfully in Ghidra 12.1.2, and REA returned
architecture details, decompiler output, instruction listings, and caller
relationships. The selected provider did not expose REA's generic
`current_document` navigation operation. That capability gap did not block
the requested decompilation or the instruction/caller analysis recorded here.
Ghidra pseudocode remains a hypothesis: the machine-level copies and field
accesses above are cross-checked against instruction evidence rather than
treated as faithful source decompilation. The existing
[startup/platform report](STARTUP-AND-PLATFORM.md) records the imported
library inventory. The 59-record evidence bundle (zero unknowns) was exported
locally to the ignored `analysis/raw/rea/mcr-03-evidence-20261031.json`. REA
reported the target closed with no cleanup pending; Ghidra 12.1.2's
installation, headless, native decompiler, and JDK checks passed. The fresh
single-function export is ignored at
`analysis/raw/rea/mcr-03-function-20261101.json`.

## Reproduction

Recheck the pinned inputs and project gates:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

For the static trace, open the exact executable hash with REA's Ghidra
provider. In addition to the dispatcher and consumer RVAs listed above,
inspect `0x50040`, `0x18c10`, `0x18da0`, `0x401b0`, `0x4ed40`, `0x19000`,
`0x2e2b0`, `0x1bfa0`, `0x1b4a0`, and `0x1c220`. Compare the call and write
sites at VAs `0x45018d`, `0x4501c3–0x4501cd`, `0x418cbd–0x418d52`,
`0x418eb8–0x418efb`, `0x4190eb–0x419150`, `0x41bfc2–0x41c08a`, and
`0x41c2c0–0x41c2d2`. `objdump -h original/asphalt-duell/AsphaltDuell.exe`
independently confirms the section containing `0x46f528`. Evidence IDs are
listed below.

To repeat the controlled Wine check, mount the pinned ISO as read-only and
pass its mount directory to `analysis/scripts/run-mcr03-wine.sh`. The script
checks the hashes and ISO mount options, initializes only its dedicated
ignored prefix, maps `Y:` as CD-ROM, disables network access, records file and
Wine traces, and stops at a bounded timeout. Headless mode now uses a Wine
virtual desktop inside Xvfb; host mode remains explicit. Screenshots are
disabled by default and capture only the virtual display when enabled.

### Runner isolation boundaries

The runner uses bubblewrap with `--unshare-net` and binds the host root
read-only. It overlays `/home` with a temporary filesystem, then exposes only
this checkout read-only; Wine's `HOME` points to the per-run directory. The
only writable host-backed paths inside the sandbox are the dedicated ignored
Wine prefix at `analysis/raw/wine-mcr03/` and that run's ignored evidence
directory under `analysis/raw/runtime-traces/mcr03/followup/`. `/tmp` maps to
a subdirectory of that run directory. The ordinary `~/.wine-asphalt-duell`
prefix and other host home files are not exposed. Original/extracted files
remain read-only, and the mounted ISO is checked for `iso9660` and `ro`, then
bound read-only at `Y:`. Input hashes are checked before the replay; the
executable and DAT hashes are checked again afterward. Prefix initialization,
drive registration, current-directory lookup, the game, and prefix shutdown
all have time bounds. `HOME` is redirected to a fresh directory inside the
writable run area, rather than the host user's home.

This is a bounded development sandbox, not a complete host filesystem
container: system files and paths outside `/home`, including mounted-media
paths, remain visible read-only through the root bind. The default headless
mode masks `/run/user`, uses a private `/tmp`, and isolates the network, PID,
and IPC namespaces. Its Xvfb server, authority file, and screenshot client
run inside bubblewrap; the host display is not exposed. Explicit host mode
shares the selected graphical session and does not capture screenshots. See
the [headless runtime evidence](MCR-03-HEADLESS-WINE.md).

## Implementation / tests

No parser or game logic was added. The observed in-memory writers are not
enough to define the serialized format, resource origin, or expected output.
Existing CMake and CTest gates were run for repository regression coverage;
results are recorded in `docs/RESEARCH-LOG.md`.

## Evidence references

| Finding | Evidence IDs |
| --- | --- |
| Small `FUN_0041b0f0` initializer decompilation | `ev_70a3e0fa311046d86f87f589f573f9a1577968b31ef7e5f3706d58629e4d82a8` |
| Dispatcher copies, mode call sites, and exact instructions | `ev_246edc1b2c7d07e5412e73153592854d2081c8bd1eab36cd65fdc5e4b9499e28`, `ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`, `ev_70a3e0fa311046d86f87f589f573f9a1577968b31ef7e5f3706d58629e4d82a8` |
| Loader staging wrapper and callers | `ev_1e2d8149f11c81c3d66374aaaa1c3a782bec286fe908a8f2a41d95b0ed52e290`; MCR-02 loader evidence in [the structured resource map](MCR-02-STRUCTURED-RESOURCE-MAP.md) |
| `FUN_00421f10` fields and helpers | `ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`, `ev_cd3cb9e2a4e145f150e2c13c9d3cd473e1ced55ea1fd54cb9653b6bbf1bfaa91`, `ev_bff03ce619ae8318fae09d0ac4874b74c8c9e7143e85e3a0c8022b95ec0a6520`, `ev_d1e122c53dbc8928617e9eff56d4248a08d3c82c8e1e1caa1c92b9a8e7e1295b` |
| Three-slot and four-field writers; static lookup bases | `ev_cd7471e98364e0a0df4c1fc1d62ac3f10c81a799d583db18909c6bd1ff430cd1`, `ev_e63fce0cf1630032cfb704a13aa2db1b929510435a7ee2578776f2f7fc18c851`, `ev_84e9cb7218ded23c946da8c349adfd36984ea4cdb55b1ff9ac905487163d6d5c`, `ev_d5d1541dac6c8feb8dd2a98c8575507467fef563620239ab68cb4c3ddf1b7908`, `ev_a0ca81182fe24eef6e42dd06ecd68f9663572b3db621d2e8d29d243faed25576`, `ev_12390a5011706fa171535b18f4836329a97c7c2c77b7b1d6008df17d1012af6b` |
| Mode 3 and modes 7–9 consumers | `ev_3897835b65077dd84e842ad5d1d36d320545854dff0d19c766430c7ddc14a2c4`, `ev_f46c61e67cab886ad74f994bb312cac871aeb484f51a2130e7074abb89b04fa4`, `ev_3c4e0bb69c5ce2e3f0807956e13ccd0ab5bbbba1738d0d9377e5b2f60fc1e82d`, `ev_60057c6b805c98d4d36fa1bfb60e85ce66f591dfef2c89907e3e47ffe74959b4` |
| Trigonometric transform and nested consumer | `ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b`, `ev_d6e3836852031f6db6889682f70241b73e9688eb30ac8ea2c557e2138e76e341`, `ev_9fda75e1e9756ed6c8edeb8c5c9fe56fd02cea87ce586d2e0c50fc29249b6a32`, `ev_2aec267ad533e3c1b0c08d79839f445da374ba8b035f668211e946e9afb6a312` |
| Caller setup, slot initialization, and input-ID record population | `ev_1a2274ce6b8097610024c7a2d6b3159baebf81625eab1bbf9dd4c0e55babbaef`, `ev_97816c28053e900c815a7218f3e684dd04747b3a00b7ba053f6857b476929820`, `ev_a2e7bb75fe51a9f33df5d7b2d6bdea7841bf0fe8361722e300b6e312c70d6d29`, `ev_e92e87b0badc3083ffb4bea7ba469d5d5fc78471b66226ceed9c57e23e0915be`, `ev_2af7bd631c59295bf185821308fa9beb9270940a101d23d6832399d806885fc7`, `ev_91ffe124b71afb7c752475d6b1986ce50b3f7333377a1c0edd021f553a1cbbe2`, `ev_afafb402a78e6b4267e5875580d7905621004cdd3401ed784ecc5852e463b20b` |
| Static descriptor table source, reset and index writer | `ev_008f0dabc312ae2a576270c2b51de173a1ae48a0ee51e10950fca3a582e4b020`, `ev_750971dd3ea1def274b4f71e87bac4ebf297586076ac5489faf6c3780993ad64`, `ev_a527c5a243ce3b7e8dae5a910105a759acd8dea459c26d8bae8551932ee78714`, `ev_65c741ed591dea138904e7ba4358e6b764ef44d5a810c56cfc16552a61c4d46c`, `ev_70d03e7c8b3b45907052564db8545aa22747a0c82feca85b40d86b2faff257ad`, `ev_69ffa4cefa34d0d4d270f453fb22b22d8e1475adf9de821dac876b91a2be9b9a`, `ev_d58dc84f5e46bd80ccf0435beea56848fad82693c89c5cc20fb09ee483355e37`, `ev_08ac543b924496bfe377a40434fce1b7526ee0a699faaa40b0abfba36e2f0333`, `ev_3d9b1bcc62383a48a973a9e7caddde6d21a51b745c27b1ce515a467fea59ad84` |
| Direct constructor, postprocessor, bulk record update, and state callers | `ev_d53abeda1f1c3af370011aefb8a38a8a69b7b9055ee74ea23bcbcaa777e4ce09`, `ev_f0b32acff21931b7dddfb8ac122e56facad2910a676adb069f7e542d7bfb2b3c`, `ev_64b1aa2aceb63051f0c0af47a5b66946250908275fa337df4bd443a3e6a89da5`, `ev_81d09350974e0be33cb8413c16df09c3ecbca6b92f76d5e40fff95bc9f03a3c2`, `ev_18635eb3c756383fd164bcab8dcee670f684f8901ba6258faaac9b06149f2cf5`, `ev_6df4efb33ea0505583e95bda4054f4f7efb6ba7b0c9db0cb8118a8c4515c0e07`, `ev_e441d00196ff1be35c9d53a22f09ee3033ea6a7fe238055215da28d3d862da21`, `ev_8087b646e915b04dbfd85e690a92d4c32ab4bc32b3a7a983eb900a4e6ae302ab`, `ev_a475f1c10df215a6461c5f7c37d668be18cbcd1de3a1f4862fe2acdf5d68e335`, `ev_4cc1f9816f2e82d954a80fe3991058bc058b6dc74b705767421dbf503418e1ae` |
| CD-ROM guard, DAT opener, and prompt mapping | `ev_365d9c54544fd80619dd6a20e9c4a5992a806827f73c500a66d0a74fa5c0e510`, `ev_c38ee9982edcfe66bf92ce252510589e1d015686c7cf4006c867bb6a6db11397`, `ev_9f3e3beebdcd85880333773d49a0111ed89f220e0e2c281d0977b10b8b48e2c0`, `ev_1b327f50085d0b8d355630c6ec39f08809b010b7a82e74069bc41c9fac143ac7`, `ev_98ee786cddc89562f548fbb6e9f7d8d6225c45a0ffce33fbd168ac16cdfdb537`, `ev_15a27034dbcb0dcda2efbb0ac3ea6cff69e29b31f18fd97c08d6e7d1b5232de4`, `ev_cf13656925d052f33142933bb0cb992ff69cf8212f68ce60b374ccd46a407742` |

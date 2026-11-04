---
title: "MCR-02 Structured Resource Consumers"
summary: "Evidence for which executable routines consume structured archive resources, with RVAs and call relationships from the MCR-02 investigation."
category: evidence
status: current
tags:
  - resources
  - consumers
  - mcr-02
---

# Evidence: MCR-02 structured resource consumers

- Investigation date: 2026-10-31
- Exact game edition: Asphalt Duell
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Image base: `0x400000`
- Tool: REA 6.8.0, Ghidra 12.1.2
- Classification: observed behavior separated from analyst inference below

## Question

Do the prioritized resource loaders and their downstream consumers identify
track or vehicle data, and can one pointer-adjusted resource layout be
reconstructed safely?

## Key function address map

The image base is `0x400000`; each RVA below is the VA minus that base.

| Function | VA | RVA | Role in this trace |
| --- | ---: | ---: | --- |
| `FUN_0041ac40` | `0x41ac40` | `0x1ac40` | Loads the mode-specific resource bundle and dispatches it |
| `FUN_0041eca0` | `0x41eca0` | `0x1eca0` | Receives the staging buffer and invokes the structured loader |
| `FUN_0043ab10` | `0x43ab10` | `0x3ab10` | Loads IDs 198–252, with one mutually exclusive ten-ID set |
| `FUN_0043f710` | `0x43f710` | `0x3f710` | Rewrites a 16-bit-counted pointer table relative to the bundle base |
| `FUN_0043fd70` | `0x43fd70` | `0x3fd70` | Rebuilds pointer slots over a variable-step record chain |
| `FUN_00421f10` | `0x421f10` | `0x21f10` | Consumes mode 1, 5, and 6 bundles |
| `FUN_00422290` | `0x422290` | `0x22290` | Consumes mode 3 bundles |
| `FUN_004229f0` | `0x4229f0` | `0x229f0` | Consumes mode 7–9 bundles |
| `FUN_0040cea0` | `0x40cea0` | `0x0cea0` | Writes repeated three-slot subrecords |
| `FUN_0040cf30` | `0x40cf30` | `0x0cf30` | Writes a repeated four-field record |
| `FUN_0041fce0` | `0x41fce0` | `0x1fce0` | Applies trigonometric transforms to loaded data |
| `FUN_0043bc50` | `0x43bc50` | `0x3bc50` | Converts color values and invokes the nested helper |
| `FUN_004481f0` | `0x4481f0` | `0x481f0` | Loads fixed and table-selected state resources |
| `FUN_0041cd70` | `0x41cd70` | `0x1cd70` | Calls the priority-B loaders and state selectors |
| `FUN_004017b0` | `0x4017b0` | `0x17b0` | Loads IDs 228, 230–232 and other state resources |
| `FUN_0042c030` | `0x42c030` | `0x2c030` | Selects IDs 165/166 and attaches their pointers |
| `FUN_00436ac0` | `0x436ac0` | `0x36ac0` | Selects IDs 174/175, attaches pointers, and loads audio |
| `FUN_00426c70` | `0x426c70` | `0x26c70` | Resolves IDs through a global three-word table |
| `FUN_00428e00` | `0x428e00` | `0x28e00` | Attaches selected pointers to descriptors |
| `FUN_004294b0` | `0x4294b0` | `0x294b0` | Operates on a 640-by-480 surface |

## Priority A: IDs 218–252

### Observed load path

`FUN_0041ac40` calls `FUN_0041eca0` at VA `0x41aca0` (RVA `0x1aca0`). The
wrapper records the caller-supplied data pointer and a limit derived from the
`0xd00000` size value, then calls `FUN_0043ab10`. It does not itself allocate
the resource buffer. `FUN_0043ab10` selects archive IDs, reads their indexed
lengths with `FUN_0042c870`, places the bytes in the supplied staging area,
and aligns the next start to four bytes. Allocation ownership above the
caller-supplied pointer remains unresolved.

The loader first processes IDs 198–217 in two groups, then IDs 218–225. It
reads 226 and 227 without applying either pointer helper, then reads IDs
228–232; 228–232 use `FUN_0043fd70`. It next reads one of two mutually
exclusive sets:

- when `[DAT_0046f164 + 0xcad4] == 1`, IDs 243–252;
- otherwise, IDs 233–242.

The branch is observed at VA `0x43b3e6` (RVA `0x3b3e6`), where the global
word is loaded and decremented before the conditional jump at VA `0x43b3f3`
(RVA `0x3b3f3`).
The field's game meaning is unknown. Do not combine the two branches as one
runtime bundle.

### Indexed extents

Offsets and lengths below come from the local `datfile.dat` index. The helper
column is the transform called by `FUN_0043ab10`; “none” means the bytes are
read without either pointer helper in this function.

| ID | File offset | Length | Helper / branch |
| ---: | ---: | ---: | --- |
| 218 | 305,308,794 | 470 | `FUN_0043f710`, common |
| 219 | 305,309,264 | 348 | `FUN_0043f710`, common |
| 220 | 305,309,612 | 456 | `FUN_0043f710`, common |
| 221 | 305,310,068 | 408 | `FUN_0043f710`, common |
| 222 | 305,310,476 | 358 | `FUN_0043f710`, common |
| 223 | 305,310,834 | 126 | `FUN_0043f710`, common |
| 224 | 305,310,960 | 176 | `FUN_0043f710`, common |
| 225 | 305,311,136 | 66 | `FUN_0043f710`, common |
| 226 | 305,311,202 | 2,544 | none, common |
| 227 | 305,313,746 | 4,646 | none, common |
| 228 | 305,318,392 | 574 | `FUN_0043fd70`, common |
| 229 | 305,318,966 | 1,524 | `FUN_0043fd70`, common |
| 230 | 305,320,490 | 4,832 | `FUN_0043fd70`, common |
| 231 | 305,325,322 | 2,688 | `FUN_0043fd70`, common |
| 232 | 305,328,010 | 2,152 | `FUN_0043fd70`, common |
| 233 | 305,330,162 | 1,308 | `FUN_0043f710`, flag not 1 |
| 234 | 305,331,470 | 1,574 | `FUN_0043f710`, flag not 1 |
| 235 | 305,333,044 | 1,922 | `FUN_0043f710`, flag not 1 |
| 236 | 305,334,966 | 2,054 | `FUN_0043f710`, flag not 1 |
| 237 | 305,337,020 | 2,328 | `FUN_0043f710`, flag not 1 |
| 238 | 305,339,348 | 1,404 | `FUN_0043f710`, flag not 1 |
| 239 | 305,340,752 | 1,478 | `FUN_0043f710`, flag not 1 |
| 240 | 305,342,230 | 1,670 | `FUN_0043f710`, flag not 1 |
| 241 | 305,343,900 | 396 | `FUN_0043f710`, flag not 1 |
| 242 | 305,344,296 | 324 | `FUN_0043f710`, flag not 1 |
| 243 | 305,344,620 | 1,928 | `FUN_0043f710`, flag equals 1 |
| 244 | 305,346,548 | 1,594 | `FUN_0043f710`, flag equals 1 |
| 245 | 305,348,142 | 2,882 | `FUN_0043f710`, flag equals 1 |
| 246 | 305,351,024 | 2,344 | `FUN_0043f710`, flag equals 1 |
| 247 | 305,353,368 | 3,122 | `FUN_0043f710`, flag equals 1 |
| 248 | 305,356,490 | 1,404 | `FUN_0043f710`, flag equals 1 |
| 249 | 305,357,894 | 3,018 | `FUN_0043f710`, flag equals 1 |
| 250 | 305,360,912 | 1,552 | `FUN_0043f710`, flag equals 1 |
| 251 | 305,362,464 | 412 | `FUN_0043f710`, flag equals 1 |
| 252 | 305,362,876 | 312 | `FUN_0043f710`, flag equals 1 |

### Downstream consumers

`FUN_0041ac40` dispatches the resulting buffer to `FUN_00421f10` for mode
values 1, 5 and 6, to `FUN_00422290` for mode 3, and to `FUN_004229f0` for
modes 7–9. `FUN_00421f10` reads a count and iterates entries with a stride of
`0x1b` dwords (108 bytes). Per entry it creates three repeated subrecords
through `FUN_0040cea0`, writes another four-field record through
`FUN_0040cf30`, and calls `FUN_0041fce0`. The latter applies sine/cosine
transforms and calls `FUN_0043bc50`, which converts color values and invokes
`FUN_0043f710` on a nested pointer selected through its arguments.

These are observed structured-object and transform operations. Calling them
triangle-like or world-geometry fields is an inference. No direct evidence
links an individual ID in 218–252 to track selection, checkpoints, collision
boundaries, steering, or a vehicle identity.

## Priority B: IDs 120–124, 172–174, 179–181 and associated groups

### Loader and ID selection

`FUN_004481f0` is called from `FUN_0041cd70`. It reads fixed IDs in the order
124, 120, 121, 122, 123, then reads local ID arrays:

- 158–166 (9 IDs);
- a permutation of 167–171 (5 IDs);
- 175–178 (4 IDs);
- explicit 172, 174, 173;
- explicit 179, 180, 181;
- 182–189 (8 IDs).

`FUN_0043fd70` is applied to IDs 158–178 and 180. IDs 179 and 181 are copied
without that helper; IDs 182–189 are copied without it. The function also
loads audio IDs 194 and 195 through `FUN_00442d00`.

The vtable call at VA `0x448218` passes `0x74`, but its return value is not
used as the buffer pointer in the subsequent loads. `FUN_004481f0` copies
resources into its caller-supplied `param_1`. Its caller first gets a pointer
from an indirect vtable call at `0x41ce20` and passes that pointer at
`0x41ce2b`; the allocation/ownership behavior behind that vtable method is
not identified.

| ID | File offset | Length | Transform in `FUN_004481f0` |
| ---: | ---: | ---: | --- |
| 120 | 295,774,883 | 1,998 | none |
| 121 | 295,776,881 | 2,332 | none |
| 122 | 295,779,213 | 4,142 | none |
| 123 | 295,783,355 | 3,420 | none |
| 124 | 295,786,775 | 320 | none |
| 158 | 301,200,156 | 113,536 | `FUN_0043fd70` |
| 159 | 301,313,692 | 43,168 | `FUN_0043fd70` |
| 160 | 301,356,860 | 60,114 | `FUN_0043fd70` |
| 161 | 301,416,974 | 107,752 | `FUN_0043fd70` |
| 162 | 301,524,726 | 121,092 | `FUN_0043fd70` |
| 163 | 301,645,818 | 80,606 | `FUN_0043fd70` |
| 164 | 301,726,424 | 57,122 | `FUN_0043fd70` |
| 165 | 301,783,546 | 76,800 | `FUN_0043fd70` |
| 166 | 301,860,346 | 153,284 | `FUN_0043fd70` |
| 167 | 302,013,630 | 31,738 | `FUN_0043fd70` |
| 168 | 302,045,368 | 82,060 | `FUN_0043fd70` |
| 169 | 302,127,428 | 32,394 | `FUN_0043fd70` |
| 170 | 302,159,822 | 76,038 | `FUN_0043fd70` |
| 171 | 302,235,860 | 101,620 | `FUN_0043fd70` |
| 172 | 302,337,480 | 89,638 | `FUN_0043fd70` |
| 173 | 302,427,118 | 15,692 | `FUN_0043fd70` |
| 174 | 302,442,810 | 127,346 | `FUN_0043fd70` |
| 175 | 302,570,156 | 42,894 | `FUN_0043fd70` |
| 176 | 302,613,050 | 159,262 | `FUN_0043fd70` |
| 177 | 302,772,312 | 57,154 | `FUN_0043fd70` |
| 178 | 302,829,466 | 105,200 | `FUN_0043fd70` |
| 179 | 302,934,666 | 120 | none |
| 180 | 302,934,786 | 5,508 | `FUN_0043fd70` |
| 181 | 302,940,294 | 930 | none |
| 182 | 302,941,224 | 242,732 | none |
| 183 | 303,183,956 | 240,388 | none |
| 184 | 303,424,344 | 251,864 | none |
| 185 | 303,676,208 | 255,104 | none |
| 186 | 303,931,312 | 238,542 | none |
| 187 | 304,169,854 | 242,540 | none |
| 188 | 304,412,394 | 233,140 | none |
| 189 | 304,645,534 | 250,086 | none |

### Consumers and context

At VA `0x41ce2b`, `FUN_0041cd70` calls `FUN_004481f0`; at `0x41ce38` it calls
`FUN_004017b0`; at `0x41ce49` it calls `FUN_0042c030`; and at `0x41ce56` it
calls `FUN_00436ac0`. This parent then scans eight descriptors at stride
`0x6c`, checks sentinel fields at `+4` and `+0x0c`, and dispatches through
indirect methods. `FUN_0041d020` also calls `FUN_004017b0`; both parents are
called by `FUN_00419580`.

`FUN_00426c70` looks up an ID in a global three-word table and returns the
pointer associated with the current table bank. `FUN_0042c030` selects IDs
165 and 166 and attaches them to two `0x30`-byte descriptors through
`FUN_00428e00`. `FUN_00436ac0` selects IDs 174 and 175, attaches those
pointers similarly, then loads audio ID 194. Both paths call
`FUN_004294b0`, which operates on a 640-by-480 surface.

The screen-surface path and descriptor dispatch make a menu/setup or other
interface state plausible, but that classification is inferred. The evidence
does not identify a track or vehicle. `FUN_004017b0` also loads IDs 228, 230,
231 and 232 through `FUN_0043fd70`, plus ID 152 through `FUN_004297d0`; it
computes min/max values from a separate eight-entry global table. Those bounds
are not shown to be read from the four just-loaded resources.

## Pointer-adjustment behavior

### `FUN_0043fd70` (RVA `0x3fd70`)

The helper reads a 32-bit count at `+4`, treats non-positive signed counts as
empty, starts slots at `+8`, and starts records at `+8 + count * 4`. For each
record it stores the current record address in a slot and advances using the
32-bit value at record `+0x0c`. It returns 1. It does not inspect the original
slot words or allocate memory.

### `FUN_0043f710` (RVA `0x3f710`)

This separate helper reads a signed 16-bit count at `+0`, reads a 16-bit field
at `+4`, and uses a 32-bit table beginning at `+12`. It adds the resource
base to every table entry, writes a pointer to the table end at `+0`, a
pointer to the table start at `+4`, and packs the original two 16-bit fields
into `+8`. It does not allocate or validate bounds.

Instruction-level checks include the count read at VA `0x43f71f` (RVA
`0x3f71f`), the signed extension at VA `0x43f72a` (RVA `0x3f72a`), the table
start at VA `0x43f727` (RVA `0x3f727`), and the table-end calculation at VA
`0x43f734` (RVA `0x3f734`). The signed `JLE` at VA `0x43f737` (RVA
`0x3f737`) skips the entry loop for non-positive counts. Inside the loop,
the dword is read at VA `0x43f73c` (RVA `0x3f73c`), the resource base is
added at VA `0x43f741` (RVA `0x3f741`), and the adjusted entry is written at
VA `0x43f744` (RVA `0x3f744`). The table-end and table-start pointers are
written at VAs `0x43f74c`/`0x43f750` (RVAs `0x3f74c`/`0x3f750`); the packed
16-bit header fields are copied to `+8` at VA `0x43f757` (RVA `0x3f757`).
The listing spans 80 bytes and contains no call instruction, allocation,
I/O, or bounds check. These are observed memory operations; interpreting
entries as resource-relative offsets is inferred from the base addition and
loader call sites.

For IDs 218–225 and whichever 10-entry branch is selected, all table counts
fit their local resources. Some table values exceed the current resource
length. Modeling the loader's contiguous four-byte-aligned buffer showed that
some of those `base + value` targets fall into the next loaded resource;
others land in alignment padding or outside the modeled bundle. For branch
233–242, the scan found 27 values beyond their source extents: 13 target a
later resource, 13 land in alignment padding, and 1 is beyond the modeled
bundle. For branch 243–252, it found 29: 15 target a later resource, 12 land
in padding, and 2 are beyond the modeled bundle. The target semantics of
these values are unresolved, so this helper family is not modeled as
self-contained offsets.

Observed cross-resource target groups, expressed only as IDs, are:

```text
common: 201→202, 204→205, 207→208, 210→211, 214→215, 217→218,
        219→220, 224→225
branch 233–242: 233→234, 237→238, 238→239, 241→242
branch 243–252: 243→244, 248→249, 250→251, 251→252
```

These are pointer-target relationships under the observed loader layout, not
semantic parent/child relationships. The pointer-adjustment code and local
resource extents support the address mapping; any higher-level meaning is
unverified.

The `FUN_0043fd70` helper also has two callers (`FUN_004340b0` and
`FUN_00436e60`) that load ID 138. A third mode helper, `FUN_0041d6b0`, uses
`FUN_0043f710` on ID 155 or 156 depending on the same global flag. These
additional paths reinforce that the helpers are shared transforms, not
track-specific parsers.

## Candidate ranking

| Rank | Resource family | Candidate role | Confidence and alternatives |
| ---: | --- | --- | --- |
| 1 | IDs 218–252, with 233–242 / 243–252 as alternatives | Possible scene/world or model data, hence the strongest current track investigation lead. | Low for “track”: the downstream path builds three-slot records and applies transforms, but it could be vehicle, prop, preview, or other object data. No track selection, checkpoints, collision boundary, or surface data was tied to a specific ID. |
| 2 | IDs 158–180 | Shared structured objects consumed in the state/setup path. | Low for either track or vehicle. The observed 640-by-480 surface and descriptor flow make interface/setup assets plausible; there is no vehicle selection or physics link. |
| 3 | IDs 228–232 | Structured resources loaded in the same state path and in the 218–252 loader. | Low for track/vehicle; one loader uses them alongside eight-entry bounds and audio, but the bounds come from a separate global table. |

The candidate evidence is bounded as follows:

- **IDs 218–252:** their individual indexed extents are listed above. They
  enter through `FUN_0043ab10` (RVA `0x3ab10`), reached from
  `FUN_0041eca0` (RVA `0x1eca0`); mode dispatch reaches
  `FUN_00421f10` (`0x21f10`), `FUN_00422290` (`0x22290`), or
  `FUN_004229f0` (`0x229f0`), then the transform path through
  `FUN_0041fce0` (`0x1fce0`) and `FUN_0043bc50` (`0x3bc50`). Observed
  fields include counts, pointer tables, 108-byte entry strides, repeated
  three-slot subrecords, and transform inputs. The mapping of those fields to
  any particular ID remains incomplete. Alternative roles include vehicle,
  prop, preview, or other shared object data. Confidence is high for a
  structured bundle and low for a track classification.
- **IDs 165, 166, 174, and 175:** their indexed extents are in the priority-B
  table. `FUN_004481f0` (RVA `0x481f0`) loads the group, and
  `FUN_0042c030` (`0x2c030`) or `FUN_00436ac0` (`0x36ac0`) selects and attaches
  the indicated pointers through `FUN_00428e00` (`0x28e00`). The payload
  fields themselves remain unknown; the surrounding path also reaches a
  640-by-480 surface operation. Interface/setup graphics are one plausible
  interpretation, with vehicle previews or props as alternatives. Confidence
  is low for either track or vehicle data.
- **IDs 228–232:** their individual extents are in the priority-A table.
  `FUN_0043ab10` (RVA `0x3ab10`) applies `FUN_0043fd70` (`0x3fd70`), while
  `FUN_004017b0` (`0x17b0`) loads IDs 228, 230, 231, and 232. The bounded
  record-chain structure is observed, but `FUN_004017b0`'s min/max values
  come from a separate global table. They could be shared state or object
  data; no track or vehicle consumer is established. Confidence is low.

No track or vehicle resource is confirmed. No vehicle-specific steering,
collision, physical parameter, or selection consumer was identified. The
highest-priority next experiment is to trace the values in the 108-byte
records and the fields used by `FUN_0041fce0` back to individual resource
starts, then check whether a consumer reads collision, surface, checkpoint,
or vehicle-motion fields.

## Relationship map

```mermaid
flowchart LR
  A[41ac40 / 1ac40] --> B[41eca0 / 1eca0]
  B --> C[43ab10 / 3ab10]
  C -->|F710: 198–225 and selected 10-ID set| D[relative pointer tables]
  C -->|FDD: 228–232| E[variable-step record chains]
  C --> F{flag at global +0xcad4}
  F -->|not 1| G[IDs 233–242]
  F -->|1| H[IDs 243–252]
  G --> D
  H --> D
  B --> I[41ac40 mode dispatch]
  I --> J[421f10 / 21f10]
  I --> K[422290 / 22290]
  I --> L[4229f0 / 229f0]
  J --> M[41fce0 transforms]
  K --> M
  L --> M
  M --> N[43bc50 color and object state]
  O[41cd70 / 1cd70] --> P[4481f0 / 481f0]
  P -->|FDD groups| E
  O --> Q[4017b0 / 17b0]
  Q -->|IDs 228,230–232| E
  O --> R[42c030 and 436ac0]
  R --> S[426c70 ID lookup + 428e00 attachments]
```

The diagram shows observed call/data flow. It does not assign game-object
names to the resources. “F710” and “FDD” distinguish the two helpers by RVA
family only.

## Reproduction

The archive extents and helper-chain counts can be rechecked without executing
the game:

```sh
sha256sum original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

`record-chain-local-asset` validates the 28 local `FUN_0043fd70` resources;
`asphalt-duell-record-chain` exercises synthetic valid, truncated, oversized,
out-of-bounds, overflowing, and incorrect-boundary fixtures. The CTest uses
skip code 77 when the local archive is missing.

## Limitations and open questions

- `FUN_00419580` pseudocode reports a decompiler restart warning; its state
  names and complete control flow are not established.
- Some indirect calls in `FUN_0041cd70`, `FUN_004017b0`, `FUN_0042c030`, and
  `FUN_00436ac0` have unresolved targets. Ghidra caller/callee inventories
  report this coverage limitation.
- The exact allocation owner behind vtable slots `+0x20` and `+0x24` is
  unresolved. The resource loaders receive writable pointers and copy bytes
  into them.
- The 32-bit pointer tables transformed by `FUN_0043f710` are not safe to
  decode as per-resource file offsets; some targets cross indexed extents.
- No individual resource has been validated as a track, vehicle, checkpoint,
  surface, collision mesh, or vehicle-physics structure.
- The project remains static-only; no original executable was run and no
  local asset bytes are included in Git.

## REA/Ghidra evidence

All functions use Ghidra's default `FUN_...` names. Pseudocode is a
decompiler hypothesis; assembly and exact ID call sites are used for the
structural claims.

| Finding | Evidence IDs |
| --- | --- |
| `FUN_0043ab10` identity, ID loads, branch and call sites | `ev_887df21584414d30b91ec2d95d56b8f159b33863d5c21f85f6051e0c39d7f52e`, `ev_a70831662a30095bdba2f2c036ef54d63996cfc6fe4f52e4302a8e41e3e6cc5f`, `ev_9f268dc66318abf51d26e303e0b8cb2e82e36c55870259ab8bfed769aa40177c`, `ev_36b9a92464ea1a847b62c8ff070a5a908bda841c16546c03c6be2dbc5e1e1ff0` |
| `FUN_0041eca0` wrapper and `FUN_0041ac40` consumer | `ev_1e2d8149f11c81c3d66374aaaa1c3a782bec286fe908a8f2a41d95b0ed52e290`, `ev_fe3eb5091a856426bc02a81d76b28038f2b9d23e50aad5506f333b98da3a7cce`, `ev_246edc1b2c7d07e5412e73153592854d2081c8bd1eab36cd65fdc5e4b9499e28` |
| `FUN_00421f10`, three-slot helpers, and `FUN_0041fce0` | `ev_d07fe1249f09bc566cb7167c847e2f8df5d70fc235055fa1721b8cec20a686b0`, `ev_cd7471e98364e0a0df4c1fc1d62ac3f10c81a799d583db18909c6bd1ff430cd1`, `ev_84e9cb7218ded23c946da8c349adfd36984ea4cdb55b1ff9ac905487163d6d5c`, `ev_3dc359a1b8a38292e6bcb2639cd5d956d90a30125ac7b47a385156e6792f427b`, `ev_9fda75e1e9756ed6c8edeb8c5c9fe56fd02cea87ce586d2e0c50fc29249b6a32` |
| Alternate A mode consumers | `ev_3897835b65077dd84e842ad5d1d36d320545854dff0d19c766430c7ddc14a2c4`, `ev_3c4e0bb69c5ce2e3f0807956e13ccd0ab5bbbba1738d0d9377e5b2f60fc1e82d` |
| `FUN_0043f710` relocation behavior and callers | `ev_377f66ec058c7faa6688bdbe2e27dcb5b482093c29199dabe881d100b16125cd`, `ev_bd6a844b083a520e3bb12c367fdd1e79be291b3ace3d38b8b2bb4daef2ea4925`, `ev_97aaf91eff03a3fde9f74a3023f1619c3d4fa78ea7e6cd6501498f4e23571d73` |
| `FUN_0043fd70` body and direct callers | `ev_628089f2c408238aaa6c5ba02e71f1c154ee869049dcf332ebf2aeaec1e67a05`, `ev_e0571a85d4fc79902f335eecbcddd452777dddf82aa908598fb5cfd49aab65ff`, `ev_3f3d3751ef030417ca72587f651b90b84558fd9570f2cf3056f0eb9d6fb23c98`, `ev_0ecdb59d26cf7fa61f3e88c7538098bd2c56b2a9dadd52bfac47e37c1a98a37f` |
| `FUN_004481f0`, `FUN_0041cd70` and instruction-level dispatch | `ev_78c9a52c7ff911f4c1bf92192b182b565b95e191d149fe321e248dc14ecd0d70`, `ev_3f5637253a55b9435589680ee2b758c287c927177ce46a8c3a36394e69ee291f`, `ev_a586f550f10a0040cf2f844906bd625d2ddb80919d57b53c43cfdbda4c6d68e8`, `ev_10d1ffc2f651eb77f829bcf3ccd72e99a56384252ee3a0e7f80a0dfe346c12e9`, `ev_819a3c45eeb60e082aba34dec77849f09af9ed60d0dd20b381d16e9f8eb12bea` |
| B-family pointer consumers and ID lookup | `ev_66771bca257b227fa921d3ba522fe734ab7e8bfb09b515018b45baeafc165471`, `ev_13714d34d6ecf5e6e7ad01e57025d20ae652f4832e6f5f4f6b7ec69d5371ea37`, `ev_4d3ebf761411b27ab76193ffead73434049ab5de648dc0d97d9504b2dda65021`, `ev_98ee786cddc89562f548fbb6e9f7d8d6225c45a0ffce33fbd168ac16cdfdb537`, `ev_5ba314d122355ac2bdb17b2cfe0dfbdd01782066dc144ad5d925e119f024e268`, `ev_1797df69f38fae5a02ec5cbd6b1294197f1edc59445116a069fb184807f2b0a8` |
| Additional ID 138 and ID 155/156 helper paths | `ev_859bb7bcad4dc0b937f249fa8af761128ace1656ad8f33a464b1b56e3dd52f39`, `ev_ee67a9cb831f6ec4808d1e93bc5a63269b16d26431d907edd26f3a3ed7235ef3`, `ev_b6a2eec85cd72eafbff6577b8c97f171e37f001a31a45d5e8eb7189abce8df73` |

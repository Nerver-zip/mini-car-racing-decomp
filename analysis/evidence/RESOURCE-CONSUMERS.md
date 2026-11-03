---
title: "Prioritized Archive Consumers"
summary: "RVA-level list of executable routines that consume archive resources, used to choose what to investigate next. Ghidra default names are retained."
category: evidence
status: current
tags:
  - resources
  - consumers
  - rva
---

# Evidence: prioritized archive consumers for MCR-02

All RVAs below use the image base `0x400000` and the executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
Ghidra's default `FUN_...` names are retained; no semantic function names are
invented.

The ranking prioritizes work that can close the track/vehicle content gap.
Confidence describes the static observation, not the proposed resource role.
The listed ID groups are not mutually exclusive; one archive entry can be
consumed by more than one function.

| Rank | Resource IDs | Consumer (RVA) | Observed behavior | Confidence | Next experiment |
| ---: | --- | --- | --- | --- | --- |
| 1 | 218–252 | `FUN_0043ab10` (`0x3ab10`), reached through `FUN_0041eca0` (`0x1eca0`) | Loads a repeated group of indexed resources and invokes `FUN_0043f710` for pointer-table adjustment. This is a structured data group; no track or vehicle label is established. | High for ID/group loads and helper calls; unknown semantic role | Trace fields read from the loaded objects into scene, geometry, and vehicle setup callers; compare lengths and local signatures for each ID |
| 2 | 120–124, 172–174, 179–181, plus dynamic IDs | `FUN_004481f0` (`0x481f0`), reached by `FUN_0041cd70` (`0x1cd70`) | Loads multiple IDs and calls pointer-adjustment helpers. The parent processes eight descriptors; the role is unknown. | High for observed loads and pointer adjustment; unknown semantic role | Follow the eight descriptors into their consumers and determine whether any are track or car state |
| 3 | 110–121 | `FUN_00445320` (`0x45320`) and `FUN_00440020` (`0x40020`) | Reads indexed groups, consumes three-byte records, and writes 16-bit converted values. This may be display/color data, but no user-facing type is confirmed. | High for record conversion; medium for display/color interpretation | Trace the converted buffers to their callers and determine whether they feed UI, palette, or another subsystem |
| 4 | 190–196 (`0xbe`–`0xc4`) | `FUN_00442d00` (`0x42d00`) and `FUN_00442e50` (`0x42e50`) | Selects indexed bytes, obtains resource length, creates a DirectSound buffer, and copies resource data into it. Several call sites provide constants in this ID range. | High for DirectSound consumption; individual sound roles unresolved | Finish the constant-ID call-site map, then inspect local headers without exporting or committing audio |
| 5 | 139 | `FUN_00450040` (`0x50040`) and `FUN_0043f2b0` (`0x3f2b0`) | Reads 16 groups of 32 rows, each row containing a count and three-byte records; converts each record's 16-bit color field. The payload type is not confirmed. | High for structure and color conversion; low for image-like role | Trace the converted object to a draw call and test whether any row/record value maps to a screen coordinate |

The short helper `FUN_0043fd70` (RVA `0x3fd70`, 47-byte body) is called from
`FUN_0043ab10` and `FUN_004481f0`. Its observed code reads a count at
`param_1 + 4`, writes pointer values into slots starting at `param_1 + 8`, and
advances through records using the 32-bit dword at offset `+0xc` from each
record. Calling this pointer-table adjustment is an interpretation of the
observed writes; the exact object schema and the meaning of that step value
remain unknown. Ghidra pseudocode and assembly are
`ev_3f3d3751ef030417ca72587f651b90b84558fd9570f2cf3056f0eb9d6fb23c98` and
`ev_e0571a85d4fc79902f335eecbcddd452777dddf82aa908598fb5cfd49aab65ff`;
direct caller references are
`ev_0ecdb59d26cf7fa61f3e88c7538098bd2c56b2a9dadd52bfac47e37c1a98a37f`.
The call sites include VA `0x43b0a0` (RVA `0x3b0a0`) in
`FUN_0043ab10` and VA `0x4484c0` (RVA `0x484c0`) in `FUN_004481f0`. See the
[MCR-02 structured-resource map](MCR-02-STRUCTURED-RESOURCE-MAP.md) for the
complete loader paths, indexed extents, candidate ranking, and limitations.

Evidence for IDs 218–252: `FUN_0043ab10` pseudocode
`ev_6d2c752daa9a55e1d62c95294ac4e5e2045c78a8bdaece2a867d996511236978`,
procedure identity `ev_6ef36fe1a29bf66a5e0810da64ea88be92963f546dbfc21099361ae8c76fa38a`,
and caller references
`ev_ff055bfb1fe5cb3309e80660d8a785573f51b711a4df112e506e9e2cdb65f15b`.
The wrapper evidence is `ev_8ad9d610a8fbb24444ccdd8d3119654fe4ddcd85fdcd23013416e8ffb4e86558`
and `ev_2cc75f5cc2be913480804880f21ee0803df6f9342ca0dac259610d8d05f1141d`.
The related `FUN_0043f710` helper is supported by pseudocode
`ev_b4059da11140c3279cb9f22db264e46c77faac5e54dba19287affa92f1e9aded`
and identity `ev_dd95fd15ccb85bfd33a6ac51c4a0b833132853076d4e51f9c5d9fc2b6e0196a6`.

Evidence for the second group: `FUN_004481f0` pseudocode
`ev_bc773a6387244cef26d6e244da1c28856d49d9cbb895fc6e837a87d2f61354ae`,
identity `ev_0c3cca887bf66da5e61120ffda14b38846f292c90aaae094f6174d9399122b16`,
and callers `ev_33c3309c4ddc55bcb1a268610698fb25fae3a795b385f08977ff5078c0b33db0`.
The parent pseudocode is `ev_0eb317b75bf0c880d3900d5b0422efc8feff72867ab7dce832ab7b583bc7420e`.

Evidence for IDs 110–121: `FUN_00445320` pseudocode
`ev_25efe113d232de84dc952cbedc9ec4919615bb36e6d7d173b941b82a1f01f0e4`,
and `FUN_00440020` pseudocode
`ev_cfc58fccad7b98a0ee5bb4bbeaa7e5fae2d499d41e52e55ad853418a0dbbcf54`.

Evidence for the DirectSound path: `FUN_00442d00` pseudocode
`ev_eaa6815192318e43848bf0ba273eb6150c168b4bca7a03ef99958f414542cfce`,
`FUN_00442e50` pseudocode
`ev_408b7f36bc7bbd216d0787455eae1651725208c1feb6cd02635fabf0bdb5d2d3`,
and direct ID call-site listings
`ev_ed2360b8fd8cadce5489a4ef30685507f13aa03d1aa9e1cf8a1ec91b82aec648`,
`ev_8821b893f32a848ff765dde057d330fb6ed07389fa3c128c025901f9d55577f2`,
`ev_b4d5e50499aa09638a59a422a2036122881e004f5c3aade59467231c93734b7c`,
`ev_b7c82328e5004ea5edb5eff3d7e06a543e1452e857898245dbf86b4abd9f21a2`,
and `ev_fd0ebeb4bd0d467333d337331e3a9c432226ffc2bcad1af0e77ec64e4c384074`.

The resource-139 evidence and remaining semantic unknowns are in
[`RESOURCE-139.md`](RESOURCE-139.md). No track or vehicle resource has yet been
identified. The RIFF/WAVE signature at ID 366 has not been linked to the
DirectSound consumer.

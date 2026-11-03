---
title: "Asphalt Duell Disc and Executable Inventory"
summary: "Hashes and inventory of the Asphalt Duell disc image, game executable and launcher that define the canonical reference build. Consult for artifact identity (verification level 1)."
category: evidence
status: current
tags:
  - artifacts
  - hashes
  - provenance
---

# Evidence: Asphalt Duell disc and executable inventory

- Investigation date: 2026-10-31
- Exact game edition: Asphalt Duell disc image; no eGames Mini Car Racing
  installation was present for comparison
- ISO SHA-256: `13eec494961523f631bf50e55ad16674afde8caf97c063a469deec62e1ce5fee`
- Game executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Launcher SHA-256: `710d228bef1c5e6b2273d5526754fff62986f35fc8a1386695205f6852b3355e`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Tools: `tools/inventory.py`, bsdtar 3.8.10, `file`, REA 6.8.0, Ghidra 12.1.2
- Classification: observed artifact identity and static launcher behavior

## Observations

- The ISO is ISO 9660 with volume label `ASPHALTDUELL`, size 527,431,680
  bytes. Its listing has 1,495 files and 22 non-root directories.
- The `DirectX/` subtree contains 1,424 files, `Manual/` contains 64, and the
  root contains seven files: `AsphaltDuell.exe` (512,000 bytes), `StartUp.exe`
  (217,088 bytes), `datfile.dat` (475,009,693 bytes), `Autorun.inf` (50
  bytes), and `dsetup.dll`, `dsetup16.dll`, `dsetup32.dll`.
- The loose `original/asphalt-duell/AsphaltDuell.exe` hash matches the file
  streamed from the ISO. `StartUp.exe` and `datfile.dat` were extracted locally
  under the ignored `extracted/` tree. None of these bytes is tracked by Git.
- `tools/inventory.py original/asphalt-duell` reports the ISO as an
  unrecognized container and the loose executable as PE, x86, PE32. `file`
  independently identifies the game and launcher as 32-bit Intel GUI PEs.
- `Autorun.inf` contains `open=Startup.exe` and `icon=Startup.exe`.
- Ghidra finds `CreateProcessA` in launcher function `FUN_00401a0e` (VA
  `0x401a0e`, RVA `0x1a0e`). The function reads a `PatchPath` value; when that
  value is unavailable, it appends the strings `AsphaltDuell` and `.exe`.
  It passes the resolved path to `CreateProcessA`. This establishes the
  launcher role statically, without running it.
- The launcher imports six DLLs and 83 functions. Its imports include
  `CreateProcessA`, registry access, `ShellExecuteA`, and `DSETUP.dll` ordinal
  5. `ShellExecuteA` has no resolved caller in the analyzed image; the
  observed handoff uses `CreateProcessA`.
- The game PE is PE32 x86, GUI subsystem, image base `0x400000`, and four PE
  sections. Its COFF timestamp reports 1999-05-11; this is build metadata, not
  independent proof of release date. Linker version is 6.0. Its entry point is
  RVA `0x5326e` (VA `0x45326e`). It has 7 imported DLLs and 102 imports, with
  no delay imports. The import inventory is in
  `analysis/evidence/STARTUP-AND-PLATFORM.md`.
- Section layout from the PE header:

  | Section | RVA | Virtual size | File offset | Raw size |
  | --- | ---: | ---: | ---: | ---: |
  | `.text` | `0x1000` | `0x5aa65` | `0x1000` | `0x5b000` |
  | `.rdata` | `0x5c000` | `0x4fd2` | `0x5c000` | `0x5000` |
  | `.data` | `0x61000` | `0x11238` | `0x61000` | `0xf000` |
  | `.rsrc` | `0x73000` | `0xc5e0` | `0x70000` | `0xd000` |
- The export and debug directories are zero-sized; COFF symbols and line
  numbers are stripped. A string names the Microsoft Visual C++ Runtime
  Library and the PE linker field is 6.0, but this does not identify a precise
  compiler/runtime build. No packer or obfuscator was identified. Standard
  section names and successful static decompilation do not prove the image is
  unpacked.
- The bundled DirectX installation payloads and DSETUP files are disc content;
  they are not evidence that the game imports every bundled DLL.

## Hypotheses and unknowns

- Confirmed path: disc autorun -> `StartUp.exe` -> `CreateProcessA` with an
  `AsphaltDuell.exe` path. The target was not executed.
- No eGames edition is present, so edition comparison and transfer of offsets
  to that build remain unverified.
- File names, release metadata and resource formats outside the disc listing
  were not inferred from the launcher.

## Reproduction

From the repository root:

```sh
python3 tools/inventory.py original/asphalt-duell
file 'original/asphalt-duell/Asphalt Duell.iso' original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/StartUp.exe
objdump -h original/asphalt-duell/AsphaltDuell.exe
objdump -p original/asphalt-duell/AsphaltDuell.exe
bsdtar -tf 'original/asphalt-duell/Asphalt Duell.iso'
bsdtar -xOf 'original/asphalt-duell/Asphalt Duell.iso' Autorun.inf
bsdtar -xOf 'original/asphalt-duell/Asphalt Duell.iso' AsphaltDuell.exe | sha256sum
git check-ignore -v original/asphalt-duell/AsphaltDuell.exe extracted/asphalt-duell/datfile.dat
```

No command in this investigation executes a game binary or writes into the
original or extracted trees.

## REA evidence

Launcher identity/imports: `ev_d5e577a1ec011c95d0b046ea91104620da24ab69e8e2bd20cc746977bb0d147d`.
Launcher entry function: `ev_4b7815c5afa5c65dc8504bf3788faa38142a6713c599bc5083642adc6df931d7`.
Launcher path construction and `CreateProcessA`: `ev_f9257fc102a0d71dc923eb443c1c8a7b16ef9a9f81424aa7f849ac4b53a86a00`.
The `AsphaltDuell` string reference and launcher function extent are recorded
in `ev_2bcb205986b7d524bf5f87284f0873fe0c5b83a8d90837ab8b0e4596e3dcea37`
and `ev_91e3fd22b319c38fc223b6262ebede72327fb598c55c48cff20c16aa3a4c9a9d`.

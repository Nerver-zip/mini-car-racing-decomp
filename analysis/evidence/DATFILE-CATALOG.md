---
title: "Bounded datfile.dat Catalog Evidence"
summary: "Metadata-only catalog of the 425 datfile.dat resources (extents, signatures, bounded entropy samples) and how to regenerate it."
category: evidence
status: current
tags:
  - datfile
  - catalog
---

# Evidence: bounded `datfile.dat` catalog

- Investigation date: 2026-10-31
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Archive SHA-256: `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`
- Archive size: 475,009,693 bytes
- Catalog: [`datfile-catalog.json`](datfile-catalog.json)

## Reproduction

With the local extracted archive present:

```sh
cmake --preset dev
cmake --build --preset dev
./build/dev/mcr_datfile_catalog extracted/asphalt-duell/datfile.dat --sample-bytes 256 > analysis/evidence/datfile-catalog.json
```

The command reuses `parse_datfile_index()`. It reads the 3,400-byte index,
then seeks to each indexed entry and reads at most the requested sample size
(default 256 bytes; maximum 4,096). It does not load the 475 MB archive into
memory. The generated JSON contains offsets, lengths, signatures, sample
lengths, entropy estimates, length buckets, 64-ID windows, and repeated
eight-byte-prefix groups as IDs only. It contains no payload bytes, sample
hex, input path, or artifact hash.

The output is deterministic for the same archive and sample limit: entries
are ordered by ID; summary categories have fixed order; prefix clusters are
ordered by their first ID. Entropy is Shannon entropy over the bounded sample
and is rounded to six decimal places.

To inspect the WAV metadata for entry 366 without loading the full archive,
read only its eight-byte index record and the indexed payload:

```sh
python3 - <<'PY'
import io, struct, wave
from pathlib import Path

with Path('extracted/asphalt-duell/datfile.dat').open('rb') as archive:
    archive.seek(366 * 8)
    offset, length = struct.unpack('<II', archive.read(8))
    archive.seek(offset)
    payload = archive.read(length)
with wave.open(io.BytesIO(payload), 'rb') as wav:
    print(offset, length, wav.getnchannels(), wav.getframerate(),
          wav.getsampwidth(), wav.getnframes(), wav.getcomptype())
PY
```

## Results

- All 425 extents were read from the validated index and cataloged.
- Recognized entry-start signatures: one RIFF/WAVE (ID 366); 424 were
  `unknown` among the supported signatures.
- A bounded standard-library read of entry 366 reports mono, 22,050 Hz,
  8-bit PCM, and 12,384 frames. The entry is 12,428 bytes at offset
  474,371,357. This identifies its media header only; it does not identify
  every native reference to the numeric ID as a WAV lookup.
- Sample entropy across entries: minimum 0.965202, maximum 7.116328, mean
  4.660824 bits per byte.
- Length buckets: 40 below 1 KiB; 38 from 1 KiB to below 4 KiB; 103 from
  4 KiB to below 16 KiB; 150 from 16 KiB to below 64 KiB; 26 from 64 KiB to
  below 256 KiB; 13 from 256 KiB to below 1 MiB; 55 at least 1 MiB.
- The largest repeated eight-byte sample-prefix group contains IDs 253–356
  (104 entries). The report stores the IDs and group size, not the prefix
  bytes.

## Interpretation limits

Signature matching checks only the start of the bounded sample against common
container and media signatures. `unknown` means no supported signature was
recognized there. Entropy and shared prefixes are descriptive features only;
they do not establish compression, a resource type, or shared semantics. The
mapping of IDs 253–356 to per-driver model selections is established
separately in the [MCR-04 evidence note](MCR-04-SEMANTIC-RESOURCE-RECONSTRUCTION.md);
other prioritized consumer paths are recorded in
[`RESOURCE-CONSUMERS.md`](RESOURCE-CONSUMERS.md).

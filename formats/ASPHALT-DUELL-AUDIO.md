---
title: "Asphalt Duell audio formats"
summary: "Pinned DirectSound buffer formats and bounded native PCM decoding."
category: specification
status: in-progress
tags:
  - audio
  - formats
---

# Asphalt Duell audio formats

For executable SHA-256
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`,
`FUN_00442b50` (RVA `0x42b50`) initializes a primary PCM format at
`0x442c5c..0x442c92`: stereo, 22,050 Hz, 16 bits, block alignment 4 and
88,200 bytes/s. At `0x442cbe..0x442cf3` it initializes the secondary format:
PCM, mono, 22,050 Hz, 8 bits, block alignment 1 and 22,050 bytes/s. U8 PCM
uses unsigned samples centered at 128 under the Windows PCM convention.

`FUN_00442d00` (`0x442d48..0x442dca`) selects an archive resource, uses its
full byte length in the buffer descriptor and passes the secondary format to
`CreateSoundBuffer`. `FUN_00442e50` (`0x442e74..0x442f44`) locks the buffer,
reads archive bytes directly into the returned segments, and unlocks it.
This path has no observed RIFF parsing or header stripping. It does not prove
that every candidate ID is an audio resource or that a WAVE header should be
treated as metadata by the original.

Native `decode_original_pcm_u8` explicitly decodes raw secondary-buffer data;
`decode_pcm_wave` separately accepts bounded RIFF/WAVE integer PCM (8/16 bit,
mono/stereo) when a caller has established that the payload is a WAVE file.
Neither performs filesystem access or writes decoded media. Original event-to-
resource mapping, loop points, runtime buffer parameters and audible output
remain unverified; see [race audio evidence](../analysis/evidence/MCR-11-2-RACE-AUDIO.md).

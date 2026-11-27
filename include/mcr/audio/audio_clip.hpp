#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::audio {

// Interleaved normalized PCM. Decoding is in-memory and independent of I/O.
struct AudioClip {
    std::uint32_t sample_rate{};
    std::uint16_t channels{};
    std::vector<float> samples;
};

// FUN_00442b50 initializes the secondary buffers as 22050 Hz mono U8 PCM.
// Call only for resources verified to follow that path; RIFF data is not
// auto-detected or stripped by the original raw buffer loader.
[[nodiscard]] AudioClip decode_original_pcm_u8(std::span<const std::byte> data);

// Decode interleaved signed 16-bit little-endian PCM, rejecting incomplete
// frames. The caller must establish the rate and channels from its source.
[[nodiscard]] std::optional<AudioClip> decode_pcm_s16le(
    std::span<const std::byte> data, std::uint32_t sample_rate,
    std::uint16_t channels);

// Bounded PCM RIFF/WAVE reader for explicit WAVE payloads (8 or 16 bit,
// mono or stereo); rejects malformed or unsupported formats.
[[nodiscard]] std::optional<AudioClip> decode_pcm_wave(
    std::span<const std::byte> data);

} // namespace mcr::audio

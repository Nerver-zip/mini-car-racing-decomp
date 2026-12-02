#include "mcr/audio/audio_clip.hpp"

#include <cstring>

namespace mcr::audio {
namespace {
std::uint16_t u16(std::span<const std::byte> b, std::size_t p) {
    return static_cast<std::uint16_t>(std::to_integer<unsigned>(b[p]) |
                                      (std::to_integer<unsigned>(b[p + 1]) << 8U));
}
std::uint32_t u32(std::span<const std::byte> b, std::size_t p) {
    return static_cast<std::uint32_t>(u16(b, p)) |
           (static_cast<std::uint32_t>(u16(b, p + 2)) << 16U);
}
bool tag(std::span<const std::byte> b, std::size_t p, const char* name) {
    return std::memcmp(b.data() + p, name, 4U) == 0;
}
}

AudioClip decode_original_pcm_u8(std::span<const std::byte> data) {
    AudioClip clip{22050U, 1U, {}};
    clip.samples.reserve(data.size());
    for (auto value : data) {
        clip.samples.push_back((static_cast<int>(std::to_integer<unsigned>(value)) - 128) / 128.0F);
    }
    return clip;
}

std::optional<AudioClip> decode_pcm_s16le(std::span<const std::byte> data,
                                          std::uint32_t sample_rate,
                                          std::uint16_t channels) {
    if (sample_rate == 0 || (channels != 1 && channels != 2) ||
        data.size() % (static_cast<std::size_t>(channels) * 2U) != 0) return std::nullopt;
    AudioClip clip{sample_rate, channels, {}};
    clip.samples.reserve(data.size() / 2U);
    for (std::size_t p = 0; p < data.size(); p += 2U) {
        const auto raw = u16(data, p);
        const auto sample = raw < 0x8000U ? static_cast<int>(raw) : static_cast<int>(raw) - 65536;
        clip.samples.push_back(sample / 32768.0F);
    }
    return clip;
}

std::optional<AudioClip> decode_pcm_wave(std::span<const std::byte> data) {
    if (data.size() < 12U || !tag(data, 0, "RIFF") || !tag(data, 8, "WAVE")) return std::nullopt;
    const auto declared = static_cast<std::size_t>(u32(data, 4));
    if (declared < 4U || declared > data.size() - 8U) return std::nullopt;
    const auto end = declared + 8U;
    std::uint16_t channels = 0, bits = 0, alignment = 0;
    std::uint32_t rate = 0, byte_rate = 0;
    bool have_fmt = false, have_data = false;
    std::span<const std::byte> pcm;
    for (std::size_t pos = 12U; pos < end;) {
        if (end - pos < 8U) return std::nullopt;
        const auto size = static_cast<std::size_t>(u32(data, pos + 4));
        const auto start = pos + 8U;
        if (size > end - start || (size & 1U) > end - start - size) return std::nullopt;
        if (tag(data, pos, "fmt ")) {
            if (have_fmt || size < 16U || u16(data, start) != 1U) return std::nullopt;
            channels = u16(data, start + 2); rate = u32(data, start + 4);
            byte_rate = u32(data, start + 8); alignment = u16(data, start + 12);
            bits = u16(data, start + 14); have_fmt = true;
        } else if (tag(data, pos, "data")) {
            if (have_data) return std::nullopt;
            pcm = data.subspan(start, size); have_data = true;
        }
        pos = start + size + (size & 1U);
    }
    if (!have_fmt || !have_data || (channels != 1U && channels != 2U) ||
        (bits != 8U && bits != 16U) || rate == 0U ||
        alignment != channels * (bits / 8U) ||
        static_cast<std::uint64_t>(rate) * alignment != byte_rate ||
        pcm.size() % alignment != 0U) return std::nullopt;
    if (bits == 16U) return decode_pcm_s16le(pcm, rate, channels);
    AudioClip clip{rate, channels, {}};
    clip.samples.reserve(pcm.size() / (bits / 8U));
    if (bits == 8U) {
        for (auto v : pcm) clip.samples.push_back((static_cast<int>(std::to_integer<unsigned>(v)) - 128) / 128.0F);
    }
    return clip;
}
} // namespace mcr::audio

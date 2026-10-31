#include "mcr/formats/datfile_catalog.hpp"

#include <array>
#include <cmath>
#include <cstdint>

namespace mcr::formats {
namespace {

[[nodiscard]] bool equals_at(std::span<const std::byte> bytes,
                             std::size_t offset,
                             std::span<const std::uint8_t> expected) noexcept {
    if (offset > bytes.size() || expected.size() > bytes.size() - offset) {
        return false;
    }

    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (std::to_integer<std::uint8_t>(bytes[offset + i]) != expected[i]) {
            return false;
        }
    }
    return true;
}

template <std::size_t N>
[[nodiscard]] bool equals_at(std::span<const std::byte> bytes,
                             std::size_t offset,
                             const std::array<std::uint8_t, N>& expected) noexcept {
    return equals_at(bytes, offset, std::span<const std::uint8_t>(expected));
}

[[nodiscard]] DatfileSignature identify_signature(
    std::span<const std::byte> sample) noexcept {
    constexpr std::array<std::uint8_t, 8> png{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    constexpr std::array<std::uint8_t, 3> jpeg{0xff, 0xd8, 0xff};
    constexpr std::array<std::uint8_t, 6> gif87a{0x47, 0x49, 0x46, 0x38, 0x37, 0x61};
    constexpr std::array<std::uint8_t, 6> gif89a{0x47, 0x49, 0x46, 0x38, 0x39, 0x61};
    constexpr std::array<std::uint8_t, 4> dds{0x44, 0x44, 0x53, 0x20};
    constexpr std::array<std::uint8_t, 4> zip{0x50, 0x4b, 0x03, 0x04};
    constexpr std::array<std::uint8_t, 4> ogg{0x4f, 0x67, 0x67, 0x53};
    constexpr std::array<std::uint8_t, 4> riff{0x52, 0x49, 0x46, 0x46};
    constexpr std::array<std::uint8_t, 4> wave{0x57, 0x41, 0x56, 0x45};
    constexpr std::array<std::uint8_t, 3> id3{0x49, 0x44, 0x33};
    constexpr std::array<std::uint8_t, 2> bmp{0x42, 0x4d};
    constexpr std::array<std::uint8_t, 2> mz{0x4d, 0x5a};

    if (equals_at(sample, 0, png)) return DatfileSignature::png;
    if (equals_at(sample, 0, jpeg)) return DatfileSignature::jpeg;
    if (equals_at(sample, 0, gif87a) || equals_at(sample, 0, gif89a)) {
        return DatfileSignature::gif;
    }
    if (equals_at(sample, 0, bmp)) return DatfileSignature::bmp;
    if (equals_at(sample, 0, dds)) return DatfileSignature::dds;
    if (equals_at(sample, 0, zip)) return DatfileSignature::zip;
    if (equals_at(sample, 0, ogg)) return DatfileSignature::ogg;
    if (equals_at(sample, 0, id3)) return DatfileSignature::mp3_id3;
    if (equals_at(sample, 0, riff)) {
        return equals_at(sample, 8, wave) ? DatfileSignature::riff_wave
                                          : DatfileSignature::riff;
    }
    if (equals_at(sample, 0, mz)) return DatfileSignature::mz;
    return DatfileSignature::unknown;
}

} // namespace

std::string_view datfile_signature_name(DatfileSignature signature) noexcept {
    switch (signature) {
    case DatfileSignature::unknown: return "unknown";
    case DatfileSignature::riff_wave: return "RIFF/WAVE";
    case DatfileSignature::riff: return "RIFF";
    case DatfileSignature::png: return "PNG";
    case DatfileSignature::jpeg: return "JPEG";
    case DatfileSignature::gif: return "GIF";
    case DatfileSignature::bmp: return "BMP";
    case DatfileSignature::dds: return "DDS";
    case DatfileSignature::zip: return "ZIP";
    case DatfileSignature::ogg: return "Ogg";
    case DatfileSignature::mp3_id3: return "MP3 ID3";
    case DatfileSignature::mz: return "MZ";
    }
    return "unknown";
}

DatfileSampleAnalysis analyze_datfile_sample(
    std::span<const std::byte> sample) noexcept {
    DatfileSampleAnalysis result;
    result.signature = identify_signature(sample);
    if (sample.empty()) {
        return result;
    }

    std::array<std::size_t, 256> frequencies{};
    for (const auto value : sample) {
        ++frequencies[std::to_integer<std::uint8_t>(value)];
    }

    const auto sample_size = static_cast<double>(sample.size());
    double entropy = 0.0;
    for (const auto frequency : frequencies) {
        if (frequency == 0) {
            continue;
        }
        const auto probability = static_cast<double>(frequency) / sample_size;
        entropy -= probability * std::log2(probability);
    }
    result.shannon_entropy_bits_per_byte = entropy;
    return result;
}

} // namespace mcr::formats

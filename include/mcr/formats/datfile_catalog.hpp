#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace mcr::formats {

enum class DatfileSignature {
    unknown,
    riff_wave,
    riff,
    png,
    jpeg,
    gif,
    bmp,
    dds,
    zip,
    ogg,
    mp3_id3,
    mz,
};

struct DatfileSampleAnalysis {
    DatfileSignature signature{DatfileSignature::unknown};
    double shannon_entropy_bits_per_byte{};
};

[[nodiscard]] std::string_view datfile_signature_name(
    DatfileSignature signature) noexcept;

// Examines only the supplied bounded sample. Entropy describes this sample,
// not the full payload or a compression decision.
[[nodiscard]] DatfileSampleAnalysis analyze_datfile_sample(
    std::span<const std::byte> sample) noexcept;

} // namespace mcr::formats

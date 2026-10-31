#include "mcr/formats/datfile_catalog.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

[[nodiscard]] std::byte byte(char value) {
    return static_cast<std::byte>(static_cast<unsigned char>(value));
}

} // namespace

int main() {
    const std::array<std::byte, 4> repeated{
        byte('A'), byte('A'), byte('A'), byte('A')};
    const auto repeated_analysis =
        mcr::formats::analyze_datfile_sample(repeated);
    if (repeated_analysis.signature != mcr::formats::DatfileSignature::unknown ||
        repeated_analysis.shannon_entropy_bits_per_byte != 0.0) {
        return 1;
    }

    const std::array<std::byte, 4> balanced{
        byte('A'), byte('B'), byte('C'), byte('D')};
    const auto balanced_analysis =
        mcr::formats::analyze_datfile_sample(balanced);
    if (std::abs(balanced_analysis.shannon_entropy_bits_per_byte - 2.0) > 1e-12) {
        return 2;
    }

    const std::array<std::byte, 12> riff_wave{
        byte('R'), byte('I'), byte('F'), byte('F'),
        std::byte{0x04}, std::byte{0}, std::byte{0}, std::byte{0},
        byte('W'), byte('A'), byte('V'), byte('E'),
    };
    const auto wave_analysis =
        mcr::formats::analyze_datfile_sample(riff_wave);
    if (wave_analysis.signature != mcr::formats::DatfileSignature::riff_wave) {
        return 3;
    }

    const std::array<std::byte, 8> png{
        std::byte{0x89}, byte('P'), byte('N'), byte('G'),
        std::byte{0x0d}, std::byte{0x0a}, std::byte{0x1a}, std::byte{0x0a},
    };
    const std::array<std::byte, 3> jpeg{
        std::byte{0xff}, std::byte{0xd8}, std::byte{0xff}};
    const std::array<std::byte, 6> gif{
        byte('G'), byte('I'), byte('F'), byte('8'), byte('9'), byte('a')};
    const std::array<std::byte, 2> bmp{byte('B'), byte('M')};
    const std::array<std::byte, 4> dds{
        byte('D'), byte('D'), byte('S'), byte(' ')};
    const std::array<std::byte, 4> zip{
        byte('P'), byte('K'), std::byte{0x03}, std::byte{0x04}};
    const std::array<std::byte, 4> ogg{
        byte('O'), byte('g'), byte('g'), byte('S')};
    const std::array<std::byte, 3> id3{byte('I'), byte('D'), byte('3')};
    const std::array<std::byte, 2> mz{byte('M'), byte('Z')};
    if (mcr::formats::analyze_datfile_sample(png).signature !=
            mcr::formats::DatfileSignature::png ||
        mcr::formats::analyze_datfile_sample(jpeg).signature !=
            mcr::formats::DatfileSignature::jpeg ||
        mcr::formats::analyze_datfile_sample(gif).signature !=
            mcr::formats::DatfileSignature::gif ||
        mcr::formats::analyze_datfile_sample(bmp).signature !=
            mcr::formats::DatfileSignature::bmp ||
        mcr::formats::analyze_datfile_sample(dds).signature !=
            mcr::formats::DatfileSignature::dds ||
        mcr::formats::analyze_datfile_sample(zip).signature !=
            mcr::formats::DatfileSignature::zip ||
        mcr::formats::analyze_datfile_sample(ogg).signature !=
            mcr::formats::DatfileSignature::ogg ||
        mcr::formats::analyze_datfile_sample(id3).signature !=
            mcr::formats::DatfileSignature::mp3_id3 ||
        mcr::formats::analyze_datfile_sample(mz).signature !=
            mcr::formats::DatfileSignature::mz) {
        return 5;
    }

    const std::array<std::byte, 12> riff_other{
        byte('R'), byte('I'), byte('F'), byte('F'),
        std::byte{0x04}, std::byte{0}, std::byte{0}, std::byte{0},
        byte('T'), byte('E'), byte('S'), byte('T'),
    };
    if (mcr::formats::analyze_datfile_sample(riff_other).signature !=
        mcr::formats::DatfileSignature::riff) {
        return 6;
    }

    const auto empty_analysis =
        mcr::formats::analyze_datfile_sample(std::span<const std::byte>{});
    if (empty_analysis.signature != mcr::formats::DatfileSignature::unknown ||
        empty_analysis.shannon_entropy_bits_per_byte != 0.0) {
        return 7;
    }

    if (mcr::formats::datfile_signature_name(
            mcr::formats::DatfileSignature::riff_wave) != "RIFF/WAVE") {
        return 8;
    }

    return 0;
}

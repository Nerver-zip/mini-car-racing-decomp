#include "mcr/formats/asphalt_duell_msd_decoder.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <variant>
#include <vector>

namespace {
void put_u16(std::vector<std::byte>& bytes, std::size_t offset,
             std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::byte>(value >> 8U);
}

std::vector<std::byte> zero_frame() {
    constexpr std::size_t coefficient_bits = 5040U * 14U;
    constexpr std::size_t frame_size = 6U + (coefficient_bits + 7U) / 8U;
    std::vector<std::byte> frame(frame_size, std::byte{});
    put_u16(frame, 0U, static_cast<std::uint16_t>(frame_size));
    return frame;
}

void set_msb_bits(std::vector<std::byte>& bytes, std::size_t bit_offset,
                  std::uint32_t value, unsigned count) {
    for (unsigned index = 0U; index < count; ++index) {
        const auto bit = (value >> (count - index - 1U)) & 1U;
        const auto target = bit_offset + index;
        auto byte = std::to_integer<std::uint8_t>(bytes[target / 8U]);
        const auto mask = static_cast<std::uint8_t>(1U << (7U - target % 8U));
        byte = bit != 0U ? static_cast<std::uint8_t>(byte | mask)
                         : static_cast<std::uint8_t>(byte & ~mask);
        bytes[target / 8U] = static_cast<std::byte>(byte);
    }
}
}  // namespace

int main() {
    using namespace mcr::formats;
    const auto zero = zero_frame();
    const auto decoded = decode_msd_intro_frame(zero);
    const auto* image = std::get_if<MsdDecodedFrame>(&decoded);
    if (image == nullptr || image->width != msd_intro_width ||
        image->height != msd_intro_height ||
        image->rgb565.size() != static_cast<std::size_t>(msd_intro_width) *
                                    msd_intro_height) {
        std::cerr << "zero-coefficient MSD frame did not decode\n";
        return EXIT_FAILURE;
    }
    for (const auto pixel : image->rgb565) {
        if (pixel != 0x8410U) {
            std::cerr << "zero-coefficient neutral frame was not neutral RGB565\n";
            return EXIT_FAILURE;
        }
    }

    auto variable_length = zero;
    // The first block has one AC symbol. Its two-bit prefix is zero, the
    // four-bit prefix encodes coefficient +1, and the short symbol consumes
    // four bits although the original routine peeks at ten.
    variable_length.push_back(std::byte{});
    put_u16(variable_length, 0U,
            static_cast<std::uint16_t>(variable_length.size()));
    put_u16(variable_length, 2U, 255U);
    set_msb_bits(variable_length, 6U * 8U + 10U, 1U, 4U);
    set_msb_bits(variable_length, 6U * 8U + 14U, 0x1U, 4U);
    const auto variable_decoded = decode_msd_intro_frame(variable_length);
    const auto* variable_image = std::get_if<MsdDecodedFrame>(&variable_decoded);
    if (variable_image == nullptr || variable_image->rgb565 == image->rgb565) {
        std::cerr << "variable-length AC symbol did not affect decoded pixels\n";
        return EXIT_FAILURE;
    }

    const std::vector<std::byte> short_frame(5U);
    if (std::get<MsdDecodeError>(decode_msd_intro_frame(short_frame)) !=
        MsdDecodeError::short_frame) {
        std::cerr << "short frame was not rejected\n";
        return EXIT_FAILURE;
    }
    auto bad_size = zero;
    put_u16(bad_size, 0U, static_cast<std::uint16_t>(bad_size.size() - 1U));
    if (std::get<MsdDecodeError>(decode_msd_intro_frame(bad_size)) !=
        MsdDecodeError::frame_size_mismatch) {
        std::cerr << "mismatched frame size was not rejected\n";
        return EXIT_FAILURE;
    }
    auto truncated = zero;
    truncated.resize(12U);
    put_u16(truncated, 0U, static_cast<std::uint16_t>(truncated.size()));
    if (std::get<MsdDecodeError>(decode_msd_intro_frame(truncated)) !=
        MsdDecodeError::truncated_coefficients) {
        std::cerr << "truncated coefficient stream was not rejected\n";
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

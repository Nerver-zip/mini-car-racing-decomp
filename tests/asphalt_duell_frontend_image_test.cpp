#include "mcr/formats/asphalt_duell_frontend_image.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <variant>
#include <vector>

namespace {
int failures = 0;
#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                          \
                      << " CHECK failed: " #condition "\n";                  \
            ++failures;                                                       \
        }                                                                      \
    } while (false)

void put_u16(std::vector<std::byte>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value & 0xffU));
    bytes.push_back(static_cast<std::byte>(value >> 8U));
}

void put_u32(std::vector<std::byte>& bytes, std::uint32_t value) {
    for (unsigned shift = 0U; shift < 32U; shift += 8U) {
        bytes.push_back(static_cast<std::byte>((value >> shift) & 0xffU));
    }
}

std::vector<std::byte> fixture(std::array<std::uint16_t, 3U> tokens) {
    constexpr std::uint32_t byte_size = 22U + 4U + 6U;
    std::vector<std::byte> bytes;
    put_u32(bytes, 1U);
    put_u32(bytes, 3U);
    put_u32(bytes, 2U);
    put_u32(bytes, byte_size);
    put_u32(bytes, 0U);
    put_u16(bytes, 2U);
    put_u16(bytes, 0xf800U);
    put_u16(bytes, 0x07e0U);
    for (const auto token : tokens) put_u16(bytes, token);
    return bytes;
}
}  // namespace

int main() {
    using namespace mcr::formats;

    const auto bytes = fixture({2U, 5U, 0U});
    const auto decoded = decode_asphalt_duell_frontend_image(bytes);
    CHECK(std::holds_alternative<FrontendImage>(decoded));
    if (const auto* image = std::get_if<FrontendImage>(&decoded)) {
        CHECK(image->width == 3U && image->height == 2U);
        CHECK(image->palette_entries == 2U);
        CHECK(image->encoded_pixel_count == 6U);
        CHECK((image->rgb565 == std::vector<std::uint16_t>{
                                  0xf800U, 0xf800U, 0x07e0U,
                                  0x07e0U, 0x07e0U, 0xf800U}));
    }

    auto bad = bytes;
    bad[0] = std::byte{2U};
    CHECK(std::get<FrontendImageError>(decode_asphalt_duell_frontend_image(bad)) ==
          FrontendImageError::unsupported_type);
    bad = bytes;
    bad[20] = std::byte{0U};
    CHECK(std::get<FrontendImageError>(decode_asphalt_duell_frontend_image(bad)) ==
          FrontendImageError::invalid_palette_size);
    bad = bytes;
    bad[28] = std::byte{0x07U};
    bad[29] = std::byte{0xffU};  // Run exceeds the six-pixel canvas.
    CHECK(std::get<FrontendImageError>(decode_asphalt_duell_frontend_image(bad)) ==
          FrontendImageError::run_exceeds_image);
    CHECK(std::get<FrontendImageError>(decode_asphalt_duell_frontend_image({})) ==
          FrontendImageError::short_header);

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

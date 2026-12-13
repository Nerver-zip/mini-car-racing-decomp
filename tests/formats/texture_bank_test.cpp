#include "mcr/formats/asphalt_duell_texture_bank.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                             \
    do {                                                                     \
        if (!(c)) {                                                          \
            std::cerr << __FILE__ << ':' << __LINE__                         \
                      << " CHECK failed: " #c "\n";                          \
            ++failures;                                                      \
        }                                                                    \
    } while (false)

void put_u32(std::vector<std::byte>& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xffU));
    }
}

void put_u16(std::vector<std::byte>& out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xffU));
    out.push_back(static_cast<std::byte>((v >> 8U) & 0xffU));
}

std::vector<std::byte> make_bank() {
    std::vector<std::byte> b;
    b.push_back(std::byte{0x41});
    b.push_back(std::byte{0x52});
    b.push_back(std::byte{2});
    b.push_back(std::byte{3});
    put_u32(b, 2U);       // frame count
    put_u32(b, 0U);       // per-frame table (unused)
    put_u32(b, 0U);

    // Frame 0: type 0, 2x1 RGB565.
    put_u32(b, 0U);
    put_u32(b, 2U);
    put_u32(b, 1U);
    put_u32(b, 24U);      // 16-byte header + 4-byte prefix + 4 pixel bytes
    put_u32(b, 0U);       // payload prefix
    put_u16(b, 0xf800U);  // red
    put_u16(b, 0x07e0U);  // green

    // Frame 1: unsupported type 1, metadata only.
    put_u32(b, 1U);
    put_u32(b, 1U);
    put_u32(b, 1U);
    put_u32(b, 20U);      // 16-byte header + 4 payload bytes
    put_u32(b, 0U);
    return b;
}

void test_synthetic_bank() {
    const auto blob = make_bank();
    const auto bank = mcr::formats::decode_texture_bank(blob);
    CHECK(bank.has_value());
    if (!bank) return;
    CHECK(bank->frames.size() == 2U);
    CHECK(bank->frames[0].type == 0U);
    CHECK(bank->frames[0].width == 2U && bank->frames[0].height == 1U);
    CHECK(bank->frames[0].pixels.size() == 2U);
    CHECK(bank->frames[0].pixels[0] == 0xf800U);
    CHECK(bank->frames[0].pixels[1] == 0x07e0U);
    CHECK(bank->frames[1].type == 1U);
    CHECK(bank->frames[1].pixels.empty());

    // Reject malformed inputs.
    CHECK(!mcr::formats::decode_texture_bank({}).has_value());
    std::vector<std::byte> bad = blob;
    bad[0] = std::byte{0x58};
    CHECK(!mcr::formats::decode_texture_bank(bad).has_value());
    std::vector<std::byte> truncated = blob;
    truncated.resize(truncated.size() - 3U);
    CHECK(!mcr::formats::decode_texture_bank(truncated).has_value());
    std::vector<std::byte> zero_count = blob;
    zero_count[4] = std::byte{0};
    zero_count[5] = std::byte{0};
    zero_count[6] = std::byte{0};
    zero_count[7] = std::byte{0};
    CHECK(!mcr::formats::decode_texture_bank(zero_count).has_value());
}

void test_pinned_resource_if_present() {
    const std::filesystem::path path =
        "extracted/asphalt-duell/datfile.dat";
    if (!std::filesystem::is_regular_file(path)) {
        std::cout << "texture_bank_test: local datfile.dat missing; "
                     "asset checks skipped\n";
        return;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cout << "texture_bank_test: datfile.dat unreadable; "
                     "asset checks skipped\n";
        return;
    }
    std::vector<std::byte> archive;
    archive.reserve(static_cast<std::size_t>(std::filesystem::file_size(path)));
    char c{};
    while (in.get(c)) {
        archive.push_back(std::byte{static_cast<unsigned char>(c)});
    }
    if (archive.size() < 425U * 8U) {
        std::cout << "texture_bank_test: datfile.dat index missing; "
                     "asset checks skipped\n";
        return;
    }
    const auto read_index = [&](std::size_t index) {
        std::array<std::uint32_t, 2U> v{};
        for (int k = 0; k < 2; ++k) {
            for (int i = 0; i < 4; ++i) {
                const auto byte = std::to_integer<std::uint8_t>(
                    archive[index * 8U + static_cast<std::size_t>(k * 4 + i)]);
                v[static_cast<std::size_t>(k)] |=
                    static_cast<std::uint32_t>(byte) << (8 * i);
            }
        }
        return v;
    };
    const auto check_resource = [&](std::size_t index, std::uint32_t frames,
                                    std::uint32_t width, std::uint32_t height) {
        const auto [offset, length] = read_index(index);
        if (static_cast<std::size_t>(offset) + length > archive.size()) {
            std::cout << "texture_bank_test: resource " << index
                      << " outside archive; skipped\n";
            return;
        }
        const auto bank = mcr::formats::decode_texture_bank(
            std::span<const std::byte>(archive.data() + offset, length));
        CHECK(bank.has_value());
        if (!bank) return;
        CHECK(bank->frames.size() == frames);
        for (const auto& frame : bank->frames) {
            CHECK(frame.width == width && frame.height == height);
        }
    };
    // DAT 138: 13-frame 16x16 particle texture bank (12 type-0 frames and one
    // undecoded type-1 frame). DAT 230: 9-frame 16x16 gray bank cross-check.
    check_resource(138U, 13U, 16U, 16U);
    check_resource(230U, 9U, 16U, 16U);
}

}  // namespace

int main() {
    test_synthetic_bank();
    test_pinned_resource_if_present();
    if (failures != 0) return EXIT_FAILURE;
    std::cout << "texture_bank_test passed\n";
    return EXIT_SUCCESS;
}

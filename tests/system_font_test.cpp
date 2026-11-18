#include "mcr/formats/asphalt_duell_system_font.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #c "\n"; ++failures; } } while (false)

void put_u32(std::vector<std::byte>& v, std::uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::byte>((x >> (8 * i)) & 0xffU));
}
}  // namespace

int main() {
    using namespace mcr::formats;
    // Synthetic font: glyph 'A' = 2x2 with nibbles 1,2,3,4 (high nibble first).
    std::vector<std::byte> blob;
    for (std::uint32_t w : {20U, 14U, 12U, 11U, 4U}) put_u32(blob, w);
    for (unsigned c = 0; c < 256; ++c) {
        if (c == 'A') { for (std::uint32_t w : {2U, 0U, 2U, 1U, 5120U}) put_u32(blob, w); }
        else { for (std::uint32_t w : {4U, 0U, 0U, 0U, 5120U}) put_u32(blob, w); }
    }
    blob.push_back(std::byte{0x12});
    blob.push_back(std::byte{0x34});
    const auto font = decode_system_font(blob);
    CHECK(font.has_value());
    if (font) {
        CHECK(font->coverage('A', 0, 0) == 1 && font->coverage('A', 1, 0) == 2);
        CHECK(font->coverage('A', 0, 1) == 3 && font->coverage('A', 1, 1) == 4);
        CHECK(font->coverage('A', 2, 0) == 0);
        CHECK(font->glyphs[' '].width == 4U);
    }
    auto bad = blob;
    bad[16] = std::byte{5};  // wrong format tag
    CHECK(!decode_system_font(bad).has_value());
    CHECK(!decode_system_font({}).has_value());

    // Local asset (ignored directory): skipped when absent.
    const std::filesystem::path p = "extracted/asphalt-duell/resources/GDATA_CGSYSTEMFONT6.bin";
    if (std::filesystem::exists(p)) {
        std::ifstream f(p, std::ios::binary);
        std::vector<char> raw((std::istreambuf_iterator<char>(f)), {});
        std::vector<std::byte> bytes(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i) bytes[i] = static_cast<std::byte>(raw[i]);
        const auto real = decode_system_font(bytes);
        CHECK(real.has_value());
        if (real) {
            CHECK(real->glyphs['0'].width == 8U && real->glyphs['0'].height == 8U);
            CHECK(real->glyphs['!'].width == 2U && real->glyphs['!'].height == 8U);
            // '0' top row is blank at x=0 and inked in the middle (observed decode).
            CHECK(real->coverage('0', 0, 0) < real->coverage('0', 3, 0));
        }
    } else {
        std::cout << "system_font_test: local font resource missing, asset check skipped\n";
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

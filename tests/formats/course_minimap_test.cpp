#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #c "\n"; ++failures; } } while (false)

void put_u32(std::vector<std::byte>& v, std::uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::byte>((x >> (8 * i)) & 0xffU));
}
}

int main() {
    // 4 x 3 image: row 0 empty, row 1 pairs (1,0x80) (3,0x20), row 2 pairs
    // (0,0x03) (2,0xe0). The byte coding is the HUD run coding:
    // v = alpha << 5 | (run - 1), coverage = 8 - alpha.
    std::vector<std::byte> s;
    put_u32(s, 4); put_u32(s, 3);
    const std::uint32_t base = 8 + 3 * 4;
    put_u32(s, base + 4U);  // row 0 starts at the end of row 1's data
    put_u32(s, base);
    put_u32(s, base + 4U);
    for (auto b : {1, 0x80, 3, 0x20, 0, 0x03, 2, 0xe0}) s.push_back(static_cast<std::byte>(b));
    // Fix row 0 to be empty: it shares the offset of row 1 only when begin == end.
    s[8] = static_cast<std::byte>(base & 0xff);
    s[9] = s[10] = s[11] = std::byte{0};
    auto mask = mcr::formats::decode_course_minimap_mask(s);
    CHECK(mask.has_value());
    if (mask) {
        CHECK(mask->width == 4U && mask->height == 3U);
        CHECK(mask->pixels[0 * 4 + 1] == 0U);
        // alpha 4 -> coverage 4; alpha 1 -> coverage 7.
        CHECK(mask->pixels[1 * 4 + 1] == 4U && mask->pixels[1 * 4 + 3] == 7U);
        // (0,0x03): alpha 0, run 4 -> solid coverage across x = 0..3.
        CHECK(mask->pixels[2 * 4 + 0] == 8U && mask->pixels[2 * 4 + 3] == 8U);
        // (2,0xe0): alpha 7 -> coverage 1 (overwrites x = 2).
        CHECK(mask->pixels[2 * 4 + 2] == 1U);
    }
    if (mask) {
        const auto ink = mcr::formats::course_minimap_ink(*mask);
        CHECK(ink.left == 0L && ink.top == 1L);
    }
    const auto none = mcr::formats::course_minimap_ink({3U, 2U, std::vector<std::uint8_t>(6U)});
    CHECK(none.left == 0L && none.top == 0L);
    CHECK(!mcr::formats::decode_course_minimap_mask({}).has_value());
    std::vector<std::byte> bad;
    put_u32(bad, 5000); put_u32(bad, 5);
    CHECK(!mcr::formats::decode_course_minimap_mask(bad).has_value());
    if (failures) return EXIT_FAILURE;
    std::cout << "course_minimap_test passed\n";
}

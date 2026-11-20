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
    // 4 x 3 image: row 0 empty, row 1 pairs (1,0x80) (3,0x20), row 2 pair (2,0xe0).
    std::vector<std::byte> s;
    put_u32(s, 4); put_u32(s, 3);
    const std::uint32_t base = 8 + 3 * 4;
    put_u32(s, base + 4U);  // row 0 starts at the end of row 1's data? use empty row via equal offsets below
    put_u32(s, base);
    put_u32(s, base + 4U);
    for (auto b : {1, 0x80, 3, 0x20, 2, 0xe0}) s.push_back(static_cast<std::byte>(b));
    // Fix row 0 to be empty: it shares the offset of row 1 only when begin == end.
    s[8] = static_cast<std::byte>(base & 0xff);
    s[9] = s[10] = s[11] = std::byte{0};
    // row 0: [base, base) empty? its end is row 1's offset == base -> empty.
    auto mask = mcr::formats::decode_course_minimap_mask(s);
    CHECK(mask.has_value());
    if (mask) {
        CHECK(mask->width == 4U && mask->height == 3U);
        CHECK(mask->pixels[0 * 4 + 1] == 0U);
        CHECK(mask->pixels[1 * 4 + 1] == 0x80U && mask->pixels[1 * 4 + 3] == 0x20U);
        CHECK(mask->pixels[2 * 4 + 2] == 0xe0U);
    }
    CHECK(!mcr::formats::decode_course_minimap_mask({}).has_value());
    std::vector<std::byte> bad;
    put_u32(bad, 5000); put_u32(bad, 5);
    CHECK(!mcr::formats::decode_course_minimap_mask(bad).has_value());
    if (failures) return EXIT_FAILURE;
    std::cout << "course_minimap_test passed\n";
}

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"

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
    // 4 x 2 sprite, header {rows = 2, width = 4, X}, two row
    // starts; the last row ends at the end of the blob:
    // row 0 = solid run of 2 at x=1 (v = 0x01), row 1 = alpha 3 single pixel at x=2.
    std::vector<std::byte> b;
    put_u32(b, 2); put_u32(b, 4); put_u32(b, 99);  // rows, width, X
    const std::uint32_t data = 12 + 2 * 4;
    put_u32(b, data); put_u32(b, data + 2);
    for (int v : {1, 0x01, 2, 0x60}) b.push_back(static_cast<std::byte>(v));
    const auto s = decode_hud_sprite(b);
    CHECK(s.has_value());
    if (s) {
        CHECK(s->width == 4U && s->height == 2U);
        CHECK(s->coverage[0 * 4 + 1] == 8U && s->coverage[0 * 4 + 2] == 8U);
        CHECK(s->coverage[0 * 4 + 0] == 0U && s->coverage[0 * 4 + 3] == 0U);
        CHECK(s->coverage[1 * 4 + 2] == 5U);  // alpha 3 -> coverage 8 - 3
    }
    CHECK(!decode_hud_sprite({}).has_value());
    std::vector<std::byte> bad;
    put_u32(bad, 0); put_u32(bad, 5);
    CHECK(!decode_hud_sprite(bad).has_value());

    // Local DAT: resources 198..217 are the italic HUD digits. The first header
    // word is the row count: 198 is 25 x 38, 218 (`LAP`) is 31 x 18.
    const std::filesystem::path dat = "extracted/asphalt-duell/datfile.dat";
    if (std::filesystem::exists(dat)) {
        std::ifstream f(dat, std::ios::binary);
        auto entry = [&](std::size_t id) {
            f.clear(); f.seekg(static_cast<std::streamoff>(id * 8));
            std::uint32_t o = 0, l = 0;
            f.read(reinterpret_cast<char*>(&o), 4); f.read(reinterpret_cast<char*>(&l), 4);
            std::vector<std::byte> v(l);
            f.seekg(o); f.read(reinterpret_cast<char*>(v.data()), l);
            return v;
        };
        const auto bt = decode_hud_sprite(entry(242));  // English `BT:` banner
        CHECK(bt.has_value());
        if (bt) { CHECK(bt->width == 21U && bt->height == 16U); }
        const auto bz = decode_hud_sprite(entry(252));  // German `BZ:` counterpart
        CHECK(bz.has_value());
        if (bz) { CHECK(bz->width == 21U && bz->height == 16U); }
        const auto lap = decode_hud_sprite(entry(218));  // `LAP` label
        CHECK(lap.has_value());
        if (lap) { CHECK(lap->width == 31U && lap->height == 18U); }
        if (lap) {
            // The final row has ink; the original draws it below the label.
            std::size_t ink = 0;
            for (std::size_t c = 0; c < 31U; ++c) ink += lap->coverage[17U * 31U + c] != 0;
            CHECK(ink > 0);
        }
        const auto last_lap = decode_hud_sprite(entry(233));  // `Last Lap!`
        CHECK(last_lap.has_value());
        if (last_lap) { CHECK(last_lap->width == 99U && last_lap->height == 26U); }
        const auto zero = decode_hud_sprite(entry(198));  // big digit 0
        CHECK(zero.has_value());
        if (zero) { CHECK(zero->width == 25U && zero->height == 38U); }
        const auto one = decode_hud_sprite(entry(199));
        const auto first = decode_hud_sprite(entry(219));
        CHECK(one && one->width == 20U && one->height == 36U);
        CHECK(first && first->width == 23U && first->height == 20U);
        for (std::size_t id = 198; id <= 217; ++id) {
            const auto sprite = decode_hud_sprite(entry(id));
            CHECK(sprite.has_value());
            if (sprite) {
                std::size_t ink = 0;
                for (auto c : sprite->coverage) ink += c != 0;
                CHECK(ink > 20);
                if (id <= 207) {
                    CHECK(sprite->width >= 20U && sprite->width <= 29U);
                    CHECK(sprite->height >= 36U && sprite->height <= 38U);
                } else {
                    CHECK(sprite->width >= 10U && sprite->width <= 15U);
                    CHECK(sprite->height >= 18U && sprite->height <= 20U);
                }
            }
        }
    } else {
        std::cout << "hud_sprite_test: local DAT missing, asset check skipped\n";
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

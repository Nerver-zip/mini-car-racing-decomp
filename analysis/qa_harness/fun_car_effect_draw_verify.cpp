// Compare original plume blits with the native compositor on captured backgrounds.
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include <bit>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
static std::vector<std::byte> read(const char *p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<char> c{std::istreambuf_iterator<char>(f), {}};
    std::vector<std::byte> b(c.size());
    std::memcpy(b.data(), c.data(), c.size());
    return b;
}
static std::uint32_t u32(std::span<const std::byte> b, std::size_t p) {
    return std::to_integer<unsigned>(b[p]) | std::to_integer<unsigned>(b[p + 1]) << 8U |
           std::to_integer<unsigned>(b[p + 2]) << 16U | std::to_integer<unsigned>(b[p + 3]) << 24U;
}
int main(int n, char **v) {
    if (n != 3)
        return 2;
    auto d = read(v[1]), r = read(v[2]);
    if (r.size() <= 113592U)
        return 2;
    auto p = mcr::formats::parse_bm15_sprite_bank(std::span<const std::byte>{r}.subspan(113592));
    auto *bank = std::get_if<mcr::formats::Bm15SpriteBank>(&p);
    constexpr std::size_t area = 640U * 220U, size = 144 + area * 4;
    if (!bank || d.empty() || d.size() % size)
        return 2;
    std::size_t errors = 0;
    for (std::size_t o = 0; o < d.size(); o += size) {
        auto f = std::to_integer<unsigned>(d[o + 16 + 0x68]);
        if (f >= bank->frames.size())
            return 2;
        auto x = std::bit_cast<std::int32_t>(u32(d, o + 16 + 0x50)),
             y = std::bit_cast<std::int32_t>(u32(d, o + 16 + 0x54));
        std::vector<std::uint16_t> pixels(area), expected(area);
        std::memcpy(pixels.data(), d.data() + o + 144, area * 2);
        std::memcpy(expected.data(), d.data() + o + 144 + area * 2, area * 2);
        if (!mcr::render::composite_original_weapon_sprite(
                pixels, 640, 220, bank->frames[f], bank->palette, x, y,
                static_cast<std::uint8_t>(u32(d, o + 12))))
            return 2;
        std::size_t m = 0;
        for (std::size_t i = 0; i < area; i++)
            m += pixels[i] != expected[i];
        errors += m;
        std::cout << "frame=" << f << " x=" << x << " diff=" << m << '\n';
    }
    std::cout << "errors=" << errors << '\n';
    return errors == 0 ? 0 : 1;
}

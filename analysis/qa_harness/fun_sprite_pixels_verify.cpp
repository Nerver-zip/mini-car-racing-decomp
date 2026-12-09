// Compare captured original type-1 Quantumtorpedo draws with the native sprite
// compositor using original backgrounds, origin, frame and local DAT resource.
#include "mcr/render/fun_projectile_visual.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

static std::vector<std::byte> read(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open input");
    std::vector<char> bytes{std::istreambuf_iterator<char>(f), {}};
    std::vector<std::byte> out(bytes.size());
    std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}
static std::uint32_t u32(std::span<const std::byte> data, std::size_t offset) {
    if (offset + 4 > data.size()) throw std::runtime_error("truncated input");
    return std::to_integer<std::uint32_t>(data[offset]) |
           std::to_integer<std::uint32_t>(data[offset+1]) << 8U |
           std::to_integer<std::uint32_t>(data[offset+2]) << 16U |
           std::to_integer<std::uint32_t>(data[offset+3]) << 24U;
}
int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "usage: verifier sprite-pixels.bin dat357.bin\n"; return 2; }
    try {
        const auto capture = read(argv[1]), resource = read(argv[2]);
        if (resource.size() <= 55695U) throw std::runtime_error("short DAT 357 resource");
        const auto parsed = mcr::formats::parse_bm15_sprite_bank(std::span{resource}.subspan(55695U));
        const auto* bank = std::get_if<mcr::formats::Bm15SpriteBank>(&parsed);
        if (!bank || bank->frames.size() != 6U) throw std::runtime_error("quantum bank unavailable");
        constexpr std::size_t area = 640U * 220U, recsize = 16U + 128U + area * 4U;
        if (capture.empty() || capture.size() % recsize) throw std::runtime_error("capture size mismatch");
        std::size_t total = 0, changed = 0, mismatches = 0;
        for (std::size_t p = 0; p < capture.size(); p += recsize) {
            const auto tick = u32(capture,p), pitch = u32(capture,p+4), height = u32(capture,p+8);
            const auto layer = static_cast<std::uint8_t>(u32(capture,p+12));
            if (pitch != 640U || height != 220U) throw std::runtime_error("unexpected viewport");
            const auto object = p + 16U;
            const auto frame = std::to_integer<std::uint8_t>(capture[object+0x68U]);
            const auto left = static_cast<std::int32_t>(u32(capture,object+0x50U));
            const auto top = static_cast<std::int32_t>(u32(capture,object+0x54U));
            if (frame >= bank->frames.size()) throw std::runtime_error("invalid frame");
            std::vector<std::uint16_t> pixels(area), expected(area);
            std::memcpy(pixels.data(),capture.data()+p+144U,area*2U);
            std::memcpy(expected.data(),capture.data()+p+144U+area*2U,area*2U);
            const auto before = pixels;
            if (!mcr::render::composite_original_weapon_sprite(pixels, 640, 220, bank->frames[frame], bank->palette, left, top, static_cast<std::uint8_t>(layer)))
                throw std::runtime_error("native compositor failed");
            std::size_t c = 0, m = 0;
            for (std::size_t i=0;i<area;++i) { c += before[i] != expected[i]; m += pixels[i] != expected[i]; }
            std::cout << "tick=" << tick << " frame=" << unsigned(frame) << " layer=" << unsigned(layer) << " changed=" << c << " mismatches=" << m << '\n';
            ++total; changed += c; mismatches += m;
        }
        std::cout << "records=" << total << " changed=" << changed << " mismatches=" << mismatches << '\n';
        return changed && !mismatches ? 0 : 1;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
}

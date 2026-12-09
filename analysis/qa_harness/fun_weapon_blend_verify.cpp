// Checks captured original Laser draw pixels against the portable blend.
// Raw original capture files are local and ignored; this tool distributes none.
#include "mcr/render/fun_projectile_visual.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

static std::uint32_t u32(const std::vector<std::uint8_t>& b, std::size_t p) {
    return std::uint32_t(b[p]) | (std::uint32_t(b[p+1]) << 8U) |
           (std::uint32_t(b[p+2]) << 16U) | (std::uint32_t(b[p+3]) << 24U);
}
static std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t p) {
    return static_cast<std::uint16_t>(b[p] | (std::uint16_t(b[p+1]) << 8U));
}
static std::vector<std::uint8_t> read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open capture");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
int main(int argc, char** argv) {
    if (argc != 3) { std::cerr << "usage: verifier context.bin pixels.bin\n"; return 2; }
    try {
        const auto contexts = read(argv[1]); const auto pixels = read(argv[2]);
        constexpr std::size_t context_size = 0x656U;
        if (contexts.size() % context_size != 0U) throw std::runtime_error("truncated context");
        std::size_t cursor = 0U, records = 0U, changed = 0U, unmatched = 0U;
        for (std::size_t off = 0U; off < contexts.size(); off += context_size) {
            if (cursor + 16U > pixels.size()) throw std::runtime_error("truncated pixel header");
            const auto tick = u32(pixels, cursor), pitch = u32(pixels, cursor+4U), height = u32(pixels, cursor+8U);
            if (tick != u32(contexts, off) || pitch == 0U || pitch > 1024U || height == 0U || height > 768U)
                throw std::runtime_error("capture header mismatch");
            const auto size = std::size_t(pitch) * height * 2U;
            if (cursor + 16U + size * 2U > pixels.size()) throw std::runtime_error("truncated pixels");
            const auto palette = off + 16U + 0x35eU + std::size_t(contexts[off + 16U + 0x1dcU]) * 64U;
            if (palette + 64U > off + context_size) throw std::runtime_error("palette outside context");
            for (std::size_t i = 0U; i < size; i += 2U) {
                const auto before = u16(pixels, cursor + 16U + i);
                const auto after = u16(pixels, cursor + 16U + size + i);
                if (before == after) continue;
                ++changed; bool found = false;
                for (std::size_t k = 0U; k < 32U && !found; ++k)
                    for (std::uint8_t alpha = 1U; alpha <= 8U; ++alpha)
                        if (mcr::render::blend_original_weapon_visual_pixel(before, alpha, u16(contexts, palette + 2U*k)) == after) { found = true; break; }
                if (!found) ++unmatched;
            }
            ++records; cursor += 16U + 2U * size;
        }
        if (cursor != pixels.size() || records == 0U || changed == 0U) throw std::runtime_error("empty or trailing capture");
        std::cout << "records=" << records << " changed_pixels=" << changed << " unexplained=" << unmatched << '\n';
        return unmatched == 0U ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}

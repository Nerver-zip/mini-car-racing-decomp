// Compare captured original subtype-4 viewport buffers against the portable
// unoccluded quad scan converter. The canonical EXE is supplied locally.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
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
    if (!in) throw std::runtime_error("cannot open input");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
int main(int argc, char** argv) {
    if (argc != 4) { std::cerr << "usage: verifier context.bin pixels.bin canonical.exe\n"; return 2; }
    try {
        const auto contexts = read(argv[1]); const auto pixels = read(argv[2]); const auto exe = read(argv[3]);
        constexpr std::size_t context_size = 0x656U;
        if (contexts.size() % context_size != 0U || exe.size() < 0x6484cU) throw std::runtime_error("truncated input");
        const auto lookup = mcr::render::prepare_original_weapon_visual_lookup(
            std::span<const std::uint8_t, 1024U>(exe.data()+0x6404cU, 1024U),
            std::span<const std::uint8_t, 1024U>(exe.data()+0x6444cU, 1024U));
        std::size_t cursor = 0U, records = 0U, changed = 0U, mismatches = 0U;
        std::size_t coefficients = 0U, vertex_mismatches = 0U;
        for (std::size_t off = 0U; off < contexts.size(); off += context_size) {
            if (cursor + 16U > pixels.size()) throw std::runtime_error("truncated pixel header");
            const auto tick = u32(pixels, cursor), pitch = u32(pixels, cursor+4U), height = u32(pixels, cursor+8U);
            if (tick != u32(contexts, off) || pitch == 0U || pitch > 1024U || height == 0U || height > 768U)
                throw std::runtime_error("capture header mismatch");
            const auto size = std::size_t(pitch) * height * 2U;
            if (cursor + 16U + size * 2U > pixels.size()) throw std::runtime_error("truncated pixels");
            const auto base = off + 16U;
            const auto palette_offset = base + 0x35eU + std::size_t(contexts[base+0x1dcU]) * 64U;
            if (palette_offset + 64U > off + context_size) throw std::runtime_error("palette outside context");
            std::array<std::uint16_t, 32U> palette{};
            for (std::size_t i = 0; i < palette.size(); ++i) palette[i] = u16(contexts, palette_offset + 2U*i);
            std::array<mcr::render::OriginalWeaponVisualVertex, 4U> vertices{};
            std::array<std::int32_t, 12U> matrix{};
            for (std::size_t i = 0; i < matrix.size(); ++i) {
                const auto value = std::bit_cast<float>(u32(contexts, base + 0x15cU + i * 4U));
                matrix[i] = mcr::render::native_projection_coefficient_to_8_8(value);
                if (matrix[i] != std::bit_cast<std::int32_t>(u32(contexts, base + 0x19cU + i * 4U)))
                    throw std::runtime_error("fixed-point coefficient mismatch");
                ++coefficients;
            }
            const std::array<std::int32_t, 2U> origin{{
                std::bit_cast<std::int32_t>(u32(contexts, base + 0x0cU)),
                std::bit_cast<std::int32_t>(u32(contexts, base + 0x10U))}};
            for (std::size_t i = 0; i < vertices.size(); ++i) {
                const auto vertex = base + 0x3cU + i * 0x1cU;
                const std::array<std::int32_t, 3U> local{{
                    std::bit_cast<std::int32_t>(u32(contexts, vertex)),
                    std::bit_cast<std::int32_t>(u32(contexts, vertex + 4U)),
                    std::bit_cast<std::int32_t>(u32(contexts, vertex + 8U))}};
                vertices[i] = mcr::render::project_original_weapon_visual_vertex(local, matrix, origin);
                vertex_mismatches += vertices[i].x_16_16 != std::bit_cast<std::int32_t>(u32(contexts, vertex + 0x0cU)) ||
                    vertices[i].y != std::bit_cast<std::int16_t>(u16(contexts, vertex + 0x18U));
            }
            std::vector<std::uint16_t> output(size / 2U);
            for (std::size_t i = 0; i < output.size(); ++i) output[i] = u16(pixels, cursor + 16U + i*2U);
            if (!mcr::render::rasterize_original_weapon_visual_unoccluded(output, pitch, height, vertices, lookup, palette))
                throw std::runtime_error("invalid raster inputs");
            for (std::size_t i = 0; i < output.size(); ++i) {
                const auto before = u16(pixels, cursor + 16U + i*2U);
                const auto after = u16(pixels, cursor + 16U + size + i*2U);
                changed += before != after; mismatches += output[i] != after;
            }
            ++records; cursor += 16U + 2U * size;
        }
        if (cursor != pixels.size() || records == 0U || changed == 0U) throw std::runtime_error("empty or trailing capture");
        std::cout << "records=" << records << " coefficients=" << coefficients
                  << " vertex_mismatches=" << vertex_mismatches << " changed_pixels=" << changed
                  << " mismatches=" << mismatches << '\n';
        return mismatches == 0U && vertex_mismatches == 0U ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}

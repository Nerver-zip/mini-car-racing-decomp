// Compare captured original subtype-4 viewport buffers against the portable
// unoccluded quad scan converter. The canonical EXE is supplied locally.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include <array>
#include <bit>
#include <cmath>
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
    if (argc < 4 || argc > 6) { std::cerr << "usage: verifier context.bin pixels.bin canonical.exe [projectile-state.bin [visibility.bin]]\n"; return 2; }
    try {
        const auto contexts = read(argv[1]); const auto pixels = read(argv[2]);
        const auto states = argc >= 5 ? read(argv[4]) : std::vector<std::uint8_t>{};
        const auto visibility = argc == 6 ? read(argv[5]) : std::vector<std::uint8_t>{};
        constexpr std::size_t visibility_record_size = 32U + 0x304U + 0x1000U + 193U * 132U;
        if (argc == 6 && visibility.size() != (contexts.size() / 0x656U) * visibility_record_size)
            throw std::runtime_error("invalid visibility capture");
        if (argc >= 5 && (states.empty() || states.size() % 472U != 0U))
            throw std::runtime_error("invalid projectile state capture");
        constexpr std::size_t context_size = 0x656U;
        if (contexts.size() % context_size != 0U) throw std::runtime_error("truncated input");
        const auto loaded = mcr::render::load_pinned_weapon_visual_lookup(argv[3]);
        const auto* lookup = std::get_if<mcr::render::OriginalWeaponVisualLookup>(&loaded);
        if (!lookup) throw std::runtime_error("canonical executable tables unavailable or hash mismatch");
        std::size_t cursor = 0U, records = 0U, changed = 0U, mismatches = 0U;
        std::size_t coefficients = 0U, vertex_mismatches = 0U, palette_entries = 0U;
        const auto palettes = mcr::render::make_original_weapon_visual_palettes_rgb565();
        const auto native_basis = mcr::render::original_race_camera_matrix();
        std::size_t basis_coefficients = 0U;
        std::size_t composed_coefficients = 0U;
        for (std::size_t off = 0U; off < contexts.size(); off += context_size) {
            if (cursor + 16U > pixels.size()) throw std::runtime_error("truncated pixel header");
            const auto tick = u32(pixels, cursor), pitch = u32(pixels, cursor+4U), height = u32(pixels, cursor+8U);
            if (tick != u32(contexts, off) || pitch == 0U || pitch > 1024U || height == 0U || height > 768U)
                throw std::runtime_error("capture header mismatch");
            const auto size = std::size_t(pitch) * height * 2U;
            if (cursor + 16U + size * 2U > pixels.size()) throw std::runtime_error("truncated pixels");
            const auto base = off + 16U;
            for (std::size_t i = 0; i < native_basis.size(); ++i) {
                if (std::bit_cast<std::uint32_t>(native_basis[i]) != u32(contexts, base + 0xc4U + i * 4U))
                    throw std::runtime_error("native camera basis differs from captured weapon basis");
                ++basis_coefficients;
            }
            std::array<float, 16U> composed{};
            std::optional<mcr::formats::AsphaltDuellCoursePoint> shot_direction;
            if (argc >= 5) {
                std::size_t state = 0U;
                while (state < states.size() && u32(states, state) != tick) state += 472U;
                if (state == states.size() || u32(states, state + 8U) == 0U || u32(states, state + 8U) > 8U)
                    throw std::runtime_error("matching projectile state missing");
                const auto shot = state + 88U;
                const float dx = std::bit_cast<float>(u32(states, shot + 12U));
                const float dy = std::bit_cast<float>(u32(states, shot + 16U));
                const float dz = std::bit_cast<float>(u32(states, shot + 20U));
                shot_direction = mcr::formats::AsphaltDuellCoursePoint{dx, dy, dz};
                if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz) || (dx == 0.0F && dy == 0.0F))
                    throw std::runtime_error("comparison requires a finite nonvertical shot");
                for (std::size_t i = 1; i < u32(states, state + 8U); ++i) {
                    const auto next = shot + i * 48U;
                    if (u32(states, next + 12U) != u32(states, shot + 12U) ||
                        u32(states, next + 16U) != u32(states, shot + 16U) ||
                        u32(states, next + 20U) != u32(states, shot + 20U))
                        throw std::runtime_error("projectile directions differ");
                }
                const auto yaw = static_cast<std::int32_t>(std::atan2(static_cast<double>(dy),
                    static_cast<double>(dx)) * static_cast<double>(std::bit_cast<float>(0x4622f973U)));
                const auto pitch_angle = static_cast<float>(std::atan2(static_cast<double>(dz),
                    std::hypot(static_cast<double>(dx), static_cast<double>(dy))));
                const auto pitch = static_cast<std::int32_t>(static_cast<double>(pitch_angle) *
                    static_cast<double>(std::bit_cast<float>(0xc622f973U)));
                composed = mcr::render::compose_original_weapon_visual_transform(native_basis,
                    {static_cast<std::uint16_t>(yaw), 0U, static_cast<std::uint16_t>(pitch)});
                for (std::size_t i = 0; i < 12U; ++i) {
                    if (std::bit_cast<std::uint32_t>(composed[i]) != u32(contexts, base + 0x15cU + i * 4U))
                        throw std::runtime_error("composed weapon matrix mismatch");
                    ++composed_coefficients;
                }
            }
            for (std::size_t bank = 0; bank < palettes.size(); ++bank) {
                const auto palette_offset = base + 0x35eU + bank * 64U;
                if (palette_offset + 64U > off + context_size) throw std::runtime_error("palette outside context");
                for (std::size_t i = 0; i < palettes[bank].size(); ++i) {
                    if (palettes[bank][i] != u16(contexts, palette_offset + 2U*i))
                        throw std::runtime_error("palette entry mismatch");
                    ++palette_entries;
                }
            }
            const auto bank = contexts[base + 0x1dcU];
            if (bank >= palettes.size()) throw std::runtime_error("unknown palette bank");
            std::array<mcr::render::OriginalWeaponVisualVertex, 4U> vertices{};
            std::array<std::int32_t, 12U> matrix{};
            for (std::size_t i = 0; i < matrix.size(); ++i) {
                const auto value = argc >= 5 ? composed[i] : std::bit_cast<float>(u32(contexts, base + 0x15cU + i * 4U));
                matrix[i] = mcr::render::native_projection_coefficient_to_8_8(value);
                if (matrix[i] != std::bit_cast<std::int32_t>(u32(contexts, base + 0x19cU + i * 4U)))
                    throw std::runtime_error("fixed-point coefficient mismatch");
                ++coefficients;
            }
            const std::array<std::int32_t, 2U> origin{{
                std::bit_cast<std::int32_t>(u32(contexts, base + 0x0cU)),
                std::bit_cast<std::int32_t>(u32(contexts, base + 0x10U))}};
            const auto native_quad = shot_direction ?
                mcr::render::prepare_original_laser_quad(*shot_direction, native_basis, origin) : std::nullopt;
            if (shot_direction && !native_quad) throw std::runtime_error("native quad preparation failed");
            for (std::size_t i = 0; i < vertices.size(); ++i) {
                const auto vertex = base + 0x3cU + i * 0x1cU;
                const std::array<std::int32_t, 3U> local{{
                    std::bit_cast<std::int32_t>(u32(contexts, vertex)),
                    std::bit_cast<std::int32_t>(u32(contexts, vertex + 4U)),
                    std::bit_cast<std::int32_t>(u32(contexts, vertex + 8U))}};
                vertices[i] = mcr::render::project_original_weapon_visual_vertex(local, matrix, origin);
                if (native_quad && ((*native_quad)[i].x_16_16 != vertices[i].x_16_16 ||
                                    (*native_quad)[i].y != vertices[i].y))
                    throw std::runtime_error("native quad differs from captured transform");
                vertex_mismatches += vertices[i].x_16_16 != std::bit_cast<std::int32_t>(u32(contexts, vertex + 0x0cU)) ||
                    vertices[i].y != std::bit_cast<std::int16_t>(u16(contexts, vertex + 0x18U));
            }
            std::vector<std::uint8_t> hidden;
            if (argc == 6) {
                const auto vbase = records * visibility_record_size;
                if (u32(visibility, vbase) != tick || !u32(visibility, vbase + 24U))
                    throw std::runtime_error("visibility capture header mismatch");
                const auto y0 = std::bit_cast<std::int32_t>(u32(contexts, base + 0xb0U));
                const auto rows = std::bit_cast<std::int32_t>(u32(contexts, base + 0xbcU));
                if (rows < 0 || rows > 193) throw std::runtime_error("visibility rows outside snapshot");
                auto min_x = vertices[0].x_16_16 >> 16, max_x = min_x;
                for (const auto& vertex : vertices) {
                    min_x = std::min(min_x, vertex.x_16_16 >> 16);
                    max_x = std::max(max_x, vertex.x_16_16 >> 16);
                }
                hidden.resize(size / 2U);
                const auto flag_mask = (u32(visibility, vbase + 12U) & 0xffU) ? 4U : 6U;
                for (int row = 0; row < rows; ++row) {
                    const auto y = y0 + row;
                    if (y < 0 || y >= static_cast<int>(height)) continue;
                    const auto row_offset = vbase + 32U + 0x304U + 0x1000U + static_cast<std::size_t>(row) * 132U;
                    if (u32(visibility, row_offset) != 128U) throw std::runtime_error("incomplete visibility row");
                    for (int x = std::max(0, min_x); x < std::min<int>(pitch, max_x); ++x) {
                        bool found = false;
                        for (std::size_t i = 0; i < 21U; ++i) {
                            const auto span = row_offset + 4U + i * 6U;
                            const auto end = std::bit_cast<std::int16_t>(u16(visibility, span + 2U));
                            if (end < x) continue;
                            hidden[static_cast<std::size_t>(y) * pitch + x] = (u16(visibility, span + 4U) & flag_mask) != 0U;
                            found = true;
                            break;
                        }
                        if (!found) throw std::runtime_error("visibility row ends before quad");
                    }
                }
            }
            std::vector<std::uint16_t> output(size / 2U);
            for (std::size_t i = 0; i < output.size(); ++i) output[i] = u16(pixels, cursor + 16U + i*2U);
            if (!mcr::render::rasterize_original_weapon_visual_unoccluded(output, pitch, height, vertices, *lookup, palettes[bank], hidden))
                throw std::runtime_error("invalid raster inputs");
            std::size_t record_mismatches = 0U, extra_pixels = 0U, missing_pixels = 0U;
            for (std::size_t i = 0; i < output.size(); ++i) {
                const auto before = u16(pixels, cursor + 16U + i*2U);
                const auto after = u16(pixels, cursor + 16U + size + i*2U);
                changed += before != after; record_mismatches += output[i] != after;
                extra_pixels += output[i] != after && before == after;
                missing_pixels += output[i] != after && before == output[i];
            }
            mismatches += record_mismatches;
            if (record_mismatches) std::cerr << "tick=" << tick << " record=" << records
                                             << " mismatches=" << record_mismatches
                                             << " extra=" << extra_pixels << " missing=" << missing_pixels << '\n';
            ++records; cursor += 16U + 2U * size;
        }
        if (cursor != pixels.size() || records == 0U || changed == 0U) throw std::runtime_error("empty or trailing capture");
        std::cout << "records=" << records << " composed_coefficients=" << composed_coefficients
                  << " basis_coefficients=" << basis_coefficients
                  << " palette_entries=" << palette_entries << " coefficients=" << coefficients
                  << " vertex_mismatches=" << vertex_mismatches << " changed_pixels=" << changed
                  << " mismatches=" << mismatches << '\n';
        return mismatches == 0U && vertex_mismatches == 0U ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}

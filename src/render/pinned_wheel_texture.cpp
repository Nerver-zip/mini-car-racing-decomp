#include "mcr/render/pinned_wheel_texture.hpp"

#include "mcr/core/sha256.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <limits>

namespace mcr::render {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return std::to_integer<std::uint32_t>(bytes[offset]) |
           (std::to_integer<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

[[nodiscard]] std::variant<std::vector<std::byte>, PinnedWheelTextureError>
read_pinned_executable_region(const std::filesystem::path& executable_path,
                              std::size_t file_offset,
                              std::size_t region_size) {
    std::ifstream input(executable_path, std::ios::binary | std::ios::ate);
    if (!input) {
        return PinnedWheelTextureError{PinnedWheelTextureErrorCode::cannot_open, {}};
    }
    const auto end = input.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > 128U * 1024U * 1024U) {
        return PinnedWheelTextureError{PinnedWheelTextureErrorCode::cannot_read, {}};
    }
    const auto file_size = static_cast<std::size_t>(end);
    if (file_offset > file_size || region_size > file_size - file_offset) {
        return PinnedWheelTextureError{
            PinnedWheelTextureErrorCode::region_out_of_range, {}};
    }
    std::vector<std::byte> executable(file_size);
    input.seekg(0, std::ios::beg);
    input.read(reinterpret_cast<char*>(executable.data()),
               static_cast<std::streamsize>(executable.size()));
    if (input.gcount() != static_cast<std::streamsize>(executable.size())) {
        return PinnedWheelTextureError{PinnedWheelTextureErrorCode::cannot_read, {}};
    }

    const auto digest = sha256_hex(executable);
    if (digest != pinned_wheel_texture_executable_sha256) {
        return PinnedWheelTextureError{
            PinnedWheelTextureErrorCode::digest_mismatch, digest};
    }
    return std::vector<std::byte>(
        executable.begin() + static_cast<std::ptrdiff_t>(file_offset),
        executable.begin() + static_cast<std::ptrdiff_t>(file_offset + region_size));
}

} // namespace

PinnedCpuNamesResult decode_pinned_cpu_names(std::span<const std::byte> region) {
    // 0x44f99d..0x44fbfd initializes pointers in reverse address order.
    // The pinned strings are NUL-terminated and aligned to four bytes.
    PinnedCpuNames names;
    const PinnedWheelTextureError invalid{PinnedWheelTextureErrorCode::invalid_descriptor, {}};
    std::size_t offset = 0;
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        while (offset < region.size() && region[offset] != std::byte{}) {
            const auto c = std::to_integer<unsigned char>(region[offset++]);
            if (c < 32 || c > 126 || it->size() >= 19) return invalid; // participant +0x58..6b
            it->push_back(static_cast<char>(c));
        }
        if (it->empty() || offset == region.size()) return invalid;
        offset = (offset + 4U) & ~std::size_t{3};
    }
    if (offset != region.size()) return invalid;
    return names;
}

PinnedCpuNamesResult load_pinned_cpu_names(const std::filesystem::path& executable_path) {
    constexpr std::size_t start = 0x6de28, end = 0x6e1c4;
    const auto bytes = read_pinned_executable_region(executable_path, start, end - start);
    if (const auto* error = std::get_if<PinnedWheelTextureError>(&bytes)) return *error;
    return decode_pinned_cpu_names(std::get<std::vector<std::byte>>(bytes));
}

PinnedWheelTextureResult decode_pinned_wheel_texture_region(
    std::span<const std::byte> region) {
    if (region.size() != pinned_wheel_texture_region_size) {
        return PinnedWheelTextureError{
            PinnedWheelTextureErrorCode::region_out_of_range, {}};
    }
    const auto width_exponent = read_u32_le(region, 0U);
    const auto height_exponent = read_u32_le(region, 4U);
    const auto opaque_word = read_u32_le(region, 8U);
    const auto palette_count = read_u32_le(region, 12U);
    if (width_exponent != 6U || height_exponent != 4U ||
        opaque_word != 0x0fffU || palette_count != 16U) {
        return PinnedWheelTextureError{
            PinnedWheelTextureErrorCode::invalid_descriptor, {}};
    }

    PinnedWheelTexture result;
    result.texture.width = 1U << width_exponent;
    result.texture.height = 1U << height_exponent;
    result.texture.opaque_word = opaque_word;
    result.texture.palette_count = palette_count;
    result.palette_words.reserve(palette_count);
    for (std::size_t i = 0; i < palette_count; ++i) {
        result.palette_words.push_back(read_u32_le(region, 16U + i * 4U));
    }
    result.texture.sample_bytes.reserve(
        static_cast<std::size_t>(result.texture.width) * result.texture.height);
    for (std::size_t i = 80U; i < region.size(); ++i) {
        result.texture.sample_bytes.push_back(
            std::to_integer<std::uint8_t>(region[i]));
    }
    if (result.texture.sample_bytes.size() != 1024U ||
        (opaque_word >> 2U) >= result.texture.sample_bytes.size()) {
        return PinnedWheelTextureError{
            PinnedWheelTextureErrorCode::invalid_descriptor, {}};
    }
    for (const auto sample : result.texture.sample_bytes) {
        if (sample >= result.palette_words.size()) {
            return PinnedWheelTextureError{
                PinnedWheelTextureErrorCode::invalid_descriptor, {}};
        }
    }
    return result;
}

PinnedWheelTextureResult load_pinned_wheel_texture(
    const std::filesystem::path& executable_path) {
    const auto region = read_pinned_executable_region(
        executable_path, pinned_wheel_texture_file_offset,
        pinned_wheel_texture_region_size);
    if (const auto* error = std::get_if<PinnedWheelTextureError>(&region)) {
        return *error;
    }
    return decode_pinned_wheel_texture_region(std::get<std::vector<std::byte>>(region));
}

PinnedSmokeNoiseResult load_pinned_smoke_noise_table(
    const std::filesystem::path& executable_path) {
    const auto region = read_pinned_executable_region(
        executable_path, pinned_smoke_noise_file_offset,
        pinned_smoke_noise_size);
    if (const auto* error = std::get_if<PinnedWheelTextureError>(&region)) {
        return *error;
    }
    const auto& bytes = std::get<std::vector<std::byte>>(region);
    PinnedSmokeNoiseTable table{};
    for (std::size_t i = 0; i < table.size(); ++i) {
        table[i] = std::to_integer<std::uint8_t>(bytes[i]);
    }
    return table;
}

PinnedWeaponVisualResult load_pinned_weapon_visual_lookup(
    const std::filesystem::path& executable_path) {
    constexpr std::size_t table_size = 1024U;
    const auto region = read_pinned_executable_region(executable_path, 0x6404cU, 2U * table_size);
    if (const auto* error = std::get_if<PinnedWheelTextureError>(&region)) return *error;
    const auto& bytes = std::get<std::vector<std::byte>>(region);
    std::array<std::uint8_t, table_size> alpha{}, intensity{};
    for (std::size_t i = 0; i < table_size; ++i) {
        alpha[i] = std::to_integer<std::uint8_t>(bytes[i]);
        intensity[i] = std::to_integer<std::uint8_t>(bytes[table_size + i]);
    }
    return prepare_original_weapon_visual_lookup(alpha, intensity);
}

PinnedSmokeNoiseTable fallback_smoke_noise_table() noexcept {
    PinnedSmokeNoiseTable table{};
    table.fill(128U);
    return table;
}

bool append_pinned_wheel_texture(DiagnosticMaterial& material,
                                 PinnedWheelTexture wheel_texture) {
    auto& texture = wheel_texture.texture;
    const auto sample_count = static_cast<std::uint64_t>(texture.width) * texture.height;
    if (texture.width == 0U || texture.height == 0U ||
        sample_count != texture.sample_bytes.size() ||
        wheel_texture.palette_words.empty() ||
        texture.palette_count != wheel_texture.palette_words.size() ||
        texture.opaque_word >> 2U >= sample_count ||
        wheel_texture.palette_words.size() > std::numeric_limits<std::uint32_t>::max() ||
        material.raw_palette_words.size() > std::numeric_limits<std::uint32_t>::max() -
                                                 wheel_texture.palette_words.size()) {
        return false;
    }
    for (const auto sample : texture.sample_bytes) {
        if (sample >= wheel_texture.palette_words.size()) return false;
    }

    texture.palette_base = static_cast<std::uint32_t>(material.raw_palette_words.size());
    material.raw_palette_words.insert(material.raw_palette_words.end(),
                                      wheel_texture.palette_words.begin(),
                                      wheel_texture.palette_words.end());
    material.textures.push_back(std::move(texture));
    return true;
}

} // namespace mcr::render

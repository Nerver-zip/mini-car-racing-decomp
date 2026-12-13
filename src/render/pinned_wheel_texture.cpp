#include "mcr/render/pinned_wheel_texture.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <fstream>
#include <limits>

namespace mcr::render {
namespace {

constexpr std::array<std::uint32_t, 64> sha256_round_constants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U,
    0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
    0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU,
    0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
    0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U,
    0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U,
    0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
    0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

[[nodiscard]] std::string sha256_hex(std::span<const std::byte> bytes) {
    std::array<std::uint32_t, 8> state{
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
    };
    const auto padded_size = ((bytes.size() + 9U + 63U) / 64U) * 64U;
    std::vector<std::uint8_t> padded(padded_size, 0U);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        padded[i] = std::to_integer<std::uint8_t>(bytes[i]);
    }
    padded[bytes.size()] = 0x80U;
    const auto bit_length = static_cast<std::uint64_t>(bytes.size()) * 8U;
    for (std::size_t i = 0; i < 8U; ++i) {
        padded[padded_size - 1U - i] =
            static_cast<std::uint8_t>(bit_length >> (i * 8U));
    }

    for (std::size_t offset = 0; offset < padded.size(); offset += 64U) {
        std::array<std::uint32_t, 64> words{};
        for (std::size_t i = 0; i < 16U; ++i) {
            const auto base = offset + i * 4U;
            words[i] = (static_cast<std::uint32_t>(padded[base]) << 24U) |
                       (static_cast<std::uint32_t>(padded[base + 1U]) << 16U) |
                       (static_cast<std::uint32_t>(padded[base + 2U]) << 8U) |
                       static_cast<std::uint32_t>(padded[base + 3U]);
        }
        for (std::size_t i = 16U; i < words.size(); ++i) {
            const auto s0 = std::rotr(words[i - 15U], 7) ^
                            std::rotr(words[i - 15U], 18) ^
                            (words[i - 15U] >> 3U);
            const auto s1 = std::rotr(words[i - 2U], 17) ^
                            std::rotr(words[i - 2U], 19) ^
                            (words[i - 2U] >> 10U);
            words[i] = words[i - 16U] + s0 + words[i - 7U] + s1;
        }

        auto a = state[0];
        auto b = state[1];
        auto c = state[2];
        auto d = state[3];
        auto e = state[4];
        auto f = state[5];
        auto g = state[6];
        auto h = state[7];
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto sum1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
            const auto choose = (e & f) ^ (~e & g);
            const auto first = h + sum1 + choose + sha256_round_constants[i] + words[i];
            const auto sum0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
            const auto majority = (a & b) ^ (a & c) ^ (b & c);
            const auto second = sum0 + majority;
            h = g;
            g = f;
            f = e;
            e = d + first;
            d = c;
            c = b;
            b = a;
            a = first + second;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

    constexpr char hex_digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(64U);
    for (const auto word : state) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            result.push_back(hex_digits[(word >> static_cast<unsigned>(shift)) & 0xfU]);
        }
    }
    return result;
}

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

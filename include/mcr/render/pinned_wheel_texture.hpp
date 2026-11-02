#pragma once

#include "mcr/render/material_diagnostic.hpp"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace mcr::render {

inline constexpr char pinned_wheel_texture_executable_sha256[] =
    "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af";
inline constexpr std::size_t pinned_wheel_texture_file_offset = 397432U;
inline constexpr std::size_t pinned_wheel_texture_region_size = 1104U;

struct PinnedWheelTexture {
    DiagnosticTexture texture;
    std::vector<std::uint32_t> palette_words;
};

enum class PinnedWheelTextureErrorCode {
    cannot_open,
    cannot_read,
    digest_mismatch,
    region_out_of_range,
    invalid_descriptor,
};

struct PinnedWheelTextureError {
    PinnedWheelTextureErrorCode code{};
    std::string observed_sha256;
};

using PinnedWheelTextureResult =
    std::variant<PinnedWheelTexture, PinnedWheelTextureError>;

// The region parser is exposed so its metadata, palette and bounds can be
// regression-tested using synthetic bytes without storing game data.
[[nodiscard]] PinnedWheelTextureResult decode_pinned_wheel_texture_region(
    std::span<const std::byte> region);

// Reads only the hash-pinned executable. The embedded bytes remain in memory;
// this function never writes extracted assets to disk.
[[nodiscard]] PinnedWheelTextureResult load_pinned_wheel_texture(
    const std::filesystem::path& executable_path);

// Appends the embedded palette and texture as a separate indexed material
// layer while leaving the DAT palette and texture indexes intact.
[[nodiscard]] bool append_pinned_wheel_texture(
    DiagnosticMaterial& material, PinnedWheelTexture wheel_texture);

} // namespace mcr::render

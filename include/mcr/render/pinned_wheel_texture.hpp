#pragma once

#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/fun_projectile_visual.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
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
// VA 0x46484c in .data (file offset 0x6484c = 411724): 256x32 uint8 smoke noise ramp.
inline constexpr std::size_t pinned_smoke_noise_file_offset = 411724U;
inline constexpr std::size_t pinned_smoke_noise_size = 8192U;

using PinnedSmokeNoiseTable = std::array<std::uint8_t, pinned_smoke_noise_size>;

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
using PinnedSmokeNoiseResult =
    std::variant<PinnedSmokeNoiseTable, PinnedWheelTextureError>;
using PinnedWeaponVisualResult =
    std::variant<OriginalWeaponVisualLookup, PinnedWheelTextureError>;

// FUN_0044f990 selects one of 64 profile names in the local image.
// Keep the same hash check and in-memory lifetime as the other UI assets.
using PinnedCpuNames = std::array<std::string, 64>;
using PinnedCpuNamesResult = std::variant<PinnedCpuNames, PinnedWheelTextureError>;
[[nodiscard]] PinnedCpuNamesResult decode_pinned_cpu_names(std::span<const std::byte> region);
[[nodiscard]] PinnedCpuNamesResult load_pinned_cpu_names(const std::filesystem::path& executable_path);

// The region parser is exposed so its metadata, palette and bounds can be
// regression-tested using synthetic bytes without storing game data.
[[nodiscard]] PinnedWheelTextureResult decode_pinned_wheel_texture_region(
    std::span<const std::byte> region);

// Reads only the hash-pinned executable. The embedded bytes remain in memory;
// this function never writes extracted assets to disk.
[[nodiscard]] PinnedWheelTextureResult load_pinned_wheel_texture(
    const std::filesystem::path& executable_path);

// Reads the 256x32 smoke/dust noise table at VA 0x46484c from the hash-pinned
// executable into memory without committing or redistributing asset bytes.
[[nodiscard]] PinnedSmokeNoiseResult load_pinned_smoke_noise_table(
    const std::filesystem::path& executable_path);

// Load and prepare the two subtype-4 effect tables only from the pinned EXE.
[[nodiscard]] PinnedWeaponVisualResult load_pinned_weapon_visual_lookup(
    const std::filesystem::path& executable_path);

// Deterministic uniform-128 fallback table used when the pinned executable is
// absent (for example headless tests without local canonical game data).
[[nodiscard]] PinnedSmokeNoiseTable fallback_smoke_noise_table() noexcept;

// Appends the embedded palette and texture as a separate indexed material
// layer while leaving the DAT palette and texture indexes intact.
[[nodiscard]] bool append_pinned_wheel_texture(
    DiagnosticMaterial& material, PinnedWheelTexture wheel_texture);

} // namespace mcr::render

#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

struct DiagnosticTexture {
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t opaque_word{};
    std::vector<std::uint8_t> sample_bytes;
};

struct DiagnosticMaterial {
    // Palette values and texture samples are copied verbatim. Static evidence
    // confirms sample-to-palette lookup and high/middle/low byte order as
    // red/green/blue; the RGB565 mask layout used by the preview is inferred.
    std::vector<std::uint32_t> raw_palette_words;
    std::vector<DiagnosticTexture> textures;
};

enum class MaterialDiagnosticErrorCode {
    missing_palette_entry,
    missing_texture_face,
    invalid_texture_selector,
    palette_index_out_of_range,
};

struct MaterialDiagnosticError {
    MaterialDiagnosticErrorCode code{};
    // Associated palette, face, or texture index, depending on code.
    std::size_t index{};
    // Texture sample offset for palette_index_out_of_range errors.
    std::size_t sample_index{};
};

using MaterialDiagnosticResult =
    std::variant<DiagnosticMaterial, MaterialDiagnosticError>;

// Copies and bounds-checks source palette/texture data. Every indexed sample
// must address the retained palette; non-sentinel face selectors must resolve.
[[nodiscard]] MaterialDiagnosticResult prepare_material_diagnostic(
    const formats::AsphaltDuellMeshPayloadView& payload);

// Diagnostic-only byte-order view; unlike the native palette ramp, it displays
// the first three palette bytes in their source storage order.
[[nodiscard]] std::vector<std::uint8_t> expand_indexed_texture_raw_byte_order(
    const DiagnosticMaterial& material, std::size_t texture_index);

// Alternative diagnostic view that shows sample magnitudes as grayscale.
[[nodiscard]] std::vector<std::uint8_t> expand_texture_indices_grayscale(
    const DiagnosticMaterial& material, std::size_t texture_index);

// Builds the 32-level palette used by FUN_004153d0 for the observed 16-bit
// DirectDraw mode, using the inferred common RGB565 masks. Output is tightly
// packed RGB8, row-major by intensity level then palette index.
[[nodiscard]] std::vector<std::uint8_t> expand_native_rgb565_intensity_ramp(
    std::span<const std::uint32_t> palette_words);

} // namespace mcr::render

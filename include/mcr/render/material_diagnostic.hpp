#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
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
    // Palette values and texture samples are copied verbatim. The original
    // loader's sample-to-palette lookup is confirmed; the 4-byte palette
    // channel order is deliberately left unnamed.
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

// Copies source palette/texture bytes without claiming their original
// display semantics. Every indexed sample must address the retained palette;
// non-sentinel face texture selectors must resolve.
[[nodiscard]] MaterialDiagnosticResult prepare_material_diagnostic(
    const formats::AsphaltDuellMeshPayloadView& payload);

// Diagnostic-only expansion: the sample-index relationship is confirmed by
// the original loader, but the first three palette bytes are emitted in
// stored order because their display-channel meaning remains unresolved.
[[nodiscard]] std::vector<std::uint8_t> expand_indexed_texture_raw_byte_order(
    const DiagnosticMaterial& material, std::size_t texture_index);

// Alternative diagnostic view that shows sample magnitudes as grayscale,
// independent of the unresolved palette channel order.
[[nodiscard]] std::vector<std::uint8_t> expand_texture_indices_grayscale(
    const DiagnosticMaterial& material, std::size_t texture_index);

} // namespace mcr::render

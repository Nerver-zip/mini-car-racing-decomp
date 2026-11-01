#include "mcr/render/material_diagnostic.hpp"

#include <utility>

namespace mcr::render {

MaterialDiagnosticResult prepare_material_diagnostic(
    const formats::AsphaltDuellMeshPayloadView& payload) {
    DiagnosticMaterial result;
    result.raw_palette_words.reserve(payload.palette_count);
    for (std::size_t i = 0; i < payload.palette_count; ++i) {
        const auto value = payload.palette_entry(i);
        if (!value) {
            return MaterialDiagnosticError{
                MaterialDiagnosticErrorCode::missing_palette_entry, i};
        }
        result.raw_palette_words.push_back(*value);
    }

    result.textures.reserve(payload.textures.size());
    for (std::size_t texture_index = 0;
         texture_index < payload.textures.size(); ++texture_index) {
        const auto& texture = payload.textures[texture_index];
        DiagnosticTexture copied;
        copied.width = texture.width;
        copied.height = texture.height;
        copied.opaque_word = texture.opaque_word;
        copied.sample_bytes.reserve(texture.samples.size());
        for (std::size_t sample_index = 0;
             sample_index < texture.samples.size(); ++sample_index) {
            const auto index = std::to_integer<std::uint8_t>(
                texture.samples[sample_index]);
            if (index >= result.raw_palette_words.size()) {
                return MaterialDiagnosticError{
                    MaterialDiagnosticErrorCode::palette_index_out_of_range,
                    texture_index, sample_index};
            }
            copied.sample_bytes.push_back(index);
        }
        result.textures.push_back(std::move(copied));
    }

    for (std::size_t i = 0; i < payload.face_count; ++i) {
        const auto face = payload.face(i);
        if (!face) {
            return MaterialDiagnosticError{
                MaterialDiagnosticErrorCode::missing_texture_face, i};
        }
        if (face->texture_selector != 0xffU &&
            face->texture_selector >= result.textures.size()) {
            return MaterialDiagnosticError{
                MaterialDiagnosticErrorCode::invalid_texture_selector, i};
        }
    }
    return result;
}

std::vector<std::uint8_t> expand_indexed_texture_raw_byte_order(
    const DiagnosticMaterial& material, std::size_t texture_index) {
    std::vector<std::uint8_t> result;
    if (texture_index >= material.textures.size()) return result;
    const auto& texture = material.textures[texture_index];
    result.reserve(texture.sample_bytes.size() * 3U);
    for (const auto sample : texture.sample_bytes) {
        if (sample >= material.raw_palette_words.size()) {
            result.clear();
            return result;
        }
        const auto word = material.raw_palette_words[sample];
        result.push_back(static_cast<std::uint8_t>(word & 0xffU));
        result.push_back(static_cast<std::uint8_t>((word >> 8U) & 0xffU));
        result.push_back(static_cast<std::uint8_t>((word >> 16U) & 0xffU));
    }
    return result;
}

std::vector<std::uint8_t> expand_texture_indices_grayscale(
    const DiagnosticMaterial& material, std::size_t texture_index) {
    if (texture_index >= material.textures.size()) return {};
    const auto& samples = material.textures[texture_index].sample_bytes;
    std::vector<std::uint8_t> result;
    result.reserve(samples.size() * 3U);
    for (const auto sample : samples) {
        result.push_back(sample);
        result.push_back(sample);
        result.push_back(sample);
    }
    return result;
}

std::vector<std::uint8_t> expand_native_rgb565_intensity_ramp(
    std::span<const std::uint32_t> palette_words) {
    std::vector<std::uint8_t> result;
    result.reserve(palette_words.size() * 32U * 3U);
    const auto expand5 = [](std::uint32_t value) {
        return static_cast<std::uint8_t>((value << 3U) | (value >> 2U));
    };
    const auto expand6 = [](std::uint32_t value) {
        return static_cast<std::uint8_t>((value << 2U) | (value >> 4U));
    };
    for (std::uint32_t level = 0; level < 32U; ++level) {
        for (const auto word : palette_words) {
            const auto factor = level + 5U;
            const auto red = (((word >> 16U) & 0xffU) * factor / 36U) >> 3U;
            const auto green = (((word >> 8U) & 0xffU) * factor / 36U) >> 2U;
            const auto blue = ((word & 0xffU) * factor / 36U) >> 3U;
            auto packed = (red << 11U) | (green << 5U) | blue;
            if (packed == 0U) packed = 0x0821U;
            result.push_back(expand5((packed >> 11U) & 0x1fU));
            result.push_back(expand6((packed >> 5U) & 0x3fU));
            result.push_back(expand5(packed & 0x1fU));
        }
    }
    return result;
}

} // namespace mcr::render

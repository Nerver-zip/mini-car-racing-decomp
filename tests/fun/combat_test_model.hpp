#pragma once

// Test-only in-memory model payload for the combat fixtures. It is the DAT 261
// mode-1 layout (model row 2, the cruiser) used by original_physics_test.cpp:
// the same header words and bounding vertices, so the collision ellipse comes
// from the production routine (apply_original_model_collision_ellipse) and no
// game asset is needed.

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace combat_test {

inline void write_model_u32_le(std::array<std::byte, 64U>& encoded, std::size_t offset,
                               std::uint32_t value) {
    for (std::size_t byte = 0; byte < 4U; ++byte) {
        encoded[offset + byte] = static_cast<std::byte>((value >> (8U * byte)) & 0xffU);
    }
}

// `encoded` must outlive the returned view, which points into it.
[[nodiscard]] inline mcr::formats::AsphaltDuellMeshPayloadView make_combat_test_model(
    std::array<std::byte, 64U>& encoded) {
    const std::array<std::uint32_t, 10U> header{
        1U, 1U, std::bit_cast<std::uint32_t>(1.7F),
        std::bit_cast<std::uint32_t>(-0.99F),
        std::bit_cast<std::uint32_t>(-0.15F),
        std::bit_cast<std::uint32_t>(1.7F),
        std::bit_cast<std::uint32_t>(0.31F),
        std::bit_cast<std::uint32_t>(0.31F),
        std::bit_cast<std::uint32_t>(0.3F), 2U,
    };
    for (std::size_t word = 0; word < header.size(); ++word) {
        write_model_u32_le(encoded, word * sizeof(std::uint32_t), header[word]);
    }
    const std::array<std::int32_t, 6U> vertices{-256, -594, 31, 255, 675, 313};
    for (std::size_t word = 0; word < vertices.size(); ++word) {
        write_model_u32_le(encoded, 40U + word * sizeof(std::uint32_t),
                           std::bit_cast<std::uint32_t>(vertices[word]));
    }

    mcr::formats::AsphaltDuellMeshPayloadView model;
    model.encoded = encoded;
    model.header_words = header;
    model.header_word_count = header.size();
    model.mode = 1U;
    model.vertex_count = 2U;
    model.vertices_offset = 40U;
    return model;
}

} // namespace combat_test

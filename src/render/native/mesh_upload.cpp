#include "renderer_impl.hpp"

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcr::render {

namespace {

struct GpuVertex {
    float position[3]{};
    float color[3]{};
    float normal[3]{};
    float texel_coordinate[2]{};
    std::int32_t texture_layer{-1};
    std::int32_t shade_level{31};
};

[[nodiscard]] std::array<float, 3> face_normal(const std::array<float, 3> &a,
                                               const std::array<float, 3> &b,
                                               const std::array<float, 3> &c) noexcept {
    const auto abx = b[0] - a[0];
    const auto aby = b[1] - a[1];
    const auto abz = b[2] - a[2];
    const auto acx = c[0] - a[0];
    const auto acy = c[1] - a[1];
    const auto acz = c[2] - a[2];
    const auto x = aby * acz - abz * acy;
    const auto y = abz * acx - abx * acz;
    const auto z = abx * acy - aby * acx;
    const auto length = std::sqrt(x * x + y * y + z * z);
    if (length <= 1.0e-10F) return {0.0F, 0.0F, 1.0F};
    return {x / length, y / length, z / length};
}

// Body, wireframe and wheels use the same vertex attributes and index type.
void upload_geometry(GLuint &vao, GLuint &vbo, GLuint &ebo, std::span<const GpuVertex> vertices,
                     std::span<const std::uint32_t> indices) {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GpuVertex)),
                 vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)), indices.data(),
                 GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, position)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, color)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, texel_coordinate)));
    glEnableVertexAttribArray(3);
    glVertexAttribIPointer(4, 1, GL_INT, sizeof(GpuVertex),
                           reinterpret_cast<void *>(offsetof(GpuVertex, texture_layer)));
    glEnableVertexAttribArray(4);
    glVertexAttribIPointer(5, 1, GL_INT, sizeof(GpuVertex),
                           reinterpret_cast<void *>(offsetof(GpuVertex, shade_level)));
    glEnableVertexAttribArray(5);
    glBindVertexArray(0);
}

} // namespace

NativeRenderer::Impl::GpuScene::~GpuScene() {
    if (!index_textures.empty())
        glDeleteTextures(static_cast<GLsizei>(index_textures.size()), index_textures.data());
    if (indexed_texture_array != 0U) glDeleteTextures(1, &indexed_texture_array);
    if (palette_texture != 0U) glDeleteTextures(1, &palette_texture);
    if (solid_ebo != 0U) glDeleteBuffers(1, &solid_ebo);
    if (solid_vbo != 0U) glDeleteBuffers(1, &solid_vbo);
    if (solid_vao != 0U) glDeleteVertexArrays(1, &solid_vao);
    if (wire_ebo != 0U) glDeleteBuffers(1, &wire_ebo);
    if (wire_vbo != 0U) glDeleteBuffers(1, &wire_vbo);
    if (wire_vao != 0U) glDeleteVertexArrays(1, &wire_vao);
    if (wheel_ebo != 0U) glDeleteBuffers(1, &wheel_ebo);
    if (wheel_vbo != 0U) glDeleteBuffers(1, &wheel_vbo);
    if (wheel_vao != 0U) glDeleteVertexArrays(1, &wheel_vao);
}

void NativeRenderer::Impl::GpuScene::upload_wheels(const VehicleMesh &mesh,
                                                   const DiagnosticMaterial &material) {
    if (mesh.native_wheels) {
        std::vector<GpuVertex> wheels;
        std::vector<std::uint32_t> wheel_indices;
        const auto &assembly = *mesh.native_wheels;
        const auto wheel_projection_base =
            static_cast<std::uint32_t>(this->projection_vertices.size());
        this->wheel_projection_base = wheel_projection_base;
        for (const auto &vertex : assembly.vertices) {
            formats::AsphaltDuellMeshVertex source;
            std::array<std::int32_t *, 3> coordinates{&source.x, &source.y, &source.z};
            for (std::size_t axis = 0; axis < coordinates.size(); ++axis) {
                const auto value = vertex.position[axis];
                const auto native_integer = std::trunc(value + 0.5);
                if (!std::isfinite(native_integer) ||
                    native_integer < std::numeric_limits<std::int32_t>::min() ||
                    native_integer > std::numeric_limits<std::int32_t>::max()) {
                    throw std::runtime_error(
                        "generated wheel coordinate exceeds native integer range");
                }
                *coordinates[axis] = static_cast<std::int32_t>(native_integer);
            }
            this->projection_vertices.push_back(source);
        }
        wheels.reserve(assembly.faces.size() * 6U);
        wheel_indices.reserve(assembly.faces.size() * 6U);
        for (const auto &face : assembly.faces) {
            if (face.corner_count != 3U && face.corner_count != 4U) {
                throw std::runtime_error("native wheel face has an unsupported corner count");
            }
            const bool is_textured = face.texture_selector < material.textures.size();
            const auto texture_layer =
                is_textured ? static_cast<std::int32_t>(face.texture_selector) : -1;
            const std::array<float, 3> color = face.texture_selector == 0xffU
                                                   ? std::array<float, 3>{0.018F, 0.019F, 0.020F}
                                                   : std::array<float, 3>{0.105F, 0.108F, 0.112F};
            const std::array<std::array<std::size_t, 3>, 2> triangles{{
                {{0U, 1U, 2U}},
                {{0U, 2U, 3U}},
            }};
            const auto triangle_count = face.corner_count == 3U ? 1U : 2U;
            for (std::size_t triangle_index = 0; triangle_index < triangle_count;
                 ++triangle_index) {
                const auto &triangle = triangles[triangle_index];
                std::array<std::array<float, 3>, 3> positions{};
                for (std::size_t corner = 0; corner < 3U; ++corner) {
                    const auto vertex_index = face.vertex_indices[triangle[corner]];
                    positions[corner] = viewer_native_wheel_position(mesh, vertex_index);
                }
                const auto normal = face_normal(positions[0], positions[1], positions[2]);
                constexpr std::array<float, 3> light_direction{0.36F, -0.42F, 0.83F};
                const auto light_length = std::sqrt(light_direction[0] * light_direction[0] +
                                                    light_direction[1] * light_direction[1] +
                                                    light_direction[2] * light_direction[2]);
                const auto diffuse =
                    std::abs(normal[0] * light_direction[0] + normal[1] * light_direction[1] +
                             normal[2] * light_direction[2]) /
                    light_length;
                const auto brightness = 0.30F + 0.70F * diffuse;
                const auto shade_level = static_cast<std::int32_t>(
                    std::clamp(std::lround(brightness * 36.0F - 5.0F), 5L, 31L));
                if (triangle_index == 0U) {
                    ScanlineCpuFace scanline_face;
                    scanline_face.corner_count = face.corner_count;
                    scanline_face.texture_layer =
                        is_textured ? static_cast<std::int32_t>(face.texture_selector) : -1;
                    scanline_face.shade_level = shade_level;
                    scanline_face.flat_rgb = {
                        static_cast<std::uint8_t>(std::lround(color[0] * 255.0F)),
                        static_cast<std::uint8_t>(std::lround(color[1] * 255.0F)),
                        static_cast<std::uint8_t>(std::lround(color[2] * 255.0F)),
                    };
                    scanline_face.flat_source_rgb = scanline_face.flat_rgb;
                    // Wheel colors are still native-viewer approximations,
                    // but the original flat-face path applies the same
                    // level-5 visibility run to them as to body faces.
                    scanline_face.shadow_flat_rgb = expand_native_face_color(
                        observed_wine_rgb565_pixel_format(), scanline_face.flat_rgb, 5U);
                    scanline_face.wheel = true;
                    scanline_face.wheel_id = face.wheel_id;
                    for (std::size_t face_corner = 0; face_corner < face.corner_count;
                         ++face_corner) {
                        const auto vertex_index = face.vertex_indices[face_corner];
                        scanline_face.positions[face_corner] =
                            viewer_native_wheel_position(mesh, vertex_index);
                        scanline_face.projection_indices[face_corner] =
                            wheel_projection_base + vertex_index;
                        const auto packed = face.packed_corner_words[face_corner];
                        scanline_face.u[face_corner] = std::bit_cast<std::int16_t>(
                            static_cast<std::uint16_t>(packed & 0xffffU));
                        scanline_face.v[face_corner] =
                            std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed >> 16U));
                    }
                    this->scanline_faces.push_back(scanline_face);
                }
                for (std::size_t corner = 0; corner < positions.size(); ++corner) {
                    GpuVertex vertex;
                    std::copy(positions[corner].begin(), positions[corner].end(), vertex.position);
                    std::copy(color.begin(), color.end(), vertex.color);
                    std::copy(normal.begin(), normal.end(), vertex.normal);
                    const auto face_corner = triangle[corner];
                    const auto texcoord =
                        native_texture_coordinate(face.packed_corner_words[face_corner]);
                    vertex.texel_coordinate[0] = texcoord.u;
                    vertex.texel_coordinate[1] = texcoord.v;
                    vertex.texture_layer = texture_layer;
                    vertex.shade_level = shade_level;
                    wheel_indices.push_back(static_cast<std::uint32_t>(wheels.size()));
                    wheels.push_back(vertex);
                }
            }
        }
        if (wheel_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
            throw std::runtime_error("native wheel geometry exceeds OpenGL draw limits");
        }
        this->wheel_count = static_cast<GLsizei>(wheel_indices.size());
        this->wheel_instance_count = assembly.wheels.size();
        upload_geometry(wheel_vao, wheel_vbo, wheel_ebo, wheels, wheel_indices);
    }
}

void NativeRenderer::Impl::GpuScene::upload_textures(const DiagnosticMaterial &material) {
    if (material.textures.size() > 9U) {
        throw std::runtime_error("vehicle exceeds the renderer's nine texture layers");
    }
    std::vector<std::uint32_t> palette_words = material.raw_palette_words;
    if (palette_words.empty()) {
        palette_words.reserve(256U);
        for (std::uint32_t i = 0; i < 256U; ++i)
            palette_words.push_back((i << 16U) | (i << 8U) | i);
    }
    if (palette_words.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()))
        throw std::runtime_error("vehicle palette exceeds OpenGL texture limits");
    const auto palette =
        expand_native_intensity_ramp(palette_words, observed_wine_rgb565_pixel_format());
    this->scanline_palette = palette;
    this->scanline_textures = material.textures;
    glGenTextures(1, &this->palette_texture);
    glBindTexture(GL_TEXTURE_2D, this->palette_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, static_cast<GLsizei>(palette_words.size()), 32, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, palette.data());

    this->index_textures.resize(material.textures.size(), 0U);
    this->texture_sizes.reserve(material.textures.size());
    this->texture_masks.reserve(material.textures.size());
    this->texture_palette_bases.reserve(material.textures.size());
    if (!this->index_textures.empty()) {
        glGenTextures(static_cast<GLsizei>(this->index_textures.size()),
                      this->index_textures.data());
        glGenTextures(1, &this->indexed_texture_array);
        glBindTexture(GL_TEXTURE_2D_ARRAY, this->indexed_texture_array);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, 64, 128,
                     static_cast<GLsizei>(material.textures.size()), 0, GL_RED, GL_UNSIGNED_BYTE,
                     nullptr);
    }
    for (std::size_t i = 0; i < material.textures.size(); ++i) {
        const auto &texture = material.textures[i];
        if (texture.width != 64U || texture.height == 0U || texture.height > 128U ||
            !std::has_single_bit(texture.height) ||
            static_cast<std::uint64_t>(texture.width) * texture.height !=
                texture.sample_bytes.size()) {
            throw std::runtime_error("native texture dimensions do not match indexed data");
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, this->indexed_texture_array);
        const auto mask = texture.opaque_word >> 2U;
        const auto sample_count = static_cast<std::uint64_t>(texture.width) * texture.height;
        if (mask >= sample_count ||
            mask > static_cast<std::uint32_t>(std::numeric_limits<GLint>::max()) ||
            texture.palette_count == 0U || texture.palette_base > palette_words.size() ||
            texture.palette_count > palette_words.size() - texture.palette_base) {
            throw std::runtime_error("native texture address mask exceeds indexed data");
        }
        if (std::any_of(
                texture.sample_bytes.begin(), texture.sample_bytes.end(),
                [&texture](std::uint8_t sample) { return sample >= texture.palette_count; })) {
            throw std::runtime_error("native texture sample exceeds its palette table");
        }
        this->texture_masks.push_back(static_cast<GLint>(mask));
        this->texture_palette_bases.push_back(static_cast<GLint>(texture.palette_base));
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, static_cast<GLint>(i), 64,
                        static_cast<GLsizei>(texture.height), 1, GL_RED, GL_UNSIGNED_BYTE,
                        texture.sample_bytes.data());
        glBindTexture(GL_TEXTURE_2D, this->index_textures[i]);
        this->texture_sizes.push_back({texture.width, texture.height});
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, static_cast<GLsizei>(texture.width),
                     static_cast<GLsizei>(texture.height), 0, GL_RED, GL_UNSIGNED_BYTE,
                     texture.sample_bytes.data());
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

std::unique_ptr<NativeRenderer::Impl::GpuScene>
NativeRenderer::Impl::make_scene(const VehicleMesh &mesh, const DiagnosticMaterial &material) {
    auto gpu = std::make_unique<GpuScene>();
    gpu->projection_vertices = mesh.source_vertices;
    std::vector<GpuVertex> expanded;
    std::vector<std::uint32_t> expanded_indices;
    gpu->scanline_faces.reserve(mesh.faces.size() +
                                (mesh.native_wheels ? mesh.native_wheels->faces.size() : 0U));
    expanded.reserve(mesh.triangle_indices.size());
    expanded_indices.reserve(mesh.triangle_indices.size());
    constexpr std::array<std::array<std::size_t, 3>, 2> triangulation{{
        {0, 1, 2},
        {0, 2, 3},
    }};
    for (const auto &face : mesh.faces) {
        const auto raw = face.raw_color_components;
        const auto is_textured = native_face_uses_texture(face);
        if (is_textured && face.texture_selector >= material.textures.size()) {
            throw std::runtime_error("textured face selects a missing indexed texture");
        }
        const auto texture_layer =
            is_textured ? static_cast<std::int32_t>(face.texture_selector) : -1;
        const auto triangles = face.corner_count == 3U ? 1U : 2U;
        std::array<std::array<float, 3>, 3> face_positions{};
        for (std::size_t corner = 0; corner < 3U; ++corner) {
            face_positions[corner] = viewer_position(mesh, face.vertex_indices[corner]);
        }
        const auto normal = face_normal(face_positions[0], face_positions[1], face_positions[2]);
        constexpr std::array<float, 3> light_direction{0.36F, -0.42F, 0.83F};
        const auto light_length = std::sqrt(light_direction[0] * light_direction[0] +
                                            light_direction[1] * light_direction[1] +
                                            light_direction[2] * light_direction[2]);
        const auto diffuse =
            std::abs(normal[0] * light_direction[0] + normal[1] * light_direction[1] +
                     normal[2] * light_direction[2]) /
            light_length;
        const auto brightness = 0.30F + 0.70F * diffuse;
        const auto shade_level =
            static_cast<std::int32_t>(std::clamp(std::lround(brightness * 36.0F - 5.0F), 5L, 31L));
        const auto flat_rgb = expand_native_face_color(observed_wine_rgb565_pixel_format(), raw,
                                                       static_cast<std::uint32_t>(shade_level));
        ScanlineCpuFace scanline_face;
        scanline_face.corner_count = face.corner_count;
        scanline_face.texture_layer = texture_layer;
        scanline_face.shade_level = shade_level;
        scanline_face.flat_source_rgb = raw;
        scanline_face.flat_rgb = flat_rgb;
        scanline_face.shadow_flat_rgb =
            expand_native_face_color(observed_wine_rgb565_pixel_format(), raw, 5U);
        for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
            scanline_face.positions[corner] = viewer_position(mesh, face.vertex_indices[corner]);
            scanline_face.projection_indices[corner] = face.vertex_indices[corner];
            const auto packed = face.packed_corner_words[corner];
            scanline_face.u[corner] =
                std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed & 0xffffU));
            scanline_face.v[corner] =
                std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed >> 16U));
        }
        gpu->scanline_faces.push_back(scanline_face);
        const std::array<float, 3> color{
            flat_rgb[0] / 255.0F,
            flat_rgb[1] / 255.0F,
            flat_rgb[2] / 255.0F,
        };
        for (std::size_t t = 0; t < triangles; ++t) {
            std::array<std::array<float, 3>, 3> positions{};
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const auto face_corner = triangulation[t][corner];
                positions[corner] = viewer_position(mesh, face.vertex_indices[face_corner]);
            }
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const auto face_corner = triangulation[t][corner];
                GpuVertex vertex;
                std::copy(positions[corner].begin(), positions[corner].end(), vertex.position);
                std::copy(color.begin(), color.end(), vertex.color);
                std::copy(normal.begin(), normal.end(), vertex.normal);
                const auto texcoord =
                    native_texture_coordinate(face.packed_corner_words[face_corner]);
                vertex.texel_coordinate[0] = texcoord.u;
                vertex.texel_coordinate[1] = texcoord.v;
                vertex.texture_layer = texture_layer;
                vertex.shade_level = shade_level;
                expanded.push_back(vertex);
                expanded_indices.push_back(static_cast<std::uint32_t>(expanded_indices.size()));
            }
        }
    }
    if (expanded_indices.empty() ||
        expanded_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        throw std::runtime_error("vehicle has no drawable triangles or exceeds OpenGL limits");
    }

    gpu->solid_count = static_cast<GLsizei>(expanded_indices.size());
    upload_geometry(gpu->solid_vao, gpu->solid_vbo, gpu->solid_ebo, expanded, expanded_indices);

    std::vector<GpuVertex> wire(mesh.source_vertices.size());
    for (std::size_t i = 0; i < mesh.source_vertices.size(); ++i) {
        const auto position = viewer_position(mesh, i);
        std::copy(position.begin(), position.end(), wire[i].position);
        wire[i].color[0] = 0.83F;
        wire[i].color[1] = 0.88F;
        wire[i].color[2] = 0.96F;
        wire[i].normal[2] = 1.0F;
    }
    if (mesh.wire_indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max())) {
        throw std::runtime_error("vehicle wireframe exceeds OpenGL draw limits");
    }
    gpu->wire_count = static_cast<GLsizei>(mesh.wire_indices.size());
    upload_geometry(gpu->wire_vao, gpu->wire_vbo, gpu->wire_ebo, wire, mesh.wire_indices);
    gpu->upload_wheels(mesh, material);
    gpu->upload_textures(material);
    const auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error("OpenGL scene upload failed with error " + std::to_string(error));
    return gpu;
}

} // namespace mcr::render

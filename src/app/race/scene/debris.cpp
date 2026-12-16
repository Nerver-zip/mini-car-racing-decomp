#include "race/assets/destruction.hpp"

#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/sample_bounds.hpp"
#include "mcr/render/scene_state.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

[[nodiscard]] std::size_t draw_destruction_debris(
    std::vector<std::uint16_t> &pixels, std::size_t width, std::size_t height,
    const DestructionGeometry &geometry, const render::DiagnosticMaterial &material,
    const render::DiagnosticMaterial &static_material,
    const render::DiagnosticMaterial &sphere_material,
    const render::NativeVisibilityGrid *visibility_grid, std::uint32_t object_mask,
    std::span<const render::DestructionParticle> particles, std::span<const float, 16U> main_matrix,
    std::span<const float, 16U> face_orientation_matrix, std::array<std::int32_t, 3U> light,
    std::span<const float, 16U> projection_matrix, std::array<float, 2U> course_offsets,
    std::array<std::int32_t, 2U> raster_camera, render::SampleGrid samples,
    std::vector<render::NativeRaceDebris> *deferred, std::int32_t owner_depth) {
    struct ScreenVertex {
        double x{};
        double y{};
        std::int32_t depth{};
    };
    struct PreparedFace {
        std::array<render::NativeProjectedVertex, 4U> vertices{};
        std::uint8_t corner_count{};
        std::size_t record_order{};
        std::size_t face_order{};
        double record_depth{};
        std::int32_t depth{};
        int light_level{};
        std::uint16_t flat_color{};
        std::uint16_t shadow_flat_color{};
        std::int16_t texture_layer{-1};
        std::int32_t visibility_index{-1};
        std::uint16_t visibility_mask{};
        std::uint8_t material_kind{};
    };
    struct PreparedVisibility {
        render::NativeVisibilityRuns runs;
        std::int32_t top{};
    };
    std::vector<PreparedFace> faces;
    faces.reserve(96U);
    std::vector<PreparedVisibility> visibility_sets;
    visibility_sets.reserve(particles.size());
    const auto pixel_format = render::observed_wine_rgb565_pixel_format();
    const auto make_scanline_palette = [&](const render::DiagnosticMaterial &source) {
        return source.raw_palette_words.empty()
                   ? std::vector<std::uint8_t>{}
                   : render::expand_native_intensity_ramp(source.raw_palette_words, pixel_format);
    };
    const auto vehicle_scanline_palette = make_scanline_palette(material);
    const auto static_scanline_palette = make_scanline_palette(static_material);
    const auto sphere_scanline_palette = make_scanline_palette(sphere_material);

    for (std::size_t particle_order = 0U; particle_order < particles.size(); ++particle_order) {
        const auto &particle = particles[particle_order];
        if (!particle.active || particle.object_index < 5U ||
            particle.object_index >= 5U + geometry.size() ||
            (object_mask & (std::uint32_t{1U} << particle.object_index)) == 0U) {
            continue;
        }
        const auto &mesh = geometry[particle.object_index - 5U];
        if (mesh.vertices.empty() || mesh.faces.empty()) continue;
        const auto origin = render::project_original_race_world_point(
            {particle.x, particle.y, particle.z}, projection_matrix, course_offsets);
        if (!origin) continue;
        // FUN_00416e60 composes the record angles with this object's own
        // +0x184 base matrix. The +0x1c4 orientation is shared.
        const auto object_main_matrix =
            render::destruction_object_base_view_matrix(main_matrix, particle.object_index);
        auto matrix = render::destruction_mesh_instance_matrix(
            object_main_matrix, 1.0, render::destruction_record_angles(particle));
        std::array<std::int32_t, 12U> projection_8_8{};
        for (std::size_t row = 0U; row < 3U; ++row) {
            for (std::size_t column = 0U; column < 4U; ++column) {
                projection_8_8[row * 4U + column] = render::native_projection_coefficient_to_8_8(
                    static_cast<float>(matrix[row * 4U + column]) *
                    samples.row_scale_from_good(row));
            }
        }
        // FUN_00413700 passes the per-vertex-group flag to FUN_00413a60.
        // Destruction vertices use group 0, so FUN_00416470 copies this
        // composed +0x204 matrix directly; the row-0 scale branch is skipped.
        const auto orientation = render::destruction_mesh_instance_matrix(
            face_orientation_matrix, 1.0, render::destruction_record_angles(particle));
        std::array<std::int32_t, 12U> orientation_8_8{};
        for (std::size_t row = 0U; row < 3U; ++row) {
            for (std::size_t column = 0U; column < 4U; ++column) {
                orientation_8_8[row * 4U + column] = render::native_projection_coefficient_to_8_8(
                    static_cast<float>(orientation[row * 4U + column]));
            }
        }
        std::vector<ScreenVertex> projected(mesh.vertices.size());
        const double origin_x = static_cast<double>((*origin)[0U] - raster_camera[0U]);
        const double origin_y = static_cast<double>((*origin)[1U] - raster_camera[1U]);
        for (std::size_t vertex_index = 0U; vertex_index < mesh.vertices.size(); ++vertex_index) {
            const auto &vertex = mesh.vertices[vertex_index].position;
            const auto x = static_cast<std::int32_t>(vertex[0U]);
            const auto y = static_cast<std::int32_t>(vertex[1U]);
            const auto z = static_cast<std::int32_t>(vertex[2U]);
            const auto transform_row = [&](std::size_t row) {
                const auto base = row * 4U;
                std::uint32_t transformed = static_cast<std::uint32_t>(projection_8_8[base]) *
                                            static_cast<std::uint32_t>(x);
                transformed += static_cast<std::uint32_t>(projection_8_8[base + 1U]) *
                               static_cast<std::uint32_t>(y);
                transformed += static_cast<std::uint32_t>(projection_8_8[base + 2U]) *
                               static_cast<std::uint32_t>(z);
                transformed += static_cast<std::uint32_t>(std::bit_cast<std::int32_t>(
                    static_cast<std::uint32_t>(projection_8_8[base + 3U]) << 8U));
                return std::bit_cast<std::int32_t>(transformed);
            };
            auto &out = projected[vertex_index];
            // FUN_00413700 uses the view's sample grid for this race path.
            // FUN_004156c0 bounds the grid, and levels 1 and 2 resolve it to
            // one output pixel (FUN_004137a0/FUN_00414d00). Screen
            // displacement is the projected 16.16 value over the grid size.
            out.x = origin_x + static_cast<double>(transform_row(0U)) /
                                   (65536.0 * static_cast<double>(samples.horizontal));
            out.y = origin_y - static_cast<double>(transform_row(1U)) /
                                   (65536.0 * static_cast<double>(samples.vertical));
            out.depth = transform_row(2U);
        }
        std::optional<render::NativeVisibilityRuns> particle_visibility;
        std::int32_t particle_visibility_top{};
        if (visibility_grid != nullptr) {
            double minimum_x = std::numeric_limits<double>::infinity();
            double minimum_y = std::numeric_limits<double>::infinity();
            double maximum_x = -std::numeric_limits<double>::infinity();
            double maximum_y = -std::numeric_limits<double>::infinity();
            for (const auto &vertex : projected) {
                minimum_x = std::min(minimum_x, vertex.x);
                minimum_y = std::min(minimum_y, vertex.y);
                maximum_x = std::max(maximum_x, vertex.x);
                maximum_y = std::max(maximum_y, vertex.y);
            }
            const auto bounded_coordinate = [](double value) {
                return static_cast<std::int32_t>(
                    std::clamp(value, static_cast<double>(std::numeric_limits<std::int16_t>::min()),
                               static_cast<double>(std::numeric_limits<std::int16_t>::max())));
            };
            const render::NativeVisibilityBounds bounds{
                bounded_coordinate(std::floor(minimum_x) - 1.0),
                bounded_coordinate(std::floor(minimum_y) - 1.0),
                bounded_coordinate(std::ceil(maximum_x) + 1.0),
                bounded_coordinate(std::ceil(maximum_y) + 1.0),
            };
            const auto visibility = render::build_native_visibility_runs(
                *visibility_grid, bounds, raster_camera[0U], raster_camera[1U]);
            if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&visibility)) {
                particle_visibility = *runs;
                particle_visibility_top = bounds.top;
            } else {
                continue;
            }
        }
        std::int32_t visibility_index = -1;
        if (particle_visibility) {
            visibility_index = static_cast<std::int32_t>(visibility_sets.size());
            visibility_sets.push_back({std::move(*particle_visibility), particle_visibility_top});
        }

        for (std::size_t face_order = 0U; face_order < mesh.faces.size(); ++face_order) {
            const auto &face = mesh.faces[face_order];
            if (face.corner_count < 3U || face.corner_count > 4U) continue;
            bool valid = true;
            for (std::size_t corner = 0U; corner < face.corner_count; ++corner) {
                if (face.vertex_indices[corner] >= projected.size()) {
                    valid = false;
                    break;
                }
            }
            if (!valid) continue;
            const auto &a = mesh.vertices[face.vertex_indices[0U]].position;
            const auto &b = mesh.vertices[face.vertex_indices[1U]].position;
            const auto &c = mesh.vertices[face.vertex_indices[2U]].position;
            const auto normal = render::destruction_mesh_face_normal(
                {static_cast<std::int32_t>(a[0U]), static_cast<std::int32_t>(a[1U]),
                 static_cast<std::int32_t>(a[2U])},
                {static_cast<std::int32_t>(b[0U]), static_cast<std::int32_t>(b[1U]),
                 static_cast<std::int32_t>(b[2U])},
                {static_cast<std::int32_t>(c[0U]), static_cast<std::int32_t>(c[1U]),
                 static_cast<std::int32_t>(c[2U])});
            const std::int64_t facing =
                static_cast<std::int64_t>(normal[0U]) * orientation_8_8[8U] +
                static_cast<std::int64_t>(normal[1U]) * orientation_8_8[9U] +
                static_cast<std::int64_t>(normal[2U]) * orientation_8_8[10U];
            const bool two_sided = render::destruction_face_two_sided(face.backface_flags);
            const bool flagged_backface =
                render::destruction_face_backface_exception(facing, face.backface_flags);
            if (facing < 0 && !two_sided) continue;
            const auto level =
                render::native_face_light_level(normal, orientation_8_8, light, two_sided);
            const auto lit_rgb = render::expand_native_face_color(
                pixel_format, face.color, static_cast<std::uint32_t>(level));
            const auto lit_color = render::pack_native_rgb_to_16(pixel_format, lit_rgb);
            PreparedFace prepared;
            prepared.corner_count = face.corner_count;
            prepared.record_order = particle_order;
            prepared.face_order = face_order;
            // FUN_00423910 builds the queue key from the vertical camera row,
            // scales it, rounds with +0.5/FUN_00451f30, then negates it.
            // FUN_00424610 sorts queue keys ascending, so records draw in
            // descending projected vertical depth.
            prepared.record_depth = static_cast<double>(particle.x) * projection_matrix[4U] +
                                    static_cast<double>(particle.y) * projection_matrix[5U] +
                                    static_cast<double>(particle.z) * projection_matrix[6U] +
                                    projection_matrix[7U];
            prepared.light_level = static_cast<int>(level);
            prepared.flat_color = lit_color;
            prepared.shadow_flat_color = render::pack_native_rgb_to_16(
                pixel_format, render::expand_native_face_color(pixel_format, face.color, 5U));
            prepared.visibility_index = visibility_index;
            prepared.visibility_mask = render::destruction_visibility_mask(particle.layer);
            prepared.material_kind =
                particle.object_index <= 9U ? 1U : (particle.object_index == 10U ? 2U : 0U);
            if (render::destruction_face_uses_texture(face.texture_selector, flagged_backface)) {
                prepared.texture_layer = face.texture_selector;
            }
            bool projectable = true;
            std::array<std::int32_t, 4U> vertex_depths{};
            for (std::size_t corner = 0U; corner < face.corner_count; ++corner) {
                const auto &source = projected[face.vertex_indices[corner]];
                // Levels 1 and 2 store projected geometry in the sample
                // buffer before FUN_00414d00 resolves it to the DirectDraw
                // target; level 0 draws into the target directly.
                const double fixed_x =
                    std::trunc(source.x * static_cast<double>(samples.horizontal) * 65536.0);
                const double integer_y =
                    std::trunc(source.y * static_cast<double>(samples.vertical));
                if (!std::isfinite(fixed_x) || fixed_x < std::numeric_limits<std::int32_t>::min() ||
                    fixed_x > std::numeric_limits<std::int32_t>::max() ||
                    integer_y < std::numeric_limits<std::int16_t>::min() ||
                    integer_y > std::numeric_limits<std::int16_t>::max()) {
                    projectable = false;
                    break;
                }
                const auto packed_uv = face.packed_corner_words[corner];
                prepared.vertices[corner] = {
                    static_cast<std::int32_t>(fixed_x),
                    static_cast<std::int16_t>(integer_y),
                    std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed_uv & 0xffffU)),
                    std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(packed_uv >> 16U)),
                };
                vertex_depths[corner] = source.depth;
            }
            if (!projectable) continue;
            prepared.depth =
                render::destruction_face_depth_average(vertex_depths, face.corner_count);
            faces.push_back(prepared);
        }
    }

    // FUN_00424610 orders type-0 records by their projected vertical key
    // before FUN_00423c50 draws them. FUN_00414140 separately orders each
    // object's faces by average camera depth. Preserve those two levels
    // instead of globally interleaving faces from different particle objects.
    std::stable_sort(faces.begin(), faces.end(),
                     [deferred](const PreparedFace &lhs, const PreparedFace &rhs) {
                         // The scene queue uses the signed, quantized key.
                         // Preserve particle submission order until that pass.
                         if (!deferred && lhs.record_depth != rhs.record_depth) {
                             return lhs.record_depth > rhs.record_depth;
                         }
                         if (lhs.record_order != rhs.record_order) {
                             return lhs.record_order < rhs.record_order;
                         }
                         if (lhs.depth != rhs.depth) {
                             return lhs.depth < rhs.depth;
                         }
                         // FUN_00414140's strict less-than merge chooses the
                         // right run on ties, reversing equal-depth face
                         // submission order.
                         return lhs.face_order > rhs.face_order;
                     });

    const auto columns = static_cast<std::size_t>(samples.horizontal);
    const auto rows = static_cast<std::size_t>(samples.vertical);
    if (width == 0U || height == 0U || width > std::numeric_limits<std::size_t>::max() / 4U ||
        width * 4U > std::numeric_limits<std::size_t>::max() / height) {
        return 0U;
    }
    if (faces.empty())
        return 0U;
    const auto render_width = width * columns;
    const auto render_height = height * rows;
    const auto sample_count = render_width * render_height;
    std::vector<std::uint16_t> sample_pixels(sample_count, 0U);
    std::vector<std::uint8_t> sample_covered(sample_count, 0U);
    std::vector<std::uint32_t> packed_pairs(
        deferred || samples != render::kGoodSamples ? 0 : width * height, 0U);
    render::SampleBounds bounds;
    std::size_t drawn = 0U;
    auto active_record = std::numeric_limits<std::size_t>::max();
    const auto resolve_record = [&] {
        if (active_record == std::numeric_limits<std::size_t>::max()) return;
        if (deferred) {
            const auto &part = particles[active_record];
            const auto projected = render::project_affine_queue_point_bounded(
                {{projection_matrix[0], projection_matrix[1], projection_matrix[2]},
                 projection_matrix[3],
                 {projection_matrix[4], projection_matrix[5], projection_matrix[6]},
                 projection_matrix[7],
                 course_offsets[0],
                 course_offsets[1]},
                {part.x, part.y, part.z});
            if (projected) {
                const auto depth = projected.point.depth;
                render::NativeRaceDebris piece{depth, depth > owner_depth, {}, !samples.resolved()};
                const auto sample = [&](std::size_t i) {
                    return sample_covered[i] ? sample_pixels[i] : std::uint16_t{};
                };
                bounds.each_pixel(width, samples, [&](auto pixel, const auto &at) {
                    if (render::SampleBounds::any(sample_covered, at))
                        piece.pixels.push_back(
                            {pixel, {sample(at[0]), sample(at[1]), sample(at[2]), sample(at[3])}});
                });
                drawn += piece.pixels.size();
                if (!piece.pixels.empty()) deferred->push_back(std::move(piece));
            }
            bounds.clear(sample_covered, render_width);
            bounds = {};
            active_record = std::numeric_limits<std::size_t>::max();
            return;
        }
        if (!samples.resolved()) {
            // Level 0 wrote each covered sample straight into the frame.
            for (std::size_t i = 0U; i < sample_count; ++i) {
                if (sample_covered[i] == 0U) continue;
                pixels[i] = sample_pixels[i];
                ++drawn;
            }
            std::fill(sample_covered.begin(), sample_covered.end(), 0U);
            active_record = std::numeric_limits<std::size_t>::max();
            return;
        }
        if (rows == 2U) {
            for (std::size_t i = 0U; i < sample_count; ++i) {
                if (sample_covered[i] == 0U) sample_pixels[i] = 0U;
                if (sample_pixels[i] != 0U) ++drawn;
            }
            if (!render::resolve_native_2x_rgb16(sample_pixels, render_width, render_height, pixels,
                                                 width, 0U, 0U, pixel_format)) {
                throw std::runtime_error("canonical destruction 2x2 resolve rejected its buffers");
            }
            std::fill(sample_covered.begin(), sample_covered.end(), 0U);
            active_record = std::numeric_limits<std::size_t>::max();
            return;
        }
        for (std::size_t y = 0U; y < height; ++y) {
            for (std::size_t x = 0U; x < width; ++x) {
                const auto first_index = y * render_width + x * 2U;
                const auto second_index = first_index + 1U;
                const auto first = sample_covered[first_index] != 0U ? sample_pixels[first_index]
                                                                     : std::uint16_t{0U};
                const auto second = sample_covered[second_index] != 0U ? sample_pixels[second_index]
                                                                       : std::uint16_t{0U};
                packed_pairs[y * width + x] =
                    static_cast<std::uint32_t>(first) | (static_cast<std::uint32_t>(second) << 16U);
                if (first != 0U || second != 0U) ++drawn;
            }
        }
        if (!render::resolve_native_2x1_rgb16(packed_pairs, width, height, pixels, width, 0U, 0U,
                                              pixel_format)) {
            throw std::runtime_error(
                "canonical destruction mode-1 sample resolve rejected its buffers");
        }
        std::fill(sample_covered.begin(), sample_covered.end(), 0U);
        active_record = std::numeric_limits<std::size_t>::max();
    };
    for (const auto &face : faces) {
        if (active_record != face.record_order) {
            resolve_record();
            active_record = face.record_order;
        }
        const auto raster = render::rasterize_native_projected_polygon(
            std::span<const render::NativeProjectedVertex>(face.vertices.data(), face.corner_count),
            static_cast<std::int32_t>(render_width), static_cast<std::int32_t>(render_height));
        const auto *spans = std::get_if<std::vector<render::NativeScanlineSpan>>(&raster);
        if (spans == nullptr) continue;
        const render::DiagnosticMaterial *face_material = &material;
        const std::vector<std::uint8_t> *scanline_palette = &vehicle_scanline_palette;
        if (face.material_kind == 1U) {
            face_material = &static_material;
            scanline_palette = &static_scanline_palette;
        } else if (face.material_kind == 2U) {
            face_material = &sphere_material;
            scanline_palette = &sphere_scanline_palette;
        }
        const std::size_t palette_width = face_material->raw_palette_words.size();
        const render::DiagnosticTexture *texture = nullptr;
        if (face.texture_layer >= 0) {
            const auto texture_index = static_cast<std::size_t>(face.texture_layer);
            if (texture_index >= face_material->textures.size()) continue;
            texture = &face_material->textures[texture_index];
        }
        for (const auto &span : *spans) {
            if (span.y < 0 || span.y >= static_cast<std::int32_t>(render_height)) {
                continue;
            }
            auto packed_uv = span.packed_uv;
            for (std::int32_t x = span.left_x; x < span.right_x; ++x) {
                if (x >= 0 && x < static_cast<std::int32_t>(render_width)) {
                    std::uint16_t run_code = 0U;
                    if (face.visibility_index >= 0) {
                        const auto &visibility =
                            visibility_sets[static_cast<std::size_t>(face.visibility_index)];
                        const auto code = render::native_visibility_sample_code(
                            visibility.runs, visibility.top, x,
                            span.y / samples.vertical, samples.horizontal);
                        if (!code || (*code & face.visibility_mask) != 0U) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        // The run's low bit selects shadow shading separately
                        // from the face visibility mask.
                        run_code = *code;
                    }
                    const bool shadowed = render::destruction_visibility_run_shadowed(run_code);
                    auto color = shadowed ? face.shadow_flat_color : face.flat_color;
                    if (texture != nullptr) {
                        if (texture->sample_bytes.empty() ||
                            face_material->raw_palette_words.empty() || palette_width == 0U) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const auto sample_index = render::native_scanline_sample_index(
                            packed_uv, texture->opaque_word, texture->sample_bytes.size());
                        if (!sample_index) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const auto palette_index = static_cast<std::size_t>(texture->palette_base) +
                                                   texture->sample_bytes[*sample_index];
                        const auto level =
                            static_cast<std::size_t>(render::destruction_texture_face_level(
                                static_cast<std::uint8_t>(std::clamp(face.light_level, 0, 31)),
                                run_code));
                        const auto palette_offset = (level * palette_width + palette_index) * 3U;
                        if (palette_index >= face_material->raw_palette_words.size() ||
                            palette_offset + 2U >= scanline_palette->size()) {
                            packed_uv += span.packed_uv_step;
                            continue;
                        }
                        const std::array<std::uint8_t, 3U> rgb{
                            (*scanline_palette)[palette_offset],
                            (*scanline_palette)[palette_offset + 1U],
                            (*scanline_palette)[palette_offset + 2U]};
                        color = render::pack_native_rgb_to_16(pixel_format, rgb);
                    }
                    const auto sample_index = static_cast<std::size_t>(span.y) * render_width +
                                              static_cast<std::size_t>(x);
                    sample_pixels[sample_index] = color;
                    bounds.cover(x, span.y);
                    sample_covered[sample_index] = 1U;
                }
                packed_uv += span.packed_uv_step;
            }
        }
    }
    resolve_record();
    return drawn;
}

} // namespace mcr::app::race

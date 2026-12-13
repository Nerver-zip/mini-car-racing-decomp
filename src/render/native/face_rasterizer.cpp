#include "face_rasterizer.hpp"

#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_ghost_blend.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

namespace mcr::render {

void NativeRenderer::Impl::FaceRasterizer::draw(const GpuScene *car_scene,
                                                const NativePickerProjection *projection,
                                                const NativeVisibilityRuns *visibility_runs,
                                                std::int32_t visibility_top,
                                                std::uint16_t visibility_mask,
                                                bool count_spans) const {
    struct ScreenPoint {
        double x{};
        double y{};
        double depth{};
    };

    std::vector<std::size_t> face_order;
    face_order.reserve(car_scene->scanline_faces.size());
    for (std::size_t face_index = 0U; face_index < car_scene->scanline_faces.size(); ++face_index) {
        face_order.push_back(face_index);
    }
    if (painter_order) {
        const auto average_projected_depth = [&](const ScanlineCpuFace &face) {
            std::int64_t sum = 0;
            for (std::size_t corner = 0U; corner < face.corner_count; ++corner) {
                const auto vertex_index = face.projection_indices[corner];
                if (vertex_index >= projection->vertices.size()) {
                    return std::numeric_limits<std::int32_t>::max();
                }
                sum += projection->vertices[vertex_index].z_16_16;
            }
            return static_cast<std::int32_t>(sum / static_cast<std::int64_t>(face.corner_count));
        };
        // FUN_00414140 uses a bottom-up merge sort on the integer average
        // projected depth. Its strict '<' comparison takes the right run
        // first on equal depths, so equal-depth faces are ordered by
        // descending submission index. Match that tie rule: it affects
        // overlapping tire/body spans. The source path has no per-pixel Z.
        std::stable_sort(
            face_order.begin(), face_order.end(), [&](std::size_t left, std::size_t right) {
                const auto left_depth = average_projected_depth(car_scene->scanline_faces[left]);
                const auto right_depth = average_projected_depth(car_scene->scanline_faces[right]);
                return left_depth == right_depth ? left > right : left_depth < right_depth;
            });
    }

    const bool native_face_culling_available =
        painter_order &&
        projection->native_face_visibility.size() == car_scene->scanline_faces.size();
    for (const auto face_index : face_order) {
        const auto &face = car_scene->scanline_faces[face_index];
        const bool has_original_light = projection && projection->native_face_light_levels.size() ==
                                                          car_scene->scanline_faces.size();
        const auto face_level =
            has_original_light
                ? static_cast<std::int32_t>(projection->native_face_light_levels[face_index])
                : face.shade_level;
        const auto lit_flat = has_original_light
                                  ? expand_native_face_color(observed_wine_rgb565_pixel_format(),
                                                             face.flat_source_rgb, face_level)
                                  : face.flat_rgb;
        if (face.wheel && !show_native_wheels) continue;
        if (backface_culling && !reverse_scanline_winding && native_face_culling_available &&
            projection->native_face_visibility[face_index] == 0U) {
            continue;
        }
        std::array<NativeProjectedVertex, 4> projected{};
        std::array<ScreenPoint, 4> screen{};
        bool projectable = true;
        for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
            double screen_x = 0.0;
            double screen_y = 0.0;
            double screen_depth = 0.5;
            if (projection) {
                const auto vertex_index = face.projection_indices[corner];
                if (vertex_index >= projection->vertices.size()) {
                    projectable = false;
                    break;
                }
                const auto &point = projection->vertices[vertex_index];
                const auto native_x = static_cast<double>(point.x_16_16) / 65'536.0;
                const auto native_y = static_cast<double>(point.y);
                const auto native_z = static_cast<double>(point.z_16_16) / 65'536.0;
                screen_x = static_cast<double>(projection->bounds.x_origin) * 2.0 + native_x;
                screen_y = static_cast<double>(projection->bounds.y_origin) *
                               (race_projection_enabled ? race_rows : 2) +
                           native_y;
                const auto z_range = std::max(native_max_z - native_min_z, 1.0);
                const auto normalized_depth = (native_z - native_min_z) / z_range;
                // The mode-1 projected Z grows toward the viewer, while
                // the local depth buffer treats smaller values as nearer.
                screen_depth = 0.9 - normalized_depth * 0.8;
            } else {
                const auto &p = face.positions[corner];
                const double clip_x = static_cast<double>(mvp[0]) * p[0] +
                                      static_cast<double>(mvp[4]) * p[1] +
                                      static_cast<double>(mvp[8]) * p[2] + mvp[12];
                const double clip_y = static_cast<double>(mvp[1]) * p[0] +
                                      static_cast<double>(mvp[5]) * p[1] +
                                      static_cast<double>(mvp[9]) * p[2] + mvp[13];
                const double clip_z = static_cast<double>(mvp[2]) * p[0] +
                                      static_cast<double>(mvp[6]) * p[1] +
                                      static_cast<double>(mvp[10]) * p[2] + mvp[14];
                const double clip_w = static_cast<double>(mvp[3]) * p[0] +
                                      static_cast<double>(mvp[7]) * p[1] +
                                      static_cast<double>(mvp[11]) * p[2] + mvp[15];
                if (!std::isfinite(clip_x) || !std::isfinite(clip_y) || !std::isfinite(clip_z) ||
                    !std::isfinite(clip_w) || clip_w <= 1.0e-9) {
                    projectable = false;
                    break;
                }
                const auto ndc_x = clip_x / clip_w;
                const auto ndc_y = clip_y / clip_w;
                const auto ndc_z = clip_z / clip_w;
                if (ndc_z < -1.0 || ndc_z > 1.0) {
                    projectable = false;
                    break;
                }
                screen_x = (ndc_x * 0.5 + 0.5) * render_width;
                screen_y = (0.5 - ndc_y * 0.5) * render_height;
                screen_depth = ndc_z * 0.5 + 0.5;
            }
            const auto fixed_x = std::trunc(screen_x * 65'536.0);
            const auto integer_y = std::trunc(screen_y);
            if (!std::isfinite(fixed_x) || fixed_x < std::numeric_limits<std::int32_t>::min() ||
                fixed_x > std::numeric_limits<std::int32_t>::max() ||
                integer_y < std::numeric_limits<std::int16_t>::min() ||
                integer_y > std::numeric_limits<std::int16_t>::max()) {
                projectable = false;
                break;
            }
            projected[corner] = {
                static_cast<std::int32_t>(fixed_x),
                static_cast<std::int16_t>(integer_y),
                face.u[corner],
                face.v[corner],
            };
            screen[corner] = {screen_x, screen_y, screen_depth};
        }
        if (!projectable) continue;

        if (backface_culling && (!native_face_culling_available || reverse_scanline_winding)) {
            const auto area_top_down = (screen[1].x - screen[0].x) * (screen[2].y - screen[0].y) -
                                       (screen[1].y - screen[0].y) * (screen[2].x - screen[0].x);
            // OpenGL's default front face is CCW in bottom-left window
            // coordinates, the inverse sign of this top-left image space.
            const bool rejected_winding =
                reverse_scanline_winding ? area_top_down <= 0.0 : area_top_down >= 0.0;
            if (rejected_winding) continue;
        }

        const auto raster = rasterize_native_projected_polygon(
            std::span<const NativeProjectedVertex>(projected.data(), face.corner_count),
            render_width, race_projection_enabled ? world_height * race_rows : render_height);
        if (!std::holds_alternative<std::vector<NativeScanlineSpan>>(raster)) {
            throw std::runtime_error(
                "native scanline preview encountered an unsupported projected face");
        }
        const auto &spans = std::get<std::vector<NativeScanlineSpan>>(raster);
        const auto triangle_depth = [&](std::size_t a, std::size_t b, std::size_t c, double x,
                                        double y) -> std::optional<double> {
            const auto &p0 = screen[a];
            const auto &p1 = screen[b];
            const auto &p2 = screen[c];
            const auto denominator = (p1.y - p2.y) * (p0.x - p2.x) + (p2.x - p1.x) * (p0.y - p2.y);
            if (std::abs(denominator) < 1.0e-12) return std::nullopt;
            const auto w0 = ((p1.y - p2.y) * (x - p2.x) + (p2.x - p1.x) * (y - p2.y)) / denominator;
            const auto w1 = ((p2.y - p0.y) * (x - p2.x) + (p0.x - p2.x) * (y - p2.y)) / denominator;
            const auto w2 = 1.0 - w0 - w1;
            return w0 * p0.depth + w1 * p1.depth + w2 * p2.depth;
        };

        for (const auto &span : spans) {
            bool span_visible = !race_projection_enabled || !visibility_runs;
            for (auto x = static_cast<std::int32_t>(span.left_x); x < span.right_x; ++x) {
                std::uint16_t run_code = 0;
                if (race_projection_enabled && visibility_runs) {
                    const auto code = native_visibility_mode1_code(*visibility_runs, visibility_top,
                                                                   x, span.y / race_rows);
                    if (!code || (*code & visibility_mask) != 0U) continue;
                    run_code = *code;
                    span_visible = true;
                }
                const auto sample_x = static_cast<double>(x) + 0.5;
                const auto sample_y = static_cast<double>(span.y) + 0.5;
                auto interpolated_depth = triangle_depth(0U, 1U, 2U, sample_x, sample_y);
                if (!interpolated_depth && face.corner_count == 4U) {
                    interpolated_depth = triangle_depth(0U, 2U, 3U, sample_x, sample_y);
                }
                if (!interpolated_depth) continue;
                const auto pixel =
                    static_cast<std::size_t>(span.y) * static_cast<std::size_t>(render_width) +
                    static_cast<std::size_t>(x);
                if (!painter_order && *interpolated_depth > depth[pixel]) {
                    continue;
                }

                std::array<std::uint8_t, 3> color =
                    (run_code & 1U) != 0U ? face.shadow_flat_rgb : lit_flat;
                if (face.texture_layer >= 0) {
                    const auto layer = static_cast<std::size_t>(face.texture_layer);
                    if (layer >= car_scene->scanline_textures.size()) continue;
                    const auto &texture = car_scene->scanline_textures[layer];
                    auto packed_uv =
                        span.packed_uv +
                        span.packed_uv_step * static_cast<std::uint32_t>(x - span.left_x);
                    const auto sample_index = native_scanline_sample_index(
                        packed_uv, texture.opaque_word, texture.sample_bytes.size());
                    if (!sample_index) continue;
                    const auto palette_index = static_cast<std::size_t>(texture.palette_base) +
                                               texture.sample_bytes[*sample_index];
                    const auto palette_width = car_scene->scanline_palette.size() / (32U * 3U);
                    if (palette_index >= palette_width) continue;
                    const auto palette_offset =
                        (static_cast<std::size_t>(
                             std::clamp((run_code & 1U) != 0U ? 5 : face_level, 0, 31)) *
                             palette_width +
                         palette_index) *
                        3U;
                    color = {car_scene->scanline_palette[palette_offset],
                             car_scene->scanline_palette[palette_offset + 1U],
                             car_scene->scanline_palette[palette_offset + 2U]};
                }
                covered[pixel] = 1U;
                if (!painter_order) {
                    depth[pixel] = *interpolated_depth;
                }
                supersample_pixels[pixel] = pack_native_rgb_to_16(pixel_format, color);
            }
            if (span_visible && count_spans) ++scanline_visible_geometry_spans;
        }
    }
}

// The ghost may be translucent. An opaque ghost and each opponent use
// exactly the same covered samples and the same RGB565 blend.
void NativeRenderer::Impl::FaceRasterizer::composite_car(std::span<std::uint16_t> resolved_pixels,
                                                         bool opaque) const {
    for (int y = 0; y < surface_height; ++y) {
        for (int x = 0; x < surface_width; ++x) {
            const auto first =
                static_cast<std::size_t>(y * race_rows) * static_cast<std::size_t>(render_width) +
                static_cast<std::size_t>(x) * 2U;
            const auto sample = [&](std::size_t index) {
                return covered[index] != 0U ? supersample_pixels[index] : std::uint16_t{0U};
            };
            auto &destination = resolved_pixels[static_cast<std::size_t>(y) *
                                                    static_cast<std::size_t>(surface_width) +
                                                static_cast<std::size_t>(x)];
            const auto below = first + static_cast<std::size_t>(render_width);
            if (opaque) {
                const std::array<std::uint16_t, 4U> values{
                    sample(first), sample(first + 1U),
                    race_rows == 2 ? sample(below) : sample(first),
                    race_rows == 2 ? sample(below + 1U) : sample(first + 1U)};
                destination = native_opaque_car_2x2_rgb565(values, destination);
            } else
                destination =
                    race_rows == 2
                        ? native_ghost_2x2_rgb565({sample(first), sample(first + 1U), sample(below),
                                                   sample(below + 1U)},
                                                  destination)
                        : native_ghost_rgb565(sample(first), sample(first + 1U), destination);
        }
    }
}

void NativeRenderer::Impl::FaceRasterizer::resolve_player(
    std::span<std::uint16_t> resolved_pixels, std::vector<std::uint32_t> &packed_pixels) const {
    if (race_projection_enabled && race_rows == 1) {
        packed_pixels.resize(static_cast<std::size_t>(surface_width) *
                             static_cast<std::size_t>(surface_height));
        for (int y = 0; y < surface_height; ++y) {
            for (int x = 0; x < surface_width; ++x) {
                const auto first =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(render_width) +
                    static_cast<std::size_t>(x) * 2U;
                const auto second = first + 1U;
                const auto color0 =
                    covered[first] != 0U ? supersample_pixels[first] : std::uint16_t{0U};
                const auto color1 =
                    covered[second] != 0U ? supersample_pixels[second] : std::uint16_t{0U};
                const auto packed_index =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(surface_width) +
                    static_cast<std::size_t>(x);
                // Write every slot, including uncovered pairs as zero:
                // the resolver scans the whole buffer on each frame.
                packed_pixels[packed_index] = static_cast<std::uint32_t>(color0) |
                                              (static_cast<std::uint32_t>(color1) << 16U);
            }
        }
        if (!resolve_native_2x1_rgb16(packed_pixels, static_cast<std::size_t>(surface_width),
                                      static_cast<std::size_t>(surface_height), resolved_pixels,
                                      static_cast<std::size_t>(surface_width), 0U, 0U,
                                      pixel_format)) {
            throw std::runtime_error(
                "native mode-1 RGB565 scanline resolve rejected its frame buffers");
        }
    } else {
        if (race_projection_enabled) {
            for (std::size_t i = 0U; i < covered.size(); ++i)
                if (covered[i] == 0U) supersample_pixels[i] = 0U;
        }
        if (!resolve_native_2x_rgb16(supersample_pixels, static_cast<std::size_t>(render_width),
                                     static_cast<std::size_t>(render_height), resolved_pixels,
                                     static_cast<std::size_t>(surface_width), 0U, 0U,
                                     pixel_format)) {
            throw std::runtime_error(
                "native 2x RGB565 scanline resolve rejected its frame buffers");
        }
    }
}

} // namespace mcr::render

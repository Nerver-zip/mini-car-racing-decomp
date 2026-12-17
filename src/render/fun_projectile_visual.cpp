#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/material_diagnostic.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mcr::render {

std::optional<std::size_t> original_weapon_quad_palette(int weapon_id) noexcept {
    if (weapon_id == 4) return 0U;
    if (weapon_id == 8) return 1U;
    return std::nullopt;
}

std::optional<std::size_t> original_quantum_sprite_frame(std::int16_t lifetime) noexcept {
    if (lifetime < 0) return std::nullopt;
    return static_cast<std::size_t>((lifetime / 6) % 6);
}

std::optional<std::array<std::int16_t, 3U>> original_weapon_mesh_angles(
    formats::AsphaltDuellCoursePoint direction, bool follows_ground,
    float vertical_correction) noexcept {
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) ||
        !std::isfinite(direction.z) || (follows_ground && !std::isfinite(vertical_correction)))
        return std::nullopt;
    const double x = direction.x, y = direction.y;
    const double z = static_cast<double>(direction.z) + (follows_ground ? vertical_correction : 0.0);
    constexpr float angle_units = 10430.3623046875F;
    const float yaw = static_cast<float>(std::atan2(y, x));
    const float pitch = static_cast<float>(std::atan2(z, std::sqrt(x * x + y * y)));
    const auto word = [](double value) noexcept {
        const auto whole = static_cast<std::int32_t>(value);
        return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(whole));
    };
    return std::array<std::int16_t, 3U>{word(static_cast<double>(yaw) * angle_units), 0,
        word(-static_cast<double>(pitch) * angle_units)};
}

std::array<float, 16U> original_swarmer_view_basis(
    std::span<const float, 16U> view_basis) noexcept {
    return original_weapon_mesh_view_basis(view_basis, 0.9F);
}

std::array<float, 16U> original_weapon_mesh_view_basis(
    std::span<const float, 16U> view_basis, float scale) noexcept {
    std::array<float, 16U> result{};
    std::copy(view_basis.begin(), view_basis.end(), result.begin());
    for (std::size_t row = 0; row < 3U; ++row)
        for (std::size_t col = 0; col < 3U; ++col)
            result[row * 4U + col] = static_cast<float>(
                static_cast<double>(result[row * 4U + col]) * scale);
    return result;
}

std::optional<OriginalWeaponMeshProjection> project_original_weapon_mesh_mode1(
    std::span<const std::array<std::int32_t, 3U>> vertices,
    std::span<const std::int32_t, 12U> transform, SampleGrid samples) {
    if (vertices.empty()) return std::nullopt;
    OriginalWeaponMeshProjection result;
    result.vertices.reserve(vertices.size());
    for (const auto& v : vertices) {
        std::array<std::int32_t, 3U> projected{};
        for (std::size_t row = 0; row < 3; ++row) {
            auto sum = static_cast<std::uint32_t>(transform[row * 4 + 3]) << 8U;
            for (std::size_t column = 0; column < 3; ++column)
                sum += static_cast<std::uint32_t>(transform[row * 4 + column]) *
                       static_cast<std::uint32_t>(v[column]);
            projected[row] = std::bit_cast<std::int32_t>(sum);
        }
        result.vertices.push_back(projected);
    }
    auto min_x = result.vertices[0][0];
    auto max_y = result.vertices[0][1];
    for (const auto& v : result.vertices) {
        min_x = std::min(min_x, v[0]);
        max_y = std::max(max_y, v[1]);
    }
    // Arithmetic flooring and alignment follow 0x413ceb..0x413d4a: an odd x
    // origin moves left unless the level is 0, an odd y origin moves up only
    // at level 2.
    auto left = static_cast<std::uint32_t>(min_x) & 0xffff0000U;
    if (samples.level() != 0 && (left & 0x10000U) != 0U) left -= 0x10000U;
    auto top = static_cast<std::uint32_t>(max_y) & 0xffff0000U;
    if ((static_cast<std::uint32_t>(max_y) & 0xffffU) != 0U) top += 0x10000U;
    if (samples.level() == 2 && (top & 0x10000U) != 0U) top += 0x10000U;
    const auto left_signed = std::bit_cast<std::int32_t>(left);
    const auto top_signed = std::bit_cast<std::int32_t>(top);
    result.bounds_origin = {left_signed >> 16, -(top_signed >> 16)};
    for (auto& v : result.vertices) {
        v[0] = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(v[0]) - left);
        v[1] = std::bit_cast<std::int32_t>(top - static_cast<std::uint32_t>(v[1]));
    }
    return result;
}

bool rasterize_original_flat_weapon_mesh_mode1(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::span<const std::array<std::int32_t, 3U>> vertices,
    std::span<const OriginalWeaponMeshFace> faces,
    std::span<const std::int32_t, 12U> transform,
    const std::array<std::int32_t, 12U>& orientation,
    std::array<std::int32_t, 3U> light,
    std::array<std::int32_t, 2U> screen_origin,
    const NativeVisibilityRuns* visibility, std::int32_t visibility_top,
    std::uint16_t visibility_mask, SampleGrid samples) {
    if (width <= 0 || height <= 0 || width > 16383 || height * samples.vertical > 32767 ||
        static_cast<std::uint64_t>(width) * height != pixels.size()) return false;
    const auto projection = project_original_weapon_mesh_mode1(vertices, transform, samples);
    if (!projection) return false;
    const auto columns = samples.horizontal;
    const auto rows = samples.vertical;
    // FUN_004156c0 places the aligned origin at the screen offset scaled to
    // the grid; the origins are multiples of the grid at levels 1 and 2.
    const std::int64_t left = static_cast<std::int64_t>(screen_origin[0]) * columns +
                              projection->bounds_origin[0];
    const std::int64_t top = static_cast<std::int64_t>(screen_origin[1]) * rows +
                             projection->bounds_origin[1];
    struct Face {
        std::array<NativeProjectedVertex, 4U> vertices{};
        std::uint8_t count{};
        std::size_t order{};
        std::int32_t depth{};
        std::uint16_t color{}, shadow{};
    };
    const auto format = observed_wine_rgb565_pixel_format();
    std::vector<Face> prepared;
    prepared.reserve(faces.size());
    for (std::size_t index = 0; index < faces.size(); ++index) {
        const auto& face = faces[index];
        if (face.corner_count < 3U || face.corner_count > 4U) return false;
        for (std::size_t j = 0; j < face.corner_count; ++j)
            if (face.vertices[j] >= vertices.size()) return false;
        const auto normal = destruction_mesh_face_normal(vertices[face.vertices[0]],
            vertices[face.vertices[1]], vertices[face.vertices[2]]);
        const auto facing = static_cast<std::int64_t>(normal[0]) * orientation[8] +
            static_cast<std::int64_t>(normal[1]) * orientation[9] +
            static_cast<std::int64_t>(normal[2]) * orientation[10];
        const auto two_sided = destruction_face_two_sided(face.flags);
        if (facing < 0 && !two_sided) continue;
        const auto level = native_face_light_level(normal, orientation, light, two_sided);
        Face out; out.count = face.corner_count; out.order = index;
        out.color = pack_native_rgb_to_16(format, expand_native_face_color(format, face.color, level));
        out.shadow = pack_native_rgb_to_16(format, expand_native_face_color(format, face.color, 5U));
        std::array<std::int32_t, 4U> depths{};
        for (std::size_t j = 0; j < face.corner_count; ++j) {
            const auto& v = projection->vertices[face.vertices[j]];
            const auto x = static_cast<std::int64_t>(v[0]) + left * 65536;
            const auto y = static_cast<std::int64_t>(v[1] >> 16) + top;
            if (x < std::numeric_limits<std::int32_t>::min() || x > std::numeric_limits<std::int32_t>::max() ||
                y < std::numeric_limits<std::int16_t>::min() || y > std::numeric_limits<std::int16_t>::max()) return false;
            out.vertices[j] = {static_cast<std::int32_t>(x), static_cast<std::int16_t>(y), 0, 0};
            depths[j] = v[2];
        }
        out.depth = destruction_face_depth_average(depths, face.corner_count);
        prepared.push_back(out);
    }
    std::stable_sort(prepared.begin(), prepared.end(), [](const Face& a, const Face& b) {
        return a.depth != b.depth ? a.depth < b.depth : a.order > b.order;
    });
    const auto sample_width = static_cast<std::size_t>(width) * static_cast<std::size_t>(columns);
    const auto sample_height = height * rows;
    std::vector<std::uint16_t> buffer(sample_width * static_cast<std::size_t>(sample_height));
    std::vector<std::uint8_t> covered(samples.resolved() ? 0U : buffer.size());
    for (const auto& face : prepared) {
        const auto raster = rasterize_native_projected_polygon(
            {face.vertices.data(), face.count}, width * columns, sample_height);
        const auto* spans = std::get_if<std::vector<NativeScanlineSpan>>(&raster);
        if (!spans) return false;
        for (const auto& span : *spans) {
            if (span.y < 0 || span.y >= sample_height) continue;
            for (auto x = std::max<int>(0, span.left_x);
                 x < std::min<int>(width * columns, span.right_x); ++x) {
                std::uint16_t code = 0U;
                if (visibility) {
                    const auto run = native_visibility_sample_code(
                        *visibility, visibility_top, x, span.y / rows, columns);
                    if (!run || (*run & visibility_mask) != 0U) continue;
                    code = *run;
                }
                const auto at = static_cast<std::size_t>(span.y) * sample_width +
                                static_cast<std::size_t>(x);
                buffer[at] = destruction_visibility_run_shadowed(code) ? face.shadow : face.color;
                if (!covered.empty()) covered[at] = 1U;
            }
        }
    }
    if (!samples.resolved()) {
        // Level 0 writes the target directly (0x41389d..0x4138c2).
        for (std::size_t i = 0; i < pixels.size(); ++i)
            if (covered[i] != 0U) pixels[i] = buffer[i];
        return true;
    }
    if (rows == 2)
        return resolve_native_2x_rgb16(buffer, sample_width, static_cast<std::size_t>(sample_height),
                                       pixels, width, 0U, 0U, format);
    std::vector<std::uint32_t> pairs(pixels.size());
    for (std::size_t i = 0; i < pairs.size(); ++i)
        pairs[i] = buffer[2U * i] | (static_cast<std::uint32_t>(buffer[2U * i + 1U]) << 16U);
    return resolve_native_2x1_rgb16(pairs, width, height, pixels, width, 0U, 0U, format);
}

std::array<NativeProjectedVertex, 4U> project_original_weapon_shadow_mode1(
    std::array<std::int32_t, 4U> xy_bounds, std::int32_t z,
    std::span<const std::int32_t, 12U> transform, std::int32_t height_correction,
    std::array<std::int32_t, 2U> screen_origin) noexcept {
    const auto [min_x, min_y, max_x, max_y] = xy_bounds;
    const std::array<std::array<std::int32_t, 3U>, 4U> corners{{
        {{min_x, min_y, z}}, {{min_x, max_y, z}},
        {{max_x, max_y, z}}, {{max_x, min_y, z}}}};
    std::array<NativeProjectedVertex, 4U> result{};
    const auto shift = static_cast<std::uint32_t>(height_correction) * 2560U;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        std::array<std::uint32_t, 2U> xy{};
        for (std::size_t row = 0; row < 2; ++row) {
            auto value = (static_cast<std::uint32_t>(transform[row * 4 + 3]) << 8U) + shift;
            for (std::size_t column = 0; column < 3; ++column)
                value += static_cast<std::uint32_t>(transform[row * 4 + column]) *
                         static_cast<std::uint32_t>(corners[i][column]);
            xy[row] = value;
        }
        const auto x = (static_cast<std::uint32_t>(screen_origin[0]) << 16U) + xy[0];
        const auto y = (static_cast<std::uint32_t>(screen_origin[1]) << 16U) - xy[1];
        result[i] = {std::bit_cast<std::int32_t>(x),
            std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(y >> 16U)), 0, 0};
    }
    return result;
}

bool composite_original_weapon_sprite(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    const formats::Bm15SpriteFrame& frame, std::span<const std::uint16_t> palette,
    std::int32_t left, std::int32_t top, std::uint8_t layer,
    const NativeVisibilityRuns* runs, bool shadow_palette) noexcept {
    if (width <= 0 || height <= 0 || (frame.width & 1U) != 0U ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) != pixels.size()) return false;
    const auto size = static_cast<std::size_t>(frame.width) * frame.height;
    if (frame.color_indices.size() < size || frame.alpha_nibbles.size() < (size + 1U) / 2U) return false;
    const std::uint16_t mask = layer == 0xffU ? 0U : (layer == 0U ? 6U : 4U);
    for (std::int32_t y = 0; y < frame.height; ++y) {
        const auto py = static_cast<std::int64_t>(top) + y;
        if (py < 0 || py >= height) continue;
        for (std::int32_t x = 0; x < frame.width; ++x) {
            const auto px = static_cast<std::int64_t>(left) + x;
            if (px < 0 || px >= width) continue;
            const auto offset = static_cast<std::size_t>(y) * frame.width + x;
            const auto packed = std::to_integer<unsigned>(frame.alpha_nibbles[offset / 2U]);
            const auto alpha = (offset & 1U) ? packed & 15U : packed >> 4U;
            if (!alpha) continue;
            std::uint16_t code = 0;
            if (runs) {
                const auto span = native_sprite_visibility_code(*runs, top,
                    static_cast<std::int32_t>(px), static_cast<std::int32_t>(py));
                if (!span || (*span & mask)) continue;
                code = *span;
            }
            const auto index = std::to_integer<std::size_t>(frame.color_indices[offset]);
            if (index >= palette.size()) continue;
            auto& dst = pixels[static_cast<std::size_t>(py) * width + static_cast<std::size_t>(px)];
            auto src = palette[index];
            // DAT 357 flag bit 0 selects a second palette in shadow runs
            // (0x401221..37). Divide each channel before blending (0x401549..b4).
            if (shadow_palette && (code & 1U)) {
                src = static_cast<std::uint16_t>((((src >> 11U) / 3U) << 11U) |
                        ((((src >> 5U) & 63U) / 3U) << 5U) | ((src & 31U) / 3U));
            }
            if (alpha >= 8U) { dst = src; continue; }
            const auto inv = 8U - alpha;
            dst = static_cast<std::uint16_t>(((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
        }
    }
    return true;
}

std::array<float, 16U> compose_original_weapon_visual_transform(
    std::span<const float, 16U> view_basis,
    std::array<std::uint16_t, 3U> angle_words) noexcept {
    constexpr float radians_per_word = std::bit_cast<float>(0x38c90fdaU);
    std::array<float, 3U> angles{};
    for (std::size_t i = 0; i < angles.size(); ++i)
        angles[i] = static_cast<float>(angle_words[i]) * radians_per_word;
    return compose_original_scene_transform(view_basis, angles);
}

std::array<float, 16U> compose_original_scene_transform(
    std::span<const float, 16U> view_basis, std::array<float, 3U> angles) noexcept {
    std::array<float, 16U> rotation{};
    rotation[0] = rotation[5] = rotation[10] = rotation[15] = 1.0F;
    const auto rotate = [&](std::size_t first, std::size_t second, float angle, bool reverse) {
        const double c = std::cos(static_cast<double>(angle));
        const double s = std::sin(static_cast<double>(angle)) * (reverse ? -1.0 : 1.0);
        for (std::size_t col = 0; col < 4U; ++col) {
            const double a = rotation[first * 4U + col], b = rotation[second * 4U + col];
            rotation[first * 4U + col] = static_cast<float>(c * a - s * b);
            rotation[second * 4U + col] = static_cast<float>(s * a + c * b);
        }
    };
    rotate(0U, 2U, angles[2], true); // axis 1
    rotate(1U, 2U, angles[1], false); // axis 0
    rotate(0U, 1U, angles[0], false); // axis 2
    std::array<float, 16U> result{};
    for (std::size_t row = 0; row < 4U; ++row) {
        for (std::size_t col = 0; col < 4U; ++col) {
            double value = static_cast<double>(view_basis[row * 4U]) * rotation[col];
            for (std::size_t k = 1; k < 4U; ++k)
                value += static_cast<double>(view_basis[row * 4U + k]) * rotation[k * 4U + col];
            result[row * 4U + col] = static_cast<float>(value);
        }
    }
    return result;
}

std::array<std::array<std::uint16_t, 32U>, 2U>
make_original_weapon_visual_palettes_rgb565() noexcept {
    constexpr std::array<std::uint32_t, 2U> targets{{0x00ff00U, 0xa000ffU}};
    std::array<std::array<std::uint16_t, 32U>, 2U> palettes{};
    for (std::size_t bank = 0; bank < palettes.size(); ++bank) {
        for (std::size_t i = 0; i < palettes[bank].size(); ++i) {
            const auto amount = static_cast<std::uint32_t>(std::min<std::size_t>(i + 5U, 30U));
            const auto channel = [&](unsigned shift) {
                return (255U * (31U - amount) + ((targets[bank] >> shift) & 0xffU) * amount) / 31U;
            };
            palettes[bank][i] = static_cast<std::uint16_t>(
                ((channel(16U) >> 3U) << 11U) | ((channel(8U) >> 2U) << 5U) | (channel(0U) >> 3U));
        }
    }
    return palettes;
}

OriginalWeaponVisualVertex project_original_weapon_visual_vertex(
    std::array<std::int32_t, 3U> local,
    std::span<const std::int32_t, 12U> transform,
    std::array<std::int32_t, 2U> screen_origin) noexcept {
    // x86 IMUL/ADD and SHL use low 32 bits; avoid signed-overflow UB.
    const auto row = [&](std::size_t base) {
        auto value = static_cast<std::uint32_t>(transform[base + 3U]) << 8U;
        for (std::size_t j = 0; j < 3U; ++j)
            value += static_cast<std::uint32_t>(transform[base + j]) *
                     static_cast<std::uint32_t>(local[j]);
        return value;
    };
    const auto x = (static_cast<std::uint32_t>(screen_origin[0]) << 16U) + row(0U);
    const auto y = (static_cast<std::uint32_t>(screen_origin[1]) << 16U) - row(4U);
    return {std::bit_cast<std::int32_t>(x),
            std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(y >> 16U))};
}

std::optional<std::array<OriginalWeaponVisualVertex, 4U>>
prepare_original_laser_quad(formats::AsphaltDuellCoursePoint direction,
                            std::span<const float, 16U> view_basis,
                            std::array<std::int32_t, 2U> screen_origin) noexcept {
    const double dx = static_cast<float>(direction.x);
    const double dy = static_cast<float>(direction.y);
    const double dz = static_cast<float>(direction.z);
    if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz) ||
        (dx == 0.0 && dy == 0.0) ||
        !std::all_of(view_basis.begin(), view_basis.end(), [](float v) { return std::isfinite(v); })) return std::nullopt;
    constexpr float angle_scale = std::bit_cast<float>(0x4622f973U);
    const auto yaw = static_cast<std::int32_t>(std::atan2(dy, dx) * static_cast<double>(angle_scale));
    const auto pitch_angle = static_cast<float>(std::atan2(dz, std::hypot(dx, dy)));
    const auto pitch = static_cast<std::int32_t>(-static_cast<double>(pitch_angle) * angle_scale);
    const auto matrix = compose_original_weapon_visual_transform(view_basis,
        {static_cast<std::uint16_t>(yaw), 0U, static_cast<std::uint16_t>(pitch)});
    std::array<std::int32_t, 12U> fixed{};
    for (std::size_t i = 0; i < fixed.size(); ++i)
        fixed[i] = native_projection_coefficient_to_8_8(matrix[i]);
    constexpr std::array<std::array<std::int32_t, 3U>, 4U> local{{
        {{17, 4, 0}}, {{-17, 4, 0}}, {{-17, -4, 0}}, {{17, -4, 0}}}};
    std::array<OriginalWeaponVisualVertex, 4U> result{};
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = project_original_weapon_visual_vertex(local[i], fixed, screen_origin);
    return result;
}

OriginalWeaponVisualLookup prepare_original_weapon_visual_lookup(
    std::span<const std::uint8_t, 1024U> alpha_source,
    std::span<const std::uint8_t, 1024U> intensity_source) noexcept {
    OriginalWeaponVisualLookup result;
    for (std::size_t i = 0; i < result.alpha.size(); ++i) {
        result.alpha[i] = static_cast<std::uint8_t>(8U - (alpha_source[i] * 9U >> 8U));
        result.intensity[i] = static_cast<std::uint8_t>(intensity_source[i] * 31U >> 8U);
    }
    return result;
}

std::uint16_t blend_original_weapon_visual_pixel(
    std::uint16_t destination, std::uint8_t alpha, std::uint16_t palette_color) noexcept {
    if (alpha == 0U) return destination;
    if (alpha >= 8U) return palette_color;
    const unsigned inverse = 8U - alpha;
    const auto blend = [&](unsigned mask) {
        return (((destination & mask) * inverse + (palette_color & mask) * alpha) >> 3U) & mask;
    };
    return static_cast<std::uint16_t>(blend(0xf800U) | blend(0x07e0U) | blend(0x001fU));
}

bool rasterize_original_weapon_visual_unoccluded(
    std::span<std::uint16_t> pixels, std::int32_t pitch, std::int32_t height,
    std::span<const OriginalWeaponVisualVertex, 4U> vertices,
    const OriginalWeaponVisualLookup& lookup,
    std::span<const std::uint16_t, 32U> palette,
    std::span<const std::uint8_t> visibility_mask) noexcept {
    if (pitch <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(pitch) * static_cast<std::uint64_t>(height) > pixels.size()) return false;
    if (!visibility_mask.empty() && visibility_mask.size() <
        static_cast<std::uint64_t>(pitch) * static_cast<std::uint64_t>(height)) return false;
    struct Edge {
        std::int32_t y0{}, y1{};
        std::int64_t x{}, dx{}, u{}, du{}, v{}, dv{};
    };
    constexpr std::array<std::array<std::int32_t, 2U>, 4U> uv{{
        {{0x3fff, 0}}, {{0, 0}}, {{0, 0x0fff}}, {{0x3fff, 0x0fff}}
    }};
    std::array<Edge, 4U> edges{};
    std::size_t count = 0U;
    int first_y = vertices[0].y, last_y = vertices[0].y;
    for (std::size_t i = 0; i < 4U; ++i) {
        const auto j = (i + 1U) % 4U;
        first_y = std::min(first_y, static_cast<int>(vertices[i].y));
        last_y = std::max(last_y, static_cast<int>(vertices[i].y));
        if (vertices[i].y == vertices[j].y) continue;
        const bool forward = vertices[i].y < vertices[j].y;
        const auto a = forward ? i : j, b = forward ? j : i;
        const auto dy = static_cast<std::int64_t>(vertices[b].y) - vertices[a].y;
        edges[count++] = Edge{vertices[a].y, vertices[b].y, vertices[a].x_16_16,
            (static_cast<std::int64_t>(vertices[b].x_16_16) - vertices[a].x_16_16) / dy,
            uv[a][0], (uv[b][0] - uv[a][0]) / dy,
            uv[a][1], (uv[b][1] - uv[a][1]) / dy};
    }
    for (int y = std::max(0, first_y); y < std::min(height, last_y); ++y) {
        struct Point { std::int64_t x{}, u{}, v{}; };
        std::array<Point, 4U> hits{}; std::size_t n = 0U;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& e = edges[i];
            if (y < e.y0 || y >= e.y1) continue;
            const auto t = static_cast<std::int64_t>(y - e.y0);
            hits[n++] = Point{e.x + t * e.dx, e.u + t * e.du, e.v + t * e.dv};
        }
        if (n != 2U) continue;
        if (hits[0].x > hits[1].x) std::swap(hits[0], hits[1]);
        const auto left = hits[0].x >> 16, right = hits[1].x >> 16;
        const auto width = right - left;
        if (width <= 0) continue;
        const auto du = (hits[1].u - hits[0].u) / width;
        const auto dv = (hits[1].v - hits[0].v) / width;
        auto packed = (static_cast<std::uint32_t>(hits[0].u) << 16U) |
                      (static_cast<std::uint32_t>(hits[0].v) & 0xffffU);
        const auto step = (static_cast<std::uint32_t>(du) << 16U) |
                          (static_cast<std::uint32_t>(dv) & 0xffffU);
        if (left < 0) packed -= step * static_cast<std::uint32_t>(left);
        for (auto x = std::max<std::int64_t>(0, left); x < std::min<std::int64_t>(pitch, right); ++x) {
            const auto index = ((packed >> 2U) & 0x3fc0U) | (packed >> 24U);
            if (index >= lookup.alpha.size() || lookup.intensity[index] >= palette.size() || lookup.alpha[index] > 8U) return false;
            const auto offset = static_cast<std::size_t>(y) * static_cast<std::size_t>(pitch) + static_cast<std::size_t>(x);
            if (visibility_mask.empty() || visibility_mask[offset] == 0U) {
                auto& dst = pixels[offset];
                dst = blend_original_weapon_visual_pixel(dst, lookup.alpha[index], palette[lookup.intensity[index]]);
            }
            packed += step;
        }
    }
    return true;
}

void draw_approximate_laser(std::span<std::uint16_t> pixels, std::int32_t width,
                            std::int32_t height,
                            formats::AsphaltDuellCoursePoint p,
                            formats::AsphaltDuellCoursePoint d,
                            std::span<const float, 16U> matrix,
                            std::array<float, 2U> offsets,
                            std::array<std::int32_t, 2U> camera) noexcept {
    if (width <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > pixels.size()) return;
    const double length = std::hypot(static_cast<double>(d.x), static_cast<double>(d.y));
    if (!std::isfinite(length) || length < 1e-8 || !std::isfinite(d.z)) return;
    const double dx = d.x / length, dy = d.y / length;
    // FUN_00437ae0 initializes local vertices at +/-17 and +/-4 in an
    // coordinate system. Treating those coordinates as 8-bit fractional,
    // orientation and rasterization here are approximations, not a port of
    // FUN_00437e70.
    constexpr double half_length = 17.0 / 256.0;
    constexpr double half_width = 4.0 / 256.0;
    const auto project = [&](double x, double y, double z) {
        return project_original_race_world_point({x, y, z}, matrix, offsets);
    };
    const auto a = project(p.x - half_length * dx, p.y - half_length * dy,
                           p.z - half_length * d.z / length);
    const auto b = project(p.x + half_length * dx, p.y + half_length * dy,
                           p.z + half_length * d.z / length);
    const auto c = project(p.x, p.y, p.z);
    const auto edge = project(p.x - half_width * dy, p.y + half_width * dx, p.z);
    if (!a || !b || !c || !edge) return;
    const double ax = static_cast<double>((*a)[0]) - camera[0];
    const double ay = static_cast<double>((*a)[1]) - camera[1];
    const double bx = static_cast<double>((*b)[0]) - camera[0];
    const double by = static_cast<double>((*b)[1]) - camera[1];
    const double vx = bx - ax, vy = by - ay;
    const double squared = vx * vx + vy * vy;
    if (squared < 1.0) return;
    // The original blends the quad's edges. A narrow opaque core is a
    // temporary visual approximation, tuned against the captured Laser frame.
    const double radius = std::clamp(0.35 * std::hypot(
        static_cast<double>((*edge)[0]) - (*c)[0],
        static_cast<double>((*edge)[1]) - (*c)[1]), 0.75, 2.0);
    const double left = std::max(0.0, std::floor(std::min(ax, bx) - radius));
    const double right = std::min(static_cast<double>(width - 1), std::ceil(std::max(ax, bx) + radius));
    const double top = std::max(0.0, std::floor(std::min(ay, by) - radius));
    const double bottom = std::min(static_cast<double>(height - 1), std::ceil(std::max(ay, by) + radius));
    if (left > right || top > bottom) return;
    for (auto y = static_cast<std::int32_t>(top); y <= static_cast<std::int32_t>(bottom); ++y) {
        for (auto x = static_cast<std::int32_t>(left); x <= static_cast<std::int32_t>(right); ++x) {
            const double t = ((x - ax) * vx + (y - ay) * vy) / squared;
            if (t < 0.0 || t > 1.0) continue;
            const double distance = std::abs((x - ax) * vy - (y - ay) * vx) / std::sqrt(squared);
            if (distance > radius) continue;
            // Bright green with a pale center, approximating the observed ramp.
            const auto core = static_cast<std::uint16_t>(std::max(0.0, 1.0 - distance / radius) * 12.0);
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
                static_cast<std::uint16_t>(0x07e0U | (core << 11U) | core);
        }
    }
}

} // namespace mcr::render

#include "mcr/render/material_diagnostic.hpp"

#include <algorithm>
#include <bit>
#include <limits>
#include <utility>

namespace mcr::render {
namespace {

struct ChannelMask {
    std::uint8_t shift{};
    std::uint8_t width{};
};

[[nodiscard]] std::optional<ChannelMask> inspect_channel_mask(
    std::uint32_t mask, std::uint32_t bit_count) noexcept {
    if (mask == 0U || bit_count == 0U || bit_count > 16U ||
        (mask >> bit_count) != 0U) {
        return std::nullopt;
    }
    const auto shift = static_cast<std::uint8_t>(std::countr_zero(mask));
    const auto width = static_cast<std::uint8_t>(std::popcount(mask));
    if (width == 0U || width > 8U) return std::nullopt;
    const auto shifted = mask >> shift;
    if ((shifted & (shifted + 1U)) != 0U) return std::nullopt;
    return ChannelMask{shift, width};
}

[[nodiscard]] std::uint16_t pack_native_rgb(
    const NativePixelFormat& format, std::uint32_t red,
    std::uint32_t green, std::uint32_t blue) noexcept {
    const auto red_pixel =
        (red >> (8U - format.red_width)) << format.red_shift;
    const auto green_pixel =
        (green >> (8U - format.green_width)) << format.green_shift;
    const auto blue_pixel =
        (blue >> (8U - format.blue_width)) << format.blue_shift;
    auto result = static_cast<std::uint16_t>(red_pixel | green_pixel | blue_pixel);
    if (result == 0U) {
        result = static_cast<std::uint16_t>(
            (1U << format.red_shift) | (1U << format.green_shift) |
            (1U << format.blue_shift));
    }
    return result;
}

[[nodiscard]] std::uint16_t pack_quantized_rgb(
    const NativePixelFormat& format, std::uint32_t red,
    std::uint32_t green, std::uint32_t blue) noexcept {
    auto result = static_cast<std::uint16_t>(
        (red << format.red_shift) | (green << format.green_shift) |
        (blue << format.blue_shift));
    if (result == 0U) {
        result = static_cast<std::uint16_t>(
            (1U << format.red_shift) | (1U << format.green_shift) |
            (1U << format.blue_shift));
    }
    return result;
}

[[nodiscard]] std::uint8_t unpack_native_channel(
    std::uint16_t pixel, std::uint32_t mask,
    std::uint8_t shift, std::uint8_t width) noexcept {
    const auto value = (static_cast<std::uint32_t>(pixel) & mask) >> shift;
    const auto maximum = (1U << width) - 1U;
    return static_cast<std::uint8_t>((value * 255U + maximum / 2U) / maximum);
}

[[nodiscard]] std::array<std::uint8_t, 3> unpack_native_rgb(
    const NativePixelFormat& format, std::uint16_t pixel) noexcept {
    return {
        unpack_native_channel(pixel, format.red_mask, format.red_shift,
                             format.red_width),
        unpack_native_channel(pixel, format.green_mask, format.green_shift,
                             format.green_width),
        unpack_native_channel(pixel, format.blue_mask, format.blue_shift,
                             format.blue_width),
    };
}

} // namespace

std::optional<NativePixelFormat> native_pixel_format_from_masks(
    std::uint32_t bit_count, std::uint32_t red_mask,
    std::uint32_t green_mask, std::uint32_t blue_mask) noexcept {
    if ((red_mask & green_mask) != 0U || (red_mask & blue_mask) != 0U ||
        (green_mask & blue_mask) != 0U) {
        return std::nullopt;
    }
    const auto red = inspect_channel_mask(red_mask, bit_count);
    const auto green = inspect_channel_mask(green_mask, bit_count);
    const auto blue = inspect_channel_mask(blue_mask, bit_count);
    if (!red || !green || !blue) return std::nullopt;
    return NativePixelFormat{
        red_mask, green_mask, blue_mask,
        red->shift, green->shift, blue->shift,
        red->width, green->width, blue->width,
    };
}

NativePixelFormat observed_wine_rgb565_pixel_format() noexcept {
    return NativePixelFormat{
        0x0000f800U, 0x000007e0U, 0x0000001fU,
        11U, 5U, 0U, 5U, 6U, 5U,
    };
}

std::uint16_t pack_native_rgb_to_16(
    const NativePixelFormat& format,
    const std::array<std::uint8_t, 3>& source_rgb) noexcept {
    return pack_native_rgb(format, source_rgb[0], source_rgb[1], source_rgb[2]);
}

std::array<std::uint8_t, 3> unpack_native_rgb_from_16(
    const NativePixelFormat& format, std::uint16_t pixel) noexcept {
    return unpack_native_rgb(format, pixel);
}

std::array<std::uint8_t, 3> expand_native_face_color(
    const NativePixelFormat& format,
    const std::array<std::uint8_t, 3>& source_rgb,
    std::uint32_t level) noexcept {
    const auto red = static_cast<std::uint32_t>(source_rgb[0] >>
                                                (8U - format.red_width));
    const auto green = static_cast<std::uint32_t>(source_rgb[1] >>
                                                  (8U - format.green_width));
    const auto blue = static_cast<std::uint32_t>(source_rgb[2] >>
                                                 (8U - format.blue_width));
    const auto red_lit = (red * level) >> 5U;
    const auto green_lit = (green * level) >> 5U;
    const auto blue_lit = (blue * level) >> 5U;
    return unpack_native_rgb(format,
        pack_quantized_rgb(format, red_lit, green_lit, blue_lit));
}

bool resolve_native_2x_rgb16(
    std::span<const std::uint16_t> source,
    std::size_t source_width, std::size_t source_height,
    std::span<std::uint16_t> destination,
    std::size_t destination_pitch_pixels,
    std::size_t destination_x, std::size_t destination_y,
    const NativePixelFormat& format) noexcept {
    const auto validated_format = native_pixel_format_from_masks(
        16U, format.red_mask, format.green_mask, format.blue_mask);
    if (!validated_format || (source_width & 1U) != 0U ||
        (source_height & 1U) != 0U) {
        return false;
    }
    if (source_width == 0U || source_height == 0U) return true;

    const auto max_size = std::numeric_limits<std::size_t>::max();
    if (source_width > max_size / source_height ||
        source.size() < source_width * source_height) {
        return false;
    }
    const auto output_width = source_width / 2U;
    const auto output_height = source_height / 2U;
    if (destination_x > max_size - output_width ||
        destination_x + output_width > destination_pitch_pixels ||
        destination_y > max_size - output_height) {
        return false;
    }
    const auto destination_rows = destination_y + output_height;
    if (destination_pitch_pixels != 0U &&
        destination_rows > max_size / destination_pitch_pixels) {
        return false;
    }
    if (destination_rows * destination_pitch_pixels > destination.size()) {
        return false;
    }

    const auto red_mask = static_cast<std::uint16_t>(format.red_mask);
    const auto green_mask = static_cast<std::uint16_t>(format.green_mask);
    const auto blue_mask = static_cast<std::uint16_t>(format.blue_mask);
    for (std::size_t y = 0; y < output_height; ++y) {
        for (std::size_t x = 0; x < output_width; ++x) {
            const auto source_index = (y * 2U) * source_width + (x * 2U);
            std::array<std::uint16_t, 4> samples{
                source[source_index], source[source_index + 1U],
                source[source_index + source_width],
                source[source_index + source_width + 1U],
            };
            if (samples[0] == 0U && samples[1] == 0U &&
                samples[2] == 0U && samples[3] == 0U) {
                continue;
            }

            const auto destination_index =
                (destination_y + y) * destination_pitch_pixels +
                destination_x + x;
            const auto underlay = destination[destination_index];
            for (auto& sample : samples) {
                if (sample == 0U) sample = underlay;
            }

            std::uint32_t red_sum = 0U;
            std::uint32_t green_sum = 0U;
            std::uint32_t blue_sum = 0U;
            for (const auto sample : samples) {
                red_sum += sample & red_mask;
                green_sum += sample & green_mask;
                blue_sum += sample & blue_mask;
            }
            destination[destination_index] = static_cast<std::uint16_t>(
                ((red_sum >> 2U) & red_mask) |
                ((green_sum >> 2U) & green_mask) |
                ((blue_sum >> 2U) & blue_mask));
        }
    }
    return true;
}

bool resolve_native_2x1_rgb16(
    std::span<const std::uint32_t> packed_source,
    std::size_t packed_width, std::size_t source_height,
    std::span<std::uint16_t> destination,
    std::size_t destination_pitch_pixels,
    std::size_t destination_x, std::size_t destination_y,
    const NativePixelFormat& format) noexcept {
    const auto validated_format = native_pixel_format_from_masks(
        16U, format.red_mask, format.green_mask, format.blue_mask);
    if (!validated_format) return false;

    if (packed_width == 0U || source_height == 0U) return true;

    const auto max_size = std::numeric_limits<std::size_t>::max();
    if (packed_width > max_size / source_height ||
        packed_source.size() < packed_width * source_height) {
        return false;
    }
    if (destination_x > max_size - packed_width ||
        destination_x + packed_width > destination_pitch_pixels ||
        destination_y > max_size - source_height) {
        return false;
    }
    const auto destination_rows = destination_y + source_height;
    if (destination_pitch_pixels != 0U &&
        destination_rows > max_size / destination_pitch_pixels) {
        return false;
    }
    if (destination_rows * destination_pitch_pixels > destination.size()) {
        return false;
    }

    const auto red_mask = static_cast<std::uint16_t>(format.red_mask);
    const auto green_mask = static_cast<std::uint16_t>(format.green_mask);
    const auto blue_mask = static_cast<std::uint16_t>(format.blue_mask);
    for (std::size_t y = 0; y < source_height; ++y) {
        for (std::size_t x = 0; x < packed_width; ++x) {
            const auto packed = packed_source[y * packed_width + x];
            if (packed == 0U) continue;

            const auto destination_index =
                (destination_y + y) * destination_pitch_pixels +
                destination_x + x;
            const auto underlay = destination[destination_index];
            auto first = static_cast<std::uint16_t>(packed & 0xffffU);
            auto second = static_cast<std::uint16_t>(packed >> 16U);
            if (first == 0U) first = underlay;
            if (second == 0U) second = underlay;

            const auto red_sum = (first & red_mask) + (second & red_mask);
            const auto green_sum = (first & green_mask) + (second & green_mask);
            const auto blue_sum = (first & blue_mask) + (second & blue_mask);
            destination[destination_index] = static_cast<std::uint16_t>(
                ((red_sum >> 1U) & red_mask) |
                ((green_sum >> 1U) & green_mask) |
                ((blue_sum >> 1U) & blue_mask));
        }
    }
    return true;
}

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
        copied.palette_base = 0U;
        copied.palette_count = static_cast<std::uint32_t>(result.raw_palette_words.size());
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
        if (face->texture_selector < 0x80U &&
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
    return expand_native_intensity_ramp(
        palette_words, observed_wine_rgb565_pixel_format());
}

std::vector<std::uint8_t> expand_native_intensity_ramp(
    std::span<const std::uint32_t> palette_words,
    const NativePixelFormat& format) {
    std::vector<std::uint8_t> result;
    result.reserve(palette_words.size() * 32U * 3U);
    for (std::uint32_t level = 0; level < 32U; ++level) {
        for (const auto word : palette_words) {
            const auto factor = level + 5U;
            const auto red = ((word >> 16U) & 0xffU) * factor / 36U;
            const auto green = ((word >> 8U) & 0xffU) * factor / 36U;
            const auto blue = (word & 0xffU) * factor / 36U;
            const auto packed = pack_native_rgb(format, red, green, blue);
            const auto rgb = unpack_native_rgb(format, packed);
            result.insert(result.end(), rgb.begin(), rgb.end());
        }
    }
    return result;
}

} // namespace mcr::render

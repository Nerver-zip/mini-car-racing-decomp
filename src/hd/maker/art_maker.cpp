#include "mcr/hd/art_maker.hpp"

#include "mcr/hd/jpeg.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>

namespace mcr::hd {
namespace {

constexpr int course_context = 32; // game pixels the networks see around a page
constexpr int picture_context = 16;
constexpr int network_scale = 4;

Raster cropped(const Raster &from, int x, int y, int width, int height) {
    Raster result(width, height, from.channels);
    for (int row = 0; row < height; ++row)
        std::copy_n(from.at(x, y + row),
                    static_cast<std::size_t>(width) * static_cast<std::size_t>(from.channels),
                    result.at(0, row));
    return result;
}

// Gives back what a network removed, except its edge repairs. At the original
// size the difference is mostly fine grain and colour drift, which are small,
// or stairs that the network straightened, which are large.
Raster lost_grain(const Raster &big, const Raster &small) {
    const auto shrunk = resample(big, small.width, small.height, Resample::box);
    Raster lost(small.width, small.height, 3);
    for (std::size_t i = 0; i < lost.data.size(); ++i) lost.data[i] = small.data[i] - shrunk.data[i];
    const auto drift = blurred(lost, 6);
    for (std::size_t i = 0; i + 2U < lost.data.size(); i += 3U) {
        float level = 0;
        for (std::size_t c = 0; c < 3U; ++c)
            level = std::max(level, std::abs(lost.data[i + c] - drift.data[i + c]));
        level *= 255.0F / 16.0F;
        const float keep = std::exp(-level * level);
        for (std::size_t c = 0; c < 3U; ++c)
            lost.data[i + c] = drift.data[i + c] + (lost.data[i + c] - drift.data[i + c]) * keep;
    }
    return lost;
}

void add(Raster &to, const Raster &more) {
    for (std::size_t i = 0; i < to.data.size(); ++i)
        to.data[i] = std::clamp(to.data[i] + more.data[i], 0.0F, 1.0F);
}

Raster with_grain(const Raster &big, const Raster &small, int scale) {
    auto result = scale * small.width == big.width
                      ? big
                      : resample(big, small.width * scale, small.height * scale, Resample::lanczos);
    add(result, resample(lost_grain(big, small), result.width, result.height, Resample::bicubic));
    return result;
}

// Mostly a plain enlargement where ground is only noise. Grown ground keeps its
// own network, which draws such detail well.
void calm_noise(Raster &result, const Raster &small, const Raster &grown) {
    constexpr float plain_share = 0.7F;
    auto noise = noisy_ground(small);
    bool any = false;
    for (std::size_t i = 0; i < noise.data.size(); ++i)
        any |= (noise.data[i] *= plain_share * (1.0F - grown.data[i])) > 0;
    if (!any) return;
    const auto plain = resample(small, result.width, result.height, Resample::bicubic);
    const auto weight = resample(noise, result.width, result.height, Resample::bilinear);
    for (std::size_t i = 0; i < result.data.size(); ++i)
        result.data[i] = std::clamp(
            result.data[i] + (plain.data[i] - result.data[i]) * weight.data[i / 3U], 0.0F, 1.0F);
}

ArtPicture packed(Raster picture, bool compress, std::uint32_t levels) {
    ArtPicture result{compress ? PixelFormat::bc7 : PixelFormat::rgba8,
                      static_cast<std::uint32_t>(picture.width),
                      static_cast<std::uint32_t>(picture.height), levels, {}};
    for (std::uint32_t level = 0; level < levels; ++level) {
        if (level)
            picture = resample(picture, std::max(1, picture.width / 2),
                               std::max(1, picture.height / 2), Resample::box);
        if (compress) {
            compress_bc7(picture, result.bytes);
            continue;
        }
        const auto n = static_cast<std::size_t>(picture.channels);
        for (std::size_t i = 0; i < picture.data.size(); i += n)
            for (std::size_t c = 0; c < 4U; ++c)
                result.bytes.push_back(static_cast<std::byte>(
                    c < n ? std::lround(std::clamp(picture.data[i + c], 0.0F, 1.0F) * 255) : 255));
    }
    return result;
}

// The picture with room around it: more of the edge, or clear pixels.
Raster padded(const Picture &from, int room, int first_channel, int channels, bool repeat_edge) {
    Raster result(from.width + 2 * room, from.height + 2 * room, 3);
    for (int y = 0; y < result.height; ++y)
        for (int x = 0; x < result.width; ++x) {
            int u = x - room, v = y - room;
            if (repeat_edge) u = std::clamp(u, 0, from.width - 1), v = std::clamp(v, 0, from.height - 1);
            else if (u < 0 || v < 0 || u >= from.width || v >= from.height) continue;
            const auto at = static_cast<std::size_t>(v * from.width + u) * 4U;
            for (int c = 0; c < 3; ++c)
                result.at(x, y)[c] =
                    static_cast<float>(from.rgba[at + static_cast<std::size_t>(
                                                          first_channel + std::min(c, channels - 1))]) /
                    255.0F;
        }
    return result;
}

// Sharp letters and marks without a network: Lanczos, then a steeper edge.
Raster sharp_coverage(const Raster &from, int scale) {
    auto big = resample(from, from.width * scale, from.height * scale, Resample::lanczos);
    for (auto &v : big.data)
        v = std::clamp((v - 0.5F) * static_cast<float>(scale) * 0.55F + 0.5F, 0.0F, 1.0F);
    return big;
}

// Colour and alpha back into one premultiplied picture without its room.
Raster joined(const Raster &color, const Raster &alpha, int room) {
    Raster result(color.width - 2 * room, color.height - 2 * room, 4);
    for (int y = 0; y < result.height; ++y)
        for (int x = 0; x < result.width; ++x) {
            const float a = std::clamp(alpha.at(x + room, y + room)[0], 0.0F, 1.0F);
            for (int c = 0; c < 3; ++c)
                result.at(x, y)[c] = std::clamp(color.at(x + room, y + room)[c], 0.0F, a);
            result.at(x, y)[3] = a;
        }
    return result;
}

} // namespace

ArtMaker::ArtMaker(Upscale upscale, int scale) : upscale_(std::move(upscale)), scale_(scale) {
    if (std::ranges::find(art_scales, static_cast<std::uint32_t>(scale)) == art_scales.end())
        throw std::invalid_argument("unsupported art scale");
}

ArtPicture as_texture(ArtPicture picture) {
    if (picture.format != PixelFormat::jpeg) return picture;
    const auto image = read_jpeg(picture.bytes, static_cast<int>(picture.width),
                                 static_cast<int>(picture.height));
    Raster raster(image.width, image.height, 3);
    std::ranges::transform(image.rgb, raster.data.begin(),
                           [](auto value) { return static_cast<float>(value) / 255.0F; });
    return packed(std::move(raster), true, picture.levels);
}

ArtMaker::Finish ArtMaker::page(CourseArt &art, Rect area) const {
    const Rect seen{area.x - course_context, area.y - course_context,
                    area.width + 2 * course_context, area.height + 2 * course_context};
    const auto pixels = art.decode(seen, CourseColors::smooth);
    Raster small(pixels.width, pixels.height, 3);
    for (std::size_t i = 0; i < small.data.size(); ++i)
        small.data[i] = static_cast<float>(pixels.rgb[i]) / 255.0F;
    const auto mask = grown_ground(small);
    // Each network sees only the part of the page that shows its result.
    const auto part = [&](NetworkUse use, float unused) {
        constexpr int outside = course_context - CourseArt::page_margin;
        int left = small.width, top = small.height, right = 0, bottom = 0;
        for (int y = outside; y < small.height - outside; ++y)
            for (int x = outside; x < small.width - outside; ++x)
                if (*mask.at(x, y) != unused) {
                    left = std::min(left, x), right = std::max(right, x + 1);
                    top = std::min(top, y), bottom = std::max(bottom, y + 1);
                }
        if (left >= right) return Raster{};
        left = std::max(0, left - course_context), top = std::max(0, top - course_context);
        right = std::min(small.width, right + course_context);
        bottom = std::min(small.height, bottom + course_context);
        const auto seen_part = cropped(small, left, top, right - left, bottom - top);
        const auto big = upscale_(use, seen_part);
        if (big.data.empty()) throw Cancelled{};
        if (seen_part.width == small.width && seen_part.height == small.height) return big;
        auto whole = resample(small, small.width * network_scale, small.height * network_scale,
                              Resample::bilinear);
        for (int y = 0; y < big.height; ++y)
            std::copy_n(big.at(0, y), static_cast<std::size_t>(big.width) * 3U,
                        whole.at(left * network_scale, top * network_scale + y));
        return whole;
    };
    auto built = part(NetworkUse::surfaces, 1);
    auto grown = part(NetworkUse::nature, 0);
    return [scale = scale_, small = std::move(small), mask = std::move(mask),
            built = std::move(built), grown = std::move(grown)] {
        Raster result;
        if (built.data.empty() || grown.data.empty()) {
            result = with_grain(built.data.empty() ? grown : built, small, scale);
        } else {
            result = with_grain(built, small, scale);
            const auto other = with_grain(grown, small, scale);
            const auto weight = resample(mask, result.width, result.height, Resample::bilinear);
            for (std::size_t i = 0; i < result.data.size(); ++i)
                result.data[i] += (other.data[i] - result.data[i]) * weight.data[i / 3U];
        }
        calm_noise(result, small, mask);
        constexpr int cut = course_context - CourseArt::page_margin;
        return packed(cropped(result, cut * scale, cut * scale, result.width - 2 * cut * scale,
                              result.height - 2 * cut * scale),
                      true, 3U);
    };
}

ArtMaker::Finish ArtMaker::painting(const Picture &original) const {
    auto small = padded(original, picture_context, 0, 3, true);
    auto big = upscale_(NetworkUse::surfaces, small);
    if (big.data.empty()) throw Cancelled{};
    return [scale = scale_, car = original.kind == ArtClass::car, small = std::move(small),
            big = std::move(big)] {
        const auto result = with_grain(big, small, scale);
        const int room = picture_context * scale;
        auto cut = cropped(result, room, room, result.width - 2 * room, result.height - 2 * room);
        const auto sides = std::min(cut.width, cut.height);
        return packed(std::move(cut), car || sides >= 256, car && sides >= 16 ? 4U : 1U);
    };
}

ArtMaker::Finish ArtMaker::picture(const Picture &original) const {
    switch (original.kind) {
    case ArtClass::letters:
        return [scale = scale_, small = padded(original, 2, 3, 1, false)] {
            const auto big = sharp_coverage(small, scale);
            return packed(joined(big, big, 2 * scale), false, 2U);
        };
    case ArtClass::effects:
        // Smoke, fire and sparks are soft and seen for moments.
        return [scale = scale_, color = padded(original, 2, 0, 3, false),
                alpha = padded(original, 2, 3, 1, false)] {
            const auto grown = [&](const Raster &from) {
                return resample(from, from.width * scale, from.height * scale, Resample::bicubic);
            };
            return packed(joined(grown(color), grown(alpha), 2 * scale), false, 1U);
        };
    default: break;
    }
    if (!original.translucent) return painting(original);
    auto color = upscale_(NetworkUse::surfaces, padded(original, picture_context, 0, 3, false));
    auto alpha = upscale_(NetworkUse::surfaces, padded(original, picture_context, 3, 1, false));
    if (color.data.empty() || alpha.data.empty()) throw Cancelled{};
    return [scale = scale_, color = std::move(color), alpha = std::move(alpha)] {
        const auto sized = [&](const Raster &from) {
            return scale == network_scale
                       ? from
                       : resample(from, from.width / network_scale * scale,
                                  from.height / network_scale * scale, Resample::lanczos);
        };
        return packed(joined(sized(color), sized(alpha), picture_context * scale), false, 1U);
    };
}

} // namespace mcr::hd

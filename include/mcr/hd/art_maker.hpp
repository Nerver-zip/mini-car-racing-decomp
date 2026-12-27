#pragma once

#include "mcr/hd/art_catalog.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/hd/network.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

namespace mcr::hd {

// Changes whenever the same original would give another picture, so that art
// of an older version is not taken for current.
inline constexpr std::string_view art_recipe = "mix-1";
// Enhanced pixels per original pixel, in both directions.
inline constexpr std::array<std::uint32_t, 2> art_scales{2, 4};

enum class Resample { box, bilinear, bicubic, lanczos };
[[nodiscard]] Raster resample(const Raster &from, int width, int height, Resample method);
[[nodiscard]] Raster blurred(const Raster &from, float radius);
// 1 where ground looks grown (grass, soil, leaves), 0 on built surfaces.
[[nodiscard]] Raster grown_ground(const Raster &rgb);
// 1 where wide ground is noise as fine as its pixels (coarse snow, moon dust),
// 0 on smooth surfaces and along lines, rails and other edges. A network sees
// strokes in such noise that the original does not have.
[[nodiscard]] Raster noisy_ground(const Raster &rgb);

// BC7 blocks of an opaque picture, sides rounded up to 4 pixels.
void compress_bc7(const Raster &rgb, std::vector<std::byte> &to);
[[nodiscard]] Raster decompress_bc7(std::span<const std::byte> blocks, int width, int height);

// What the graphics card takes: a JPEG picture becomes BC7 blocks with all its
// levels, any other stays as it is.
[[nodiscard]] ArtPicture as_texture(ArtPicture picture);

// Makes enhanced pictures from original ones. Every picture keeps its
// placement and becomes `scale` times as wide and high.
class ArtMaker {
  public:
    // Runs a network. An empty result means that the user cancelled.
    using Upscale = std::function<Raster(NetworkUse, const Raster &rgb)>;
    explicit ArtMaker(Upscale upscale, int scale);

    // The part that needs the network, and the rest, which may run on another
    // thread while the network works on the next picture.
    using Finish = std::function<ArtPicture()>;
    [[nodiscard]] Finish picture(const Picture &original) const;
    // `area` is a page of `art` without its margin.
    [[nodiscard]] Finish page(CourseArt &art, Rect area) const;

  private:
    [[nodiscard]] Finish painting(const Picture &original) const;
    Upscale upscale_;
    int scale_;
};

struct Cancelled {};

} // namespace mcr::hd

#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::hd {

struct Rect {
    int x{}, y{}, width{}, height{};
    friend bool operator==(const Rect &, const Rect &) = default;
};

struct Rgb8Image {
    int width{}, height{};
    std::vector<std::uint8_t> rgb;
};

// Which pixels of a course a layer hides, as 4-bit RGBA words for the GPU:
// red hides the ground layer, green hides the bridge layer as well, blue is
// shaded ground and alpha marks pixels that the original art covers.
struct CourseMask {
    static constexpr std::uint16_t hides_ground = 0xf000U, hides_bridge = 0x0f00U,
                                   shaded = 0x00f0U, covered = 0x000fU;
    Rect area; // in absolute course pixels
    std::vector<std::uint16_t> rgba4;
    [[nodiscard]] std::uint16_t at(int x, int y) const noexcept;
};

enum class CourseColors {
    game,  // exactly the RGB565 values that the original raster shows
    smooth // the codec's full precision, with the local mean of `game`
};

// The ground picture of one course, cut into square pages that are decoded on
// request. Past its edge the art continues as a mirror image, because a wide
// view can reach pixels that the original never shows.
class CourseArt {
  public:
    static constexpr int page_size = 512;
    static constexpr int page_margin = 8; // stored around a page for filtering
    static constexpr int border = 256;    // game pixels added around the course

    // The payload borrows its bytes, which must outlive this object.
    explicit CourseArt(const formats::AsphaltDuellCoursePayloadView &payload,
                       std::span<const std::byte> encoded);

    [[nodiscard]] Rect area() const noexcept { return area_; }
    // Pages near covered ground, without their margin.
    [[nodiscard]] const std::vector<Rect> &pages() const noexcept { return pages_; }
    // Any rectangle, continued past the edge of the art.
    [[nodiscard]] Rgb8Image decode(Rect wanted, CourseColors colors);
    [[nodiscard]] CourseMask mask() const;
    [[nodiscard]] bool covers(int x, int y) const noexcept;

  private:
    [[nodiscard]] bool tile_covered(int column, int row) const noexcept;
    [[nodiscard]] Rgb8Image decode_game(Rect wanted);
    [[nodiscard]] Rgb8Image decode_smooth(Rect wanted);
    [[nodiscard]] std::vector<float> decode_precise(Rect wanted);
    struct Source {
        int x, y;
        bool soft;
    };
    [[nodiscard]] std::vector<Source> sources(Rect area) const;

    formats::AsphaltDuellCoursePayloadView payload_;
    std::span<const std::byte> encoded_;
    render::AsphaltDuellCourseTileMapRenderCache cache_;
    Rect tiles_; // bounds of the drawn tiles, in tiles
    Rect area_;  // the same with the border, in pixels
    std::vector<std::uint8_t> covered_;
    struct Tile {
        int column, row;
    };
    std::vector<Tile> edge_tiles_; // covered tiles beside an uncovered one
    std::vector<Rect> pages_;
};

} // namespace mcr::hd

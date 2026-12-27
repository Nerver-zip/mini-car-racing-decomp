#include "large.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/hd/art_catalog.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/hd/jpeg.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace studio {
namespace {

using mcr::hd::CourseArt;
using mcr::hd::Rgb8Image;

constexpr int side = (CourseArt::page_size + 2 * CourseArt::page_margin) * large_scale;

std::size_t place(int width, int x, int y) {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x)) *
           3U;
}

// One colour between the pixels of a picture that is shown at twice its size.
std::uint8_t between(const Rgb8Image &small, int x, int y, std::size_t c) {
    const auto axis = [](int at, int size) {
        const int first = (at + 1) / large_scale - 1;
        return std::array{std::max(first, 0), std::min(first + 1, size - 1), at % 2 ? 1 : 3};
    };
    const auto [x0, x1, u] = axis(x, small.width);
    const auto [y0, y1, v] = axis(y, small.height);
    const auto at = [&](int a, int b) { return int{small.rgb[place(small.width, a, b) + c]}; };
    return static_cast<std::uint8_t>(((at(x0, y0) * (4 - u) + at(x1, y0) * u) * (4 - v) +
                                      (at(x0, y1) * (4 - u) + at(x1, y1) * u) * v + 8) /
                                     16);
}

} // namespace

void write_large(const std::filesystem::path &to, std::span<const std::byte> course,
                 const Rgb8 &picture, int quality) {
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course);
    const auto *payload = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!payload) throw std::runtime_error("the game cannot read this course");
    const auto pages = CourseArt(*payload, course).pages(); // a copy: the art goes away
    std::vector<mcr::hd::ArtPicture> result(pages.size());
    std::vector<std::exception_ptr> problems(pages.size());
    parallel(static_cast<int>(pages.size()), [&](int i) {
        const auto index = static_cast<std::size_t>(i);
        try {
            CourseArt art(*payload, course);
            const int left = pages[index].x - CourseArt::page_margin,
                      top = pages[index].y - CourseArt::page_margin;
            const auto small = art.decode({left, top, side / large_scale, side / large_scale},
                                          mcr::hd::CourseColors::smooth);
            Rgb8Image page{side, side, std::vector<std::uint8_t>(place(side, 0, side))};
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x) {
                    const int u = left * large_scale + x, v = top * large_scale + y;
                    const bool drawn = u >= 0 && v >= 0 && u < picture.width &&
                                       v < picture.height &&
                                       art.covers(u / large_scale, v / large_scale);
                    for (std::size_t c = 0; c < 3U; ++c)
                        page.rgb[place(side, x, y) + c] =
                            drawn ? picture.rgb[place(picture.width, u, v) + c]
                                  : between(small, x, y, c);
                }
            result[index] = {mcr::hd::PixelFormat::jpeg, side, side, 3U,
                             mcr::hd::write_jpeg(page, quality)};
        } catch (...) {
            problems[index] = std::current_exception();
        }
    });
    for (const auto &problem : problems)
        if (problem) std::rethrow_exception(problem);
    auto unfinished = to;
    unfinished += mcr::hd::unfinished_art; // of a run that was stopped
    std::filesystem::remove(unfinished);
    mcr::hd::write_art_file(to,
                            {static_cast<std::uint32_t>(mcr::hd::own_course_art), large_scale,
                             mcr::sha256(course), std::string(mcr::hd::own_course_recipe)},
                            result);
}

} // namespace studio

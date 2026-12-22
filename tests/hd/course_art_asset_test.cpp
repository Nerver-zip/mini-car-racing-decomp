// Decodes the ground picture of every course in the player's local archive.
#include "mcr/hd/course_art.hpp"

#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <variant>

namespace {

using namespace mcr;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

int as_565(const std::uint8_t *rgb) {
    return (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3;
}

double milliseconds(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) return 77;
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) return 77;
    std::vector<std::byte> head(formats::datfile_index_size);
    file.read(reinterpret_cast<char *>(head.data()), static_cast<std::streamsize>(head.size()));
    file.seekg(0, std::ios::end);
    const auto parsed_index =
        formats::parse_datfile_index(head, static_cast<std::uint64_t>(file.tellg()));
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed_index);
    check(index, "archive index");
    const std::size_t first = argc > 2 ? std::stoul(argv[2]) : 0U;
    const std::size_t last = argc > 2 ? first : 51U;
    for (std::size_t id = first; id <= last; ++id) {
        const auto name = "course " + std::to_string(id) + ": ";
        const auto extent = index->entry(id);
        std::vector<std::byte> encoded(extent->length);
        file.seekg(static_cast<std::streamoff>(extent->offset));
        file.read(reinterpret_cast<char *>(encoded.data()),
                  static_cast<std::streamsize>(encoded.size()));
        const auto parsed = formats::decode_asphalt_duell_course_payload(encoded);
        const auto *payload = std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
        // Entry 40 is a valid course too, although no known selector names it.
        check(payload, name + "payload");
        auto start = std::chrono::steady_clock::now();
        hd::CourseArt art(*payload, encoded);
        const auto open_ms = milliseconds(start);
        const auto area = art.area();
        const auto &pages = art.pages();
        check(!pages.empty(), name + "pages");
        start = std::chrono::steady_clock::now();
        const auto mask = art.mask();
        const auto mask_ms = milliseconds(start);

        // Every covered pixel belongs to exactly one page.
        std::size_t covered = 0, in_pages = 0;
        for (int y = area.y + 8; y < area.y + area.height; y += 16)
            for (int x = area.x + 8; x < area.x + area.width; x += 16) covered += art.covers(x, y);
        std::size_t fullest = 0, most = 0;
        for (std::size_t i = 0; i < pages.size(); ++i) {
            const auto &page = pages[i];
            const auto before = in_pages;
            for (int y = page.y + 8; y < page.y + page.height; y += 16)
                for (int x = page.x + 8; x < page.x + page.width; x += 16)
                    in_pages += art.covers(x, y);
            if (in_pages - before > most) most = in_pages - before, fullest = i;
        }
        check(covered == in_pages && covered > 0, name + "pages miss covered ground");

        // The page with the most ground stands for the rest. Naming a course
        // checks all of them.
        double worst_ms = 0.0, difference = 0.0;
        std::array<double, 3> drift{};
        std::size_t compared = 0;
        for (auto at = argc > 2 ? 0U : fullest; at < pages.size();
             at += argc > 2 ? 1U : pages.size()) {
            constexpr int m = hd::CourseArt::page_margin;
            const auto &page = pages[at];
            const hd::Rect wanted{page.x - m, page.y - m, page.width + 2 * m, page.height + 2 * m};
            start = std::chrono::steady_clock::now();
            const auto game = art.decode(wanted, hd::CourseColors::game);
            worst_ms = std::max(worst_ms, milliseconds(start));
            const auto smooth = art.decode(wanted, hd::CourseColors::smooth);
            check(game.rgb.size() == smooth.rgb.size() &&
                      game.rgb.size() == static_cast<std::size_t>(wanted.width * wanted.height * 3),
                  name + "picture size");
            render::AsphaltDuellCourseTileMapRenderCache cache;
            const auto raster = render::render_asphalt_duell_course_tile_map_rgb565(
                *payload,
                std::get<render::AsphaltDuellPixelFormatFields>(
                    render::make_asphalt_duell_pixel_format_fields({0xf800U, 0x07e0U, 0x001fU})),
                {static_cast<std::size_t>(wanted.width), static_cast<std::size_t>(wanted.height),
                 wanted.x, wanted.y, 0U},
                cache);
            const auto &pixels = std::get<render::AsphaltDuellCourseTileMapImage>(raster).pixels;
            for (std::size_t i = 0; i < pixels.size(); ++i) {
                const int x = wanted.x + static_cast<int>(i) % wanted.width;
                const int y = wanted.y + static_cast<int>(i) / wanted.width;
                check(((mask.at(x, y) & hd::CourseMask::covered) != 0) == art.covers(x, y),
                      name + "mask coverage");
                if (!art.covers(x, y)) continue;
                check(as_565(&game.rgb[i * 3U]) == pixels[i], name + "original colours differ");
                for (std::size_t c = 0; c < 3U; ++c) {
                    const int change = smooth.rgb[i * 3U + c] - game.rgb[i * 3U + c];
                    difference += std::abs(change), drift[c] += change;
                }
                compared += 3U;
            }
        }
        const double mean = compared ? difference / static_cast<double>(compared) : 0.0;
        check(mean < 6.0, name + "precise colours drift from the original: " + std::to_string(mean));
        check(compared > 0U, name + "no ground was compared");
        // Less than half a step of 8-bit colour. It cannot be zero: colours
        // that would fall below black or above white are cut off.
        for (const auto sum : drift)
            check(std::abs(sum * 3.0 / static_cast<double>(compared)) < 0.5,
                  name + "the mean colour changed by " +
                      std::to_string(sum * 3.0 / static_cast<double>(compared)));
        std::cout << name << area.width << 'x' << area.height << " pages=" << pages.size()
                  << " open_ms=" << open_ms << " mask_ms=" << mask_ms
                  << " worst_page_ms=" << worst_ms << " smooth_difference=" << mean << '\n';
    }
} catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
}

#include "mcr/app/tour_art.hpp"

#include "mcr/app/asset_package.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string_view>

namespace mcr::app {
namespace {

using Json = nlohmann::json;
constexpr std::array<std::string_view, tour_picture_count> picture_files{
    "map.bc1",      "league-a.bc1", "league-b.bc1", "league-c.bc1", "league-d.bc1",
    "league-e.bc1", "league-f.bc1", "league-g.bc1", "moon.bc1"};

constexpr int width = tour_picture_width * tour_master_scale;
constexpr int height = tour_picture_height * tour_master_scale;
constexpr std::size_t file_size = static_cast<std::size_t>(width * height / 2);
using Color = std::array<std::uint8_t, 3>;

// Blocks of 4x4 pixels in 8 bytes: two RGB565 colours, then two bits for each
// pixel (BC1 with four colours, which is all that tour_art writes).
std::vector<Color> decode(std::span<const std::byte> file) {
    std::vector<Color> pixels(static_cast<std::size_t>(width * height));
    for (std::size_t block = 0; block < file.size() / 8U; ++block) {
        std::array<unsigned, 8> in{};
        for (std::size_t i = 0; i < in.size(); ++i)
            in[i] = std::to_integer<unsigned>(file[block * 8U + i]);
        std::array<Color, 4> colors{};
        for (std::size_t end = 0; end < 2U; ++end) {
            const unsigned c = in[2U * end] | in[2U * end + 1U] << 8U;
            const unsigned r = c >> 11U, g = c >> 5U & 63U, b = c & 31U;
            colors[end] = {static_cast<std::uint8_t>(r << 3U | r >> 2U),
                           static_cast<std::uint8_t>(g << 2U | g >> 4U),
                           static_cast<std::uint8_t>(b << 3U | b >> 2U)};
        }
        for (std::size_t i = 0; i < 3U; ++i) {
            const unsigned a = colors[0][i], b = colors[1][i];
            colors[2][i] = static_cast<std::uint8_t>((2U * a + b + 1U) / 3U);
            colors[3][i] = static_cast<std::uint8_t>((a + 2U * b + 1U) / 3U);
        }
        const auto left = block % (width / 4) * 4U, top = block / (width / 4) * 4U;
        for (std::size_t row = 0; row < 4U; ++row)
            for (std::size_t column = 0; column < 4U; ++column)
                pixels[(top + row) * width + left + column] =
                    colors[in[4U + row] >> (2U * column) & 3U];
    }
    return pixels;
}

template <std::size_t count>
std::array<TourPlaces::Point, count> points(const Json &list) {
    if (!list.is_array() || list.size() != count)
        throw std::runtime_error("places.json has the wrong number of places");
    std::array<TourPlaces::Point, count> result{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto x = list[i].at(0).get<float>(), y = list[i].at(1).get<float>();
        // Inside the picture, and above the row of buttons.
        if (!(x >= 0 && x < tour_picture_width && y >= 12 && y < 400))
            throw std::runtime_error("places.json has a place outside the picture");
        result[i] = {x, y};
    }
    return result;
}

TourPlaces read_places(const std::filesystem::path &file) {
    const auto json = Json::parse(platform::read_text(file, 1U << 20U).value_or(""));
    TourPlaces places;
    places.route = points<std::tuple_size_v<decltype(places.route)>>(json.at("route"));
    const auto &stages = json.at("stages");
    if (stages.size() != places.stages.size())
        throw std::runtime_error("places.json has the wrong number of leagues");
    for (std::size_t league = 0; league < places.stages.size(); ++league)
        places.stages[league] = points<TourPlaces::worlds>(stages[league]);
    return places;
}

} // namespace

TourArt::TourArt(const std::filesystem::path &package) {
    try {
        places = std::make_shared<const TourPlaces>(read_places(package / "places.json"));
    } catch (const Json::exception &error) {
        throw std::runtime_error(std::string("places.json: ") + error.what());
    }
    for (std::size_t i = 0; i < files_.size(); ++i) {
        auto file = platform::read_file(package / picture_files[i], file_size);
        if (!file || file->size() != file_size)
            throw std::runtime_error(std::string(picture_files[i]) + " is missing or has the wrong size");
        files_[i] = std::move(*file);
    }
}

std::optional<TourArt> find_tour_art(const std::filesystem::path &assets, std::string &problem) {
    problem.clear();
    for (const auto &package : find_asset_packages(assets, *parse_asset_need(championship_tour_assets))) {
        try {
            return TourArt(package.directory);
        } catch (const std::exception &error) {
            if (problem.empty()) problem = package.version + ": " + error.what();
        }
    }
    return std::nullopt;
}

std::vector<std::uint16_t> TourArt::picture(std::size_t index) const {
    const auto master = decode(files_.at(index));
    // An ordered pattern hides the steps of the 5- and 6-bit channels in the sky.
    constexpr std::array<int, 16> pattern{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    std::vector<std::uint16_t> picture(
        static_cast<std::size_t>(tour_picture_width * tour_picture_height));
    for (std::size_t i = 0; i < picture.size(); ++i) {
        const auto x = i % tour_picture_width, y = i / tour_picture_width;
        const auto channel = [&](std::size_t c, int bits) {
            const auto at = [&](std::size_t dx, std::size_t dy) {
                return int{master[(2U * y + dy) * width + 2U * x + dx][c]};
            };
            const int sum = at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1); // 0..1020
            const int top = (1 << bits) - 1;
            const int wanted = sum * top * 16 + (2 * pattern[y % 4U * 4U + x % 4U] + 1) * 510;
            return static_cast<unsigned>(std::min(top, wanted / (1020 * 16)));
        };
        picture[i] = static_cast<std::uint16_t>(channel(0, 5) << 11U | channel(1, 6) << 5U |
                                                channel(2, 5));
    }
    return picture;
}

std::vector<std::byte> TourArt::master(std::size_t index, unsigned levels) const {
    auto level = decode(files_.at(index));
    std::vector<std::byte> bytes;
    for (int w = width, h = height; levels > 0; --levels, w /= 2, h /= 2) {
        for (const auto &pixel : level) {
            for (const auto channel : pixel) bytes.push_back(static_cast<std::byte>(channel));
            bytes.push_back(std::byte{255});
        }
        std::vector<Color> half(static_cast<std::size_t>(w / 2 * (h / 2)));
        for (std::size_t i = 0; levels > 1 && i < half.size(); ++i) {
            const auto row = static_cast<std::size_t>(w), from = i / (row / 2U) * 2U * row + i % (row / 2U) * 2U;
            for (std::size_t c = 0; c < 3U; ++c)
                half[i][c] = static_cast<std::uint8_t>(
                    (level[from][c] + level[from + 1U][c] + level[from + row][c] +
                     level[from + row + 1U][c] + 2) / 4);
        }
        level = std::move(half);
    }
    return bytes;
}

} // namespace mcr::app

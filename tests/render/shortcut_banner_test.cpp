#include "mcr/render/shortcut_banner.hpp"

#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {
using namespace mcr;
using formats::HudSprite;

void check(bool ok, const std::string &what) {
    if (!ok) throw std::runtime_error(what);
}

using Words = std::map<std::uint16_t, HudSprite>;

// The slices, which are drawn at high resolution, take the same pixels of the
// words as the line itself: none is missing and none of a neighbouring letter
// comes along.
void same_letters(const render::ShortcutBanner &banner, const Words &words) {
    for (const auto &line : banner) {
        check(!line.art && !line.slices.empty(), "a line names its parts and has no art of its own");
        check(line.coverage.size() == std::size_t{line.width} * line.height, "the size of a line");
        std::vector<std::uint8_t> drawn(line.coverage.size());
        for (const auto &slice : line.slices) {
            const auto &word = words.at(slice.art.resource);
            for (std::uint32_t y = 0; y < word.height; ++y)
                for (std::uint32_t x = 0; x < word.width; ++x) {
                    const auto got = word.coverage[std::size_t{y} * word.width + x];
                    const double middle = y + 0.5, edge = slice.left - slice.lean * middle;
                    if (!got || middle < slice.top || middle > slice.top + slice.height || x + 0.5 < edge ||
                        x + 0.5 > edge + slice.width)
                        continue;
                    const int to_x = static_cast<int>(x) + static_cast<int>(slice.shift_x);
                    const int to_y = static_cast<int>(y) + static_cast<int>(slice.shift_y);
                    check(to_x >= 0 && to_y >= 0 && to_x < static_cast<int>(line.width) &&
                              to_y < static_cast<int>(line.height),
                          "a slice reaches out of its line");
                    auto &to = drawn[static_cast<std::size_t>(to_y) * line.width + static_cast<std::size_t>(to_x)];
                    to = std::max(to, got);
                }
        }
        check(drawn == line.coverage, "the slices show other pixels than the line");
        const auto ink = static_cast<std::size_t>(std::ranges::count_if(drawn, [](auto value) { return value != 0; }));
        check(ink > 300U, "a line without letters");
        const auto column = [&](std::size_t x) {
            for (std::size_t y = 0; y < line.height; ++y)
                if (line.coverage[y * line.width + x]) return true;
            return false;
        };
        check(column(0) && column(line.width - 1U), "empty columns would move a line off the centre");
    }
    check(banner[0].slices.size() == 13U && banner[1].slices.size() == 6U, "the number of slices");
}

void made_up() {
    Words words;
    unsigned seed = 1;
    for (const auto &[id, size] : std::map<std::uint16_t, std::pair<unsigned, unsigned>>{
             {236, {156, 22}}, {240, {128, 24}}, {247, {135, 46}}, {250, {111, 24}}}) {
        auto &word = words[id];
        word.width = size.first, word.height = size.second, word.art = {id, 0};
        for (unsigned i = 0; i < size.first * size.second; ++i)
            word.coverage.push_back(static_cast<std::uint8_t>((seed = seed * 1103515245U + 12345U) >> 16U & 7U) + 1U);
    }
    const auto read = [&](std::uint16_t id) -> std::optional<HudSprite> {
        const auto found = words.find(id);
        if (found == words.end()) return std::nullopt;
        return found->second;
    };
    const auto banner = render::compose_shortcut_banner(read);
    check(banner.has_value(), "no banner");
    same_letters(*banner, words);
    auto small = words;
    std::swap(words[247].width, words[247].height);
    check(!render::compose_shortcut_banner(read), "letters outside a word");
    words = small;
    words[236].coverage.pop_back();
    check(!render::compose_shortcut_banner(read), "a damaged word");
    words.erase(236);
    check(!render::compose_shortcut_banner(read), "a missing word");
}

// The real words.
void original(const char *path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    check(file.good(), "the archive cannot be read");
    std::vector<std::byte> dat(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(dat.data()), static_cast<std::streamsize>(dat.size()));
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(
        std::span<const std::byte>(dat).first(formats::datfile_index_size), dat.size()));
    Words words;
    const auto banner = render::compose_shortcut_banner([&](std::uint16_t id) {
        const auto entry = index.entry(id).value();
        auto word = formats::decode_hud_sprite(std::span<const std::byte>(dat).subspan(entry.offset, entry.length));
        if (word) word->art = {id, 0}, words[id] = *word;
        return word;
    });
    check(banner.has_value(), "no banner from the archive");
    same_letters(*banner, words);
    check((*banner)[0].width == 181U && (*banner)[1].width == 98U,
          "the size of the letters: " + std::to_string((*banner)[0].width) + " and " +
              std::to_string((*banner)[1].width));
}

} // namespace

int main(int argc, char **argv) try {
    made_up();
    if (argc > 1) original(argv[1]);
} catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
}

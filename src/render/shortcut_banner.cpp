#include "mcr/render/shortcut_banner.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace mcr::render {
namespace {

// The lettering leans by one column in three rows. A cut follows it: `first`
// and `end` count columns in the top row of the word.
struct Cut {
    std::uint16_t word{};
    int first{}, end{};
    int up{};    // rows, for words that stand lower in their picture
    int space{}; // columns more before the next letter
    int rows{25};
};

constexpr Cut bar{240, 31, 37, 1}; // the l of False, also a capital I
constexpr std::array illegal_shortcut{
    bar,
    bar,
    bar,
    Cut{247, 47, 73},       // eg of Gegner
    Cut{240, 18, 37, 1, 4}, // al of False
    Cut{240, 68, 81, 1},    // S of Start
    Cut{250, 31, 44},       // h of Fehlstart
    Cut{236, 95, 108},      // o of Bonus
    Cut{250, 86, 103},      // rt of Fehlstart
    Cut{236, 51, 63},       // c of Attack
    Cut{236, 123, 136},     // u of Bonus
    Cut{250, 64, 72},       // t of Fehlstart
    Cut{250, 104, 111},     // ! of Fehlstart
};
constexpr std::array go_back{
    Cut{247, 32, 46, 0, 0, 23},    // G of Gegner, above a second line
    Cut{236, 95, 108, 0, 4},       // o of Bonus
    Cut{236, 81, 94},              // B of Bonus
    Cut{250, 73, 85},              // a of Fehlstart
    Cut{236, 51, 76},              // ck of Attack
    Cut{236, 149, 156},            // ! of Bonus
};
constexpr int lean = 3;
constexpr int rows = 25; // of a line, with the tail of its g

using Words = std::map<std::uint16_t, formats::HudSprite>;

// Without empty columns at the sides, like the words of the archive.
formats::HudSprite cropped(formats::HudSprite sprite) {
    const auto wide = static_cast<std::size_t>(sprite.width);
    const auto ink = [&](std::size_t x) {
        for (std::size_t y = 0; y < sprite.height; ++y)
            if (sprite.coverage[y * wide + x]) return true;
        return false;
    };
    std::size_t left = 0, right = wide;
    while (left < right && !ink(left)) ++left;
    while (right > left && !ink(right - 1U)) --right;
    std::vector<std::uint8_t> kept;
    kept.reserve((right - left) * sprite.height);
    for (std::size_t y = 0; y < sprite.height; ++y)
        for (std::size_t x = left; x < right; ++x) kept.push_back(sprite.coverage[y * wide + x]);
    sprite.width = static_cast<std::uint32_t>(right - left);
    sprite.coverage = std::move(kept);
    for (auto &slice : sprite.slices) slice.shift_x -= static_cast<float>(left);
    return sprite;
}

std::optional<formats::HudSprite> compose(std::span<const Cut> cuts, const Words &words) {
    // The first letter starts far enough right for its lowest row.
    constexpr int margin = rows / lean + 1;
    int width = margin;
    for (const auto &cut : cuts) width += cut.end - cut.first + 1 + cut.space;
    formats::HudSprite line{static_cast<std::uint32_t>(width), rows, {}};
    line.coverage.assign(static_cast<std::size_t>(width) * rows, 0U);
    int at = margin;
    for (const auto &cut : cuts) {
        const auto &word = words.at(cut.word);
        const int wide = static_cast<int>(word.width), high = std::min(static_cast<int>(word.height), cut.rows);
        if (cut.end - high / lean > wide) return std::nullopt;
        const int shift = at - cut.first;
        for (int y = cut.up; y < high; ++y)
            for (int x = std::max(0, cut.first - y / lean); x < std::min(wide, cut.end - y / lean); ++x) {
                auto &to = line.coverage[static_cast<std::size_t>((y - cut.up) * width + x + shift)];
                to = std::max(to, word.coverage[static_cast<std::size_t>(y * wide + x)]);
            }
        // Half a column to the right, a straight edge holds the middle of
        // every pixel that the steps above take, and of no other.
        line.slices.push_back({word.art, static_cast<float>(cut.first) + 0.5F, static_cast<float>(cut.up),
                               static_cast<float>(cut.end - cut.first), static_cast<float>(high - cut.up),
                               static_cast<float>(shift), static_cast<float>(-cut.up), 1.0F / lean});
        at += cut.end - cut.first + 1 + cut.space;
    }
    return cropped(std::move(line));
}

} // namespace

std::optional<ShortcutBanner>
compose_shortcut_banner(const std::function<std::optional<formats::HudSprite>(std::uint16_t)> &word) {
    Words words;
    for (const auto cuts : {std::span<const Cut>(illegal_shortcut), std::span<const Cut>(go_back)})
        for (const auto &cut : cuts) {
            if (words.contains(cut.word)) continue;
            auto sprite = word(cut.word);
            if (!sprite || sprite->coverage.size() != std::size_t{sprite->width} * sprite->height)
                return std::nullopt;
            words.emplace(cut.word, std::move(*sprite));
        }
    auto first = compose(illegal_shortcut, words), second = compose(go_back, words);
    if (!first || !second) return std::nullopt;
    return ShortcutBanner{std::move(*first), std::move(*second)};
}

} // namespace mcr::render

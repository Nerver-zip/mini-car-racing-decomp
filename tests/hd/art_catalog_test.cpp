// The catalog must name every archive entry once. With the player's archive
// and program file it also decodes every picture that the game contains.
#include "mcr/hd/art_catalog.hpp"

#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>

namespace {

using namespace mcr;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

void check_ranges() {
    std::size_t next = 0;
    for (const auto &range : hd::art_ranges()) {
        check(range.first == next && range.last >= range.first, "ranges leave a gap or overlap");
        check(!range.what.empty() && hd::art_class_name(range.kind) != "unknown", "unnamed range");
        next = std::size_t{range.last} + 1U;
    }
    check(next == 425U, "ranges do not cover the archive");
    check(!hd::art_range(425U), "entry past the archive");
}

void check_damage() {
    // Short, empty and random bytes must be refused, never read past the end.
    std::vector<std::byte> noise(64U);
    for (std::size_t i = 0; i < noise.size(); ++i) noise[i] = static_cast<std::byte>(i * 37U + 11U);
    for (const std::size_t resource : {52U, 103U, 110U, 120U, 138U, 139U, 158U, 214U, 228U, 300U})
        for (std::size_t size = 0; size <= noise.size(); ++size) {
            bool refused = false;
            try {
                (void)hd::decode_pictures(resource, std::span(noise).first(size));
            } catch (const std::runtime_error &) {
                refused = true;
            }
            check(refused, "damaged entry " + std::to_string(resource) + " was accepted");
        }
    check(hd::decode_pictures(192U, noise).empty(), "a sound has no pictures");
}

int check_archive(const char *archive, const char *program) {
    std::ifstream file(archive, std::ios::binary);
    if (!file) return 77;
    std::vector<std::byte> head(formats::datfile_index_size);
    file.read(reinterpret_cast<char *>(head.data()), static_cast<std::streamsize>(head.size()));
    file.seekg(0, std::ios::end);
    const auto parsed = formats::parse_datfile_index(head, static_cast<std::uint64_t>(file.tellg()));
    const auto &index = std::get<formats::DatfileIndex>(parsed);
    std::optional<render::PinnedWheelTexture> wheel;
    if (program) {
        const auto loaded = render::load_pinned_wheel_texture(program);
        check(std::holds_alternative<render::PinnedWheelTexture>(loaded), "wheel texture");
        wheel = std::get<render::PinnedWheelTexture>(loaded);
    }
    struct Total {
        std::size_t entries{}, pictures{}, pixels{};
    };
    std::map<std::string, Total> totals;
    std::set<std::string> ids;
    for (std::size_t id = 0; id < 425U; ++id) {
        const auto *range = hd::art_range(id);
        auto &total = totals[std::string(hd::art_class_name(range->kind))];
        ++total.entries;
        if (range->kind == hd::ArtClass::course || range->kind == hd::ArtClass::movie ||
            !hd::is_picture(range->kind))
            continue;
        const auto extent = index.entry(id);
        std::vector<std::byte> bytes(extent->length);
        file.seekg(static_cast<std::streamoff>(extent->offset));
        file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        const auto pictures = hd::decode_pictures(id, bytes, wheel);
        // Placeholders must not spread into the art around them.
        const auto at = [&](int x, int y) {
            const auto &picture = pictures.front();
            const auto i = static_cast<std::size_t>(y * picture.width + x) * 4U;
            return std::array{picture.rgba[i], picture.rgba[i + 1U], picture.rgba[i + 2U]};
        };
        constexpr std::array<std::uint8_t, 3> black{};
        if (id == 110U) check(at(425, 28) == at(424, 28) && at(603, 41) == at(424, 41), "window art");
        if (id == 181U) check(at(2, 2) == black && at(65, 49) == black, "slot art");
        if (id >= 182U && id <= 189U)
            check(at(22, 378) == black && at(550 + 63, 425) == black, "garage scene");
        check(!pictures.empty(), "entry " + std::to_string(id) + " has no picture");
        for (const auto &picture : pictures) {
            check(ids.insert(picture.id).second, "picture " + picture.id + " exists twice");
            check(picture.width > 0 && picture.height > 0 &&
                      picture.rgba.size() ==
                          static_cast<std::size_t>(picture.width * picture.height) * 4U,
                  "picture " + picture.id + " has a wrong size");
            if (range->kind != hd::ArtClass::route)
                for (std::size_t i = 0; i < picture.rgba.size(); i += 4U)
                    check(std::max({picture.rgba[i], picture.rgba[i + 1U], picture.rgba[i + 2U]}) <=
                              picture.rgba[i + 3U],
                          "picture " + picture.id + " is not premultiplied");
            ++total.pictures;
            total.pixels += picture.rgba.size() / 4U;
        }
    }
    for (const auto &[name, total] : totals)
        std::cout << name << " entries=" << total.entries << " pictures=" << total.pictures
                  << " pixels=" << total.pixels << '\n';
    // Counts of the canonical archive; a change means that a reader lost art.
    check(totals["car"].entries == 104U && totals["item"].pictures == 566U, "canonical counts");
    return 0;
}

} // namespace

int main(int argc, char **argv) try {
    if (argc > 1) return check_archive(argv[1], argc > 2 ? argv[2] : nullptr);
    check_ranges();
    check_damage();
} catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
}

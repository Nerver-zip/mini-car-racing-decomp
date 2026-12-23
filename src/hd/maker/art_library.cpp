#include "mcr/hd/art_library.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <deque>
#include <future>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace mcr::hd {
namespace {

namespace fs = std::filesystem;

constexpr std::array groups{
    ArtGroupInfo{ArtGroup::race, "race", "Race graphics"},
    ArtGroupInfo{ArtGroup::menus, "menus", "Menus and garage"},
    ArtGroupInfo{ArtGroup::cars, "cars", "Cars"},
    ArtGroupInfo{ArtGroup::courses, "courses", "League courses"},
    ArtGroupInfo{ArtGroup::fun, "fun", "Fun worlds"},
    ArtGroupInfo{ArtGroup::moon, "moon", "Moon courses"},
};

template <class Payload, class Parsed> const Payload &valid(const Parsed &parsed, std::size_t at) {
    const auto *payload = std::get_if<Payload>(&parsed);
    if (!payload) throw std::runtime_error("archive entry " + std::to_string(at) + ": course");
    return *payload;
}

bool is_course(std::size_t resource) {
    const auto *range = art_range(resource);
    return range && range->kind == ArtClass::course;
}

// Two networks see a course page, or the colour and shape of a clear picture.
std::uint64_t page_pixels() {
    constexpr std::uint64_t side = CourseArt::page_size + 64;
    return 3U * side * side;
}
std::uint64_t picture_pixels(const Picture &picture) {
    if (picture.kind == ArtClass::letters || picture.kind == ArtClass::effects) return 0;
    return static_cast<std::uint64_t>(picture.width + 32) *
           static_cast<std::uint64_t>(picture.height + 32) * (picture.translucent ? 2U : 1U);
}

} // namespace

std::span<const ArtGroupInfo> art_groups() noexcept { return groups; }

std::optional<ArtGroup> art_group(std::size_t resource) noexcept {
    if (resource == program_art) return ArtGroup::race;
    const auto *range = art_range(resource);
    if (!range) return std::nullopt;
    switch (range->kind) {
    case ArtClass::course:
        return resource <= 34U ? ArtGroup::courses : resource <= 40U ? ArtGroup::moon : ArtGroup::fun;
    case ArtClass::car: return ArtGroup::cars;
    case ArtClass::letters:
    case ArtClass::icon:
    case ArtClass::effects: return resource < 190U ? ArtGroup::menus : ArtGroup::race;
    case ArtClass::landscape:
    case ArtClass::scene:
    case ArtClass::widget:
    case ArtClass::emblem:
    case ArtClass::item:
    case ArtClass::pointer: return ArtGroup::menus;
    case ArtClass::route:
    case ArtClass::movie:
    case ArtClass::data:
    case ArtClass::sound: break;
    }
    return std::nullopt;
}

std::vector<std::size_t> art_entries(ArtGroup group) {
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i <= art_ranges().back().last; ++i)
        if (art_group(i) == group) result.push_back(i);
    if (art_group(program_art) == group) result.push_back(program_art);
    return result;
}

ArtLibrary::ArtLibrary(fs::path cache, std::uint32_t scale, ReadEntry read,
                       std::optional<render::PinnedWheelTexture> wheel)
    : cache_(std::move(cache)), scale_(scale), read_(std::move(read)), wheel_(std::move(wheel)) {}

ArtStamp ArtLibrary::stamp(std::size_t resource, std::span<const std::byte> source) const {
    return {static_cast<std::uint32_t>(resource), scale_, sha256(source), std::string(art_recipe)};
}

ArtLibrary::State ArtLibrary::state(std::size_t resource) const {
    const auto path = art_file_path(cache_, stamp(resource, {}));
    std::error_code error;
    if (!fs::exists(path, error)) return State::missing;
    try {
        return ArtFile(path).stamp() == stamp(resource, read_(resource)) ? State::current
                                                                         : State::outdated;
    } catch (const std::exception &) {
        return State::outdated;
    }
}

std::uint64_t ArtLibrary::bytes(std::size_t resource) const {
    std::error_code error;
    const auto size = fs::file_size(art_file_path(cache_, stamp(resource, {})), error);
    return error ? 0U : size;
}

ArtLibrary::Work ArtLibrary::work(std::size_t resource) const {
    const auto source = read_(resource);
    // The stamp reads all of the source, so make it only for a started file.
    auto unfinished = art_file_path(cache_, stamp(resource, {}));
    const auto path = unfinished;
    unfinished += unfinished_art;
    std::error_code error;
    const auto kept =
        fs::exists(unfinished, error) ? ArtWriter::kept(path, stamp(resource, source)) : 0U;
    if (is_course(resource)) {
        const auto parsed = formats::decode_asphalt_duell_course_payload(source);
        const CourseArt art(valid<formats::AsphaltDuellCoursePayloadView>(parsed, resource), source);
        // One byte per pixel, and two smaller levels.
        constexpr std::uint64_t side = CourseArt::page_size + 2 * CourseArt::page_margin;
        const std::uint64_t page = side * side * scale_ * scale_ * 21U / 16U;
        const auto left = art.pages().size() - std::min(kept, art.pages().size());
        return {left, left * page_pixels(), left * page};
    }
    Work result;
    std::size_t index = 0;
    for (const auto &picture : decode_pictures(resource, source, wheel_)) {
        if (index++ < kept) continue;
        ++result.pictures, result.pixels += picture_pixels(picture);
        const bool packed = picture.kind == ArtClass::car || picture.kind == ArtClass::scene;
        result.bytes += static_cast<std::uint64_t>(picture.width) *
                        static_cast<std::uint64_t>(picture.height) * scale_ * scale_ *
                        (packed ? 1U : 4U);
    }
    return result;
}

void ArtLibrary::make(std::size_t resource, const ArtMaker &maker, unsigned waiting,
                      const std::function<void(std::uint64_t)> &done) const {
    const auto source = read_(resource);
    const auto description = stamp(resource, source);
    std::deque<std::pair<std::future<ArtPicture>, std::uint64_t>> finishing;
    // Futures wait for their threads, so none outlives an exception.
    const auto run = [&](std::size_t count, const auto &start) {
        ArtWriter file(art_file_path(cache_, description), description, count);
        const auto store = [&] {
            file.add(finishing.front().first.get());
            done(finishing.front().second);
            finishing.pop_front();
        };
        for (std::size_t i = file.kept(); i < count; ++i) {
            auto [finish, pixels] = start(i);
            finishing.emplace_back(std::async(std::launch::async, std::move(finish)), pixels);
            while (finishing.size() > waiting) store();
        }
        while (!finishing.empty()) store();
        file.finish();
    };
    if (is_course(resource)) {
        const auto parsed = formats::decode_asphalt_duell_course_payload(source);
        const auto &payload = valid<formats::AsphaltDuellCoursePayloadView>(parsed, resource);
        CourseArt art(payload, source);
        run(art.pages().size(), [&](std::size_t i) {
            return std::pair(maker.page(art, art.pages()[i]), page_pixels());
        });
        return;
    }
    const auto pictures = decode_pictures(resource, source, wheel_);
    run(pictures.size(), [&](std::size_t i) {
        return std::pair(maker.picture(pictures[i]), picture_pixels(pictures[i]));
    });
}

void ArtLibrary::clean() const {
    std::error_code error;
    std::vector<fs::path> old;
    for (const auto &entry : fs::directory_iterator(cache_, error))
        if (entry.is_directory(error) && entry.path().filename() != fs::path(art_recipe))
            old.push_back(entry.path());
    for (const auto &path : old) fs::remove_all(path, error);
}

std::uint64_t ArtLibrary::remove(const fs::path &cache, std::optional<ArtGroup> group) {
    std::uint64_t freed = 0;
    std::vector<fs::path> files;
    std::error_code error;
    for (fs::recursive_directory_iterator at(cache, error), end; !error && at != end;
         at.increment(error)) {
        auto file = at->path();
        if (file.extension() == fs::path(unfinished_art)) file.replace_extension();
        const auto name = file.stem().string();
        std::size_t resource{};
        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), resource);
        if (file.extension() != ".art" || parsed.ec != std::errc{} ||
            parsed.ptr != name.data() + name.size() || (group && art_group(resource) != group))
            continue;
        files.push_back(at->path());
    }
    for (const auto &file : files) {
        const auto size = fs::file_size(file, error);
        if (!error && fs::remove(file, error)) freed += size;
    }
    return freed;
}

} // namespace mcr::hd

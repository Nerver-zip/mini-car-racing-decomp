#pragma once

#include "mcr/hd/art_catalog.hpp"
#include "mcr/hd/art_file.hpp"
#include "mcr/hd/course_art.hpp"
#include "mcr/hd/painter.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace mcr::hd {

// Where enhanced art comes from. Without a cache the original art is shown.
struct ArtChoice {
    std::filesystem::path cache;
    std::string recipe;
    std::uint32_t scale{};
    [[nodiscard]] bool enhanced() const noexcept { return !cache.empty(); }
};

// Textures for every picture of the archive except courses, made when a scene
// first asks for them. Enhanced and original art have the same identity and
// placement, so a picture without enhanced art falls back on its own.
class ArtStore {
  public:
    using ReadEntry = std::function<std::vector<std::byte>(std::size_t resource)>;

    ArtStore(Painter &painter, ReadEntry read, ArtChoice choice,
             std::optional<render::PinnedWheelTexture> wheel);
    ~ArtStore();
    ArtStore(const ArtStore &) = delete;
    ArtStore &operator=(const ArtStore &) = delete;

    // Nothing when the entry or frame does not exist or cannot be decoded.
    [[nodiscard]] const Image *find(std::size_t resource, std::size_t frame = 0);
    // A picture of this project under a number that the archive does not use.
    // `make` gives the large picture, or the one in game pixels.
    struct OwnPicture {
        float width{}, height{}; // in game pixels
        std::function<ArtPicture(bool large)> make;
    };
    void add(std::size_t resource, OwnPicture picture);
    // The first frame of the sprite bank at `offset` in the effect archive.
    [[nodiscard]] std::optional<std::size_t> effect_bank(std::size_t offset);
    [[nodiscard]] std::size_t count(std::size_t resource);
    // Opens the enhanced file of an entry when it matches the original.
    [[nodiscard]] std::optional<ArtFile> enhanced_file(std::size_t resource,
                                                       std::span<const std::byte> source,
                                                       std::size_t pictures);
    // The same for a course of this project, whose pictures are in `path`.
    [[nodiscard]] std::optional<ArtFile> own_course(const std::filesystem::path &path,
                                                    std::span<const std::byte> source,
                                                    std::size_t pictures);

    // What was shown from which source, for reports and tests.
    struct Report {
        std::size_t enhanced{}, original{};
        std::map<std::size_t, std::string> missing; // entry and reason
    };
    [[nodiscard]] const Report &report() const noexcept { return report_; }
    [[nodiscard]] Painter &painter() const noexcept { return painter_; }
    [[nodiscard]] const ArtChoice &choice() const noexcept { return choice_; }

  private:
    struct Entry {
        std::vector<Image> images;
        std::map<std::size_t, std::size_t> banks; // offset to first frame
    };
    [[nodiscard]] Entry &load(std::size_t resource);

    Painter &painter_;
    ReadEntry read_;
    ArtChoice choice_;
    std::optional<render::PinnedWheelTexture> wheel_;
    std::map<std::size_t, Entry> entries_;
    std::map<std::size_t, OwnPicture> own_;
    Report report_;
};

// The ground of one course as pages in texture memory. Workers decode or read
// pages around the view before they are needed.
class CourseGround {
  public:
    // `encoded` must outlive this object. `own` marks a course of this project
    // and names its enhanced pictures; the name is empty when it has none.
    CourseGround(ArtStore &store, std::size_t resource,
                 const formats::AsphaltDuellCoursePayloadView &payload,
                 std::span<const std::byte> encoded,
                 const std::optional<std::filesystem::path> &own = {});
    ~CourseGround();
    CourseGround(const CourseGround &) = delete;
    CourseGround &operator=(const CourseGround &) = delete;

    // Call once for every frame, before the views draw.
    void next_frame();
    // Draws the part of the course in the painter's view. Waits for a page
    // only when no worker finished it in time.
    void draw();
    [[nodiscard]] const Image &mask() const noexcept { return mask_; }
    [[nodiscard]] const CourseMask &codes() const noexcept { return codes_; }
    [[nodiscard]] bool enhanced() const noexcept { return file_.has_value(); }
    [[nodiscard]] std::size_t waits() const noexcept { return waits_; }

  private:
    enum class State { absent, wanted, working, ready, shown };
    struct Page {
        Rect area;
        State state{State::absent};
        ArtPicture data;
        Image image;
        std::uint64_t used{};
    };
    void work(CourseArt art);
    void want(std::size_t page, bool first);
    void show(Page &page, ArtPicture data);

    Painter &painter_;
    ArtStore &store_;
    std::size_t resource_;
    Image mask_;
    CourseMask codes_;
    std::vector<Page> pages_;
    std::optional<ArtFile> file_;
    std::mutex file_lock_;
    std::uint64_t frame_{};
    std::size_t waits_{};
    int uploads_{};

    std::mutex lock_;
    std::condition_variable changed_;
    std::deque<std::size_t> queue_;
    bool stop_{};
    std::vector<std::thread> workers_;
};

} // namespace mcr::hd

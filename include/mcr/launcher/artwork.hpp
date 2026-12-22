#pragma once

// Enhanced artwork as the launcher sees it. The game program makes it in a
// process of its own (see mcr/app/art_command.hpp), so the interface never
// waits, a stop is always possible, and finished art is never lost.

#include "mcr/platform/process.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

class Artwork {
  public:
    enum class Task : std::uint8_t { none, looking, sampling, making, removing };
    enum class Device : std::uint8_t { automatic, graphics, processor };
    struct Group {
        std::string key, title;
        std::size_t entries{}, current{}, outdated{};
        std::uint64_t bytes{};                   // on disk now
        std::uint64_t pixels_left{}, bytes_left{}; // work and room for the rest
        [[nodiscard]] bool complete() const noexcept { return current == entries; }
    };
    struct Sample {
        std::string title;
        std::filesystem::path before, after;
    };

    Artwork() = default;
    ~Artwork();
    Artwork(const Artwork &) = delete;
    Artwork &operator=(const Artwork &) = delete;

    // The program of the active game, or nothing when it cannot make art.
    // `scale` is the size of the art to look at and to make.
    void use(std::filesystem::path program, std::filesystem::path logs, int scale);
    [[nodiscard]] bool available() const noexcept { return !program_.empty(); }
    // Reads what the process said; call it every frame.
    void update();
    // The game is about to run or to be changed: a race gets the whole
    // computer. Making goes on by itself afterwards.
    void hold(bool busy);

    void look();         // what exists, and how much is missing
    void show_samples(); // a few pictures before and after
    void make(std::vector<std::string> groups, Device device);
    void stop();
    void remove(std::vector<std::string> groups);

    [[nodiscard]] Task task() const noexcept { return task_; }
    [[nodiscard]] bool paused() const noexcept { return held_ && again_; }
    [[nodiscard]] bool known() const noexcept { return known_; }
    [[nodiscard]] const std::vector<Group> &groups() const noexcept { return groups_; }
    [[nodiscard]] const std::vector<Sample> &samples() const noexcept { return samples_; }
    // Changes when `samples` shows other files.
    [[nodiscard]] unsigned samples_version() const noexcept { return samples_version_; }
    [[nodiscard]] std::uint64_t free_space() const noexcept { return free_; }
    // The graphics card or processor that works, once known.
    [[nodiscard]] const std::string &device() const noexcept { return device_; }
    [[nodiscard]] const std::string &device_note() const noexcept { return device_note_; }
    [[nodiscard]] const std::string &problem() const noexcept { return problem_; }

    struct Progress {
        std::string group; // title of what is being made
        std::uint64_t done{}, total{};
        std::optional<std::chrono::seconds> left; // unknown at first
    };
    [[nodiscard]] const Progress &progress() const noexcept { return progress_; }

  private:
    void start(Task task, std::vector<std::string> arguments);
    void end();
    void read();
    void hear(std::string_view line);
    [[nodiscard]] std::string title_of(const std::string &key) const;

    struct Order {
        std::vector<std::string> groups;
        Device device{};
    };
    std::filesystem::path program_, logs_, output_;
    int scale_{2};
    std::optional<platform::Process> process_;
    std::uintmax_t heard_{};
    Task task_{Task::none};
    bool held_{}, look_wanted_{}, ended_{}, known_{};
    std::optional<Order> order_, again_; // being made; to go on with
    std::vector<Group> groups_;
    std::vector<Sample> samples_, new_samples_;
    unsigned samples_version_{};
    std::uint64_t free_{};
    std::string device_, device_note_, problem_;
    Progress progress_;
};

} // namespace mcr::launcher

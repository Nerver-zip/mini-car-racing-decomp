#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/render/frontend_steps.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mcr::app {

// The Experimental League: new courses for the Time Trial, in the asset package
// "experimental-league". It belongs to the Enhanced experience and to the Time
// Trial of one player. No other mode knows it.

// Numbers of these courses in a race. The original's resources end at 849, so
// neither its course ids nor its records can mean one of these.
inline constexpr std::size_t experimental_course_base = 1000;
inline constexpr std::size_t experimental_series_size = 5;
inline constexpr std::size_t experimental_track_limit = 30;

struct ExperimentalTrack {
    std::string id; // stable; records are kept under it
    std::string name;
    std::string note; // difficulty and length, for example
    std::vector<std::string> about; // lines of text
    std::size_t laps{1};
    std::vector<simulation::RouteSeam> seams;
    std::vector<std::pair<float, float>> route; // on the picture, from 0 to 1
    std::filesystem::path course; // in the original's course format
    std::filesystem::path picture;
};

struct ExperimentalLeague {
    std::string name;
    std::vector<std::string> series; // each has experimental_series_size tracks
    std::vector<ExperimentalTrack> tracks;
};

// Throws std::runtime_error for a package that cannot be used.
[[nodiscard]] ExperimentalLeague read_experimental_league(const std::filesystem::path &package);
// The newest package in `assets` that works, or none. `problem` then says what
// the newest one was refused for, or stays empty if there is none.
[[nodiscard]] std::shared_ptr<const ExperimentalLeague>
find_experimental_league(const std::filesystem::path &assets, std::string &problem);

inline constexpr int experimental_picture_width = 1024;
inline constexpr int experimental_picture_height = 512;
// RGB565, or empty when the file is missing or wrong.
[[nodiscard]] std::vector<std::uint16_t>
read_experimental_picture(const std::filesystem::path &file);

// The records, in a file of their own beside the profile. The original's file
// has places for its own 35 courses only and is never touched for these.
class ExperimentalRecords {
  public:
    explicit ExperimentalRecords(std::filesystem::path file) : file_(std::move(file)) {}
    // False when the file belongs to a newer version or is damaged. It is then
    // left alone, and new records last until the game ends.
    [[nodiscard]] bool load(const ExperimentalLeague &league,
                            std::vector<ExperimentalRecord> &records);
    // Keeps the records of tracks that this league does not have.
    void save(const ExperimentalLeague &league, const std::vector<ExperimentalRecord> &records);

  private:
    std::filesystem::path file_;
    std::vector<std::pair<std::string, ExperimentalRecord>> others_;
    std::string written_;
    bool usable_{true};
};
[[nodiscard]] std::filesystem::path experimental_records_file(const std::filesystem::path &profile);

// The league while its page is open in the Time Trial's course selector.
[[nodiscard]] inline const ExperimentalLeague *
frontend_experimental_league(const FrontendNavigationState &state) noexcept {
    const auto &view = state.experimental;
    return view.open && view.league && !view.league->tracks.empty() && !state.local_mode_session &&
                   !state.network_session
               ? view.league.get()
               : nullptr;
}

// The list shows every track at once: two columns of three series, each with
// its name above its tracks.
inline constexpr int experimental_row_height = 14;
inline constexpr int experimental_heading_height = 14;
inline constexpr int experimental_column_width = 168;
[[nodiscard]] constexpr render::FrontendRect experimental_heading(std::size_t series) noexcept {
    constexpr int step = experimental_heading_height + 5 * experimental_row_height + 4;
    return {6 + static_cast<int>(series / 3U) * (experimental_column_width + 3),
            168 + static_cast<int>(series % 3U) * step, experimental_column_width,
            experimental_heading_height};
}
[[nodiscard]] constexpr render::FrontendRect experimental_row(std::size_t track) noexcept {
    auto at = experimental_heading(track / experimental_series_size);
    at.y += experimental_heading_height +
            static_cast<int>(track % experimental_series_size) * experimental_row_height;
    at.height = experimental_row_height;
    return at;
}

} // namespace mcr::app

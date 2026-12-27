#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/render/frontend_steps.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mcr::app {

// The Experimental League, which players know as "Off the Road": new courses for
// the Time Trial, in the asset package "experimental-league". It belongs to the
// Enhanced experience and to the Time Trial of one player. No other mode knows it.

// Numbers of these courses in a race. The original's resources end at 849, so
// neither its course ids nor its records can mean one of these.
inline constexpr std::size_t experimental_course_base = 1000;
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
    std::filesystem::path art; // the ground at twice the size, or empty
};

// A heading in the list and the tracks below it. Nothing but the list depends on
// it: a league may have one series of all tracks or several of different sizes.
struct ExperimentalSeries {
    std::string name;
    std::size_t first{}, count{};
};

struct ExperimentalLeague {
    std::string name;
    std::vector<ExperimentalSeries> series; // cover `tracks` in order, none is empty
    std::vector<ExperimentalTrack> tracks;
    [[nodiscard]] std::string series_of(std::size_t track) const {
        for (const auto &part : series)
            if (track >= part.first && track - part.first < part.count) return part.name;
        return {};
    }
};

// Throws std::runtime_error for a package that cannot be used.
[[nodiscard]] ExperimentalLeague read_experimental_league(const std::filesystem::path &package);
// Names the enhanced pictures that `package`, of the league in high definition,
// has for these tracks. Whether they fit a course is seen when it is shown.
void add_experimental_art(ExperimentalLeague &league, const std::filesystem::path &package);
// The newest package in `assets` that works, or none. `problem` then says what
// the newest one was refused for, or stays empty if there is none. The pictures
// in high definition are a package of their own, which may be missing.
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

// The list shows every track at once, in two columns. A block is a series, or a
// part of one that goes on in the second column.
inline constexpr int experimental_row_height = 14;
inline constexpr int experimental_column_width = 168;
struct ExperimentalBlock {
    std::size_t series{}, first{}, count{};
    render::FrontendRect heading; // a part that goes on has no name in it
    [[nodiscard]] bool has(std::size_t track) const noexcept {
        return track >= first && track - first < count;
    }
    [[nodiscard]] render::FrontendRect row(std::size_t track) const noexcept {
        auto at = heading;
        at.y += experimental_row_height * static_cast<int>(track - first + 1U);
        return at;
    }
};
// Empty when the list does not fit on the page.
[[nodiscard]] inline std::vector<ExperimentalBlock>
experimental_blocks(const ExperimentalLeague &league) {
    constexpr int top = 168, bottom = 440, gap = 4;
    const auto height = [](std::size_t tracks) {
        return experimental_row_height * static_cast<int>(tracks + 1U);
    };
    std::vector<ExperimentalBlock> best;
    int lowest = bottom + 1;
    // Try every place for the break between the columns. One between two series
    // is worth a longer column, and the first column is never the shorter one.
    for (std::size_t cut = league.tracks.size(); cut > 0; --cut) {
        std::vector<ExperimentalBlock> blocks;
        std::array<int, 2> y{top, top};
        const auto put = [&](std::size_t series, std::size_t first, std::size_t end) {
            if (first >= end) return;
            auto &at = y[first >= cut ? 1U : 0U];
            blocks.push_back({series,
                              first,
                              end - first,
                              {6 + (first >= cut ? experimental_column_width + 3 : 0), at,
                               experimental_column_width, experimental_row_height}});
            at += height(end - first) + gap;
        };
        bool split = false;
        for (std::size_t i = 0; i < league.series.size(); ++i) {
            const auto &part = league.series[i];
            const auto end = part.first + part.count;
            const auto middle = std::clamp(cut, part.first, end);
            split |= middle > part.first && middle < end;
            put(i, part.first, middle), put(i, middle, end);
        }
        const int low = std::max(y[0], y[1]) - gap;
        if (low > bottom) continue;
        if (const int cost = low + (split ? 3 * experimental_row_height : 0);
            best.empty() || cost < lowest)
            lowest = cost, best = std::move(blocks);
    }
    return best;
}

} // namespace mcr::app

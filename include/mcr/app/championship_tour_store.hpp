#pragma once

#include "mcr/app/championship_tour.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// Championship Tour progress lives in its own file beside the original
// profile (AsphaltDuell.ini), which has no room for it and stays readable by
// the original game. See formats/CHAMPIONSHIP-TOUR-SAVE.md.
inline constexpr int tour_file_version = 1;

struct SavedTour {
    std::string driver;
    std::uint8_t slot{}; // the driver's place in the list when it was saved
    std::shared_ptr<const ChampionshipTour> tour;
};

struct TourFile {
    enum class Status : std::uint8_t { good, damaged, newer };
    Status status{Status::good};
    std::vector<SavedTour> tours;
};

[[nodiscard]] std::string format_tours(const std::vector<SavedTour> &tours);
// Everything is checked before it is used. One bad value rejects the file.
[[nodiscard]] TourFile parse_tours(std::string_view text);

// The Tours of one profile, opened once and written whenever they changed.
class TourStore {
  public:
    explicit TourStore(std::filesystem::path path) : path_(std::move(path)) {}
    // Gives every driver their Tour. A Tour whose driver is not in the list
    // stays in the file. False when the file belongs to a newer version: it
    // is left alone, and the mode has to stay closed.
    [[nodiscard]] bool load(FrontendNavigationState &state);
    // Throws platform::FileError. The previous file is then still complete.
    void save(const FrontendNavigationState &state);
    // Where a file that could not be read was put aside.
    [[nodiscard]] const std::optional<std::filesystem::path> &damaged() const noexcept {
        return damaged_;
    }

  private:
    std::filesystem::path path_;
    std::string written_;
    std::vector<SavedTour> unclaimed_;
    std::array<std::shared_ptr<const ChampionshipTour>, 8> last_{};
    std::array<std::string, 8> names_{};
    std::optional<std::filesystem::path> damaged_;
};

} // namespace mcr::app

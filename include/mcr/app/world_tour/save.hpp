#pragma once

#include "mcr/app/driver_stats.hpp"
#include "mcr/app/world_tour/campaign.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// World Tour campaigns live in their own file beside the original profile
// (AsphaltDuell.ini), which has no room for them and stays readable by the
// original game. See formats/WORLD-TOUR-SAVE.md.
namespace mcr::app::world_tour {

inline constexpr int file_version = 1;

struct SavedCampaign {
    std::string driver;
    std::uint8_t slot{}; // the driver's place in the list when it was saved
    std::shared_ptr<const Campaign> campaign;
};

struct File {
    enum class Status : std::uint8_t { good, damaged, newer };
    Status status{Status::good};
    std::vector<SavedCampaign> campaigns;
};

[[nodiscard]] std::string format(std::span<const SavedCampaign> campaigns);
// Everything is checked before it is used. One bad value rejects the file.
[[nodiscard]] File parse(std::string_view text);

// The mode before this one, the Championship Tour, in its own file. Reads what
// the World Tour can carry on with: money, car and equipment, difficulty, and
// the worlds that were completed or open. The same text always gives the same
// campaigns, and nothing is paid for what they bring along.
[[nodiscard]] File import_championship_tour(const Content &content, std::string_view text);
// That mode kept no times itself. Those that the driver statistics have from
// it, on the same course over the same laps, are still the driver's best.
[[nodiscard]] std::shared_ptr<const Campaign>
with_times(const Content &content, const Campaign &campaign, const DriverStats &stats);

// The campaigns of one profile, opened once and written whenever they change.
class Store {
  public:
    using Campaigns = std::array<std::shared_ptr<const Campaign>, 8>;
    using Names = std::array<std::string, 8>;

    // `earlier` is the file of the Championship Tour. It is read when there
    // is no World Tour yet, and never changed.
    Store(std::filesystem::path path, std::filesystem::path earlier)
        : path_(std::move(path)), earlier_(std::move(earlier)) {}
    // Gives every driver their campaign. One whose driver is not in the list
    // stays in the file. False when the file cannot be used, because it
    // belongs to a newer version for example. It is left alone, `problem`
    // says why, and the mode has to stay closed.
    [[nodiscard]] bool load(const Content &content, const Names &names, Campaigns &campaigns);
    // Throws platform::FileError. The previous file is then still complete.
    void save(const Names &names, const Campaigns &campaigns);
    // The campaigns came from the Championship Tour.
    [[nodiscard]] bool imported() const noexcept { return imported_; }
    [[nodiscard]] const std::string &problem() const noexcept { return problem_; }
    // Where a file that could not be read was put aside.
    [[nodiscard]] const std::optional<std::filesystem::path> &damaged() const noexcept {
        return damaged_;
    }

  private:
    [[nodiscard]] bool read(const Content &content, const Names &names, Campaigns &campaigns);

    std::filesystem::path path_, earlier_;
    std::string written_, problem_;
    std::vector<SavedCampaign> unclaimed_;
    Campaigns last_{};
    Names names_{};
    bool imported_{};
    std::optional<std::filesystem::path> damaged_;
};

} // namespace mcr::app::world_tour

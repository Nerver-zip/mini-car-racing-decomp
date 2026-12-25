#pragma once

#include "mcr/app/driver_stats_store.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/app/race_stats.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::app {

// The money of one garage or car dealer visit, or of one race.
struct StatPurse {
    std::optional<StatCampaign> campaign; // otherwise it counts at once
};
// Nothing for a game whose money is only a setting, such as practice.
[[nodiscard]] std::optional<StatPurse> stat_purse(const FrontendNavigationState &state,
                                                  const RaceSession &races);

// What a change in the garage was, from the car and the money before and
// after it. `dealer` is a visit to the car dealer.
[[nodiscard]] StatLedger stat_purchase(const VehicleLoadout &before, std::int32_t credits_before,
                                       const VehicleLoadout &after, std::int32_t credits_after,
                                       bool dealer);

// The prize money of a race for the drivers of this computer. Take it from
// the launch before the menus settle it. `credits` is what the player of a
// Versus race on this computer had.
struct StatPay {
    struct Row {
        std::size_t row{};
        simulation::VersusAward award;
        std::int32_t balance{};
    };
    std::optional<StatCampaign> campaign;
    std::vector<Row> rows; // empty for a race without money
};
[[nodiscard]] StatPay stat_pay(const RaceLaunch &race, std::span<const RaceStats::Seat> seats,
                               RaceExit exit, std::int32_t credits);
// The prize money and, at the end of a league, what becomes of all of it.
[[nodiscard]] DriverStats stat_reward(const StatPay &pay, const StatPay::Row &row,
                                      const PostRaceReport &report);
// The same for a World Tour race. Only what was paid counts.
[[nodiscard]] DriverStats stat_reward(const StatPay::Row &row, const world_tour::Settlement &settled);

// Personal bests of the original's record table. It has a name for each
// course and nothing else, so only a name that one driver has is used.
[[nodiscard]] DriverStats imported_records(const FrontendNavigationState &state, std::size_t driver);

// Statistics count only what a player did. Any test or debug setting of the
// environment turns the collection off, unless MCR_QA_DRIVER_STATS is 1.
[[nodiscard]] bool stats_collected(std::span<const std::string_view> environment) noexcept;
[[nodiscard]] bool stats_collected();

// Joins the races, the garage and the menus with the file. Everything here
// happens between races, never during one.
class StatsKeeper {
  public:
    // Without `collect` the statistics can be read, and nothing is added to
    // them or written.
    explicit StatsKeeper(const std::filesystem::path &profile, bool collect = true);
    [[nodiscard]] bool collecting() const noexcept { return collect_; }
    // Gives every driver their history. False when the file has to be left
    // alone. The feature stays closed then.
    [[nodiscard]] bool open(FrontendNavigationState &state, std::span<const std::byte> profile);

    // What the player had before a menu action, and what the action did.
    struct Before {
        FrontendScreen screen{};
        std::size_t slot{};
        VehicleLoadout car;
        std::int32_t credits{};
    };
    [[nodiscard]] static Before before(const FrontendNavigationState &state);
    void acted(FrontendNavigationState &state, const RaceSession &races, const Before &before,
               FrontendAction action);
    // The campaigns that are kept in memory only are over. A Championship
    // that was saved continues from the start of a league, without them.
    void campaigns_ended(FrontendNavigationState &state);
    // A race is over. Call after the menus settled it. `world` is what a World
    // Tour race changed. Without it that race was not driven to the end, and
    // nothing of it is kept.
    void raced(FrontendNavigationState &state, std::vector<RaceStats::Result> results,
               const StatPay &pay, const PostRaceReport &report,
               const world_tour::Settlement *world = nullptr);
    // Joins an earlier history with the same name into that of the driver.
    void take_over(FrontendNavigationState &state, std::size_t slot);

    // Call after the profile was written, with its bytes. Only writes when
    // something was added or a driver came, went or changed the name.
    void save(FrontendNavigationState &state, std::span<const std::byte> profile);
    // The game ends. A campaign that lives in memory only ends with it.
    void close(FrontendNavigationState &state, std::span<const std::byte> profile);
    [[nodiscard]] const StatsStore &store() const noexcept { return store_; }

  private:
    void close(FrontendNavigationState &state, StatCampaign campaign);
    void add(FrontendNavigationState &state, std::size_t slot, const DriverStats &delta);
    void write(FrontendNavigationState &state, std::span<const std::byte> profile);
    void show(FrontendNavigationState &state) const;

    StatsStore store_;
    bool collect_;
    bool changed_{};
    std::array<std::string, 8> names_{};
    std::array<std::string, 8> ids_{};
    std::map<std::string, StatValue, std::less<>> session_; // time played since the start
};

} // namespace mcr::app

#pragma once

#include "mcr/app/championship_input.hpp"
#include "mcr/app/championship_session.hpp"
#include "mcr/app/championship_tour.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/app/fun_loadout.hpp"
#include "mcr/lan/session.hpp"
#include "mcr/simulation/cpu_parameters.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/versus_grid.hpp"
#include "mcr/simulation/versus_results.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mcr::app {

enum class RaceExit { cancelled, finished, window_closed, failed };

// Selector 6 owns these across races. Starting slots can change without
// reassigning participant IDs, accumulated points or purchase queues.
struct VersusSettings {
    simulation::CpuDifficulty difficulty;
    std::uint8_t laps;
    std::uint32_t money;
    std::uint32_t seed;
    simulation::OriginalVersusCpuRoster roster;
    std::uint32_t objects_rng;
    std::array<std::int32_t, 8> points{};
    simulation::VersusGridState starts{};
    std::uint32_t races{};
};

class LanNavigation;
class RaceStats;
struct LanDrive;

// Immutable launch values shared by race setup and settlement. Human rows
// are stable across disconnects and promotions. A replacement CPU can take
// over an eliminated row, without acquiring the former owner's controls.
struct LanRace {
    lan::Room setup;
    lan::PeerId peer{};
    std::uint32_t round{};
    LanDrive *drive{}; // borrowed by the platform loop during this launch
};

// Course record shared with a frontend session. `best_ticks` is read at race
// entry and updated whenever a finished attempt beats it.
struct FrontendRaceRecord {
    std::optional<std::int32_t> best_ticks;
    bool improved{};
    std::optional<VersusSettings> versus;
    std::optional<LanRace> network;
    [[nodiscard]] bool has_driver_scenes() const noexcept {
        return championship.has_value() || network.has_value();
    }
    std::optional<ChampionshipSession> championship;
    ChampionshipLocalInputMap local_inputs{};
    std::array<std::string, 4> local_names{};
    std::array<ChampionshipDriverBindingSet, 8> bindings{};
    struct CircuitFinish {
        std::size_t participant{};
        simulation::VersusAward award{};
        std::string cpu_name;
    };
    std::vector<CircuitFinish> circuit_finish;
    std::uint32_t arena_rng{}; // session-owned stream, advanced by the network match
    // Network races continue one effects stream (FUN_0044fcb0) from round
    // to round, as the original's process-wide state does after a fresh
    // start. Each new session begins at zero.
    std::uint32_t effects_rng{};
    // Present for both practice and network Fun matches.
    std::optional<simulation::FunModeSessionConfig> fun_session;
    // Per-participant results from the finished session, in standings order.
    std::vector<simulation::FunStanding> fun_standings;
    // The player loadout is shared by Fun and Versus.
    std::optional<VehicleLoadout> fun_loadout;
    std::optional<simulation::FunRefillState> fun_equipment;
    // The pilot's up, down, left and right SDL scancodes; zeros keep the
    // standalone arrows/WASD mapping.
    std::array<std::uint16_t, 4U> drive_scancodes{};
    std::array<std::uint16_t, 3U> fun_front_scancodes{};
    std::uint16_t fun_rear_scancode{};
    std::uint16_t fun_extra_scancode{};
    RaceStats *stats{}; // borrowed; watches the race for the statistics
};

// The menu freezes these choices before it hands the window to the race.
// The diagnostic viewer has its own CLI and replay options.
struct RaceLaunch {
    std::size_t course{};
    std::size_t model{};
    std::size_t paint{};
    unsigned master_volume{};
    // Value-initialized launches use the frontend default, Good.
    CarGraphicsQuality car_graphics{CarGraphicsQuality::good};
    bool realistic_car_shadow{};
    RuntimeEnhancements runtime{};
    FrontendRaceRecord record;

    [[nodiscard]] bool fun() const noexcept { return record.fun_session.has_value(); }
    [[nodiscard]] bool time_trial() const noexcept { return !fun() && !record.versus && !record.championship; }
    [[nodiscard]] std::optional<TourAccess> tour_access() const noexcept {
        return tour_ ? std::optional(tour_->access) : std::nullopt;
    }

  private:
    friend class RaceSession;
    // What a Tour race is worth is decided when it is launched. The menus
    // cannot change it afterwards.
    struct TourRace {
        TourStop stop;
        TourAccess access{TourAccess::locked};
        TourLineUp line_up;
    };
    std::uint64_t launch_id_{};
    std::optional<TourRace> tour_;
};

struct RaceReturn {
    bool keep_running;
    bool save_profile;
    // The accounts behind the results panel. At a league boundary the
    // session already contains the next roster when complete() returns.
    std::optional<decltype(simulation::ChampionshipProgress::ledger)> settled_accounts{};
};

// One owner for the roster between the setup menu and consecutive races.
// No window, timing, file access or QA environment is required here.
class RaceSession {
  public:
    // Called once when Versus options are accepted, before buying a vehicle.
    void begin_versus(const FrontendNavigationState &state, std::uint32_t seed);
    void begin_championship(const FrontendNavigationState &state, std::uint32_t seed);
    // Call when the menus report begin_tour or resume_tour. The Tours stay in
    // the frontend state; `seed` is for the draws of unranked races.
    void begin_tour(FrontendNavigationState &state, std::uint32_t seed);
    void resume_tour(std::uint32_t seed) noexcept { unranked_rng_ = seed; }
    // The waiting panel shows CPU opponents before the last player starts.
    void begin_network(const lan::Session &session);
    void network_opponents(NetworkPanelReport &panel, std::span<const std::string> names) const;
    [[nodiscard]] RaceLaunch prepare(const FrontendNavigationState &state);
    [[nodiscard]] RaceLaunch prepare_network(const FrontendNavigationState &state,
                                             const lan::Session &session,
                                             const LanNavigation &navigation);
    // Call on a private copy. Publish this candidate and its report only
    // after the session confirms every peer's ledger fingerprint.
    [[nodiscard]] lan::Settlement settle_network(PostRaceReport &report, RaceLaunch race,
                                                   RaceReturn *accounting = nullptr);
    // Return the launch record even after cancellation or a window close.
    [[nodiscard]] RaceReturn complete(FrontendNavigationState &state, RaceLaunch race,
                                      RaceExit exit);
    [[nodiscard]] const std::optional<VersusSettings> &versus() const noexcept { return versus_; }
    [[nodiscard]] const std::optional<ChampionshipSession> &championship() const noexcept {
        return championship_;
    }

  private:
    void prepare_tour(const FrontendNavigationState &state, RaceLaunch &race);
    [[nodiscard]] RaceReturn complete_tour(FrontendNavigationState &state, RaceLaunch race,
                                           RaceExit exit);
    // Keep the last committed roster until a launch actually returns.
    std::uint64_t last_launch_{};
    lan::Generation generation_{};
    std::uint32_t network_round_{};
    bool pending_{};
    std::uint32_t unranked_rng_{};
    std::uint32_t arena_rng_{};
    std::uint32_t effects_rng_{};
    std::optional<VersusSettings> versus_;
    std::optional<ChampionshipSession> championship_;
};

// CPU choices, both RNG cursors and the previous grid are part of the
// frozen setup. Session::loaded also includes the canonical human roster.
[[nodiscard]] lan::Digest network_setup_digest(const FrontendRaceRecord &record);

} // namespace mcr::app

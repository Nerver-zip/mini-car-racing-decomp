#pragma once

#include "mcr/app/championship_session.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/simulation/championship.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::app {

// Championship Tour: the original Championship on a map, where every race
// that has been driven stays open. This is new behavior, not a reconstruction.
//
// The campaign itself is an ordinary ChampionshipSession, run by the original
// rules: ten races a league, the same points, prize money, qualification and
// promotion. The Tour only adds what the original forgets: the line-up of
// every race that was driven and the state at the start of the league.

inline constexpr std::size_t tour_race_count =
    simulation::championship_leagues * simulation::championship_races_per_league;

// One race of the campaign, on the road from League A to the Moon.
struct TourStop {
    std::uint8_t league{};
    std::uint8_t race{};
    [[nodiscard]] constexpr std::size_t index() const noexcept {
        return league * simulation::championship_races_per_league + race;
    }
    [[nodiscard]] static constexpr TourStop at(std::size_t index) noexcept {
        return {static_cast<std::uint8_t>(index / simulation::championship_races_per_league),
                static_cast<std::uint8_t>(index % simulation::championship_races_per_league)};
    }
    bool operator==(const TourStop &) const = default;
};

enum class TourAccess : std::uint8_t {
    locked,
    campaign,   // the next race: counts for points, prize money and progress
    unranked, // driven before: nothing of its result is kept but the place
};

// Drivers, cars and starting order of a race, in the eight-driver record of
// the original's saved championship. Its league, money and name cursor are
// not used here.
using TourLineUp = formats::AsphaltDuellSavedChampionship;

struct TourRecord {
    // The campaign result that counts, 1..8. Cleared when the league starts
    // again; 0 while the campaign has not driven the race in this attempt.
    std::uint8_t place{};
    // Best finish so far, unranked races included; 0 for none.
    std::uint8_t best{};
    // The rivals of the last campaign race here. A race opens for good once
    // the campaign has driven it.
    std::optional<TourLineUp> line_up;
    bool operator==(const TourRecord &) const = default;
};

enum class TourLeague : std::uint8_t { locked, open, current, completed };

struct ChampionshipTour {
    ChampionshipSession campaign;
    // The campaign as it entered the current league. A failed qualification
    // returns here, as loading the original's promotion save does.
    ChampionshipSession league_start;
    std::array<TourRecord, tour_race_count> records{};
    // Final position in each league the player has qualified from, else 0.
    std::array<std::uint8_t, simulation::championship_leagues> league_rank{};
    bool won{};

    // Starts the campaign with the car and money the player has just left
    // the car selector with.
    [[nodiscard]] static ChampionshipTour begin(const FrontendNavigationState &state,
                                                std::uint32_t seed);

    // The race that continues the campaign; none once it has been won.
    [[nodiscard]] std::optional<TourStop> next() const noexcept {
        if (won) return std::nullopt;
        return TourStop{static_cast<std::uint8_t>(campaign.progress.league),
                        static_cast<std::uint8_t>(campaign.progress.race)};
    }
    [[nodiscard]] TourAccess access(TourStop stop) const noexcept {
        if (stop.index() >= records.size() ||
            stop.race >= simulation::championship_races_per_league)
            return TourAccess::locked;
        if (next() == stop) return TourAccess::campaign;
        return records[stop.index()].line_up ? TourAccess::unranked : TourAccess::locked;
    }
    [[nodiscard]] TourLeague league(std::uint8_t league) const noexcept {
        if (league >= league_rank.size()) return TourLeague::locked;
        const auto current = next();
        if (current && current->league == league) return TourLeague::current;
        if (league_rank[league] != 0) return TourLeague::completed;
        return records[TourStop{league, 0}.index()].line_up ? TourLeague::open
                                                            : TourLeague::locked;
    }

    [[nodiscard]] ChampionshipDifficulty difficulty() const noexcept {
        switch (campaign.progress.difficulty) {
        case simulation::CpuDifficulty::easy: return ChampionshipDifficulty::easy;
        case simulation::CpuDifficulty::hard: return ChampionshipDifficulty::hard;
        default: return ChampionshipDifficulty::medium;
        }
    }

    // The garage and the money it is paid from always change together.
    void store_garage(const VehicleLoadout &car, std::int32_t credits) {
        campaign.participants[0].car = car;
        campaign.progress.ledger[0].credits = credits;
    }

    // The race as it was driven in the campaign: the same rivals, cars and
    // grid, at the campaign's difficulty. Everything drawn during the race
    // comes from `seed`. The caller puts the player's present car in row 0.
    [[nodiscard]] ChampionshipSession unranked(TourStop stop, std::uint32_t seed) const;
    void record_unranked(TourStop stop, std::uint8_t place) noexcept;

    // Call once after the original settlement has moved `campaign` on.
    // `stop` is the race it settled and `rank` the player's position in the
    // league after it.
    void settled(TourStop stop, TourLineUp line_up, std::uint8_t place, std::uint8_t rank,
                 PostRaceOutcome outcome);
};

// The pilot's Tour, or null.
[[nodiscard]] const ChampionshipTour *frontend_tour(const FrontendNavigationState &state) noexcept;
[[nodiscard]] bool frontend_can_continue_tour(const FrontendNavigationState &state) noexcept;
// The race marked on the Tour screens, and what starting it would be.
[[nodiscard]] TourStop frontend_tour_selection(const FrontendNavigationState &state) noexcept;
[[nodiscard]] TourAccess frontend_tour_access(const FrontendNavigationState &state,
                                              TourStop stop) noexcept;
// Where the garage, the car selector and the options lead back to.
[[nodiscard]] FrontendScreen frontend_game_menu(const FrontendNavigationState &state) noexcept;
// Publish the campaign to the session fields that the garage and the menus
// share with the original Championship, and mark its next race.
void show_frontend_tour(FrontendNavigationState &state);
// Keep what the player has bought. apply_frontend_action calls this after
// every action of a running Tour.
void store_frontend_tour_garage(FrontendNavigationState &state);

} // namespace mcr::app

#include "mcr/app/championship_tour.hpp"

#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {

void note_best(TourRecord &record, std::uint8_t place) noexcept {
    if (place != 0 && (record.best == 0 || place < record.best)) record.best = place;
}

} // namespace

ChampionshipTour ChampionshipTour::begin(const FrontendNavigationState &state,
                                         std::uint32_t seed) {
    if (state.split_championship || state.local_player_count != 1)
        throw std::invalid_argument("a Championship Tour has one player");
    ChampionshipTour tour;
    tour.campaign = ChampionshipSession::create(state, seed);
    tour.store_garage(state.loadout, state.championship_credits);
    tour.league_start = tour.campaign;
    return tour;
}

ChampionshipSession ChampionshipTour::unranked(TourStop stop, std::uint32_t seed) const {
    if (access(stop) != TourAccess::unranked)
        throw std::logic_error("only a race that was driven before can be repeated");
    auto game = ChampionshipSession::from_roster(*records[stop.index()].line_up, seed);
    game.progress.difficulty = campaign.progress.difficulty;
    game.progress.league = stop.league;
    game.progress.race = stop.race;
    game.participants[0] = campaign.participants[0];
    return game;
}

void ChampionshipTour::record_unranked(TourStop stop, std::uint8_t place) noexcept {
    if (access(stop) == TourAccess::unranked) note_best(records[stop.index()], place);
}

void ChampionshipTour::settled(TourStop stop, TourLineUp line_up, std::uint8_t place,
                               std::uint8_t rank, PostRaceOutcome outcome) {
    auto &record = records.at(stop.index());
    record.line_up = std::move(line_up);
    record.place = place;
    note_best(record, place);
    switch (outcome) {
    case PostRaceOutcome::none: return;
    case PostRaceOutcome::new_league:
        league_rank.at(stop.league) = rank;
        league_start = campaign;
        return;
    case PostRaceOutcome::winner:
        league_rank.at(stop.league) = rank;
        won = true;
        return;
    case PostRaceOutcome::not_qualified: {
        // Money, car and rivals go back together, so nothing earned in the
        // failed attempt can be kept and earned again. The random stream goes
        // on: the next attempt is not a copy of this one.
        const auto stream = campaign.objects_rng;
        campaign = league_start;
        campaign.objects_rng = stream;
        for (std::uint8_t race = 0; race < simulation::championship_races_per_league; ++race)
            records[TourStop{stop.league, race}.index()].place = 0;
        return;
    }
    }
}

} // namespace mcr::app

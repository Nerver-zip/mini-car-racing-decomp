#include "championship_results.hpp"

#include "mcr/app/championship_ending.hpp"
#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/world_tour/opponents.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {

PostRaceRow circuit_row(const FrontendRaceRecord::CircuitFinish &entry, std::string name,
                        std::uint8_t emblem, std::int32_t rating_points) {
    const auto &award = entry.award;
    return {std::move(name), award.kills, award.accidents, award.extras, award.rank_credit,
            award.credits(), award.points, emblem, rating_points, entry.participant};
}

void publish_versus_results(FrontendNavigationState &state, VersusSettings &session,
                            const FrontendRaceRecord &record) {
    auto &report = state.post_race;
    report = {};
    report.versus_result = true;
    report.race = ++session.races;
    for (const auto &entry : record.circuit_finish) {
        const auto id = entry.participant;
        auto &points = session.points.at(id);
        points = simulation::add_circuit_score(points, entry.award.points);
        auto row = circuit_row(entry,
            id == 0 ? state.driver_names.at(state.selected_driver_slot) : entry.cpu_name,
            id == 0 ? state.player_emblems[0]
                    : static_cast<std::uint8_t>(session.roster.computers.at(id - 1).paint_variant),
            points);
        // CPUs already spent their awards during RaceDrivers::settle_versus.
        if (id == 0) state.championship_credits = simulation::add_circuit_score(state.championship_credits, row.total);
        report.rows.push_back(std::move(row));
    }
    state.screen = FrontendScreen::race_results;
}

} // namespace

void settle_championship(PostRaceReport &report, ChampionshipSession &game,
                         const FrontendRaceRecord &record,
                         const std::array<std::string, 8> &human_names, RaceReturn &outcome) {
    using namespace simulation;
    auto &progress = game.progress;
    report = {};
    report.race = progress.race + 1;
    report.league = static_cast<std::uint8_t>(progress.league);
    if (record.circuit_finish.size() != game.participants.size())
        throw std::logic_error("incomplete championship results");
    std::array<ChampionshipRaceResultRow, 8> rows{};
    for (const auto &entry : record.circuit_finish)
        rows.at(entry.participant) = entry.award.breakdown;
    apply_championship_race_results(progress.ledger, rows);
    outcome.settled_accounts = progress.ledger;
    std::array<std::int32_t, 8> points{};
    std::array<std::uint8_t, 8> drivers{};
    for (const auto &entry : record.circuit_finish) {
        const auto id = entry.participant;
        const auto &driver = game.participants.at(id);
        drivers[id] = driver.driver_slot;
        points[id] = progress.ledger[id].points;
        report.rows.push_back(circuit_row(entry,
            driver.cpu ? entry.cpu_name : human_names[id],
            driver.paint, points[id]));
    }
    report.qualifying_places = static_cast<std::uint8_t>(championship_highlight_count(
        progress.mode, progress.league, progress.difficulty, points));
    const auto change = game.advance();
    auto sequence = plan_championship_resolution(change, progress, drivers);
    while (const auto *step = sequence.current()) {
        if (step->action == ChampionshipResolutionAction::eliminated_human)
            report.eliminated.push_back(human_names.at(step->participant));
        else
            ++report.ending_playbacks;
        sequence.acknowledge();
    }
    report.eliminated_rows = change.eliminated_humans;
    if (change.outcome == ChampionshipOutcome::eliminated) {
        report.outcome = PostRaceOutcome::not_qualified;
        return;
    }
    if (change.outcome == ChampionshipOutcome::winner) {
        report.outcome = PostRaceOutcome::winner;
        return;
    }
    if (change.outcome == ChampionshipOutcome::promotion) {
        report.outcome = PostRaceOutcome::new_league;
        if (change.save) report.promotion = game.snapshot();
    }
}

namespace {

void publish_championship_results(FrontendNavigationState &state, ChampionshipSession &game,
                                  const FrontendRaceRecord &record, RaceReturn &outcome) {
    using namespace simulation;
    auto &progress = game.progress;
    std::array<std::string, 8> names;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &driver = game.participants[i];
        if (!driver.cpu) names[i] = state.driver_names.at(driver.driver_slot);
    }
    auto &report = state.post_race;
    settle_championship(report, game, record, names, outcome);
    std::array<std::int32_t, 8> points{};
    for (std::size_t i = 0; i < points.size(); ++i) points[i] = progress.ledger[i].points;
    state.championship_menu_rank = static_cast<std::uint8_t>(championship_rank(points, 0U));
    state.screen = FrontendScreen::race_results;
    if (report.outcome == PostRaceOutcome::not_qualified || report.outcome == PostRaceOutcome::winner)
        return;
    state.championship_league = static_cast<std::uint8_t>(progress.league);
    state.championship_race = static_cast<std::uint8_t>(progress.race);
    state.local_turn = 0;
    state.local_player_count = 0;
    state.championship_slots.fill(frontend_no_player);
    for (std::size_t i = 0; i < game.participants.size(); ++i) {
        if (!progress.human[i]) continue;
        const auto &driver = game.participants[i];
        const auto seat = state.local_player_count++;
        state.championship_slots.at(seat) = driver.driver_slot;
        state.player_emblems[seat] = driver.paint;
        state.championship_points[seat] = points[i];
        state.championship_rank[seat] = static_cast<std::uint8_t>(championship_rank(points, i));
        state.local_players[seat] = {true, driver.car.model, progress.ledger[i].credits, driver.car};
    }
    const auto &first = state.local_players.front();
    state.selected_vehicle = first.vehicle;
    state.loadout = first.loadout;
    state.championship_credits = first.credits;
    ++state.course_preview_restarts;
}

void publish_fun_results(FrontendNavigationState &state, const FrontendRaceRecord &record) {
    auto &report = state.post_race;
    report = {};
    report.fun_result = true;
    report.fun_deathmatch_result = record.fun_session->mode == simulation::FunMode::deathmatch;
    for (const auto &standing : record.fun_standings) {
        PostRaceRow row;
        row.kills = standing.eliminations;
        row.total = standing.total();
        row.eliminations_by_rank = standing.eliminations_by_rank;
        row.rank = static_cast<std::int32_t>(standing.rank);
        row.points = standing.score;
        const bool self = standing.participant == 0;
        row.name = self ? state.driver_names.at(state.selected_driver_slot)
                        : "Participant " + std::to_string(standing.participant + 1U);
        row.emblem = self ? state.player_emblems[0] : std::uint8_t{0};
        report.rows.push_back(std::move(row));
    }
    state.screen = FrontendScreen::race_results;
}

} // namespace

void RaceSession::begin_versus(const FrontendNavigationState &state, std::uint32_t seed) {
    const auto money = static_cast<std::uint32_t>(frontend_mode_money(state.versus_money_step));
    auto roster = simulation::make_versus_roster(state.versus_computer, money, seed);
    for (auto &cpu : roster.computers) {
        cpu.paint_variant =
            simulation::versus_cpu_paint(cpu.participant_slot, state.player_emblems[0]);
        cpu.vehicle_resource_id = static_cast<std::uint32_t>(
            formats::asphalt_duell_vehicle_model_resource_id(
                cpu.model_index, static_cast<std::int32_t>(cpu.paint_variant))
                .value());
    }
    const auto rng = roster.final_rng_state;
    versus_ = VersusSettings{cpu_difficulty(state.versus_difficulty),
                             state.versus_laps,
                             money,
                             seed,
                             std::move(roster),
                             rng};
}

void RaceSession::begin_championship(const FrontendNavigationState &state, std::uint32_t seed) {
    championship_ = state.single_player_choice == SinglePlayerChoice::load_championship &&
                            !state.split_championship && state.screen == FrontendScreen::championship_menu
                        ? ChampionshipSession::restore(state, seed)
                        : ChampionshipSession::create(state, seed);
}

void RaceSession::begin_tour(FrontendNavigationState &state, std::uint32_t seed) {
    if (!state.tour.enabled || state.tour.session != TourSession::buying_car)
        throw std::logic_error("no new World Tour to begin");
    state.tour.campaigns.at(state.selected_driver_slot) =
        std::make_shared<const world_tour::Campaign>(world_tour::begin(
            *state.tour.content, cpu_difficulty(state.championship_difficulty), state.loadout,
            state.player_emblems[0], state.championship_credits));
    state.tour.session = TourSession::running;
    state.tour.world = {};
    world_rng_ = seed;
    show_frontend_campaign(state);
}

// The player's car against the drivers of the world, always from the same
// starting places. Only what is drawn during the race differs.
void RaceSession::prepare_world(const FrontendNavigationState &state, RaceLaunch &race) {
    const auto *campaign = frontend_campaign(state);
    const auto *world = frontend_tour_world(state);
    const auto status = frontend_world_state(state, state.tour.world);
    if (state.tour.session != TourSession::running || !campaign || !world ||
        status == world_tour::WorldState::locked)
        throw std::logic_error("this world is not open");
    race.world_ = RaceLaunch::WorldRace{state.tour.world, status};
    auto &record = race.record;
    auto &circuit = record.circuit.emplace();
    circuit.difficulty = campaign->difficulty;
    circuit.laps = world->laps;
    circuit.objects_rng = world_rng_ = world_rng_ * 214013U + 2531011U;
    auto &player = circuit.drivers[0];
    player = {state.selected_driver_slot, campaign->paint, state.loadout, {}};
    for (auto &cpu : world_tour::make_opponents(world->opponents, player.paint)) {
        const auto slot = cpu.participant_slot;
        const auto paint = static_cast<std::uint8_t>(cpu.paint_variant);
        circuit.drivers.at(slot) = {frontend_no_player, paint, {}, std::move(cpu)};
    }
    race.course = world->course;
    race.model = player.car.model;
    race.paint = player.paint;
    record.fun_loadout = player.car;
    record.bindings = state.driver_binding_sets;
    record.local_names[0] = state.driver_names.at(player.driver_slot);
    record.local_inputs[0] = {0U, player.driver_slot, 0U};
}

RaceLaunch RaceSession::prepare(const FrontendNavigationState &state) {
    if (pending_) throw std::logic_error("race already in progress");
    RaceLaunch race;
    race.course = state.selected_course;
    race.model = state.selected_vehicle;
    race.paint = state.player_emblems[0];
    race.master_volume = frontend_volume_master(state.sound_volume);
    race.car_graphics = state.car_graphics_quality;
    race.realistic_car_shadow = state.realistic_car_shadow;
    auto &record = race.record;
    if (state.screen == FrontendScreen::tour_race) {
        prepare_world(state, race);
    } else if (state.screen == FrontendScreen::championship_race) {
        if (!championship_) throw std::logic_error("missing Championship participants");
        // Setup spends credits and race initialization consumes the object
        // stream. Keep both changes local until the launch succeeds.
        auto &game = record.championship.emplace(*championship_);
        race.course = game.course();
        game.prepare_cpus();
        record.bindings = state.driver_binding_sets;
        std::size_t local = 0;
        for (std::size_t i = 0; i < game.participants.size(); ++i) {
            if (!game.progress.human[i]) continue;
            auto &driver = game.participants[i];
            const auto &setup = state.local_players.at(local);
            const bool active = local == state.local_turn;
            driver.car = active ? state.loadout : setup.loadout;
            game.progress.ledger[i].credits = active ? state.championship_credits : setup.credits;
            record.local_names.at(local) = state.driver_names.at(driver.driver_slot);
            // Offline humans start in consecutive participant rows. Replacing
            // an eliminated player with a CPU never renumbers the survivors.
            const auto participant = static_cast<std::uint8_t>(i);
            record.local_inputs.at(local++) = {participant, driver.driver_slot, participant};
        }
        if (local != state.local_player_count) throw std::logic_error("missing Championship driver");
        const auto &first = game.participants.at(record.local_inputs[0].race_row);
        race.model = first.car.model;
        race.paint = first.paint;
        record.fun_loadout = first.car;
    } else if (state.local_mode_session && state.split_screen_mode == SplitScreenMode::versus) {
        if (!versus_) throw std::logic_error("missing Versus participants");
        record.versus = versus_;
        record.fun_loadout = state.loadout;
    } else if (frontend_fun_course_selector(state)) {
        race.course = frontend_fun_world_resource(state.selected_fun_track).value();
        record.fun_session = simulation::FunModeSessionConfig{
            static_cast<simulation::FunMode>(state.fun_game),
            state.fun_time_limit ? simulation::FunLimitKind::minutes
                                 : simulation::FunLimitKind::score,
            state.fun_limit, 1U};
        record.fun_loadout = state.loadout;
        record.fun_equipment = fun_front_refill_state(state.loadout);
    } else if (const auto *league = frontend_experimental_league(state)) {
        const auto index =
            std::min<std::size_t>(state.experimental.track, league->tracks.size() - 1U);
        const auto &track = league->tracks[index];
        race.course = experimental_course_base + index;
        race.experimental = RaceLaunch::Experimental{track.course,
                                                     track.laps,
                                                     index,
                                                     track.seams,
                                                     track.id,
                                                     track.name,
                                                     league->series_of(index),
                                                     track.art};
        if (index < state.experimental.records.size() &&
            state.experimental.records[index].ticks > 0)
            record.best_ticks = state.experimental.records[index].ticks;
    } else if (state.course_record_ticks.at(race.course) > 0) {
        record.best_ticks = state.course_record_ticks.at(race.course);
    }

    // The frontend stores up, left, right, down. The drive loop takes
    // up, down, left, right.
    const auto &keys = state.driver_binding_sets.at(state.selected_driver_slot);
    record.drive_scancodes = {keys[0], keys[3], keys[1], keys[2]};
    record.fun_front_scancodes = {keys[6], keys[7], keys[8]};
    record.fun_rear_scancode = keys[5];
    record.fun_extra_scancode = keys[4];
    race.launch_id_ = ++last_launch_;
    pending_ = true;
    return race;
}

// Only a race that the player has driven to the end leaves anything behind. A
// race that was left before, or that could not start, never happened. After
// the finish the player's place is final, so the race counts even when it is
// left, or the window closed, while the others are still driving.
RaceReturn RaceSession::complete_world(FrontendNavigationState &state, RaceLaunch race,
                                       RaceExit exit) {
    const auto &record = race.record;
    state.screen = FrontendScreen::tour_league;
    const bool keep_running = exit != RaceExit::window_closed;
    if (exit == RaceExit::failed || !record.player_finish.finished) return {keep_running, false};
    RaceOutcome outcome;
    outcome.finished = true;
    outcome.race_ticks = record.player_finish.race_ticks;
    outcome.best_lap = record.player_finish.best_lap;
    outcome.vehicle = static_cast<std::uint8_t>(race.model);
    outcome.date = now_ ? now_() : 0U;
    for (const auto &entry : record.circuit_finish) {
        const auto &driver = record.circuit->drivers.at(entry.participant);
        outcome.rows.push_back({entry.participant,
                                driver.cpu ? entry.cpu_name
                                           : state.driver_names.at(state.selected_driver_slot),
                                driver.paint, entry.award.kills, entry.award.accidents});
        if (entry.participant != 0) continue;
        outcome.place = static_cast<std::uint8_t>(outcome.rows.size());
        outcome.place_money = entry.award.rank_credit;
        outcome.extra_money = entry.award.extras;
    }
    auto &slot = state.tour.campaigns.at(state.selected_driver_slot);
    auto campaign = *slot;
    auto settled =
        world_tour::settle(*state.tour.content, campaign, race.world_->ref, std::move(outcome));
    slot = std::make_shared<const world_tour::Campaign>(std::move(campaign));
    show_frontend_campaign(state);
    state.tour.result = settled;
    state.screen = FrontendScreen::tour_result;
    RaceReturn result{keep_running, true};
    result.world = std::move(settled);
    return result;
}

RaceReturn RaceSession::complete(FrontendNavigationState &state, RaceLaunch race, RaceExit exit) {
    if (race.record.network || !pending_ || race.launch_id_ != last_launch_)
        throw std::logic_error("stale or duplicate race result");
    pending_ = false;
    if (race.world_) return complete_world(state, std::move(race), exit);
    auto &record = race.record;
    if (exit == RaceExit::failed) {
        state.screen = record.championship ? FrontendScreen::championship_menu
                                           : FrontendScreen::course_selector;
        return {true, false};
    }
    // Pause result 0x430 caches the interrupted race order. Selectors
    // 1, 5 and 6 all award that order through 0x41b059 and 0x419aa5.
    if (record.championship || record.versus) {
        const bool campaign = record.championship.has_value();
        if (campaign) championship_ = std::exchange(record.championship, std::nullopt);
        else versus_ = std::exchange(record.versus, std::nullopt);
        if (exit != RaceExit::finished && exit != RaceExit::cancelled) return {false, false};
        RaceReturn outcome{true, false};
        if (campaign) publish_championship_results(state, *championship_, record, outcome);
        else publish_versus_results(state, *versus_, record);
        return outcome;
    }
    const bool save = race.time_trial() && record.improved && record.best_ticks;
    if (save && race.experimental) {
        auto &records = state.experimental.records;
        if (records.size() <= race.experimental->track)
            records.resize(race.experimental->track + 1U);
        records[race.experimental->track] = {*record.best_ticks,
                                             state.driver_names.at(state.selected_driver_slot)};
    } else if (save) {
        state.course_record_ticks.at(race.course) = *record.best_ticks;
        state.course_record_drivers.at(race.course) =
            state.driver_names.at(state.selected_driver_slot);
    }
    state.screen = FrontendScreen::time_trial_race;
    if (exit == RaceExit::cancelled && !race.fun()) {
        (void)apply_frontend_action(state, FrontendAction::escape_from_time_trial);
        (void)apply_frontend_action(state, FrontendAction::pause_cancel_race);
    } else if (exit == RaceExit::finished || (race.fun() && exit == RaceExit::cancelled)) {
        if (race.fun() && !record.fun_standings.empty()) {
            publish_fun_results(state, record);
        } else {
            (void)apply_frontend_action(state, FrontendAction::finish_time_trial);
        }
    } else {
        return {false, save};
    }
    return {true, save};
}

} // namespace mcr::app

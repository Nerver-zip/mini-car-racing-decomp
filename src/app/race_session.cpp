#include "mcr/app/race_session.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <bit>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {

simulation::CpuDifficulty cpu_difficulty(ChampionshipDifficulty difficulty) {
    switch (difficulty) {
    case ChampionshipDifficulty::easy: return simulation::CpuDifficulty::easy;
    case ChampionshipDifficulty::hard: return simulation::CpuDifficulty::hard;
    default: return simulation::CpuDifficulty::medium;
    }
}

std::int32_t add_score(std::int32_t value, std::int32_t delta) noexcept {
    return std::bit_cast<std::int32_t>(std::uint32_t(value) + std::uint32_t(delta));
}

void publish_versus_results(FrontendNavigationState &state, VersusSettings &session,
                            const FrontendRaceRecord &record) {
    auto &report = state.post_race;
    report = {};
    report.versus_result = true;
    report.race = ++session.races;
    for (const auto &entry : record.versus_finish) {
        PostRaceRow row;
        const auto id = entry.participant;
        row.participant = id;
        row.name = id == 0 ? state.driver_names.at(state.selected_driver_slot) : entry.cpu_name;
        row.emblem =
            id == 0 ? state.player_emblems[0]
                    : static_cast<std::uint8_t>(session.roster.computers.at(id - 1).paint_variant);
        row.kills = entry.award.kills;
        row.accidents = entry.award.accidents;
        row.extras = entry.award.extras;
        row.rank = entry.award.rank_credit;
        row.total = entry.award.credits();
        row.points = entry.award.points;
        auto &points = session.points.at(id);
        points = add_score(points, row.points);
        row.rating_points = points;
        // CPUs already spent their awards during RaceDrivers::settle_versus.
        if (id == 0) state.championship_credits = add_score(state.championship_credits, row.total);
        report.rows.push_back(std::move(row));
    }
    state.screen = FrontendScreen::race_results;
}

void publish_fun_results(FrontendNavigationState &state, const FrontendRaceRecord &record) {
    auto &report = state.post_race;
    report = {};
    report.fun_result = true;
    report.fun_deathmatch_result = record.fun_session->mode == simulation::FunMode::deathmatch;
    for (const auto &standing : record.fun_standings) {
        PostRaceRow row;
        // FUN-MODE-RULE-STATIC, prepared duel. The displayed kill total
        // counts credited eliminations. Self-destruction display is unverified.
        row.kills = static_cast<std::int32_t>(standing.eliminations);
        row.total = row.kills;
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

RaceLaunch RaceSession::prepare(const FrontendNavigationState &state) {
    RaceLaunch race;
    race.course = state.selected_course;
    race.model = state.selected_vehicle;
    race.paint = state.player_emblems[0];
    race.master_volume = frontend_volume_master(state.sound_volume);
    race.car_graphics = state.car_graphics_quality;
    race.realistic_car_shadow = state.realistic_car_shadow;
    auto &record = race.record;
    if (state.local_mode_session && state.split_screen_mode == SplitScreenMode::versus) {
        if (!versus_) throw std::logic_error("missing Versus participants");
        record.versus = std::exchange(versus_, std::nullopt);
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
    return race;
}

RaceReturn RaceSession::complete(FrontendNavigationState &state, RaceLaunch race, RaceExit exit) {
    auto &record = race.record;
    const bool save = race.time_trial() && record.improved && record.best_ticks;
    if (save) {
        state.course_record_ticks.at(race.course) = *record.best_ticks;
        state.course_record_drivers.at(race.course) =
            state.driver_names.at(state.selected_driver_slot);
    }
    const bool versus = record.versus.has_value();
    if (versus) versus_ = std::exchange(record.versus, std::nullopt);

    state.screen = FrontendScreen::time_trial_race;
    if (exit == RaceExit::cancelled && !race.fun()) {
        (void)apply_frontend_action(state, FrontendAction::escape_from_time_trial);
        (void)apply_frontend_action(state, FrontendAction::pause_cancel_race);
    } else if (exit == RaceExit::finished || (race.fun() && exit == RaceExit::cancelled)) {
        if (versus) {
            publish_versus_results(state, *versus_, record);
        } else if (race.fun() && !record.fun_standings.empty()) {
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

#include "mcr/app/championship_session.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/championship_restore.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {
using namespace simulation;

OriginalCpuSetupMode setup_mode(ChampionshipMode mode) {
    return mode == ChampionshipMode::single ? OriginalCpuSetupMode::championship_single_player
                                           : OriginalCpuSetupMode::championship_local_multiplayer;
}

formats::AsphaltDuellSavedCar cpu_car(const OriginalVersusCpuParticipant& cpu) {
    formats::AsphaltDuellSavedCar car;
    car.model = static_cast<std::int32_t>(cpu.model_index);
    car.emblem = static_cast<std::int32_t>(cpu.paint_variant);
    car.armor = static_cast<std::int32_t>(cpu.armor);
    car.tires = static_cast<std::int32_t>(cpu.tires);
    car.motor = static_cast<std::int32_t>(cpu.motor);
    car.special = cpu.special_id;
    car.back = {cpu.rear_id, static_cast<std::int32_t>(cpu.rear_level)};
    car.extra = {cpu.extra_id, static_cast<std::int32_t>(cpu.extra_level)};
    for (std::size_t i = 0; i < car.front.size(); ++i)
        car.front[i] = {cpu.front_ids[i], static_cast<std::int32_t>(cpu.front_levels[i])};
    return car;
}

void install_cpu(ChampionshipSession& session, OriginalVersusCpuParticipant cpu) {
    const auto id = cpu.participant_slot;
    auto& participant = session.participants.at(id);
    participant.driver_slot = frontend_no_player;
    participant.paint = static_cast<std::uint8_t>(cpu.paint_variant);
    participant.car = championship_loadout(cpu_car(cpu));
    session.progress.ledger[id].credits = cpu.credits;
    participant.cpu = std::move(cpu);
}

ChampionshipSession make_roster(std::span<const std::uint8_t> emblems, CpuDifficulty difficulty,
                                ChampionshipMode mode, std::uint32_t seed) {
    if (emblems.empty() || emblems.size() > 8 || difficulty > CpuDifficulty::hard)
        throw std::invalid_argument("invalid Championship roster");
    const auto players = emblems.size();
    ChampionshipSession session;
    auto& progress = session.progress;
    progress.mode = mode;
    progress.difficulty = difficulty;
    progress.starting_money = 11500;
    std::array<std::int32_t, 8> paints;
    paints.fill(-1);
    for (std::size_t i = 0; i < players; ++i) {
        auto& row = session.participants[i];
        progress.human[i] = true;
        progress.ledger[i].credits = progress.starting_money;
        paints[i] = row.paint = emblems[i];
    }
    constexpr std::array<std::uint32_t, 8> slots{0, 1, 2, 3, 4, 5, 6, 7};
    auto roster = original_championship_cpu_roster({
        setup_mode(progress.mode), std::span(slots).subspan(players), paints,
        static_cast<std::uint32_t>(progress.difficulty), 0,
        static_cast<std::uint32_t>(progress.starting_money), seed});
    if (!roster) throw std::invalid_argument("invalid Championship setup");
    progress.next_profile = roster->next_profile_cursor;
    session.objects_rng = roster->final_rng_state;
    for (auto& cpu : roster->computers) {
        // 0x419216..26 advances the cursor only on automatic assignment.
        session.paint_cursor = std::max(session.paint_cursor,
                                        static_cast<std::uint8_t>(cpu.paint_variant));
        install_cpu(session, std::move(cpu));
    }
    return session;
}

} // namespace

ChampionshipSession ChampionshipSession::create(const FrontendNavigationState& state,
                                                 std::uint32_t seed) {
    const auto players = state.local_player_count;
    if (state.network_session || state.local_mode_session || players == 0 ||
        players > frontend_local_player_limit || (!state.split_championship && players != 1))
        throw std::invalid_argument("invalid offline Championship roster");
    auto session = make_roster(std::span(state.player_emblems).first(players),
                               cpu_difficulty(state.championship_difficulty),
                               state.split_championship ? ChampionshipMode::local : ChampionshipMode::single,
                               seed);
    for (std::size_t i = 0; i < players; ++i)
        session.participants[i].driver_slot = frontend_player_slot(state, i);
    return session;
}

ChampionshipSession ChampionshipSession::create_network(
    std::span<const std::uint8_t> paints, simulation::CpuDifficulty difficulty, std::uint32_t seed) {
    return make_roster(paints, difficulty, ChampionshipMode::local, seed);
}

ChampionshipSession ChampionshipSession::restore(const FrontendNavigationState& state,
                                                  std::uint32_t seed) {
    const auto& save = state.saved_championships.at(state.selected_driver_slot);
    if (!save.usable || !save.roster || state.network_session || state.split_championship ||
        state.local_player_count != 1)
        throw std::invalid_argument("missing saved Championship participants");
    auto game = from_roster(*save.roster, seed);
    game.progress.difficulty = static_cast<CpuDifficulty>(save.roster->difficulty);
    game.progress.league = save.roster->league;
    game.participants[0] = {state.selected_driver_slot, save.emblem, save.loadout, {}};
    // Paint cursor comes from automatic provisional assignments before loading.
    game.paint_cursor = state.driver_emblems.at(state.selected_driver_slot) >= 1 &&
                        state.driver_emblems.at(state.selected_driver_slot) <= 7 ? 8 : 7;
    return game;
}

ChampionshipSession ChampionshipSession::from_roster(
    const formats::AsphaltDuellSavedChampionship& roster, std::uint32_t seed) {
    // The saved record starts at League B, but the rows of any league have
    // the same form.
    auto rows = roster;
    rows.league = 1;
    auto restored = original_championship_restore(rows, seed);
    if (!restored) throw std::invalid_argument("invalid saved Championship");
    ChampionshipSession game;
    game.progress.mode = ChampionshipMode::single;
    game.progress.starting_money = 11500;
    game.progress.next_profile = restored->next_driver;
    game.objects_rng = restored->rng_state_after;
    for (auto& row : restored->participants) {
        const auto id = row.slot;
        game.starts.slots.at(id) = static_cast<std::size_t>(row.start_slot);
        if (row.cpu) {
            install_cpu(game, std::move(*row.cpu));
        } else if (id == 0) {
            game.participants[0] = {frontend_no_player, static_cast<std::uint8_t>(row.car.emblem),
                                    championship_loadout(row.car), {}};
            game.progress.ledger[0].credits = row.credits;
        } else {
            throw std::invalid_argument("vacant saved Championship CPU");
        }
    }
    return game;
}

void ChampionshipSession::prepare_cpus() {
    // 0x4196ff runs the purchase pass after the menus. In particular the
    // promotion snapshot still contains the unspent last-race award.
    for (std::size_t i = 0; i < participants.size(); ++i) {
        auto& row = participants[i];
        if (!row.cpu) continue;
        row.cpu->credits = progress.ledger[i].credits;
        advance_versus_cpu(*row.cpu, 0);
        row.car = championship_loadout(cpu_car(*row.cpu));
        progress.ledger[i].credits = row.cpu->credits;
    }
}

std::size_t ChampionshipSession::course() const {
    return championship_course(progress.league, progress.race).value();
}

formats::AsphaltDuellSavedChampionship ChampionshipSession::snapshot() const {
    if (progress.mode != ChampionshipMode::single || progress.race != 0 ||
        progress.league == 0 || progress.league >= championship_leagues || !progress.human[0])
        throw std::logic_error("no single-player promotion to save");
    return roster();
}

formats::AsphaltDuellSavedChampionship ChampionshipSession::roster() const {
    formats::AsphaltDuellSavedChampionship save;
    save.league = static_cast<std::uint8_t>(progress.league);
    save.difficulty = static_cast<std::uint8_t>(progress.difficulty);
    save.next_driver = progress.next_profile;
    for (std::size_t i = 0; i < participants.size(); ++i) {
        const auto& p = participants[i];
        save.money[i] = progress.ledger[i].credits;
        save.order[i] = static_cast<std::int32_t>(starts.slots[i]);
        save.driver_ids[i] = p.cpu ? static_cast<std::int32_t>(p.cpu->profile_id) : -1;
        save.cars[i] = p.cpu ? cpu_car(*p.cpu) : championship_car(p.car, p.paint);
    }
    return save;
}

simulation::ChampionshipTransition ChampionshipSession::advance() {
    std::array<std::int32_t, 8> equipment{};
    for (std::size_t i = 0; i < participants.size(); ++i) {
        const auto& row = participants[i];
        const auto car = row.cpu ? championship_loadout(cpu_car(*row.cpu)) : row.car;
        equipment[i] = frontend_vehicle_prices.at(car.model) + garage_money_spent(car);
    }
    auto transition = advance_championship(progress, equipment);
    for (std::size_t i = 0; i < participants.size(); ++i) {
        const auto profile = transition.replacement_profiles[i];
        if (profile < 0) continue;
        // 0x41c0bf..110 first releases the replaced paint, then cycles
        // through all 13 variants until no other row uses the candidate.
        do {
            paint_cursor = static_cast<std::uint8_t>((paint_cursor + 1U) % 13U);
        } while (std::any_of(participants.begin(), participants.end(), [&](const auto& row) {
            return &row != &participants[i] && row.paint == paint_cursor;
        }));
        auto replacement = original_cpu_participant({
            setup_mode(progress.mode), static_cast<std::uint32_t>(i),
            static_cast<std::uint32_t>(profile), progress.league, paint_cursor,
            static_cast<std::uint32_t>(transition.replacement_budget), objects_rng});
        if (!replacement) throw std::logic_error("invalid Championship replacement");
        objects_rng = replacement->final_rng_state;
        install_cpu(*this, std::move(replacement->participant));
    }
    return transition;
}

} // namespace mcr::app

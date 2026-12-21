#include "championship_results.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"

#include "mcr/app/frontend_lan.hpp"
#include "mcr/lan/digest.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {
using namespace simulation;

VersusSettings versus_grid(const lan::Room &room) {
    const auto &settings = room.settings;
    const auto money = static_cast<std::uint32_t>(frontend_mode_money(settings.money));
    const auto humans = room.drivers.size();
    std::array<std::uint32_t, 7> slots{};
    std::iota(slots.begin(), slots.end(), static_cast<std::uint32_t>(humans));
    auto roster = original_versus_cpu_roster(
        {std::span(slots).first(settings.computers), {}, 0, 0, money, room.seed});
    if (!roster)
        throw std::logic_error("invalid network Versus roster");
    // Selector 6 reserves all human emblems before assigning positive CPU paints.
    std::array<bool, 13> used{};
    for (const auto &d : room.drivers)
        used.at(d.identity.emblem) = true;
    for (auto &cpu : roster->computers) {
        auto paint = std::find(used.begin() + 1, used.end(), false);
        if (paint == used.end())
            throw std::logic_error("no unused paint");
        *paint = true;
        cpu.paint_variant = static_cast<std::uint32_t>(paint - used.begin());
        cpu.vehicle_resource_id =
            original_cpu_vehicle_resource_id(cpu.model_index, cpu.paint_variant).value();
    }
    const auto rng = roster->final_rng_state;
    return {static_cast<CpuDifficulty>(settings.difficulty),
            settings.laps,
            money,
            room.seed,
            std::move(*roster),
            rng};
}

void hash_cpu(lan::Hash &h, const OriginalVersusCpuParticipant &cpu) {
    h.add(cpu.participant_slot);
    h.add(cpu.profile_id);
    h.add(cpu.car_choice);
    h.add(cpu.car_category);
    h.add(cpu.model_index);
    h.add(cpu.paint_variant);
    h.add(cpu.vehicle_resource_id);
    h.add(cpu.credits);
    h.add(cpu.front_ids);
    h.add(cpu.front_levels);
    h.add(cpu.rear_id);
    h.add(cpu.extra_id);
    h.add(cpu.special_id);
    h.add(cpu.rear_level);
    h.add(cpu.extra_level);
    h.add(cpu.motor);
    h.add(cpu.tires);
    h.add(cpu.armor);
    h.add(static_cast<std::uint32_t>(cpu.pending_purchases.size()));
    for (const auto &p : cpu.pending_purchases) {
        h.add(p.kind);
        h.add(p.id);
        h.add(p.level);
    }
}

void hash_grid(lan::Hash &h, const VersusGridState &grid) {
    for (auto slot : grid.slots)
        h.add(static_cast<std::uint8_t>(slot));
    for (const auto &d : grid.drivers) {
        h.add(d.face);
        h.add(d.up);
        h.add(d.barrier_longitudinal);
        h.add(d.oil_spin_dir);
        h.add(d.last_segment_t);
        h.add(d.render_anchor);
        h.add(d.controller.path);
        h.add(d.controller.nearby_count);
        h.add(d.controller.nearest);
    }
}

void hash_versus(lan::Hash &h, const VersusSettings &game) {
    h.add(game.seed);
    h.add(game.objects_rng);
    h.add(game.roster.final_rng_state);
    h.add(game.roster.next_profile_cursor);
    h.add(game.races);
    h.add(game.points);
    hash_grid(h, game.starts);
    for (const auto &cpu : game.roster.computers)
        hash_cpu(h, cpu);
}

void hash_championship(lan::Hash &h, const ChampionshipSession &game) {
    const auto &p = game.progress;
    h.add(static_cast<std::uint8_t>(p.mode));
    h.add(static_cast<std::uint32_t>(p.difficulty));
    h.add(p.league);
    h.add(p.race);
    h.add(p.next_profile);
    h.add(p.starting_money);
    h.add(p.human);
    h.add(game.objects_rng);
    h.add(game.paint_cursor);
    hash_grid(h, game.starts);
    for (std::size_t i = 0; i < game.participants.size(); ++i) {
        const auto &row = game.participants[i];
        h.add(row.paint);
        h.add(p.ledger[i].credits);
        h.add(p.ledger[i].points);
        h.add(p.ledger[i].cumulative_fields);
        if (row.cpu)
            hash_cpu(h, *row.cpu);
    }
}

void publish_versus(PostRaceReport &report, VersusSettings &game, const FrontendRaceRecord &record,
                    lan::Settlement &result) {
    const auto &drivers = record.network->setup.drivers;
    report.versus_result = true;
    report.race = ++game.races;
    for (const auto &entry : record.circuit_finish) {
        const auto id = entry.participant;
        const auto &a = entry.award;
        auto &points = game.points.at(id);
        points = add_circuit_score(points, a.points);
        const bool human = id < drivers.size();
        if (human) {
            auto &account = result.humans.at(id);
            account.credits = add_circuit_score(account.credits, a.credits());
            account.points = points;
        }
        const std::uint8_t paint =
            human ? drivers[id].identity.emblem
                  : static_cast<std::uint8_t>(
                        game.roster.computers.at(id - drivers.size()).paint_variant);
        report.rows.push_back({human ? lan_caption(drivers[id].identity.name) : entry.cpu_name,
                               a.kills, a.accidents, a.extras, a.rank_credit, a.credits(), a.points,
                               paint, points, id});
    }
}

void publish_fun(PostRaceReport &report, const FrontendRaceRecord &record,
                 lan::Settlement &result) {
    report.fun_result = true;
    report.race = record.network->round;
    report.fun_deathmatch_result = record.fun_session->mode == FunMode::deathmatch;
    for (const auto &standing : record.fun_standings) {
        const auto id = standing.participant;
        const auto &d = record.network->setup.drivers.at(id);
        auto &points = result.humans.at(id).points;
        points = add_circuit_score(points, standing.score);
        report.rows.push_back({lan_caption(d.identity.name), standing.eliminations,
                               standing.self_destructions, 0, static_cast<int>(standing.rank),
                               standing.total(), standing.score, d.identity.emblem, points, id,
                               standing.eliminations_by_rank});
    }
}
} // namespace

lan::Digest network_setup_digest(const FrontendRaceRecord &record) {
    lan::Hash h;
    if (record.versus)
        hash_versus(h, *record.versus);
    if (record.championship)
        hash_championship(h, *record.championship);
    if (record.fun_session)
        h.add(record.arena_rng);
    return h.value();
}

void RaceSession::begin_network(const lan::Session &session) {
    if (generation_ == session.generation())
        return;
    if (pending_ || session.round() > 1 ||
        (session.phase() != lan::Phase::garage && session.phase() != lan::Phase::loading))
        throw std::logic_error("network roster outside setup");
    const auto &room = session.room();
    generation_ = session.generation();
    network_round_ = 0;
    effects_rng_ = 0;
    versus_.reset();
    championship_.reset();
    if (room.settings.mode == lan::Mode::versus)
        versus_ = versus_grid(room);
    if (room.settings.mode == lan::Mode::championship) {
        std::array<std::uint8_t, lan::max_drivers> paints{};
        std::ranges::transform(room.drivers, paints.begin(), [](const lan::Driver &driver) {
            return driver.identity.emblem;
        });
        championship_ = ChampionshipSession::create_network(
            std::span(paints).first(room.drivers.size()),
            static_cast<CpuDifficulty>(room.settings.difficulty), room.seed);
    }
    if (lan::fun(room.settings.mode)) {
        FunGameplayRng rng;
        rng.seed_once(room.seed);
        arena_rng_ = rng.state_value();
    }
}

void RaceSession::network_opponents(NetworkPanelReport &panel,
                                    std::span<const std::string> names) const {
    const auto show = [&](const OriginalVersusCpuParticipant &cpu) {
        NetworkPanelRow opponent{};
        opponent.name = cpu.profile_id < names.size()
                            ? names[cpu.profile_id]
                            : "CPU " + std::to_string(cpu.participant_slot);
        opponent.emblem = static_cast<std::uint8_t>(cpu.paint_variant);
        if (cpu.participant_slot > panel.rows.size())
            throw std::logic_error("missing network panel participant");
        if (cpu.participant_slot == panel.rows.size())
            panel.rows.push_back(std::move(opponent));
        else
            panel.rows[cpu.participant_slot] = std::move(opponent);
    };
    if (versus_)
        for (const auto &cpu : versus_->roster.computers)
            show(cpu);
    if (championship_) {
        for (const auto &row : championship_->participants)
            if (row.cpu)
                show(*row.cpu);
    }
}

RaceLaunch RaceSession::prepare_network(const FrontendNavigationState &state,
                                        const lan::Session &session, const LanNavigation &menu) {
    if (pending_ || session.phase() != lan::Phase::loading)
        throw std::logic_error("network launch outside loading");
    begin_network(session);
    const auto &room = session.room();
    if (session.round() != network_round_ + 1)
        throw std::logic_error("nonconsecutive network launch");

    RaceLaunch race;
    race.master_volume = frontend_volume_master(state.sound_volume);
    race.car_graphics = state.car_graphics_quality;
    race.realistic_car_shadow = state.realistic_car_shadow;
    race.course = room.course;
    auto &record = race.record;
    record.network.emplace(LanRace{room, session.id(), session.round()});
    record.bindings = state.driver_binding_sets;
    if (championship_) {
        auto &game = record.championship.emplace(*championship_);
        if (game.course() != room.course)
            throw std::logic_error("wrong Championship course");
        game.prepare_cpus();
    }
    std::size_t local = 0;
    for (std::size_t i = 0; i < room.drivers.size(); ++i) {
        const auto &d = room.drivers[i];
        if (record.championship && record.championship->progress.human.at(i) != d.active)
            throw std::logic_error("wrong Championship survivor");
        if (!d.active)
            continue;
        if (!d.car)
            throw std::logic_error("missing purchased vehicle");
        if (record.championship) {
            auto &game = *record.championship;
            auto &driver = game.participants.at(i);
            driver.driver_slot = menu.slot(d);
            driver.car = *d.car;
            game.progress.ledger[i].credits = d.credits;
        }
        if (d.peer != session.id())
            continue;
        if (menu.slot(d) == frontend_no_player)
            throw std::logic_error("missing local binding");
        record.local_inputs.at(local) = {static_cast<std::uint8_t>(i), menu.slot(d), d.seat};
        record.local_names.at(local++) = lan_caption(d.identity.name);
    }
    // A peer leaves after its last seat fails to qualify (0x419d97), so
    // every launch has at least one local driver.
    const auto row = championship_local_race_row(record.local_inputs, room.drivers.size());
    if (!row)
        throw std::logic_error("network grid without a local seat");
    const auto player = *row;
    const auto &primary = room.drivers.at(player);
    if (record.championship) {
        const auto &driver = record.championship->participants.at(player);
        record.fun_loadout = driver.car;
        race.paint = driver.paint;
    } else {
        record.fun_loadout = primary.car;
        race.paint = primary.identity.emblem;
    }
    race.model = record.fun_loadout.value().model;
    if (versus_) {
        record.versus = versus_;
    } else if (lan::fun(room.settings.mode)) {
        race.course = frontend_fun_world_resource(room.course).value();
        const auto mode = static_cast<FunMode>(static_cast<unsigned>(room.settings.mode) -
                                               static_cast<unsigned>(lan::Mode::deathmatch));
        record.fun_session = FunModeSessionConfig{
            mode, room.settings.minutes ? FunLimitKind::minutes : FunLimitKind::score,
            room.settings.limit, room.drivers.size()};
        record.arena_rng = arena_rng_;
        record.fun_equipment = fun_front_refill_state(*primary.car);
    } else if (!record.championship)
        throw std::logic_error("missing network Championship roster");
    record.effects_rng = effects_rng_;
    race.launch_id_ = ++last_launch_;
    pending_ = true;
    return race;
}

lan::Settlement RaceSession::settle_network(PostRaceReport &report, RaceLaunch race,
                                                   RaceReturn *accounting) {
    const auto &record = race.record;
    if (!record.network || !pending_ || race.launch_id_ != last_launch_)
        throw std::logic_error("duplicate or stale network result");
    const auto &room = record.network->setup;
    const auto count = record.championship ? record.championship->participants.size()
                                           : room.drivers.size() + room.settings.computers;
    std::array<bool, lan::max_drivers> accounted{};
    const auto account = [&](std::size_t id) {
        if (id >= count || std::exchange(accounted[id], true))
            throw std::logic_error("duplicate or invalid participant result");
    };
    if ((race.fun() ? record.fun_standings.size() : record.circuit_finish.size()) != count)
        throw std::logic_error("incomplete network result");
    lan::Hash h;
    h.add(record.network->round);
    for (const auto &s : record.fun_standings)
        account(s.participant);
    for (const auto &entry : record.circuit_finish) {
        account(entry.participant);
        h.add(entry.award.breakdown.fields);
    }
    pending_ = false;
    ++network_round_;
    effects_rng_ = record.effects_rng;
    h.add(effects_rng_);
    lan::Settlement result;
    for (const auto &d : room.drivers)
        result.humans.push_back({d.id, d.credits, d.points, d.active});
    report = {};
    if (record.versus) {
        versus_ = std::move(race.record.versus);
        publish_versus(report, *versus_, record, result);
        hash_versus(h, *versus_);
    } else if (record.championship) {
        championship_ = std::move(race.record.championship);
        std::array<std::string, 8> names;
        for (std::size_t i = 0; i < room.drivers.size(); ++i)
            names[i] = lan_caption(room.drivers[i].identity.name);
        RaceReturn outcome{};
        settle_championship(report, *championship_, record, names, outcome);
        if (accounting)
            *accounting = outcome;
        const auto &progress = championship_->progress;
        for (std::size_t i = 0; i < result.humans.size(); ++i) {
            auto &human = result.humans[i];
            if (!human.active)
                continue;
            human.active = progress.human[i];
            const auto &account = human.active ? progress.ledger[i] : outcome.settled_accounts->at(i);
            human.credits = account.credits;
            human.points = account.points;
        }
        result.terminal = report.outcome == PostRaceOutcome::not_qualified ||
                          report.outcome == PostRaceOutcome::winner;
        h.add(static_cast<std::uint8_t>(report.outcome));
        h.add(report.qualifying_places);
        hash_championship(h, *championship_);
    } else if (record.fun_session) {
        arena_rng_ = record.arena_rng;
        h.add(arena_rng_);
        publish_fun(report, record, result);
    }
    for (const auto &row : report.rows) {
        h.add(static_cast<std::uint8_t>(row.participant));
        h.add(row.emblem);
        h.add(row.kills);
        h.add(row.accidents);
        h.add(row.extras);
        h.add(row.rank);
        h.add(row.total);
        h.add(row.points);
        h.add(row.rating_points);
        for (int cell : row.eliminations_by_rank)
            h.add(cell);
    }
    result.ledger = h.value();
    return result;
}
} // namespace mcr::app

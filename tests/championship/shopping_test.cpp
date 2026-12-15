#include "mcr/app/championship_session.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {

using namespace mcr::simulation;
using Mode = OriginalCpuSetupMode;

// Project the same installed row that contributes to a promotion budget.
std::int32_t installed_value(const OriginalVersusCpuParticipant& cpu) {
    mcr::app::ChampionshipSession game{};
    game.progress.mode = ChampionshipMode::single;
    game.progress.human[0] = true;
    game.progress.league = 1;
    game.participants.at(cpu.participant_slot).cpu = cpu;
    game.progress.ledger.at(cpu.participant_slot).credits = cpu.credits;
    const auto save = game.snapshot();
    if (!save.valid()) throw std::runtime_error("invalid saved CPU car");
    return mcr::app::garage_money_spent(
        mcr::app::championship_loadout(save.cars.at(cpu.participant_slot)));
}

void state(const OriginalVersusCpuParticipant& p) {
    std::cout << "C " << p.model_index << ' ' << p.paint_variant << ' ' << p.armor
              << ' ' << p.special_id << ' ' << p.tires << ' ' << p.motor;
    for (std::size_t i = 0; i < p.front_ids.size(); ++i)
        std::cout << ' ' << p.front_ids[i] << ' ' << p.front_levels[i];
    std::cout << ' ' << p.rear_id << ' ' << p.rear_level << ' ' << p.extra_id << ' '
              << p.extra_level << ' ' << p.credits << ' ' << installed_value(p)
              << ' ' << p.pending_purchases.size();
    for (const auto& item : p.pending_purchases)
        std::cout << ' ' << item.kind << ' ' << item.id << ' ' << item.level;
    std::cout << '\n';
}

void choices(const OriginalVersusCpuParticipant& p, std::uint32_t after) {
    std::cout << "D " << after << ' ' << p.purchase_draws.size();
    for (const auto& draw : p.purchase_draws)
        std::cout << ' ' << draw.site_va << ' ' << draw.state_before << ' ' << draw.value << ' ' << draw.state_after;
    std::cout << '\n';
}

void rebuild(OriginalVersusCpuParticipant& cpu, std::uint32_t& seed) {
    auto rebuilt = original_cpu_rebuild_purchase_queue(std::move(cpu), seed);
    if (!rebuilt) throw std::runtime_error("invalid restored purchases");
    cpu = std::move(rebuilt->participant);
    seed = rebuilt->final_rng_state;
    choices(cpu, seed);
    state(cpu);
}

void shop(OriginalVersusCpuParticipant& cpu, int award) {
    advance_versus_cpu(cpu, award);
    state(cpu);
}

void scenario(Mode mode, std::uint32_t profile, std::uint32_t band,
              std::uint32_t balance, std::uint32_t seed) {
    const auto slot = 1U + (profile + band) % 7U;
    auto row = original_cpu_participant({mode, slot, profile, band, slot + 1U, balance, seed});
    if (!row) throw std::runtime_error("invalid initial purchases");
    auto cpu = std::move(row->participant);
    std::cout << "N " << static_cast<unsigned>(mode) << ' ' << slot << ' ' << profile
              << ' ' << band << ' ' << balance << ' ' << seed << '\n';
    choices(cpu, row->final_rng_state);
    state(cpu);
    if (mode == Mode::championship_restore_preload) return;
    for (const auto award : {0, 1200, 6000, 250000}) {
        std::cout << "S " << award << '\n';
        shop(cpu, award);
        if (mode != Mode::championship_single_player) continue;
        rebuild(cpu, seed);
    }
}

// Model 6 supports all five rear items. Keep its other slots full and
// inspect both the queue left after shopping and a second restore.
void installed_rear(std::int32_t id, std::uint32_t level) {
    OriginalVersusCpuParticipant cpu;
    cpu.participant_slot = 1;
    cpu.model_index = 6;
    cpu.paint_variant = 2;
    cpu.front_ids = {0, 1, -1};
    cpu.front_levels = {5, 5, 0};
    cpu.motor = cpu.armor = cpu.tires = 5;
    cpu.special_id = 1;
    cpu.extra_id = 0;
    cpu.extra_level = 5;
    cpu.rear_id = id;
    cpu.rear_level = level;
    cpu.credits = 250000;
    std::uint32_t seed = 10000;
    std::cout << "L " << id << ' ' << level << '\n';
    rebuild(cpu, seed);
    shop(cpu, 0);
    rebuild(cpu, seed);
}
// Use a partly filled car to force the restore-only selection site. The
// same RNG value from the fresh-car call would be the wrong observation.
void check_restore() {
    const auto provisional = original_cpu_participant(
        {Mode::championship_restore_preload, 3, 2, 7, 4, 11500, 10000});
    if (!provisional || provisional->participant.car_category != 3 ||
        provisional->participant.model_index != 5 ||
        provisional->participant.purchase_draws.size() != 46)
        throw std::runtime_error("last model band, first profile column");

    auto setup = original_cpu_participant({Mode::championship_single_player, 3, 0, 2, 4, 19999, 10002});
    if (!setup) throw std::runtime_error("missing CPU");
    advance_versus_cpu(setup->participant, 0);
    auto restored = original_cpu_rebuild_purchase_queue(std::move(setup->participant), 10002);
    if (!restored || restored->participant.purchase_draws.empty() ||
        restored->participant.purchase_draws.front().site_va != 0x41b797)
        throw std::runtime_error("restored front selection site");

    OriginalVersusCpuParticipant cpu;
    cpu.participant_slot = 1;
    cpu.model_index = 2;
    cpu.rear_id = 0;
    cpu.rear_level = 4;
    cpu.credits = 1500 + 4 * 1200;
    for (unsigned i = 0; i < 5; ++i) cpu.pending_purchases.push_back({2, 0, i});
    cpu.pending_purchases.push_back({4, 1, 0});
    advance_versus_cpu(cpu, 0);
    if (cpu.rear_level != 9 || cpu.credits != 0 || cpu.pending_purchases.size() != 1 ||
        installed_value(cpu) != 5 * 1500 + 4 * 1200)
        throw std::runtime_error("restored equipment price or queue");
    advance_versus_cpu(cpu, 2500);
    if (cpu.tires != 1 || cpu.credits != 0 || !cpu.pending_purchases.empty())
        throw std::runtime_error("next upgrade blocked");
    restored = original_cpu_rebuild_purchase_queue(std::move(cpu), 1234);
    if (!restored) throw std::runtime_error("rejected earned CPU equipment");
    for (const auto& item : restored->participant.pending_purchases)
        if (item.kind == 2) throw std::runtime_error("new rear entries at or above five");
}

void trace() {
    for (std::uint32_t profile = 0; profile < 64; ++profile) {
        const auto seed = (profile & 1U) == 0 ? 10000U : 20000U;
        for (const auto mode : {Mode::versus, Mode::championship_local_multiplayer})
            scenario(mode, profile, 0, 11500U, seed);
        constexpr std::array funds{11500U, 16000U, 19999U, 26500U, 32000U, 48000U, 76000U, 120000U};
        for (std::uint32_t band = 0; band < funds.size(); ++band) {
            // Mode 2 keeps the original table model. Mode 1 replaces it by price.
            scenario(Mode::championship_restore_preload, profile, band, 11500U, seed);
            scenario(Mode::championship_single_player, profile, band, funds[band], seed + band);
        }
    }
    for (std::int32_t id = 0; id < 5; ++id)
        for (std::uint32_t level = 1; level <= 5; ++level) installed_rear(id, level);
}

} // namespace

int main(int argc, char** argv) try {
    check_restore();
    if (argc == 2 && std::string_view(argv[1]) == "--trace") trace();
    else if (argc != 1) return 2;
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

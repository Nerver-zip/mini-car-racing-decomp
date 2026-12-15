#include "mcr/simulation/championship_restore.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>

using namespace mcr::simulation;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace {

constexpr std::uint32_t lcg_seed(std::uint32_t raw) noexcept {
    return raw * 214013U + 2531011U;
}

mcr::formats::AsphaltDuellSavedChampionship make_save() {
    mcr::formats::AsphaltDuellSavedChampionship save;
    save.league = 3U;
    save.difficulty = 2U;
    save.next_driver = 31U;
    save.driver_ids.fill(-1);
    for (std::size_t i = 0; i < save.cars.size(); ++i) {
        save.money[i] = static_cast<std::int32_t>(10000U + i * 1000U);
        save.order[i] = static_cast<std::int32_t>(7U - i);
        save.cars[i].model = static_cast<std::int32_t>(i % 8U);
        save.cars[i].emblem = static_cast<std::int32_t>(i % 13U);
        save.cars[i].armor = static_cast<std::int32_t>(i % 6U);
        save.cars[i].tires = static_cast<std::int32_t>((i + 1U) % 6U);
        save.cars[i].motor = static_cast<std::int32_t>((i + 2U) % 6U);
        save.cars[i].special = static_cast<std::int32_t>(i % 3U) - 1;
        save.cars[i].front[0] = {static_cast<std::int32_t>(i % 9U), 1};
        save.cars[i].back = {static_cast<std::int32_t>(i % 5U), 2};
        save.cars[i].extra = {static_cast<std::int32_t>(i % 2U), 3};
        if (i != 0U && i != 5U) save.driver_ids[i] = static_cast<std::int32_t>(i - 1U);
    }
    return save;
}

} // namespace

int main() try {
    // First restored CPU in the prepared Moon launch. Draw 205 selects
    // the only rear candidate. Draws 206 and 207 randomize two purchases.
    OriginalVersusCpuParticipant row;
    row.participant_slot = 1;
    row.credits = 26000;
    row.front_ids[0] = 2;
    row.front_levels[0] = row.motor = row.tires = row.armor = row.extra_level = 5;
    row.extra_id = 0;
    row.rear_id = 1;
    row.rear_level = 2;
    auto rebuilt = original_cpu_rebuild_purchase_queue(row, 2548224559U);
    CHECK(rebuilt && rebuilt->participant.purchase_draws.size() == 3);
    CHECK(rebuilt->participant.purchase_draws.front().site_va == 0x41b978);
    CHECK(rebuilt->participant.purchase_draws.front().value == 28383);
    advance_versus_cpu(rebuilt->participant, 0);
    CHECK(rebuilt->participant.rear_level == 4);
    row.rear_level = 5;
    rebuilt = original_cpu_rebuild_purchase_queue(row, 2548224559U);
    CHECK(rebuilt && rebuilt->participant.purchase_draws.empty());
    CHECK(rebuilt->final_rng_state == 2548224559U);

    // Restored League B row 2. Existing front prevents a late tire
    // swap. Draw 250 must remain available for the next participant.
    OriginalVersusCpuParticipant second;
    second.participant_slot = 2;
    second.model_index = 1;
    second.special_id = 0;
    second.tires = 1;
    second.front_ids[0] = 0;
    second.front_levels[0] = 2;
    second.extra_id = 0;
    second.extra_level = 3;
    rebuilt = original_cpu_rebuild_purchase_queue(second, 464325300U);
    CHECK(rebuilt && rebuilt->participant.purchase_draws.size() == 22);
    CHECK(rebuilt->final_rng_state == 2665622786U);

    const auto save = make_save();
    CHECK(save.valid());

    constexpr std::uint32_t raw_seed = 0xdecafbadU;
    const auto restored = original_championship_restore(save, raw_seed);
    CHECK(restored.has_value());
    CHECK(restored->league == save.league);
    CHECK(restored->difficulty == save.difficulty);
    CHECK(restored->next_driver == save.next_driver);
    CHECK(restored->queue_restore_calls == 7U);
    CHECK(restored->queues_rebuilt == 6U);
    CHECK(restored->provisional_cpus_built == 7U);
    CHECK(!restored->provisional_setup_draws.empty());
    CHECK(restored->rng_state_before == lcg_seed(raw_seed));
    CHECK(restored->rng_state_after != restored->rng_state_before);

    std::size_t cpu_rows = 0U;
    for (std::size_t i = 0U; i < restored->participants.size(); ++i) {
        const auto& row = restored->participants[i];
        CHECK(row.slot == i);
        CHECK(row.driver_id == save.driver_ids[i]);
        CHECK(row.credits == save.money[i]);
        CHECK(row.car == save.cars[i]);
        CHECK(row.start_slot == save.order[i]);
        const auto expected_role = i == 0U ? RestoredChampionshipRole::human
            : save.driver_ids[i] >= 0 ? RestoredChampionshipRole::computer
                                      : RestoredChampionshipRole::vacant;
        CHECK(row.role == expected_role);

        if (expected_role != RestoredChampionshipRole::computer) {
            CHECK(!row.cpu.has_value());
            continue;
        }
        ++cpu_rows;
        CHECK(row.cpu.has_value());
        const auto& cpu = *row.cpu;
        CHECK(cpu.participant_slot == i);
        CHECK(cpu.profile_id == static_cast<std::uint32_t>(save.driver_ids[i]));
        CHECK(cpu.model_index == static_cast<std::uint32_t>(save.cars[i].model));
        CHECK(cpu.paint_variant == static_cast<std::uint32_t>(save.cars[i].emblem));
        CHECK(cpu.credits == save.money[i]);
        CHECK(cpu.front_ids[0] == save.cars[i].front[0].id);
        CHECK(cpu.front_levels[0] == static_cast<std::uint32_t>(save.cars[i].front[0].level));
        CHECK(cpu.rear_id == save.cars[i].back.id);
        CHECK(cpu.rear_level == static_cast<std::uint32_t>(save.cars[i].back.level));
        CHECK(cpu.extra_id == save.cars[i].extra.id);
        CHECK(cpu.extra_level == static_cast<std::uint32_t>(save.cars[i].extra.level));
        CHECK(cpu.special_id == save.cars[i].special);
        CHECK(cpu.pending_purchases.size() > 0U);
    }
    CHECK(cpu_rows == 6U);

    // Rebuilding from the same raw startup seed and save repeats the exact
    // provisional and restored setup RNG sequence.
    const auto repeated = original_championship_restore(save, raw_seed);
    CHECK(repeated.has_value());
    CHECK(repeated->rng_state_after == restored->rng_state_after);
    CHECK(repeated->provisional_setup_draws.size() == restored->provisional_setup_draws.size());
    for (std::size_t i = 0; i < restored->provisional_setup_draws.size(); ++i) {
        const auto& a = restored->provisional_setup_draws[i];
        const auto& b = repeated->provisional_setup_draws[i];
        CHECK(a.site_va == b.site_va);
        CHECK(a.state_before == b.state_before);
        CHECK(a.value == b.value);
        CHECK(a.state_after == b.state_after);
    }

    auto unexpected_human_id = save;
    unexpected_human_id.driver_ids[0] = 0;
    CHECK(!original_championship_restore(unexpected_human_id, raw_seed));
    auto invalid = save;
    invalid.money[2] = -1;
    CHECK(!original_championship_restore(invalid, raw_seed));

    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

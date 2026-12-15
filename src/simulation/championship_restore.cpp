#include "mcr/simulation/championship_restore.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace mcr::simulation {
namespace {

constexpr std::uint32_t kLcgMultiplier = 214013U;
constexpr std::uint32_t kLcgIncrement = 2531011U;
constexpr std::uint32_t kProvisionalProfileGroup = 1U;
constexpr std::uint32_t kProvisionalInitialMoney = 11500U;
constexpr std::uint32_t kFirstProvisionalProfile = kProvisionalProfileGroup * 11U;

[[nodiscard]] constexpr std::uint32_t seed_rng(std::uint32_t raw_seed) noexcept {
    return raw_seed * kLcgMultiplier + kLcgIncrement;
}

[[nodiscard]] std::optional<OriginalVersusCpuParticipant> restored_cpu(
    std::size_t slot, const formats::AsphaltDuellSavedChampionship& save) {
    const auto& car = save.cars[slot];
    const auto profile_id = save.driver_ids[slot];
    if (slot == 0U || profile_id < 0 || profile_id >= 64 || car.model < 0 || car.model >= 8 ||
        car.emblem < 0 || car.emblem >= 13)
        return std::nullopt;

    const auto resource = original_cpu_vehicle_resource_id(
        static_cast<std::uint32_t>(car.model), static_cast<std::uint32_t>(car.emblem));
    if (!resource) return std::nullopt;

    OriginalVersusCpuParticipant cpu{};
    cpu.participant_slot = static_cast<std::uint32_t>(slot);
    cpu.profile_id = static_cast<std::uint32_t>(profile_id);
    cpu.car_choice = 0U;
    cpu.model_index = static_cast<std::uint32_t>(car.model);
    cpu.paint_variant = static_cast<std::uint32_t>(car.emblem);
    cpu.vehicle_resource_id = *resource;
    cpu.credits = save.money[slot];
    cpu.initial_money = static_cast<std::uint32_t>(save.money[slot]);
    for (std::size_t i = 0U; i < cpu.front_ids.size(); ++i) {
        cpu.front_ids[i] = car.front[i].id;
        cpu.front_levels[i] = static_cast<std::uint32_t>(car.front[i].level);
    }
    cpu.rear_id = car.back.id;
    cpu.rear_level = static_cast<std::uint32_t>(car.back.level);
    cpu.extra_id = car.extra.id;
    cpu.extra_level = static_cast<std::uint32_t>(car.extra.level);
    cpu.special_id = car.special;
    cpu.motor = static_cast<std::uint32_t>(car.motor);
    cpu.tires = static_cast<std::uint32_t>(car.tires);
    cpu.armor = static_cast<std::uint32_t>(car.armor);
    return cpu;
}

} // namespace

std::optional<OriginalChampionshipRestore> original_championship_restore(
    const formats::AsphaltDuellSavedChampionship& save, std::uint32_t raw_seed) {
    if (!save.valid() || save.driver_ids[0] != -1) return std::nullopt;

    OriginalChampionshipRestore result{};
    result.league = save.league;
    result.difficulty = save.difficulty;
    result.next_driver = save.next_driver;
    result.queue_restore_calls = 7U;
    result.rng_state_before = seed_rng(raw_seed);

    // Selector 2 first constructs temporary CPUs in the seven vacant rows.
    // The setup starts with group 1's profile cursor (11) and 11500 credits;
    // the save reader overwrites those coordinator fields later. The human
    // row zero is already active, so it only receives its balance baseline.
    auto rng_state = result.rng_state_before;
    result.provisional_cpus_built = 7U;
    for (std::uint32_t slot = 1U; slot < 8U; ++slot) {
        OriginalCpuParticipantRequest request{};
        request.mode = OriginalCpuSetupMode::championship_restore_preload;
        request.participant_slot = slot;
        request.profile_id = kFirstProvisionalProfile + slot - 1U;
        request.car_choice = 0U;
        request.paint_variant = slot;
        request.initial_money = kProvisionalInitialMoney;
        request.rng_state = rng_state;
        const auto provisional = original_cpu_participant(request);
        if (!provisional) return std::nullopt;
        rng_state = provisional->final_rng_state;
        result.provisional_setup_draws.insert(result.provisional_setup_draws.end(),
            provisional->participant.purchase_draws.begin(),
            provisional->participant.purchase_draws.end());
    }

    for (std::size_t slot = 0U; slot < result.participants.size(); ++slot) {
        auto& participant = result.participants[slot];
        participant.slot = static_cast<std::uint32_t>(slot);
        participant.driver_id = save.driver_ids[slot];
        participant.credits = save.money[slot];
        participant.car = save.cars[slot];
        participant.start_slot = save.order[slot];
        participant.role = slot == 0U ? RestoredChampionshipRole::human
            : save.driver_ids[slot] >= 0 ? RestoredChampionshipRole::computer
                                         : RestoredChampionshipRole::vacant;

        if (participant.role != RestoredChampionshipRole::computer) continue;
        auto cpu = restored_cpu(slot, save);
        if (!cpu) return std::nullopt;
        const auto rebuilt = original_cpu_rebuild_purchase_queue(std::move(*cpu), rng_state);
        if (!rebuilt) return std::nullopt;
        rng_state = rebuilt->final_rng_state;
        participant.cpu = rebuilt->participant;
        ++result.queues_rebuilt;
    }

    result.rng_state_after = rng_state;
    return result;
}

} // namespace mcr::simulation

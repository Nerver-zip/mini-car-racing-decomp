#include "mcr/simulation/championship_rewards.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

extern "C" {

void mcr_aggregate_championship_race_event_matrix(
    const std::int32_t* event_matrix, const std::int32_t participant_values[8],
    std::uint32_t active_participant_count, std::int32_t output[16]) {
    mcr::simulation::ChampionshipRaceEventMatrix matrix{};
    for (std::size_t row = 0U; row < matrix.size(); ++row) {
        for (std::size_t column = 0U; column < matrix[row].size(); ++column) {
            matrix[row][column] = event_matrix[row * matrix[row].size() + column];
        }
    }
    std::array<std::int32_t, 8> values{};
    for (std::size_t index = 0U; index < values.size(); ++index) {
        values[index] = participant_values[index];
    }
    const auto components = mcr::simulation::aggregate_championship_race_event_matrix(
        matrix, values, active_participant_count);
    for (std::size_t row = 0U; row < values.size(); ++row) {
        output[row * 2U] = components.minus_one_bucket[row];
        output[row * 2U + 1U] = components.other_bucket[row];
    }
}

void mcr_compose_championship_race_row(
    std::int32_t kill_component_0, std::int32_t kill_component_1,
    std::int32_t opaque_driver_dword_0xaf4, std::int32_t event_0_0x980,
    std::int32_t event_2_0x988, std::int32_t has_place,
    std::int32_t place, std::int32_t output[8]) {
    const auto zero_based_place = has_place != 0 && place >= 0
                                      ? std::optional<std::size_t>{static_cast<std::size_t>(place)}
                                      : std::nullopt;
    const auto row = mcr::simulation::compose_championship_race_row({
        kill_component_0,
        kill_component_1,
        opaque_driver_dword_0xaf4,
        event_0_0x980,
        event_2_0x988,
        zero_based_place,
    });
    for (std::size_t field = 0U; field < row.fields.size(); ++field) {
        output[field] = row.fields[field];
    }
}

void mcr_rebuild_championship_race_order(
    const std::int32_t previous_rank[8], const std::int32_t finish_place[8],
    const std::uint32_t controller_flags[8], std::uint32_t count,
    std::int32_t cancel_order, std::int32_t output[8]) {
    std::array<mcr::simulation::ChampionshipRaceOrderParticipant, 8> participants{};
    const auto bounded_count = count <= participants.size()
                                   ? static_cast<std::size_t>(count)
                                   : 0U;
    for (std::size_t driver = 0U; driver < bounded_count; ++driver) {
        participants[driver] = {
            previous_rank[driver],
            finish_place[driver],
            controller_flags[driver],
        };
    }
    const auto order = mcr::simulation::rebuild_championship_race_order(
        std::span<const mcr::simulation::ChampionshipRaceOrderParticipant>(
            participants.data(), bounded_count),
        cancel_order != 0);
    for (std::size_t place = 0U; place < order.size(); ++place) {
        output[place] = order[place];
    }
}

} // extern "C"

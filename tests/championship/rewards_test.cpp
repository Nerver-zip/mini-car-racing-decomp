#include "mcr/simulation/championship_rewards.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <limits>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        ++failures;
    }
}

void transfer_keeps_credits_and_points_separate() {
    std::array<ChampionshipParticipantLedger, kChampionshipParticipantCapacity> ledgers{};
    std::array<ChampionshipRaceResultRow, kChampionshipParticipantCapacity> rows{};

    ledgers[0].cumulative_fields = {100, 200, 300, 400, 500, 600, 700, 800};
    ledgers[0].credits = 1'000;
    ledgers[0].points = 9'000;
    rows[0].fields = {11, 12, 13, 14, 10, 20, 30, 40};

    apply_championship_race_results(ledgers, rows);

    check(ledgers[0].cumulative_fields ==
              std::array<std::int32_t, 8>{111, 212, 313, 414, 510, 620, 730, 840},
          "all eight per-race fields accumulate independently");
    check(ledgers[0].credits == 1'100,
          "credits add only result fields four through seven");
    check(ledgers[0].points == 9'014,
          "points add only result field three");
    check(ledgers[1].credits == 0 && ledgers[1].points == 0 &&
              ledgers[1].cumulative_fields == std::array<std::int32_t, 8>{},
          "empty participant row leaves the other ledger unchanged");
}

void compose_row_uses_the_shared_original_award_formula() {
    const ChampionshipRaceAwardInputs inputs{
        .kill_component_0 = 2,
        .kill_component_1 = 1,
        .opaque_driver_dword_0xaf4 = 37,
        .event_0_0x980 = 3,
        .event_2_0x988 = 4,
        .place = 1U,
    };

    const auto row = compose_championship_race_row(inputs);
    check(row.fields == std::array<std::int32_t, 8>{2, 1, 37, 600, 300, 450, 2000, 1400},
          "shared builder keeps raw counts, awards 600 points, 450 kill credit, and rank credit");
}

void compose_row_preserves_unmapped_place_and_x86_wrapping() {
    const ChampionshipRaceAwardInputs unmapped{
        .kill_component_0 = -1,
        .kill_component_1 = 4,
        .opaque_driver_dword_0xaf4 = -9,
        .event_0_0x980 = std::numeric_limits<std::int32_t>::max(),
        .event_2_0x988 = -2,
        .place = std::nullopt,
    };

    const auto row = compose_championship_race_row(unmapped);
    const auto expected_event_0 = std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(unmapped.event_0_0x980) * 100U);
    const auto expected_kill_credit = std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(unmapped.kill_component_0 + unmapped.kill_component_1) * 150U);
    const auto expected_event_2 = std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(unmapped.event_2_0x988) * 500U);

    check(row.fields[3] == 0 && row.fields[7] == 0,
          "unmapped result row retains initialized zero points and rank fields");
    check(row.fields[4] == expected_event_0 && row.fields[5] == expected_kill_credit &&
              row.fields[6] == expected_event_2,
          "award multipliers use wrapping 32-bit x86 dword arithmetic");
    check(row.fields[0] == -1 && row.fields[1] == 4 && row.fields[2] == -9,
          "the builder preserves attributed kill fields and the opaque source dword");
}

void aggregate_event_matrix_applies_diagonal_and_participant_buckets() {
    ChampionshipRaceEventMatrix matrix{};
    for (std::size_t row = 0U; row < kChampionshipParticipantCapacity; ++row) {
        for (std::size_t column = 0U; column < kChampionshipParticipantCapacity; ++column) {
            matrix[row][column] = static_cast<std::int32_t>(row * 10U + column + 1U);
        }
    }
    const std::array<std::int32_t, 8> participant_values{-1, 0, -1, 0, -1, 0, -1, 0};

    const auto components = aggregate_championship_race_event_matrix(
        matrix, participant_values, kChampionshipParticipantCapacity);

    check(components.minus_one_bucket ==
              std::array<std::int32_t, 8>{15, 56, 73, 136, 131, 216, 189, 296},
          "off-diagonal event counts route to field 0 for participant value -1");
    check(components.other_bucket ==
              std::array<std::int32_t, 8>{20, 48, 100, 106, 180, 164, 260, 222},
          "other participant values route to field 1 while diagonal events are excluded");
}

void aggregate_event_matrix_wraps_and_ignores_inactive_cells() {
    ChampionshipRaceEventMatrix matrix{};
    std::array<std::int32_t, 8> participant_values{};
    participant_values.fill(-1);
    matrix[0][0] = std::numeric_limits<std::int32_t>::min();
    matrix[0][1] = std::numeric_limits<std::int32_t>::max();
    matrix[0][3] = 1;
    matrix[7][7] = 1234;
    participant_values[1] = 0;
    participant_values[3] = 0;

    const auto components = aggregate_championship_race_event_matrix(
        matrix, participant_values, 4U);

    check(components.minus_one_bucket[0] == 0,
          "the diagonal is excluded from the attributed result components");
    check(components.other_bucket[0] == std::numeric_limits<std::int32_t>::min(),
          "event aggregation addition wraps at 32 bits");
    check(components.minus_one_bucket[7] == 0 && components.other_bucket[7] == 0,
          "the source matrix outside the active participant square is ignored");
}

void versus_destruction_uses_the_shared_victim_bucket_test() {
    VersusResults results(std::array{false, true});
    results.record_destruction(0U, 1U);
    results.record_destruction(1U, 0U);

    const auto human_attacker = results.championship_row({0U, 0U, false}, 0U);
    const auto cpu_attacker = results.championship_row({1U, 1U, true}, 0U);
    check(human_attacker.fields[0] == 0 && human_attacker.fields[1] == 1,
          "CPU victim maps to the non-minus-one component for its attacker");
    check(cpu_attacker.fields[0] == 1 && cpu_attacker.fields[1] == 0,
          "human victim maps to the minus-one component for its attacker");
}

void rebuild_cancel_order_fills_finished_then_controller_rows() {
    const std::array<ChampionshipRaceOrderParticipant, 8> participants{{
        {5, 1, 0x1U},
        {1, -1, 0x3U},
        {7, -1, 0x3U},
        {2, -1, 0x1U},
        {4, 0, 0x1U},
        {0, -1, 0x1U},
        {6, 2, 0x1U},
        {3, -1, 0x1U},
    }};

    const auto cancel_order = rebuild_championship_race_order(participants, true);
    const auto normal_order = rebuild_championship_race_order(participants, false);

    check(cancel_order == std::array<std::int32_t, 8>{4, 0, 6, 1, 2, 5, 3, 7},
          "Cancel preserves finished places then fills controller rows before other unfinished rows");
    check(normal_order == std::array<std::int32_t, 8>{4, 0, 6, 5, 1, 3, 7, 2},
          "normal result ordering preserves prior rank across unfinished drivers");
}

void transfer_is_slot_local_for_single_and_split_rosters() {
    std::array<ChampionshipParticipantLedger, kChampionshipParticipantCapacity> ledgers{};
    std::array<ChampionshipRaceResultRow, kChampionshipParticipantCapacity> rows{};

    ledgers[1].credits = 500;
    ledgers[1].points = 700;
    rows[1].fields = {-1, -2, -3, -4, -5, -6, -7, -8};
    rows[3].fields = {0, 0, 0, 25, 0, 0, 0, 75};

    apply_championship_race_results(ledgers, rows);

    check(ledgers[1].credits == 474 && ledgers[1].points == 696,
          "negative race deltas are added without clamping");
    check(ledgers[3].credits == 75 && ledgers[3].points == 25,
          "a different human slot receives only its own race row");
    check(ledgers[0].credits == 0 && ledgers[2].credits == 0 &&
              ledgers[4].credits == 0 && ledgers[5].credits == 0 &&
              ledgers[6].credits == 0 && ledgers[7].credits == 0,
          "single and split participant slots are not reordered or cross-awarded");
}

void transfer_wraps_x86_dwords() {
    std::array<ChampionshipParticipantLedger, kChampionshipParticipantCapacity> ledgers{};
    std::array<ChampionshipRaceResultRow, kChampionshipParticipantCapacity> rows{};
    auto& ledger = ledgers[0];
    ledger.cumulative_fields[7] = std::numeric_limits<std::int32_t>::max();
    ledger.credits = std::numeric_limits<std::int32_t>::max();
    ledger.points = std::numeric_limits<std::int32_t>::max();
    rows[0].fields[3] = 1;
    rows[0].fields[4] = 1;
    rows[0].fields[7] = 1;

    apply_championship_race_results(ledgers, rows);

    check(ledger.cumulative_fields[7] == std::numeric_limits<std::int32_t>::min(),
          "cumulative dword addition wraps at 32 bits");
    check(ledger.credits == std::numeric_limits<std::int32_t>::min() + 1,
          "sum of four credit dwords and balance addition wrap at 32 bits");
    check(ledger.points == std::numeric_limits<std::int32_t>::min(),
          "points dword addition wraps at 32 bits");
}

void transfer_is_additive_and_requires_single_publication() {
    std::array<ChampionshipParticipantLedger, kChampionshipParticipantCapacity> ledgers{};
    std::array<ChampionshipRaceResultRow, kChampionshipParticipantCapacity> rows{};
    rows[0].fields[3] = 10;
    rows[0].fields[4] = 20;

    apply_championship_race_results(ledgers, rows);
    apply_championship_race_results(ledgers, rows);

    check(ledgers[0].points == 20 && ledgers[0].credits == 40,
          "the transfer is intentionally non-idempotent across duplicate calls");
}

} // namespace

int main() {
    transfer_keeps_credits_and_points_separate();
    compose_row_uses_the_shared_original_award_formula();
    compose_row_preserves_unmapped_place_and_x86_wrapping();
    aggregate_event_matrix_applies_diagonal_and_participant_buckets();
    aggregate_event_matrix_wraps_and_ignores_inactive_cells();
    versus_destruction_uses_the_shared_victim_bucket_test();
    rebuild_cancel_order_fills_finished_then_controller_rows();
    transfer_is_slot_local_for_single_and_split_rosters();
    transfer_wraps_x86_dwords();
    transfer_is_additive_and_requires_single_publication();
    return failures == 0 ? 0 : 1;
}

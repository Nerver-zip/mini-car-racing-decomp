#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::simulation {

inline constexpr std::size_t kChampionshipParticipantCapacity = 8U;
inline constexpr std::size_t kChampionshipRaceResultFieldCount = 8U;
inline constexpr std::size_t kChampionshipPointsResultField = 3U;
inline constexpr std::size_t kChampionshipFirstCreditResultField = 4U;
inline constexpr std::size_t kChampionshipCreditResultFieldCount = 4U;

// One eight-dword race row as written by FUN_0041b1c0. Fields 0 and 1 are
// event counts after the caller's participant attribution; field 2 preserves
// a raw driver dword whose screen meaning is not established. Field 3 is
// points; fields 4..7 are credit components.
struct ChampionshipRaceResultRow {
    std::array<std::int32_t, kChampionshipRaceResultFieldCount> fields{};
};

using ChampionshipRaceEventMatrix =
    std::array<std::array<std::int32_t, kChampionshipParticipantCapacity>,
               kChampionshipParticipantCapacity>;

struct ChampionshipRaceEventComponents {
    std::array<std::int32_t, kChampionshipParticipantCapacity> minus_one_bucket{};
    std::array<std::int32_t, kChampionshipParticipantCapacity> other_bucket{};
};

// Inputs to the arithmetic in FUN_0041b1c0 after the caller has aggregated
// the event matrix and supplied the ordered place. The first two inputs are
// kept separate because the original result row stores them separately,
// though the result screen adds them for its Kills column. event_0_0x980 and
// event_2_0x988 are dwords read from each driver's race-state record.
struct ChampionshipRaceAwardInputs {
    std::int32_t kill_component_0{};
    std::int32_t kill_component_1{};
    std::int32_t opaque_driver_dword_0xaf4{};
    std::int32_t event_0_0x980{};
    std::int32_t event_2_0x988{};
    std::optional<std::size_t> place{};
};

// Per-driver state consumed by FUN_004231b0 when rebuilding result order.
// `finish_place == -1` denotes an unfinished driver; `controller_flags` is
// the dword at coordinator +0x2af9c + 4*driver.
struct ChampionshipRaceOrderParticipant {
    std::int32_t previous_rank{};
    std::int32_t finish_place{-1};
    std::uint32_t controller_flags{};
};

// Persistent fields updated by the result-row commit path. The eight totals
// mirror the original cumulative result fields; credits and points are kept
// separate because the original updates separate participant dwords.
struct ChampionshipParticipantLedger {
    std::array<std::int32_t, kChampionshipRaceResultFieldCount> cumulative_fields{};
    std::int32_t credits{};
    std::int32_t points{};
};

namespace detail {

[[nodiscard]] constexpr std::int32_t add_championship_dword(
    std::int32_t left, std::int32_t right) noexcept {
    const auto left_bits = std::bit_cast<std::uint32_t>(left);
    const auto right_bits = std::bit_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(left_bits + right_bits);
}

[[nodiscard]] constexpr std::int32_t multiply_championship_dword(
    std::int32_t value, std::uint32_t multiplier) noexcept {
    return std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(value) * multiplier);
}

[[nodiscard]] constexpr std::int32_t negate_championship_dword(
    std::int32_t value) noexcept {
    return std::bit_cast<std::int32_t>(0U - std::bit_cast<std::uint32_t>(value));
}

} // namespace detail

// Shared incremental counterpart to the matrix fold's participant test.
// Callers map their participant identity to the observed dword first.
[[nodiscard]] constexpr std::size_t championship_race_event_component(
    std::int32_t participant_value) noexcept {
    return participant_value == -1 ? 0U : 1U;
}

// FUN_0041b1c0 reads the event matrix for the active participant square and
// negates the diagonal in its scratch copy. Its attribution fold skips the
// diagonal, then sums off-diagonal cells into two result fields according to
// the corresponding participant dword at +0x33a8 + 0x6c*j. A value of -1
// selects field 0; every other value selects field 1. The inactive portion
// of the original 8x8 scratch matrix is zero after setup.
[[nodiscard]] inline ChampionshipRaceEventComponents
aggregate_championship_race_event_matrix(
    const ChampionshipRaceEventMatrix& event_matrix,
    const std::array<std::int32_t, kChampionshipParticipantCapacity>& participant_values,
    std::size_t active_participant_count) noexcept {
    ChampionshipRaceEventComponents components{};
    if (active_participant_count > kChampionshipParticipantCapacity) return components;

    ChampionshipRaceEventMatrix scratch{};
    for (std::size_t row = 0U; row < active_participant_count; ++row) {
        for (std::size_t column = 0U; column < active_participant_count; ++column) {
            const auto value = event_matrix[row][column];
            scratch[row][column] = row == column
                                       ? detail::negate_championship_dword(value)
                                       : value;
        }
    }

    for (std::size_t row = 0U; row < kChampionshipParticipantCapacity; ++row) {
        for (std::size_t column = 0U; column < kChampionshipParticipantCapacity; ++column) {
            if (row == column) continue;
            auto& component = championship_race_event_component(participant_values[column]) == 0U
                                  ? components.minus_one_bucket[row]
                                  : components.other_bucket[row];
            component = detail::add_championship_dword(component, scratch[row][column]);
        }
    }
    return components;
}

// Compose the fields written by FUN_0041b1c0 (VA 0x41b313..0x41b420), once
// its kill components, raw +0xaf4 dword, two bonus counters and zero-based
// result place are known. The x86 LEA/SHL arithmetic wraps at 32 bits. A
// missing place leaves the initialized points and rank fields at zero, as for
// the original -1/unmapped row. The original assumes positive places are in
// the range 0..7; this helper safely leaves awards at zero outside that range.
inline constexpr ChampionshipRaceResultRow compose_championship_race_row(
    const ChampionshipRaceAwardInputs& inputs) noexcept {
    constexpr std::array<std::int32_t, kChampionshipParticipantCapacity> points_by_place{
        1000, 600, 400, 300, 200, 100, 0, 0};
    constexpr std::array<std::int32_t, kChampionshipParticipantCapacity> rank_credit_by_place{
        1600, 1400, 1200, 1000, 800, 600, 400, 200};

    ChampionshipRaceResultRow row{};
    row.fields[0] = inputs.kill_component_0;
    row.fields[1] = inputs.kill_component_1;
    row.fields[2] = inputs.opaque_driver_dword_0xaf4;

    if (inputs.place.has_value() && *inputs.place < kChampionshipParticipantCapacity) {
        row.fields[kChampionshipPointsResultField] = points_by_place[*inputs.place];
        row.fields[7] = rank_credit_by_place[*inputs.place];
    }

    row.fields[4] = detail::multiply_championship_dword(inputs.event_0_0x980, 100U);
    const auto total_kills = detail::add_championship_dword(
        inputs.kill_component_0, inputs.kill_component_1);
    row.fields[5] = detail::multiply_championship_dword(total_kills, 150U);
    row.fields[6] = detail::multiply_championship_dword(inputs.event_2_0x988, 500U);
    return row;
}

// Rebuild FUN_004231b0's participant-to-place array. `cancel_order=true`
// matches its flag-0 Cancel call: finished drivers keep their recorded places,
// then unfinished drivers with controller flag bit 2 are placed first, each
// unfinished group preserving previous-rank order. With false, unfinished
// drivers all retain previous-rank order (the flag-1 result-builder call).
// The original assumes a valid 0..count-1 previous-rank permutation and
// in-range unique finish places; invalid input is left unmapped here.
[[nodiscard]] inline std::array<std::int32_t, kChampionshipParticipantCapacity>
rebuild_championship_race_order(
    std::span<const ChampionshipRaceOrderParticipant> participants,
    bool cancel_order) noexcept {
    constexpr std::uint32_t kControllerFlag = 0x2U;
    std::array<std::int32_t, kChampionshipParticipantCapacity> order{};
    order.fill(-1);

    const auto count = participants.size();
    if (count == 0U || count > kChampionshipParticipantCapacity) return order;

    std::array<std::size_t, kChampionshipParticipantCapacity> unfinished{};
    std::size_t unfinished_count = 0U;
    for (std::size_t rank = 0U; rank < count; ++rank) {
        std::size_t driver = 0U;
        while (driver < count && participants[driver].previous_rank !=
                                     static_cast<std::int32_t>(rank)) {
            ++driver;
        }
        if (driver == count) continue;
        if (participants[driver].finish_place < 0) {
            unfinished[unfinished_count++] = driver;
        }
    }

    for (std::size_t driver = 0U; driver < count; ++driver) {
        const auto place = participants[driver].finish_place;
        if (place >= 0 && static_cast<std::size_t>(place) < count) {
            order[static_cast<std::size_t>(place)] = static_cast<std::int32_t>(driver);
        }
    }

    const auto append_group = [&](bool controller_group) {
        for (std::size_t i = 0U; i < unfinished_count; ++i) {
            const auto driver = unfinished[i];
            const bool has_controller_flag =
                (participants[driver].controller_flags & kControllerFlag) != 0U;
            if (cancel_order && has_controller_flag != controller_group) continue;

            std::size_t place = 0U;
            while (place < count && order[place] >= 0) ++place;
            if (place < count) order[place] = static_cast<std::int32_t>(driver);
        }
    };

    if (cancel_order) append_group(true);
    append_group(false);
    return order;
}

// Apply one pass of the pinned post-race row accumulator (FUN_00419580,
// 0x419aa5..0x419b59). The eight result rows are committed independently in
// participant-slot order. This is an additive transfer only: it neither
// composes a result row nor guards against applying the same pass twice.
inline void apply_championship_race_results(
    std::array<ChampionshipParticipantLedger, kChampionshipParticipantCapacity>& ledgers,
    const std::array<ChampionshipRaceResultRow, kChampionshipParticipantCapacity>& rows) noexcept {
    for (std::size_t participant = 0U; participant < kChampionshipParticipantCapacity;
         ++participant) {
        auto& ledger = ledgers[participant];
        const auto& row = rows[participant].fields;

        for (std::size_t field = 0U; field < kChampionshipRaceResultFieldCount; ++field) {
            ledger.cumulative_fields[field] =
                detail::add_championship_dword(ledger.cumulative_fields[field], row[field]);
        }

        std::int32_t credit_award = 0;
        for (std::size_t component = kChampionshipFirstCreditResultField;
             component < kChampionshipFirstCreditResultField +
                             kChampionshipCreditResultFieldCount;
             ++component) {
            credit_award = detail::add_championship_dword(credit_award, row[component]);
        }
        ledger.credits = detail::add_championship_dword(ledger.credits, credit_award);
        ledger.points = detail::add_championship_dword(
            ledger.points, row[kChampionshipPointsResultField]);
    }
}

} // namespace mcr::simulation

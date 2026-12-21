#pragma once

#include "mcr/simulation/championship_rewards.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

inline constexpr std::uint32_t kVersusPostFinishTicks = 600U;

// Per-driver route state sampled after the shared route update.
struct VersusResultDriverState {
    std::int32_t laps_started{};
    std::int32_t laps_required{};
    bool finish_lock{};
    std::int32_t route_remaining{};
    bool retired{}; // car+0xb0a: network peer disconnected/retired
};

// Whole-lap lead crossing recorded during VersusResults::update in
// ascending (lapper, lapped) order (FUN_004201b0 at 0x420a82..0x420b1d).
struct VersusLapPassEvent {
    std::size_t lapper{};
    std::size_t lapped{};
    std::int32_t lead{};
};

// One classified row. `place` is zero-based, matching coordinator +0x41038.
// UI rows should display `place + 1`.
struct VersusStanding {
    std::size_t participant{};
    std::size_t place{};
    bool computer_controlled{};
};

// Circuit row (selectors 1, 5 and 6) built by FUN_0041b1c0 and displayed by FUN_00444d30.
// See analysis/evidence/MCR-14-RESULTS.md for the two place tables.
struct VersusAward {
    std::int32_t kills{}, accidents{}, extras{}, rank_credit{}, points{};
    ChampionshipRaceResultRow breakdown{};
    [[nodiscard]] std::int32_t credits() const noexcept;
};

struct VersusResultRow {
    VersusStanding standing;
    VersusAward award;
};

// Versus finish classification and the race-exit delay reconstructed from
// FUN_00421320 / FUN_0041efe0 in the pinned executable. This class is a small
// state helper. It does not decide the driver order or infer placements for
// drivers that have not met the original finish condition.
class VersusResults {
public:
    // `computer_controlled[i]` corresponds to grid row i. Versus requires at
    // least one human row. The source game permits at most eight drivers.
    explicit VersusResults(std::span<const bool> computer_controlled);

    // Call once per race tick after each driver's route/checkpoint update.
    // The original scans drivers in grid order, so a same-tick tie is resolved
    // by increasing participant index. CPU drivers receive places but do not
    // satisfy the human completion gate for the race-end runout.
    void update(std::span<const VersusResultDriverState> drivers);

    // 0x4233f0. Process pending retirements in participant order before motion.
    void retire(std::size_t participant);

    [[nodiscard]] bool race_finished() const noexcept { return race_finished_; }
    [[nodiscard]] bool computer_controlled(std::size_t participant) const {
        return computer_controlled_.at(participant);
    }
    [[nodiscard]] std::uint32_t runout_remaining() const noexcept {
        return runout_remaining_;
    }
    [[nodiscard]] std::optional<std::size_t> place(std::size_t participant) const {
        return places_.at(participant);
    }
    [[nodiscard]] std::size_t rank(std::size_t participant) const {
        return ranks_.at(participant);
    }
    // Vehicle +0xb98 as published during the previous rank update.
    [[nodiscard]] std::uint8_t finish_sound_rank(std::size_t participant) const {
        return events_.at(participant).sound_rank;
    }
    void record_destruction(std::size_t victim, std::optional<std::size_t> source);
    // Vehicle +0xb38, indexed by the two grid rows before settlement.
    [[nodiscard]] const ChampionshipRaceEventMatrix& destructions() const noexcept {
        return destructions_;
    }
    [[nodiscard]] std::uint32_t lap_passes(std::size_t participant) const {
        return events_.at(participant).passes;
    }
    [[nodiscard]] const std::array<std::int32_t, 8>& lap_leads(std::size_t participant) const {
        return events_.at(participant).lap_leads;
    }
    // Events triggered during the most recent update(), in ascending (lapper, lapped) order.
    [[nodiscard]] std::span<const VersusLapPassEvent> last_lap_passes() const noexcept {
        return std::span(last_lap_passes_).first(last_lap_pass_count_);
    }
    [[nodiscard]] ChampionshipRaceResultRow championship_row(
        const VersusStanding& standing, std::uint32_t money_pickups) const;
    [[nodiscard]] VersusAward award(const VersusStanding& standing,
                                    std::uint32_t money_pickups) const;
    // Cancel (0x41fb3f) places unfinished CPUs before unfinished humans.
    [[nodiscard]] std::vector<VersusStanding> result_rows(bool cancelled = false) const;
    // Classification only. result_rows also includes unfinished drivers.
    [[nodiscard]] std::vector<VersusStanding> standings() const;

private:
    struct Events {
        std::uint32_t passes{};
        std::uint8_t sound_rank{};
        std::array<std::int32_t, 8> lap_leads{};
    };
    std::array<Events, kChampionshipParticipantCapacity> events_{};
    std::array<VersusLapPassEvent, kChampionshipParticipantCapacity * (kChampionshipParticipantCapacity - 1U)> last_lap_passes_{};
    std::size_t last_lap_pass_count_{};
    ChampionshipRaceEventMatrix destructions_{};
    std::vector<bool> computer_controlled_;
    std::vector<std::optional<std::size_t>> places_;
    std::vector<std::size_t> ranks_;
    std::size_t next_place_{}, retired_{};
    std::size_t expected_human_finishers_{};
    std::size_t human_finishers_{};
    std::uint32_t runout_remaining_{kVersusPostFinishTicks};
    bool race_finished_{};
};

} // namespace mcr::simulation

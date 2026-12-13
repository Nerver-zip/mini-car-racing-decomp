#pragma once

#include <cstdint>
#include <array>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

struct OriginalVersusProfileDraw {
    std::uint32_t site_va{};
    std::uint32_t state_before{};
    std::uint32_t value{};
    std::uint32_t profile_id{};
    std::uint32_t state_after{};
    bool accepted{};
};

struct OriginalVersusSetupDraw {
    std::uint32_t site_va{};
    std::uint32_t state_before{};
    std::uint32_t value{};
    std::uint32_t state_after{};
};

// A row of the 0x600-byte purchase queue. The third word counts
// shuffled levels. Prices come from the participant's current levels.
struct VersusPurchase {
    std::uint32_t kind{};
    std::int32_t id{};
    std::uint32_t level{};
};

struct OriginalVersusCpuParticipant {
    std::uint32_t participant_slot{};
    std::uint32_t profile_id{};
    std::uint32_t car_choice{};
    std::uint32_t car_category{};
    std::uint32_t model_index{};
    std::uint32_t paint_variant{};
    std::uint32_t vehicle_resource_id{};
    std::uint32_t initial_money{};
    std::int32_t credits{};
    std::vector<VersusPurchase> pending_purchases;
    std::array<std::int32_t, 3> front_ids{-1, -1, -1};
    std::array<std::uint32_t, 3> front_levels{};
    std::int32_t rear_id{-1};
    std::int32_t extra_id{-1};
    std::int32_t special_id{-1};
    std::uint32_t rear_level{};
    std::uint32_t extra_level{};
    std::uint32_t motor{};
    std::uint32_t tires{};
    std::uint32_t armor{};
    std::vector<OriginalVersusProfileDraw> profile_draws;
    std::vector<OriginalVersusSetupDraw> purchase_draws;
};

// Apply the award once on a completed race. The next grid uses the
// remaining queue, without drawing another profile or reshuffling.
void advance_versus_cpu(OriginalVersusCpuParticipant& cpu, std::int32_t award) noexcept;

// Selector 6, 0x4191eb..214. Each unassigned row takes the first unused
// positive paint. With just P0 already assigned, skip that index once.
[[nodiscard]] constexpr std::uint32_t versus_cpu_paint(std::uint32_t slot,
                                                        std::uint32_t player_paint) noexcept {
    return slot + (player_paint != 0 && slot >= player_paint);
}

struct OriginalVersusCpuRoster {
    std::vector<OriginalVersusCpuParticipant> computers;
    std::uint32_t next_profile_cursor{};
    std::uint32_t final_rng_state{};
};

struct OriginalVersusCpuRosterRequest {
    // Slots occupied by computer participants, in coordinator iteration order.
    std::span<const std::uint32_t> computer_slots;
    // Existing IDs from already constructed participant rows; the original
    // retries a random candidate if it is already present in one of 8 rows.
    std::span<const std::uint32_t> occupied_profile_ids;
    // The value copied into selector +0x3048. The original maps 0, 1 and 2 to
    // initial profile cursors 0, 11 and 22; it does not name difficulty here.
    std::uint32_t profile_group{};
    // The choice argument passed to FUN_0041bfa0; standard new CPU rows use 0.
    std::uint32_t car_choice{};
    // Selector +0x3040 copied to the CPU row as its initial money balance.
    std::uint32_t initial_money{};
    // Raw value sent to the frontend RNG seed routine. The Versus selector
    // calls its seed helper at VA 0x4191a7 before making any profile draws.
    std::uint32_t rng_state{};
};

// Reconstructs normal Versus profile selection and participant setup through
// FUN_0041bfa0/FUN_0041b4a0. Profile group is coordinator +0x3048 (cursor
// buckets 0/11/22), independent of difficulty. Initial money is coordinator
// +0x3040 and the raw seed is advanced once by the original seed helper.
// Invalid roster inputs or pathological retry loops return nullopt.
[[nodiscard]] std::optional<OriginalVersusCpuRoster> original_versus_cpu_roster(
    const OriginalVersusCpuRosterRequest& request);

} // namespace mcr::simulation

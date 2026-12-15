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

enum class OriginalCpuSetupMode : std::uint32_t {
    championship_restore_preload = 2,
    championship_single_player = 1,
    championship_local_multiplayer = 5,
    versus = 6,
};

struct OriginalCpuParticipantRequest {
    OriginalCpuSetupMode mode{OriginalCpuSetupMode::versus};
    std::uint32_t participant_slot{};
    std::uint32_t profile_id{};
    // FUN_0041bfa0's car-choice argument; fresh Championship uses 0 and the
    // promotion replacement caller passes the current league.
    std::uint32_t car_choice{};
    // The row's +0x10 paint value is assigned by the surrounding roster path.
    std::uint32_t paint_variant{};
    // FUN_0041bfa0's starting balance, before the car and equipment purchases.
    std::uint32_t initial_money{};
    // Current internal LCG state immediately before FUN_0041b4a0. This API
    // continues the stream and does not apply the seed helper again.
    std::uint32_t rng_state{};
};

struct OriginalCpuParticipantConstruction {
    OriginalVersusCpuParticipant participant;
    std::uint32_t final_rng_state{};
};

struct OriginalCpuQueueReconstruction {
    OriginalVersusCpuParticipant participant;
    std::uint32_t final_rng_state{};
};

// Reconstructs one call to FUN_0041bfa0 and its shared purchase routine. The
// selector chooses the mode-specific car affordability constants; the RNG
// state is continued through front selection and the purchase queue.
[[nodiscard]] std::optional<OriginalCpuParticipantConstruction>
original_cpu_participant(const OriginalCpuParticipantRequest& request);

// Rebuild FUN_0041b4a0's equipment queue from an already-installed row, as
// used by FUN_0041c220 after loading a saved Championship car. The supplied
// RNG state is current state (the caller has already applied startup seeding).
[[nodiscard]] std::optional<OriginalCpuQueueReconstruction>
original_cpu_rebuild_purchase_queue(OriginalVersusCpuParticipant participant,
                                    std::uint32_t rng_state);

[[nodiscard]] std::optional<std::uint32_t> original_cpu_vehicle_resource_id(
    std::uint32_t model_index, std::uint32_t paint_variant) noexcept;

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

struct OriginalChampionshipCpuRoster {
    std::vector<OriginalVersusCpuParticipant> computers;
    std::array<std::int32_t, 8> participant_paints{};
    std::uint32_t next_profile_cursor{};
    std::uint32_t final_rng_state{};
};

struct OriginalChampionshipCpuRosterRequest {
    OriginalCpuSetupMode mode{OriginalCpuSetupMode::championship_single_player};
    // CPU participant rows, in coordinator iteration order.
    std::span<const std::uint32_t> computer_slots;
    // Initial row +0x10 values. Supply eight entries when known, using -1 for
    // unassigned rows; an empty span means all eight rows start unassigned.
    std::span<const std::int32_t> participant_paints;
    // The value copied to +0x3048. Fresh mode 5 sets this to 1; the mapping
    // 0/1/2 -> profile cursors 0/11/22 is shared with selector 6.
    std::uint32_t profile_group{};
    std::uint32_t car_choice{};
    std::uint32_t initial_money{};
    // Raw GetTickCount value passed to the original seed helper at 0x4191a7.
    std::uint32_t rng_seed{};
};

// Reconstructs the sequential fresh roster path for selector 1 or 5. CPU
// profiles are consecutive from profile_group*11; the original makes no
// profile draws or duplicate scan on this path. Profile-name identity,
// purchases, paint allocation, and final setup RNG are returned for review.
[[nodiscard]] std::optional<OriginalChampionshipCpuRoster>
original_championship_cpu_roster(const OriginalChampionshipCpuRosterRequest& request);

} // namespace mcr::simulation

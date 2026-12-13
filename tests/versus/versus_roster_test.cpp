#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstdint>
#include <iostream>

namespace {

int failures = 0;

void expect(bool condition, const char* label) {
    if (condition) return;
    ++failures;
    std::cerr << "FAIL " << label << '\n';
}

void check_seed_10000_max_roster() {
    for (std::uint32_t human = 0; human < 13; ++human) {
        std::uint32_t next = 1;
        for (std::uint32_t slot = 1; slot < 8; ++slot) {
            if (next == human) ++next;
            expect(mcr::simulation::versus_cpu_paint(slot, human) == next++,
                   "CPU paint skips the human emblem");
        }
    }
    constexpr std::array<std::uint32_t, 7> slots{1, 2, 3, 4, 5, 6, 7};
    const auto roster = mcr::simulation::original_versus_cpu_roster({
        slots, {}, 0U, 0U, 11000U, 10000U,
    });
    expect(roster.has_value(), "seed 10000 builds the seven-CPU roster");
    if (!roster) return;

    constexpr std::array<std::uint32_t, 7> profiles{24, 56, 17, 12, 54, 29, 25};
    constexpr std::array<std::uint32_t, 7> models{0, 0, 1, 0, 0, 1, 1};
    constexpr std::array<std::uint32_t, 7> paints{1, 2, 3, 4, 5, 6, 7};
    constexpr std::array<std::uint32_t, 7> resources{267, 268, 282, 270, 271, 285, 286};
    constexpr std::array<std::int32_t, 7> front0{2, -1, 3, 3, -1, 3, -1};
    constexpr std::array<std::size_t, 7> purchase_draw_counts{28, 29, 29, 28, 29, 29, 30};
    expect(roster->computers.size() == slots.size(), "all CPU rows are returned");
    expect(roster->next_profile_cursor == 57U, "cursor follows the last accepted profile");
    expect(roster->final_rng_state == 383362357U,
           "final RNG state follows all profile and purchase draws");

    if (roster->computers.size() != slots.size()) return;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto& cpu = roster->computers[i];
        expect(cpu.participant_slot == slots[i], "participant order is preserved");
        expect(cpu.profile_id == profiles[i], "profile matches max-roster capture");
        expect(cpu.model_index == models[i], "car model matches max-roster capture");
        expect(cpu.paint_variant == paints[i], "paint follows participant order");
        expect(cpu.vehicle_resource_id == resources[i], "vehicle resource matches capture");
        expect(cpu.front_ids[0] == front0[i], "first front item matches max-roster capture");
        expect(cpu.front_levels[0] == (front0[i] >= 0 ? 1U : 0U),
               "first front item level matches max-roster capture");
        expect(cpu.rear_id == -1 && cpu.extra_id == -1 && cpu.special_id == -1,
               "low-budget capture buys no rear, extra, or special");
        expect(cpu.motor == 0U && cpu.tires == 0U && cpu.armor == 0U,
               "low-budget capture buys no vehicle upgrades");
        expect(cpu.purchase_draws.size() == purchase_draw_counts[i],
               "purchase RNG draw count matches max-roster capture");
    }
    auto cpu = roster->computers.front();
    const auto pending = cpu.pending_purchases.size();
    expect(cpu.credits == 100 && pending > 2, "the first unaffordable purchase survives setup");
    mcr::simulation::advance_versus_cpu(cpu, 999);
    expect(cpu.credits == 1099 && cpu.pending_purchases.size() == pending && cpu.front_levels[0] == 1,
           "below the 1100 credit price the queue does not move");
    mcr::simulation::advance_versus_cpu(cpu, 1);
    expect(cpu.credits == 0 && cpu.pending_purchases.size() == pending - 1 && cpu.front_levels[0] == 2,
           "the same front item upgrades with the accumulated balance");
    mcr::simulation::advance_versus_cpu(cpu, 3600);
    expect(cpu.credits == 0 && cpu.pending_purchases.size() == pending - 3 &&
           cpu.tires == 1 && cpu.front_levels[0] == 3 && cpu.profile_id == 24 &&
           cpu.purchase_draws.size() == purchase_draw_counts[0],
           "tire and front upgrades resume without drawing a new queue");
    expect(roster->computers.front().profile_draws.size() == 1U,
           "first CPU accepts its first profile draw");
    if (!roster->computers.front().profile_draws.empty()) {
        const auto& draw = roster->computers.front().profile_draws.front();
        expect(draw.site_va == 0x00419254U, "profile RNG call site is retained");
        expect(draw.state_before == 2142661011U, "profile draw begins after seed advance");
        expect(draw.value == 12743U && draw.profile_id == 24U,
               "captured profile draw scales to 24");
        expect(draw.state_after == 835153418U && draw.accepted,
               "profile draw state and acceptance match capture");
    }
    if (!roster->computers.front().purchase_draws.empty()) {
        const auto& draw = roster->computers.front().purchase_draws.front();
        expect(draw.site_va == 0x0041b867U && draw.value == 11816U,
               "first purchase draw selects the captured front candidate");
    }
    expect(roster->computers[5].profile_draws.size() == 2U,
           "occupied profile causes one retry for CPU 6");
    if (roster->computers[5].profile_draws.size() == 2U) {
        expect(roster->computers[5].profile_draws[0].profile_id == 17U &&
                   !roster->computers[5].profile_draws[0].accepted,
               "duplicate profile 17 is rejected");
        expect(roster->computers[5].profile_draws[1].profile_id == 29U &&
                   roster->computers[5].profile_draws[1].accepted,
               "the next unique profile 29 is accepted");
    }
}

void check_high_budget_model_and_purchases() {
    constexpr std::array<std::uint32_t, 1> slots{1};
    const auto roster = mcr::simulation::original_versus_cpu_roster({
        slots, {}, 0U, 0U, 162000U, 10000U,
    });
    expect(roster.has_value(), "high-budget setup constructs one CPU");
    if (!roster) return;
    const auto& cpu = roster->computers.front();
    expect(cpu.profile_id == 24U, "high-budget reference selects profile 24");
    expect(cpu.model_index == 7U && cpu.vehicle_resource_id == 332U,
           "profile 24 selects model 7 and paint-1 resource 332");
    expect(cpu.front_ids[0] == 2 && cpu.front_levels[0] == 5U,
           "high-budget capture buys front item 2 to level 5");
    expect(cpu.front_ids[1] == 7 && cpu.front_levels[1] == 3U,
           "high-budget capture buys front item 7 to level 3");
    expect(cpu.rear_id == 0 && cpu.rear_level == 5U,
           "high-budget capture buys rear item 0 to level 5");
    expect(cpu.extra_id == 1 && cpu.extra_level == 5U,
           "high-budget capture buys engine 1 to level 5");
    expect(cpu.special_id == 1, "special id 1 represents active equipment");
    expect(cpu.motor == 5U && cpu.tires == 3U && cpu.armor == 4U,
           "high-budget vehicle upgrade levels match the roster algorithm");
    expect(cpu.purchase_draws.size() == 39U,
           "high-budget setup consumes both front-selection draws and queue draws");
    expect(roster->final_rng_state == 1739382747U,
           "high-budget final RNG state matches the captured setup trace");
}

void check_car_budget_boundary() {
    constexpr std::array<std::uint32_t, 1> slots{1};
    const auto below = mcr::simulation::original_versus_cpu_roster({
        slots, {}, 0U, 0U, 19999U, 10000U,
    });
    const auto at = mcr::simulation::original_versus_cpu_roster({
        slots, {}, 0U, 0U, 20000U, 10000U,
    });
    expect(below && below->computers.front().profile_id == 24U &&
               below->computers.front().model_index == 0U,
           "45/32767 plus 35 percent leaves the 15,000 car unaffordable at 19,999");
    expect(at && at->computers.front().profile_id == 24U &&
               at->computers.front().model_index == 2U,
           "15,000 car is selected at the exact 20,000 money threshold");
}

void check_duplicate_and_invalid_profile_handling() {
    constexpr std::array<std::uint32_t, 1> slots{3};
    constexpr std::array<std::uint32_t, 1> used{24};
    const auto duplicate = mcr::simulation::original_versus_cpu_roster({
        slots, used, 0U, 0U, 11000U, 10000U,
    });
    expect(duplicate.has_value(), "duplicate random profile is retried");
    if (duplicate) {
        const auto& cpu = duplicate->computers.front();
        expect(cpu.profile_id == 23U && cpu.profile_draws.size() == 2U,
               "seed 10000 retries profile 24 and accepts profile 23");
        expect(!cpu.profile_draws[0].accepted && cpu.profile_draws[1].accepted,
               "duplicate profile draw metadata is retained");
        expect(duplicate->next_profile_cursor == 25U,
               "rejected profile draw still advances the cursor when applicable");
    }

    // This seed's first profile draw is raw 32767, which scales to invalid ID
    // 64. The native implementation records and rejects it before retrying.
    const auto endpoint = mcr::simulation::original_versus_cpu_roster({
        slots, {}, 0U, 0U, 11000U, 32638U,
    });
    expect(endpoint.has_value(), "profile 64 endpoint is safely retried");
    if (endpoint) {
        const auto& cpu = endpoint->computers.front();
        expect(cpu.profile_draws.size() == 2U, "invalid profile 64 consumes one draw");
        if (cpu.profile_draws.size() == 2U) {
            expect(cpu.profile_draws[0].value == 32767U &&
                       cpu.profile_draws[0].profile_id == 64U &&
                       !cpu.profile_draws[0].accepted,
                   "invalid profile 64 is visibly rejected");
            expect(cpu.profile_draws[1].profile_id == 60U &&
                       cpu.profile_draws[1].accepted,
                   "next profile 60 is accepted");
        }
    }
}

void check_cursor_groups_and_invalid_inputs() {
    const auto group_one = mcr::simulation::original_versus_cpu_roster({
        {}, {}, 1U, 0U, 11000U, 10000U,
    });
    const auto group_two = mcr::simulation::original_versus_cpu_roster({
        {}, {}, 2U, 0U, 11000U, 10000U,
    });
    expect(group_one && group_one->next_profile_cursor == 11U,
           "profile group 1 initializes the independent cursor to 11");
    expect(group_two && group_two->next_profile_cursor == 22U,
           "profile group 2 initializes the independent cursor to 22");
    expect(group_one && group_one->final_rng_state == 2142661011U,
           "empty roster still performs the original seed advance");

    constexpr std::array<std::uint32_t, 2> duplicate_slots{1, 1};
    expect(!mcr::simulation::original_versus_cpu_roster({
               duplicate_slots, {}, 0U, 0U, 11000U, 10000U,
           }), "duplicate participant slots are rejected");
    constexpr std::array<std::uint32_t, 1> invalid_slot{8};
    expect(!mcr::simulation::original_versus_cpu_roster({
               invalid_slot, {}, 0U, 0U, 11000U, 10000U,
           }), "participant slots outside the eight-row table are rejected");
    expect(!mcr::simulation::original_versus_cpu_roster({
               {}, std::array<std::uint32_t, 2>{24, 24}, 0U, 0U, 11000U, 10000U,
           }), "duplicate occupied profile IDs in the initial state are rejected");
    expect(!mcr::simulation::original_versus_cpu_roster({
               {}, std::array<std::uint32_t, 1>{64}, 0U, 0U, 11000U, 10000U,
           }), "occupied profile ID 64 is rejected");
    expect(!mcr::simulation::original_versus_cpu_roster({
               {}, {}, 3U, 0U, 11000U, 10000U,
           }), "unknown profile groups are rejected");
    expect(!mcr::simulation::original_versus_cpu_roster({
               {}, {}, 0U, 0U, 0xffffffffU, 10000U,
           }), "money outside signed original storage is rejected");
}

} // namespace

int main() {
    check_seed_10000_max_roster();
    check_high_budget_model_and_purchases();
    check_car_budget_boundary();
    check_duplicate_and_invalid_profile_handling();
    check_cursor_groups_and_invalid_inputs();
    return failures == 0 ? 0 : 1;
}

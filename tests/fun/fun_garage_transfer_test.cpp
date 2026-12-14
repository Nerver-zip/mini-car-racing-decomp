// Garage-to-gameplay transfer for all eight vehicle models, exhaustively.
//
// Purchases go through the production garage functions (garage_buy_item,
// garage_upgrade_slot), and the resulting loadout is converted by the
// production Fun loadout helpers (fun_front_weapon_ids, fun_front_refill_state,
// fun_ram_booster_equipped, fun_apply_ram_booster, fun_vehicle_parameters).
//
// Expectations are written here as independent literals, copied from the
// tables and evidence they describe, so a silent edit of a production table
// fails the test. Capacity literals are backed by the static recovery in
// analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md (pinned AsphaltDuell.exe,
// SHA-256 75df2508...): FUN_00410860 (front capacity, +0x20), FUN_0040f060 (rear
// charge, +0x8), FUN_004229f0 (garage copy) and FUN_0040ed20 (refill).

#include "mcr/app/fun_loadout.hpp"
#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace mcr::app;
using mcr::simulation::FunRefillState;
using mcr::simulation::OriginalVehicleState;

namespace {

int failures = 0;

void check(bool ok, const std::string& label) {
    if (!ok) {
        std::cerr << "FAILED: " << label << "\n";
        ++failures;
    }
}

// Independent copy of the availability strings (FUN_0044f380): one row per
// model, categories weapons (indexed by runtime weapon ID), defense (rear ID),
// special (0 Ram-Booster, 1 Active armor, 2 Jumpjets, 3 Nitro).
constexpr std::array<std::array<std::string_view, 3U>, 8U> expected_equipment{{
    {"101110000", "010000000", "001000000"},
    {"101110000", "011000000", "101000000"},
    {"101100001", "100000000", "111000000"},
    {"101111001", "111010000", "101100000"},
    {"111111100", "111100000", "110100000"},
    {"110101110", "100110000", "111100000"},
    {"111111110", "111110000", "011000000"},
    {"111010011", "100110000", "010100000"},
}};

// Independent copies of the mount table and the display-to-runtime ID map.
constexpr std::array<std::size_t, 8U> expected_front_mounts{1U, 1U, 2U, 3U, 3U, 2U, 2U, 2U};
constexpr std::array<std::uint8_t, 9U> expected_weapon_ids{4U, 0U, 3U, 2U, 8U, 6U, 5U, 1U, 7U};

// Standard machinegun (ID 0) holds 10 rounds per level, every other weapon 1.
std::uint32_t expected_capacity(std::int32_t id) {
    return id == 0 ? 10U : 1U;
}

std::uint32_t wide(std::uint8_t level) {
    return static_cast<std::uint32_t>(level);
}

VehicleLoadout fresh(std::size_t model) {
    VehicleLoadout loadout;
    loadout.model = static_cast<std::uint8_t>(model);
    return loadout;
}

bool available(std::size_t model, GarageCategory category, std::size_t cell) {
    return cell < expected_equipment[model][static_cast<std::size_t>(category)].size() &&
           expected_equipment[model][static_cast<std::size_t>(category)][cell] == '1';
}

// Weapons are listed by display cell; the expected row is indexed by runtime ID.
bool weapon_cell_available(std::size_t model, std::size_t cell) {
    return cell < 9U && expected_equipment[model][0][expected_weapon_ids[cell]] == '1';
}

std::vector<std::size_t> available_weapon_cells(std::size_t model) {
    std::vector<std::size_t> cells;
    for (std::size_t c = 0; c < 9U; ++c)
        if (weapon_cell_available(model, c)) cells.push_back(c);
    return cells;
}

std::string label(const char* what, std::size_t model, std::size_t value) {
    return std::string(what) + " model=" + std::to_string(model) + " value=" + std::to_string(value);
}

void test_tables() {
    std::array<bool, 9U> seen{};
    for (const auto id : frontend_weapon_order) {
        check(id < 9U && !seen[id], "display order is a permutation of runtime IDs 0..8");
        if (id < 9U) seen[id] = true;
    }
    check(std::equal(frontend_weapon_order.begin(), frontend_weapon_order.end(),
                     expected_weapon_ids.begin()),
          "display order 4,0,3,2,8,6,5,1,7 maps list cells to runtime IDs");
    check(std::equal(frontend_vehicle_front_mounts.begin(), frontend_vehicle_front_mounts.end(),
                     expected_front_mounts.begin()),
          "front mount counts per model are 1,1,2,3,3,2,2,2");

    // The QA route selects the sixth cell in the front list.
    constexpr std::size_t emp_cell = 5;
    check(frontend_weapon_order[emp_cell] == 6, "sixth garage cell selects the EMP");
    for (std::size_t m = 0; m < 8U; ++m) {
        check(garage_item_available(m, GarageCategory::weapons, emp_cell) == (m >= 4 && m <= 6),
              label("EMP is available only on models 4, 5 and 6", m, emp_cell));
        for (std::size_t c = 0; c < 9U; ++c) {
            check(garage_item_available(m, GarageCategory::weapons, c) == weapon_cell_available(m, c),
                  label("weapon availability follows runtime ID", m, c));
        }
        for (std::size_t c = 0; c < 5U; ++c) {
            check(garage_item_available(m, GarageCategory::defense, c) == available(m, GarageCategory::defense, c),
                  label("defense availability", m, c));
        }
        for (std::size_t c = 0; c < 4U; ++c) {
            check(garage_item_available(m, GarageCategory::special, c) == available(m, GarageCategory::special, c),
                  label("special availability", m, c));
        }
        // Unused string positions must stay clear.
        for (std::size_t c = 5U; c < 9U; ++c)
            check(expected_equipment[m][1][c] == '0', label("defense row has no entry past rear ID 4", m, c));
        for (std::size_t c = 4U; c < 9U; ++c)
            check(expected_equipment[m][2][c] == '0', label("special row has no entry past cell 3", m, c));
    }
}

void test_front_slots_and_weapons(std::size_t model) {
    const auto mounts = frontend_vehicle_front_mounts[model];
    check(mounts == expected_front_mounts[model], label("mount count", model, mounts));
    for (std::size_t k = 0; k < 3U; ++k) {
        check(garage_has_slot(model, static_cast<GarageSlot>(k)) == (k < mounts),
              label("front slot exists only up to the mount count", model, k));
    }

    const auto cells = available_weapon_cells(model);
    // Each available weapon, every level, in the first front slot.
    for (const auto cell : cells) {
        auto loadout = fresh(model);
        std::int32_t credits = 1000000;
        for (std::uint8_t level = 1; level <= garage_maximum_level; ++level) {
            const auto outcome = garage_buy_item(loadout, credits, GarageCategory::weapons, cell);
            check(outcome.changed, label("weapon purchase changes loadout", model, cell * 10U + level));
            check(loadout.front[0].cell == cell && loadout.front[0].level == level,
                  label("weapon lands in front slot 1 with its list cell", model, cell));
            const auto ids = fun_front_weapon_ids(loadout);
            check(ids[0] == expected_weapon_ids[cell], label("runtime weapon ID of the installed cell", model, cell));
            check(ids[1] == -1 && ids[2] == -1, label("empty front slots stay disabled", model, cell));
            const auto refill = fun_front_refill_state(loadout);
            const auto id = expected_weapon_ids[cell];
            check(refill.front[0].factor == wide(level), label("front factor is the level", model, cell));
            check(refill.front[0].multiplier == expected_capacity(id),
                  label("front capacity per level", model, id));
            check(refill.front[0].remaining == static_cast<std::uint32_t>(level) * expected_capacity(id),
                  label("initial ammunition is level times capacity", model, id));
            check(refill.front[1].remaining == 0U && refill.front[2].remaining == 0U,
                  label("unmounted slots carry no ammunition", model, cell));
        }
        const auto over = garage_buy_item(loadout, credits, GarageCategory::weapons, cell);
        check(!over.changed, label("level above 5 is refused", model, cell));
    }

    // Unavailable weapons are refused and leave the loadout untouched.
    for (std::size_t cell = 0; cell < 9U; ++cell) {
        if (weapon_cell_available(model, cell)) continue;
        auto loadout = fresh(model);
        std::int32_t credits = 1000000;
        const auto outcome = garage_buy_item(loadout, credits, GarageCategory::weapons, cell);
        check(!outcome.changed && credits == 1000000, label("unavailable weapon is refused", model, cell));
        check(loadout.front[0].level == 0U, label("unavailable weapon installs nothing", model, cell));
    }

    // Fill every mount with distinct weapons in display order. The slot order
    // equals the purchase order, and a further weapon is refused.
    {
        auto loadout = fresh(model);
        std::int32_t credits = 1000000;
        std::size_t installed = 0U;
        for (const auto cell : cells) {
            const auto outcome = garage_buy_item(loadout, credits, GarageCategory::weapons, cell);
            if (installed < mounts) {
                check(outcome.changed && loadout.front[installed].cell == cell,
                      label("mount fill follows purchase order", model, installed));
                ++installed;
            } else {
                check(!outcome.changed, label("no free mount refuses another weapon", model, cell));
            }
        }
        const auto ids = fun_front_weapon_ids(loadout);
        for (std::size_t k = 0; k < 3U; ++k) {
            const std::int32_t expected = k < installed ? expected_weapon_ids[cells[k]] : -1;
            check(ids[k] == expected, label("runtime IDs of the filled mounts", model, k));
        }
    }

    // Purchase restriction: no money, no change.
    if (!cells.empty()) {
        auto loadout = fresh(model);
        std::int32_t credits = 0;
        const auto outcome = garage_buy_item(loadout, credits, GarageCategory::weapons, cells[0]);
        check(outcome.not_enough_money && !outcome.changed && credits == 0 && loadout.front[0].level == 0U,
              label("weapon purchase needs credits", model, cells[0]));
    }
}

void test_rear_defense(std::size_t model) {
    for (std::size_t cell = 0; cell < 5U; ++cell) {
        if (!available(model, GarageCategory::defense, cell)) {
            auto loadout = fresh(model);
            std::int32_t credits = 1000000;
            const auto outcome = garage_buy_item(loadout, credits, GarageCategory::defense, cell);
            check(!outcome.changed && loadout.back.level == 0U,
                  label("unavailable rear item is refused", model, cell));
            continue;
        }
        auto loadout = fresh(model);
        std::int32_t credits = 1000000;
        for (std::uint8_t level = 1; level <= garage_maximum_level; ++level) {
            const auto outcome = garage_buy_item(loadout, credits, GarageCategory::defense, cell);
            check(outcome.changed, label("rear purchase", model, cell));
            check(loadout.back.cell == cell && loadout.back.level == level,
                  label("rear item keeps its ID (cell equals rear ID 0..4)", model, cell));
            const auto refill = fun_front_refill_state(loadout);
            // Verified statically: FUN_0040f060 writes charge 1 at record +8 for all
            // five rear entries (0..4), and the garage copy passes the purchased
            // level, so initial charges equal the level for every rear item.
            check(refill.rear_factor == wide(level) && refill.rear_multiplier == 1U,
                  label("rear factor is the level (native model)", model, cell));
            check(refill.rear_remaining == wide(level), label("rear initial charges", model, cell));
        }
        // One rear slot: a second defense item is refused.
        for (std::size_t other = 0; other < 5U; ++other) {
            if (other == cell || !available(model, GarageCategory::defense, other)) continue;
            const auto outcome = garage_buy_item(loadout, credits, GarageCategory::defense, other);
            check(!outcome.changed, label("only one rear item can be mounted", model, other));
        }
    }
}

void test_special_and_extra(std::size_t model) {
    const bool special_exists = available(model, GarageCategory::special, 0U) ||
                                available(model, GarageCategory::special, 1U);
    const bool extra_exists = available(model, GarageCategory::special, 2U) ||
                              available(model, GarageCategory::special, 3U);
    check(garage_has_slot(model, GarageSlot::special) == special_exists,
          label("special slot exists when Ram-Booster or Active armor is sold", model, 0));
    check(garage_has_slot(model, GarageSlot::extra) == extra_exists,
          label("extra slot exists when Jumpjets or Nitro is sold", model, 0));

    for (std::size_t cell = 0; cell < 4U; ++cell) {
        if (!available(model, GarageCategory::special, cell)) continue;
        const bool is_extra = cell >= 2U;
        auto loadout = fresh(model);
        std::int32_t credits = 1000000;
        const auto outcome = garage_buy_item(loadout, credits, GarageCategory::special, cell);
        check(outcome.changed, label("special/extra purchase", model, cell));
        const auto& slot = is_extra ? loadout.extra : loadout.special;
        check(slot.cell == cell && slot.level == 1U, label("item lands in its own slot", model, cell));
        const auto refill = fun_front_refill_state(loadout);
        const auto state_flag = [&] {
            OriginalVehicleState state;
            fun_apply_ram_booster(state, loadout);
            return state.fun_ram_booster_source;
        }();
        check(fun_ram_booster_equipped(loadout) == (cell == 0U), label("Ram-Booster is special cell 0 only", model, cell));
        check(state_flag == (cell == 0U), label("Ram-Booster flag reaches vehicle state", model, cell));
        if (cell == 1U) {
            check(refill.special_remaining == 1U, label("Active armor holds one protection charge", model, cell));
        } else {
            check(refill.special_remaining == 0U, label("no protection charge without Active armor", model, cell));
        }
        if (is_extra) {
            // Verified statically: the garage copy stores the raw level as the extra
            // capacity (+0x974) and FUN_0040ed20 copies it without a multiplier, so
            // Jumpjets and Nitro hold exactly one charge per level.
            check(refill.extra_capacity == 1U && refill.extra_remaining == 1U,
                  label("extra charge at level 1", model, cell));
            for (std::uint8_t level = 2; level <= garage_maximum_level; ++level) {
                const auto more = garage_buy_item(loadout, credits, GarageCategory::special, cell);
                check(more.changed && loadout.extra.level == level, label("extra item upgrades to level 5", model, cell));
                check(fun_front_refill_state(loadout).extra_remaining == wide(level),
                      label("extra charges follow the level (native model)", model, cell));
            }
            const auto capped = garage_buy_item(loadout, credits, GarageCategory::special, cell);
            check(!capped.changed, label("extra item is capped at level 5", model, cell));
            const auto capped_refill = fun_front_refill_state(loadout);
            check(capped_refill.special_remaining == 0U, label("extra item adds no protection", model, cell));
        } else {
            const auto again = garage_buy_item(loadout, credits, GarageCategory::special, cell);
            check(!again.changed, label("special item has no upgrades", model, cell));
        }
        // Special and extra are exclusive within their slot.
        for (std::size_t other = 0; other < 4U; ++other) {
            if (other == cell || (other >= 2U) != is_extra ||
                !available(model, GarageCategory::special, other))
                continue;
            const auto refused = garage_buy_item(loadout, credits, GarageCategory::special, other);
            check(!refused.changed, label("one item per special or extra slot", model, other));
        }
    }

    // Ram-Booster flag, when Ram-Booster is not equipped at all.
    {
        OriginalVehicleState state;
        state.fun_ram_booster_source = true;
        fun_apply_ram_booster(state, fresh(model));
        check(!state.fun_ram_booster_source, label("empty loadout clears the Ram-Booster flag", model, 0));
    }
}

void test_upgrades(std::size_t model) {
    auto loadout = fresh(model);
    std::int32_t credits = 10000000;
    const std::array<GarageSlot, 3U> parts{GarageSlot::motor, GarageSlot::tires, GarageSlot::armor};
    for (const auto slot : parts) {
        for (std::uint8_t level = 1; level <= garage_maximum_level; ++level) {
            const auto outcome = garage_upgrade_slot(loadout, credits, slot);
            check(outcome.changed, label("upgrade purchase", model, static_cast<std::size_t>(slot)));
        }
        const auto capped = garage_upgrade_slot(loadout, credits, slot);
        check(!capped.changed, label("upgrade stops at level 5", model, static_cast<std::size_t>(slot)));
    }
    check(loadout.motor == garage_maximum_level && loadout.tires == garage_maximum_level &&
              loadout.armor == garage_maximum_level,
          label("all three parts at level 5", model, 0));
    const auto params = fun_vehicle_parameters(model, loadout);
    check(params.engine_upgrade_level == loadout.motor, label("motor level reaches the parameters", model, 0));
    check(params.tire_upgrade_level == loadout.tires, label("tire level reaches the parameters", model, 0));
    check(params.armor_upgrade_level == loadout.armor, label("armor level reaches the parameters", model, 0));

    // Purchase restriction: a part costs credits.
    auto poor = fresh(model);
    std::int32_t none = 0;
    const auto refused = garage_upgrade_slot(poor, none, GarageSlot::motor);
    check(refused.not_enough_money && !refused.changed && poor.motor == 0U,
          label("upgrade needs credits", model, 0));
}

void test_refill_and_reset(std::size_t model) {
    // A fully equipped car: first available weapon, rear item, special, extra.
    auto loadout = fresh(model);
    std::int32_t credits = 10000000;
    const auto cells = available_weapon_cells(model);
    if (!cells.empty()) {
        for (int i = 0; i < 2; ++i) (void)garage_buy_item(loadout, credits, GarageCategory::weapons, cells[0]);
    }
    for (std::size_t cell = 0; cell < 5U; ++cell) {
        if (available(model, GarageCategory::defense, cell)) {
            (void)garage_buy_item(loadout, credits, GarageCategory::defense, cell);
            break;
        }
    }
    for (std::size_t cell = 0; cell < 4U; ++cell) {
        if (available(model, GarageCategory::special, cell)) {
            (void)garage_buy_item(loadout, credits, GarageCategory::special, cell);
            break;
        }
    }

    const auto fresh_state = fun_front_refill_state(loadout);
    FunRefillState used = fresh_state;
    for (auto& slot : used.front) slot.remaining = 0U;
    used.rear_remaining = 0U;
    used.extra_remaining = 0U;
    used.special_remaining = 0U;
    mcr::simulation::refill_fun_equipment(used);
    check(used.front[0].remaining == fresh_state.front[0].remaining &&
              used.front[1].remaining == fresh_state.front[1].remaining &&
              used.front[2].remaining == fresh_state.front[2].remaining &&
              used.rear_remaining == fresh_state.rear_remaining &&
              used.extra_remaining == fresh_state.extra_remaining &&
              used.special_remaining == fresh_state.special_remaining,
          label("refill restores every slot to its purchased amount", model, 0));
    check(fun_front_refill_state(loadout).front[0].remaining == fresh_state.front[0].remaining,
          label("refill is a pure function of the loadout", model, 0));

    // Refill is idempotent: a second refill changes nothing.
    FunRefillState twice = used;
    mcr::simulation::refill_fun_equipment(twice);
    check(twice.front[0].remaining == used.front[0].remaining && twice.rear_remaining == used.rear_remaining,
          label("refill twice equals refill once", model, 0));
}

} // namespace

int main() {
    test_tables();
    for (std::size_t model = 0; model < 8U; ++model) {
        test_front_slots_and_weapons(model);
        test_rear_defense(model);
        test_special_and_extra(model);
        test_upgrades(model);
        test_refill_and_reset(model);
    }
    if (failures != 0) {
        std::cerr << failures << " garage-transfer check(s) failed\n";
        return 1;
    }
    std::cout << "fun garage transfer: all eight models verified\n";
    return 0;
}

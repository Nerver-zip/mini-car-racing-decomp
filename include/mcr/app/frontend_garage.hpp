#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// Garage economy of template 0x74 and the car trade-in of template 0x78, free
// of SDL, graphics and files. Rules and prices are the ones observed in
// analysis/evidence/FRONTEND-GARAGE-ROUTES.md; anything not observed is marked
// "inferred" or left unimplemented. No original routine was decompiled.
namespace mcr::app {

enum class GarageCategory : std::uint8_t {
    weapons,
    defense,
    special,
};

enum class GarageSlot : std::uint8_t {
    front1,
    front2,
    front3,
    back,     // defense items
    special,  // Ram-Booster or Active armor; no level bar
    extra,    // Jumpjets or Nitro
    motor,
    armor,
    tires,  // all four tires share one level
};

inline constexpr std::size_t garage_list_cells = 9U;
inline constexpr std::uint8_t garage_maximum_level = 5U;

// An installed list item; `cell` is its position in the category list and is
// meaningful only while `level` is not zero.
struct GarageItem {
    std::uint8_t cell{};
    std::uint8_t level{};
};

// One car with its installed parts. A bought car starts empty.
struct VehicleLoadout {
    std::uint8_t model{};
    std::array<GarageItem, 3U> front{};
    GarageItem back{};
    GarageItem special{};
    GarageItem extra{};
    std::uint8_t motor{};
    std::uint8_t armor{};
    std::uint8_t tires{};
};

enum class GarageMessage : std::uint8_t {
    none,
    item,  // list item description with a price
    not_available,
    upgrade_motor,
    upgrade_armor,
    upgrade_tires,
    upgrading,
    no_more_upgrades,
    sell_offer,
    swap,
};

// The bottom description line.
struct GarageLine {
    GarageMessage message{GarageMessage::none};
    GarageCategory category{GarageCategory::weapons};
    std::uint8_t cell{};
    std::int32_t credits{};
};

[[nodiscard]] std::string garage_line_text(const GarageLine& line);

struct GarageOutcome {
    // Absent: the line is left as it was.
    std::optional<GarageLine> line;
    bool changed{};
    bool not_enough_money{};
};

// Number of list items of a category (9, 5 and 4).
[[nodiscard]] std::size_t garage_item_count(GarageCategory category) noexcept;
[[nodiscard]] bool garage_item_available(std::size_t model,
                                         GarageCategory category,
                                         std::size_t cell) noexcept;
[[nodiscard]] bool garage_has_slot(std::size_t model, GarageSlot slot) noexcept;
// Level shown by the slot's bar; zero for an empty slot.
[[nodiscard]] std::uint8_t garage_slot_level(const VehicleLoadout& loadout,
                                             GarageSlot slot) noexcept;
// The installed list item of an item slot.
[[nodiscard]] std::optional<GarageItem> garage_slot_item(
    const VehicleLoadout& loadout, GarageSlot slot) noexcept;

// Buy mode, click on list cell `cell`.
[[nodiscard]] GarageOutcome garage_buy_item(VehicleLoadout& loadout,
                                            std::int32_t& credits,
                                            GarageCategory category,
                                            std::size_t cell) noexcept;
// Buy mode, click on an installed part.
[[nodiscard]] GarageOutcome garage_upgrade_slot(VehicleLoadout& loadout,
                                                std::int32_t& credits,
                                                GarageSlot slot) noexcept;
// Sell mode, click on a slot: removes one level for half its price.
[[nodiscard]] GarageOutcome garage_sell_slot(VehicleLoadout& loadout,
                                             std::int32_t& credits,
                                             GarageSlot slot) noexcept;
// Swap button 0 exchanges front slots 1 and 2, button 1 slots 2 and 3.
[[nodiscard]] GarageOutcome garage_swap_front(VehicleLoadout& loadout,
                                              std::size_t button) noexcept;

// Credits paid for the installed levels.
[[nodiscard]] std::int32_t garage_money_spent(
    const VehicleLoadout& loadout) noexcept;
// "Old car" value. Inferred: three quarters of the car price plus half of the
// money spent on installed upgrades fits every captured value; the original
// routine has not been located.
[[nodiscard]] std::int32_t garage_trade_in_value(
    const VehicleLoadout& loadout) noexcept;

}  // namespace mcr::app

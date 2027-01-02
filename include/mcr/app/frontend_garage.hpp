#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Garage economy of template 0x74 and the car trade-in of template 0x78, free
// of SDL, graphics and files. Rules and prices are the ones observed in
// analysis/evidence/FRONTEND-GARAGE-ROUTES.md, which also records the original
// routines the prices, swap and trade-in were read from.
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
inline constexpr std::uint8_t garage_nitro_cell = 3U; // its place among the specials

// An installed list item; `cell` is its position in the category list and is
// meaningful only while `level` is not zero.
struct GarageItem {
    std::uint8_t cell{};
    std::uint8_t level{};
    bool operator==(const GarageItem &) const = default;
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
    bool operator==(const VehicleLoadout &) const = default;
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
    no_upgrades_possible,  // filled Special slot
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

// Description line shown while the pointer is over a slot: the next level in
// Buy mode, the refund in Sell mode, blank for empty slots and stock parts
// that cannot be sold. Nothing is changed.
[[nodiscard]] GarageLine garage_hover_slot(const VehicleLoadout& loadout,
                                           GarageSlot slot, bool sell) noexcept;

// Credits paid for the installed levels.
[[nodiscard]] std::int32_t garage_money_spent(
    const VehicleLoadout& loadout) noexcept;
// "Old car" value (RVA 0x2460): three quarters of the car price plus half of
// the money spent on installed upgrades (RVA 0x4fce0), each truncated.
[[nodiscard]] std::int32_t garage_trade_in_value(
    const VehicleLoadout& loadout) noexcept;

// Item animation of template 0x74 (analysis/evidence/FRONTEND-ANIMATION.md):
// every control keeps its own frame counter, and the 50 ms window timer
// advances the one of the focused control only (RVA 0x4b9f0). Controls draw
// their bank at counter modulo frame count.
struct GaragePoint {
    int x;
    int y;
};
// Template origins of the 64x48 controls that draw a bank: front 1..3, back,
// Special, Extra, motor, armor, four tires, then the nine list cells.
inline constexpr std::array<GaragePoint, 21U> garage_animated_controls{
    {{81, 106},  {81, 169},  {81, 234},  {498, 170}, {260, 273}, {334, 273},
     {171, 169}, {298, 73},  {152, 82},  {428, 82},  {428, 263}, {152, 263},
     {22, 378},  {88, 378},  {154, 378}, {220, 378}, {286, 378}, {352, 378},
     {418, 378}, {484, 378}, {550, 378}}};
inline constexpr std::size_t garage_first_list_control = 12U;
inline constexpr std::uint64_t garage_tick_ms = 50U;

using GarageFrames =
    std::array<std::uint32_t, garage_animated_controls.size()>;

// "control:counter,..." as used by QA (MCR_FRONTEND_GARAGE_FRAMES); unlisted
// controls are zero and parsing stops at the first malformed pair.
[[nodiscard]] GarageFrames parse_garage_frames(std::string_view list) noexcept;

// The animated control whose origin is (x, y).
[[nodiscard]] std::optional<std::size_t> garage_animated_control(int x,
                                                                 int y) noexcept;

struct GarageAnimation {
    GarageFrames frames{};
    std::uint64_t tick{};

    // Credits the timer ticks up to `now` to the focused control, if any.
    // Returns whether a counter changed.
    bool advance(std::optional<std::size_t> focused,
                 std::uint64_t now) noexcept;
    // Swap button 0 or 1 restarts the two front slots it exchanges.
    void swap_front(std::size_t button) noexcept;
};

}  // namespace mcr::app

#include "mcr/app/frontend_garage.hpp"

#include "mcr/app/frontend_vehicle_tables.hpp"

#include <algorithm>
#include <charconv>
#include <string_view>
#include <utility>

namespace mcr::app {
namespace {

using vehicle_catalog::armor_prices;
using vehicle_catalog::motor_prices;
using vehicle_catalog::nitro_prices;
using vehicle_catalog::rear_prices;
using vehicle_catalog::special_prices;
using vehicle_catalog::tire_prices;
using Ladder = vehicle_catalog::UpgradePrices;
static_assert(garage_maximum_level == Ladder{}.size());

constexpr std::size_t jumpjet_cell = 2U;
constexpr std::size_t nitro_cell = garage_nitro_cell;

constexpr std::array<std::string_view, 9U> weapon_texts{
    "Laser, cheap weapon with big hit zone!",
    "Standard machinegun, low damage, high fire rate!",
    "Missile, takes any slope, high damage at low cost!",
    "Plasma, medium damage, bounces from the boundary!",
    "Disruptor, medium damage, goes through cars!",
    "EMP-Missile, low damage, but affects electronics!",
    "Swarmer, six mini-missiles per shot!",
    "Homing missile, easy handling!",
    "Quantumtorpedo, takes slopes and bounces, high damage!"};
constexpr std::array<std::string_view, 5U> defense_texts{
    "Standard mine, be first - stay first!",
    "Oil, let your opponents show their driving skill!",
    "Glue, adds extra traction for your co-drivers!",
    "EMP-Mine, low damage, but affects electronics!",
    "Clustermine, drops several explosive pods!"};
// The double space is in the original string.
constexpr std::array<std::string_view, 4U> special_texts{
    "Ram-Booster,  more collision damage for your opponents!",
    "Active armor, neutralizes one hit per lap!",
    "Jumpjets, providing the decisive leap!",
    "Nitro, gives you some extra acceleration!"};

[[nodiscard]] std::int32_t base_price(GarageCategory category,
                                      std::size_t cell) noexcept {
    switch (category) {
    case GarageCategory::weapons: return vehicle_catalog::front_prices[frontend_weapon_order[cell]];
    case GarageCategory::defense: return rear_prices[cell];
    case GarageCategory::special: return special_prices[cell];
    }
    return 0;
}

// Price of the level above `level`, or nothing when there is none. Weapons
// (RVA 0x4f080) and mines (RVA 0x4f1b0) store the same price at all five
// levels, as do Jumpjets (RVA 0x4f300). Ram-Booster and Active armor have a
// single price (RVA 0x4f360).
[[nodiscard]] std::optional<std::int32_t> item_price(
    GarageCategory category, std::size_t cell, std::uint8_t level) noexcept {
    if (level >= garage_maximum_level) return std::nullopt;
    if (category != GarageCategory::special) return base_price(category, cell);
    if (cell == nitro_cell) return nitro_prices[level];
    if (level == 0U || cell == jumpjet_cell) return base_price(category, cell);
    return std::nullopt;
}

[[nodiscard]] constexpr bool is_part(GarageSlot slot) noexcept {
    return slot == GarageSlot::motor || slot == GarageSlot::armor ||
           slot == GarageSlot::tires;
}

[[nodiscard]] constexpr const Ladder& part_prices(GarageSlot slot) noexcept {
    return slot == GarageSlot::motor   ? motor_prices
           : slot == GarageSlot::armor ? armor_prices
                                       : tire_prices;
}

[[nodiscard]] constexpr GarageMessage part_message(GarageSlot slot) noexcept {
    return slot == GarageSlot::motor   ? GarageMessage::upgrade_motor
           : slot == GarageSlot::armor ? GarageMessage::upgrade_armor
                                       : GarageMessage::upgrade_tires;
}

template <typename Loadout>
[[nodiscard]] auto* part_level(Loadout& loadout, GarageSlot slot) noexcept {
    return slot == GarageSlot::motor   ? &loadout.motor
           : slot == GarageSlot::armor ? &loadout.armor
                                       : &loadout.tires;
}

template <typename Loadout>
[[nodiscard]] auto* item_in(Loadout& loadout, GarageSlot slot) noexcept {
    switch (slot) {
    case GarageSlot::front1: return &loadout.front[0U];
    case GarageSlot::front2: return &loadout.front[1U];
    case GarageSlot::front3: return &loadout.front[2U];
    case GarageSlot::back: return &loadout.back;
    case GarageSlot::special: return &loadout.special;
    default: return &loadout.extra;
    }
}

[[nodiscard]] constexpr GarageCategory slot_category(GarageSlot slot) noexcept {
    return slot == GarageSlot::back ? GarageCategory::defense
           : slot == GarageSlot::special || slot == GarageSlot::extra
               ? GarageCategory::special
               : GarageCategory::weapons;
}

[[nodiscard]] GarageOutcome line_only(GarageLine line) noexcept {
    return {line, false, false};
}

// The first installed or, with `installed` false, free slot for an item.
[[nodiscard]] std::optional<GarageSlot> matching_slot(
    const VehicleLoadout& loadout, GarageCategory category, std::size_t cell,
    bool installed) noexcept {
    std::array<GarageSlot, 3U> candidates{};
    std::size_t count = 1U;
    if (category == GarageCategory::weapons) {
        candidates = {GarageSlot::front1, GarageSlot::front2,
                      GarageSlot::front3};
        count = 3U;
    } else if (category == GarageCategory::defense) {
        candidates[0U] = GarageSlot::back;
    } else {
        candidates[0U] = cell < 2U ? GarageSlot::special : GarageSlot::extra;
    }
    for (std::size_t i = 0U; i < count; ++i) {
        if (!garage_has_slot(loadout.model, candidates[i])) continue;
        const auto& item = *item_in(loadout, candidates[i]);
        if (installed ? item.level != 0U && item.cell == cell
                      : item.level == 0U)
            return candidates[i];
    }
    return std::nullopt;
}

}  // namespace

std::size_t garage_item_count(GarageCategory category) noexcept {
    return category == GarageCategory::weapons   ? frontend_weapon_order.size()
           : category == GarageCategory::defense ? rear_prices.size()
                                                 : special_prices.size();
}

bool garage_item_available(std::size_t model, GarageCategory category,
                           std::size_t cell) noexcept {
    if (model >= frontend_vehicle_equipment.size() ||
        cell >= garage_item_count(category))
        return false;
    const std::size_t id = category == GarageCategory::weapons
                               ? frontend_weapon_order[cell]
                               : cell;
    return frontend_vehicle_equipment[model]
                                     [static_cast<std::size_t>(category)][id] ==
           '1';
}

bool garage_has_slot(std::size_t model, GarageSlot slot) noexcept {
    if (model >= frontend_vehicle_front_mounts.size()) return false;
    switch (slot) {
    case GarageSlot::front1:
    case GarageSlot::front2:
    case GarageSlot::front3:
        return static_cast<std::size_t>(slot) <
               frontend_vehicle_front_mounts[model];
    case GarageSlot::special:
        return garage_item_available(model, GarageCategory::special, 0U) ||
               garage_item_available(model, GarageCategory::special, 1U);
    case GarageSlot::extra:
        return garage_item_available(model, GarageCategory::special, 2U) ||
               garage_item_available(model, GarageCategory::special, 3U);
    default: return true;
    }
}

std::uint8_t garage_slot_level(const VehicleLoadout& loadout,
                               GarageSlot slot) noexcept {
    return is_part(slot) ? *part_level(loadout, slot)
                         : item_in(loadout, slot)->level;
}

std::optional<GarageItem> garage_slot_item(const VehicleLoadout& loadout,
                                           GarageSlot slot) noexcept {
    if (is_part(slot) || item_in(loadout, slot)->level == 0U)
        return std::nullopt;
    return *item_in(loadout, slot);
}

GarageOutcome garage_buy_item(VehicleLoadout& loadout, std::int32_t& credits,
                              GarageCategory category,
                              std::size_t cell) noexcept {
    // Empty cells have no visible effect and leave the line blank.
    if (cell >= garage_item_count(category)) return line_only({});
    if (!garage_item_available(loadout.model, category, cell))
        return line_only({GarageMessage::not_available, category,
                          static_cast<std::uint8_t>(cell), 0});
    const auto index = static_cast<std::uint8_t>(cell);
    // The line shows the price of the next level (observed for Nitro).
    const auto description = [&](std::uint8_t level) {
        return GarageLine{GarageMessage::item, category, index,
                          item_price(category, cell, level)
                              .value_or(base_price(category, cell))};
    };
    // An installed item is raised; otherwise it takes a free slot.
    auto slot = matching_slot(loadout, category, cell, true);
    if (!slot) slot = matching_slot(loadout, category, cell, false);
    if (!slot) return line_only(description(0U));
    auto& item = *item_in(loadout, *slot);
    const std::uint8_t level = item.level;
    // A full Jumpjet or Nitro cell says so; weapon and mine cells keep their
    // description (RVA 0x4a580).
    if (*slot == GarageSlot::extra && level >= garage_maximum_level)
        return line_only({GarageMessage::no_more_upgrades});
    const auto price = item_price(category, cell, level);
    if (!price) return line_only(description(level));
    if (credits < *price) return {description(level), false, true};
    credits -= *price;
    item = {index, static_cast<std::uint8_t>(level + 1U)};
    // The purchase that fills Jumpjets or Nitro already says so (observed).
    if (*slot == GarageSlot::extra && item.level >= garage_maximum_level)
        return {GarageLine{GarageMessage::no_more_upgrades,
                           GarageCategory::weapons, 0U, 0},
                true, false};
    return {description(item.level), true, false};
}

GarageOutcome garage_upgrade_slot(VehicleLoadout& loadout,
                                  std::int32_t& credits,
                                  GarageSlot slot) noexcept {
    if (!garage_has_slot(loadout.model, slot)) return {};
    const GarageLine maximum{GarageMessage::no_more_upgrades,
                             GarageCategory::weapons, 0U, 0};
    if (is_part(slot)) {
        auto& level = *part_level(loadout, slot);
        if (level >= garage_maximum_level) return line_only(maximum);
        const auto& prices = part_prices(slot);
        const GarageLine offer{part_message(slot), GarageCategory::weapons, 0U,
                               prices[level]};
        if (credits < prices[level]) return {offer, false, true};
        credits -= prices[level];
        ++level;
        if (level == garage_maximum_level) return {maximum, true, false};
        return {GarageLine{offer.message, offer.category, 0U, prices[level]},
                true, false};
    }
    auto& item = *item_in(loadout, slot);
    // Clicking an empty slot shows nothing. A filled special slot has no
    // upgrades: no charge, only the line (observed for both its items).
    if (item.level == 0U) return {};
    if (slot == GarageSlot::special)
        return line_only({GarageMessage::no_upgrades_possible});
    if (item.level >= garage_maximum_level) return line_only(maximum);
    const auto category = slot_category(slot);
    const auto price = item_price(category, item.cell, item.level);
    if (!price) return {};
    const auto upgrading = [&](std::int32_t value) {
        return GarageLine{GarageMessage::upgrading, category, item.cell, value};
    };
    if (credits < *price) return {upgrading(*price), false, true};
    credits -= *price;
    ++item.level;
    const auto next = item_price(category, item.cell, item.level);
    return {next ? upgrading(*next) : maximum, true, false};
}

GarageOutcome garage_sell_slot(VehicleLoadout& loadout, std::int32_t& credits,
                               GarageSlot slot) noexcept {
    if (!garage_has_slot(loadout.model, slot)) return {};
    const std::uint8_t level = garage_slot_level(loadout, slot);
    // Stock parts and empty slots show no change.
    if (level == 0U) return {};
    const auto category = slot_category(slot);
    const std::uint8_t cell =
        is_part(slot) ? std::uint8_t{0U} : item_in(loadout, slot)->cell;
    const auto paid = [&](std::uint8_t bought) {
        return is_part(slot)
                   ? part_prices(slot)[bought - 1U]
                   : item_price(category, cell,
                                static_cast<std::uint8_t>(bought - 1U))
                         .value_or(base_price(category, cell));
    };
    credits += paid(level) / 2;
    const auto remaining = static_cast<std::uint8_t>(level - 1U);
    if (is_part(slot))
        *part_level(loadout, slot) = remaining;
    else
        item_in(loadout, slot)->level = remaining;
    if (remaining == 0U) return {GarageLine{}, true, false};
    return {GarageLine{GarageMessage::sell_offer, category, cell,
                       paid(remaining) / 2},
            true, false};
}

GarageLine garage_hover_slot(const VehicleLoadout& loadout, GarageSlot slot,
                             bool sell) noexcept {
    if (!garage_has_slot(loadout.model, slot)) return {};
    auto copy = loadout;
    std::int32_t money = 0;
    if (sell) {
        // The refund of the level installed now, not of the one below it.
        const std::uint8_t level = garage_slot_level(loadout, slot);
        if (level == 0U) return {};
        static_cast<void>(garage_sell_slot(copy, money, slot));
        return {GarageMessage::sell_offer, GarageCategory::weapons, 0U, money};
    }
    const auto outcome = garage_upgrade_slot(copy, money, slot);
    return outcome.line.value_or(GarageLine{});
}

GarageOutcome garage_swap_front(VehicleLoadout& loadout,
                                std::size_t button) noexcept {
    // One routine serves every car: button 0 exchanges the first two front
    // slots whenever the model has at least two (RVA 0x48e8c).
    if (loadout.model >= frontend_vehicle_front_mounts.size() ||
        button + 1U >= frontend_vehicle_front_mounts[loadout.model])
        return {};
    std::swap(loadout.front[button], loadout.front[button + 1U]);
    return {GarageLine{GarageMessage::swap, GarageCategory::weapons, 0U, 0},
            true, false};
}

std::int32_t garage_money_spent(const VehicleLoadout& loadout) noexcept {
    std::int32_t total = 0;
    for (std::size_t i = 0U; i <= static_cast<std::size_t>(GarageSlot::tires);
         ++i) {
        const auto slot = static_cast<GarageSlot>(i);
        if (slot == GarageSlot::back) {
            // FUN_0044fce0 sums the live count, including extra CPU purchases
            // after a restore. Human garage purchases still stop at level five.
            for (std::uint32_t step = 0; step < loadout.back.level; ++step) {
                const auto price = vehicle_catalog::rear_price(loadout.back.cell, step);
                if (!price) break;
                total += *price;
            }
            continue;
        }
        const std::uint8_t level = std::min(garage_slot_level(loadout, slot),
                                            garage_maximum_level);
        for (std::uint8_t step = 0U; step < level; ++step) {
            if (is_part(slot)) {
                total += part_prices(slot)[step];
                continue;
            }
            const auto category = slot_category(slot);
            const std::size_t cell = item_in(loadout, slot)->cell;
            total += item_price(category, cell, step)
                         .value_or(base_price(category, cell));
        }
    }
    return total;
}

std::int32_t garage_trade_in_value(const VehicleLoadout& loadout) noexcept {
    const std::size_t model = std::min<std::size_t>(
        loadout.model, frontend_vehicle_prices.size() - 1U);
    return frontend_vehicle_prices[model] * 3 / 4 +
           garage_money_spent(loadout) / 2;
}

std::string garage_line_text(const GarageLine& line) {
    const std::string credits = std::to_string(line.credits);
    switch (line.message) {
    case GarageMessage::none: return {};
    case GarageMessage::item: {
        if (line.cell >= garage_item_count(line.category)) return {};
        const std::string_view text =
            line.category == GarageCategory::weapons ? weapon_texts[line.cell]
            : line.category == GarageCategory::defense
                ? defense_texts[line.cell]
                : special_texts[line.cell];
        return std::string(text) + " (" + credits + " Credits)";
    }
    case GarageMessage::not_available: return "Not available for this car!";
    case GarageMessage::upgrade_motor:
        return "Upgrade engine! (" + credits + " Credits)";
    case GarageMessage::upgrade_armor:
        return "Additional armor for the defensive driver! (" + credits +
               " Credits)";
    case GarageMessage::upgrade_tires:
        return "Upgrade tires! (" + credits + " Credits)";
    case GarageMessage::upgrading:
        return "Upgrading for " + credits + " Credits!";
    case GarageMessage::no_more_upgrades: return "No more upgrades available!";
    case GarageMessage::sell_offer:
        return "You'll get " + credits + " Credits, if you sell it!";
    case GarageMessage::swap: return "Swap weapons!";
    case GarageMessage::no_upgrades_possible: return "No upgrades possible!";
    }
    return {};
}

GarageFrames parse_garage_frames(std::string_view list) noexcept {
    GarageFrames frames{};
    const char* at = list.data();
    const char* const end = at + list.size();
    while (at != end) {
        std::size_t control = 0U;
        std::uint32_t counter = 0U;
        const auto first = std::from_chars(at, end, control);
        if (first.ec != std::errc{} || first.ptr == end || *first.ptr != ':')
            break;
        const auto second = std::from_chars(first.ptr + 1, end, counter);
        if (second.ec != std::errc{}) break;
        if (control < frames.size()) frames[control] = counter;
        at = second.ptr;
        if (at == end || *at != ',') break;
        ++at;
    }
    return frames;
}

std::optional<std::size_t> garage_animated_control(int x, int y) noexcept {
    for (std::size_t i = 0U; i < garage_animated_controls.size(); ++i) {
        if (garage_animated_controls[i].x == x &&
            garage_animated_controls[i].y == y)
            return i;
    }
    return std::nullopt;
}

bool GarageAnimation::advance(std::optional<std::size_t> focused,
                              std::uint64_t now) noexcept {
    const std::uint64_t elapsed = now > tick ? now - tick : 0U;
    tick = now;
    if (elapsed == 0U || !focused || *focused >= frames.size()) return false;
    frames[*focused] += static_cast<std::uint32_t>(elapsed);
    return true;
}

void GarageAnimation::swap_front(std::size_t button) noexcept {
    if (button > 1U) return;
    frames[button] = 0U;
    frames[button + 1U] = 0U;
}

}  // namespace mcr::app

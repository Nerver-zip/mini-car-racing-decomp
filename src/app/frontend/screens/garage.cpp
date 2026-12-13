#include "screens.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace mcr::app::frontend::screens {

namespace {

void garage_item(Canvas &canvas, const FrontendComposeAssets &assets, std::uint16_t bank, int x,
                 int y, bool animated = true) {
    const auto index = static_cast<std::size_t>(bank - frontend_first_garage_bank);
    if (index >= assets.garage_items.size()) return;
    constexpr std::size_t pixels = 64U * 48U;
    const auto bank_frames = assets.garage_items[index];
    const std::size_t count = bank_frames.size() / pixels;
    if (count == 0U) return;
    const auto control = animated ? garage_animated_control(x, y) : std::nullopt;
    const std::size_t counter = control ? assets.garage_frames[*control] : 0U;
    canvas.blit(bank_frames.subspan(counter % count * pixels, pixels), 64, 48, x, y);
}

void garage_slot(Canvas &canvas, const FrontendComposeAssets &assets, int x, int y,
                 std::uint16_t bank, std::optional<std::size_t> level) {
    canvas.blit(assets.garage_slot, 68, 52, x - 2, y - 2);
    canvas.fill({x, y, 64, 48}, black);
    if (bank != 0U) garage_item(canvas, assets, bank, x, y);
    if (level)
        canvas.blit(
            assets.garage_levels[std::min<std::size_t>(*level, frontend_garage_level_count - 1U)],
            65, 7, x, y + 50);
}

[[nodiscard]] std::uint16_t garage_bank(GarageCategory category, std::size_t cell) noexcept {
    return category == GarageCategory::weapons   ? frontend_weapon_banks[cell]
           : category == GarageCategory::defense ? frontend_defense_banks[cell]
                                                 : frontend_special_banks[cell];
}

} // namespace

void compose_garage(Canvas &canvas, const FrontendComposeAssets &assets,
                    const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    const auto &loadout = state.loadout;
    const std::size_t model = std::min<std::size_t>(loadout.model, 7U);
    // Template 0x74. The player name is centred without shadow; an even
    // leftover is rounded left (fits the "Player" and "Bravo" captures).
    const auto name = driver_name(state);
    canvas.text(font, name, 8 + (135 - Canvas::text_width(font, name)) / 2, 12, white);
    canvas.label(font, std::to_string(state.championship_credits) + " $", {21, 40, 109, 22});

    for (const auto &[x, y] :
         {std::pair{152, 82}, std::pair{428, 82}, std::pair{152, 263}, std::pair{428, 263}})
        garage_slot(canvas, assets, x, y, frontend_tire_bank, loadout.tires);
    garage_slot(canvas, assets, 298, 73, frontend_armor_bank, loadout.armor);
    garage_slot(canvas, assets, 171, 169, frontend_motor_bank, loadout.motor);

    // Item slots in GarageSlot order (templates 0x452..0x468).
    constexpr std::array<std::pair<int, int>, 6U> positions{
        {{81, 106}, {81, 169}, {81, 234}, {498, 170}, {260, 273}, {334, 273}}};
    for (std::size_t i = 0U; i < positions.size(); ++i) {
        const auto slot = static_cast<GarageSlot>(i);
        if (!garage_has_slot(model, slot)) continue;
        const auto category = slot == GarageSlot::back ? GarageCategory::defense
                              : i >= 4U                ? GarageCategory::special
                                                       : GarageCategory::weapons;
        const auto item = garage_slot_item(loadout, slot);
        std::optional<std::size_t> level;
        if (slot != GarageSlot::special) level = garage_slot_level(loadout, slot);
        garage_slot(canvas, assets, positions[i].first, positions[i].second,
                    item ? garage_bank(category, item->cell) : std::uint16_t{0U}, level);
    }
    // Swap buttons (templates 0x44F and 0x450), DAT 124 keyed on black.
    for (std::size_t i = 0U; i + 1U < frontend_vehicle_front_mounts[model]; ++i)
        canvas.blit_keyed(assets.swap_icon, 16, 20, 59, 153 + 64 * static_cast<int>(i));

    const auto category = state.garage_category;
    const std::size_t count = garage_item_count(category);
    for (std::size_t i = 0U; i < garage_list_cells; ++i) {
        const int x = 22 + 66 * static_cast<int>(i);
        canvas.fill({x, 378, 64, 48}, black);
        if (i >= count) continue;
        // An unavailable item is drawn from frame 0 and shaded.
        const bool available = garage_item_available(model, category, i);
        garage_item(canvas, assets, garage_bank(category, i), x, 378, available);
        if (!available) canvas.darken({x, 378, 64, 48}, 1U, 2U, 2U);
    }

    if (const auto text = garage_line_text(state.garage_line); !text.empty())
        canvas.label(small(assets), text, {15, 448, 538, 19});
}

} // namespace mcr::app::frontend::screens

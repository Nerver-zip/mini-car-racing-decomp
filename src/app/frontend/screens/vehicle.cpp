#include "screens.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace mcr::app::frontend::screens {

namespace {

// FUN_00440080: filled width is value / maximum of the control; the colour
// runs red-yellow-green over (value - minimum) / (maximum - minimum). The
// remainder of the control is black.
void gauge(Canvas &canvas, Rect area, float minimum, float maximum, float value) {
    const double normalized =
        (static_cast<double>(value) - minimum) / (static_cast<double>(maximum) - minimum);
    const double doubled = std::clamp(normalized + normalized, 0.0, 2.0);
    const int segment = std::min(static_cast<int>(doubled), 1);
    const auto weight = static_cast<unsigned>((doubled - segment) * 255.0);
    constexpr std::array<std::uint32_t, 3U> stops{0xff0000U, 0xffff00U, 0x00ff00U};
    const auto from = stops[static_cast<std::size_t>(segment)];
    const auto to = stops[static_cast<std::size_t>(segment) + 1U];
    const auto mix = [&](unsigned shift) {
        return (((to >> shift) & 255U) * weight + ((from >> shift) & 255U) * (255U - weight)) >> 8U;
    };
    const auto color = static_cast<std::uint16_t>(((mix(16U) >> 3U) << 11U) |
                                                  ((mix(8U) >> 2U) << 5U) | (mix(0U) >> 3U));
    const int filled = std::clamp(
        static_cast<int>(static_cast<double>(value) / maximum * area.width + 0.5), 0, area.width);
    canvas.fill(area, black);
    canvas.fill({area.x, area.y, filled, area.height}, color);
}

void vehicle_gauges(Canvas &canvas, std::size_t model) {
    std::array<float, 8U> speed{}, traction{}, acceleration{};
    float armor = 0.0F;
    for (std::size_t i = 0U; i < speed.size(); ++i) {
        const auto row = simulation::original_vehicle_attributes(i);
        const auto stats = simulation::original_vehicle_attributes(model);
        if (!row || !stats) return;
        // Captions in the original: "Speed" is the FUN_0044fc20 metric,
        // "Traction" the FUN_00402aa6 score, "Acceleration" table word 0.
        speed[i] = static_cast<float>(row->ui_speed_metric);
        traction[i] = static_cast<float>(static_cast<double>(row->raw_acceleration) /
                                         std::pow(row->ui_speed_metric * 0.5, 1.1));
        acceleration[i] = row->drive_power_or_speed;
        armor = static_cast<float>(stats->armor_units);
    }
    const auto draw = [&](int y, const std::array<float, 8U> &values) {
        const auto [low, high] = std::minmax_element(values.begin(), values.end());
        gauge(canvas, {140, y, 84, 10}, *low, *high, values[model]);
    };
    gauge(canvas, {140, 332, 84, 10}, 3.0F, 5.0F, armor);
    draw(356, speed);
    draw(380, traction);
    draw(404, acceleration);
}

void equipment_icons(Canvas &canvas, const FrontendComposeAssets &assets, std::size_t model) {
    const auto &table = frontend_vehicle_equipment[model];
    for (std::size_t i = 0U; i < assets.equipment_icons.size(); ++i) {
        // Row 0: nine weapons in display order. Row 1: five defense items,
        // then four special items.
        const int row = i < 9U ? 0 : 1;
        const int column = static_cast<int>(i % 9U);
        std::size_t frame = i;
        char available = '0';
        if (row == 0) {
            frame = frontend_weapon_order[i];
            available = table[0U][frontend_weapon_order[i]];
        } else if (i < 14U) {
            available = table[1U][i - 9U];
        } else {
            available = table[2U][i - 14U];
        }
        const int x = 246 + 16 * column;
        const int y = 304 + 16 * row;
        canvas.blit(assets.equipment_icons[frame], 16, 16, x, y);
        if (available != '1') canvas.darken({x, y, 16, 16}, 3U, 3U, 3U);
    }
}

} // namespace

void compose_vehicle_selector(Canvas &canvas, const FrontendComposeAssets &assets,
                              const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    const std::size_t model = std::min<std::size_t>(state.selected_vehicle, 7U);
    // Template 0x78.
    canvas.label(font, "Choose your car", {312, 27, 320, 22});
    canvas.label(font, driver_name(state), {466, 52, 158, 27});
    // Time Trial shows no money; every championship or local-mode selector
    // does (split-screen Championship rows are inferred).
    const bool owned_car = state.screen == S::championship_car_selector;
    const bool championship = owned_car || state.vehicle_purchase_return == S::championship_menu;
    if (championship) {
        const std::int32_t trade_in = owned_car ? garage_trade_in_value(state.loadout) : 0;
        const std::array<std::pair<std::string_view, std::int32_t>, 3U> rows{
            {{"Old car", trade_in},
             {"Money", state.championship_credits},
             {"Total money", state.championship_credits + trade_in}}};
        constexpr std::array<int, 3U> label_y{120, 144, 166};
        constexpr std::array<int, 3U> value_y{120, 144, 168};
        for (std::size_t i = 0U; i < rows.size(); ++i) {
            canvas.label(font, rows[i].first, {418, label_y[i], 90, 20});
            canvas.label(font, std::to_string(rows[i].second), {516, value_y[i], 78, 19});
        }
    }
    // The first plate is centred over 90 pixels, not the template's 96.
    canvas.label(small(assets), "Front weapon", {38, 304, 90, 20});
    canvas.label(small(assets), "Armor", {38, 327, 96, 20});
    canvas.label(small(assets), "Speed", {38, 351, 96, 20});
    canvas.label(small(assets), "Traction", {38, 375, 96, 20});
    canvas.label(small(assets), "Acceleration", {38, 399, 96, 20});
    canvas.label(font, std::to_string(frontend_vehicle_front_mounts[model]), {170, 306, 26, 16});
    vehicle_gauges(canvas, model);
    equipment_icons(canvas, assets, model);
    canvas.label(font,
                 championship ? std::to_string(frontend_vehicle_prices[model]) : std::string("---"),
                 {450, 333, 96, 20});
    constexpr std::array<std::string_view, 8U> descriptions{
        "Micro, small and slow car, but excellent acceleration!",
        "Small car, fast, but bad wheels.",
        "Streetcruiser, bad acceleration, bad wheels, but fast...",
        "Pickup, for the offroad fan.",
        "Van. If you want more weapons...",
        "Multi. All you wanna do!",
        "Meloreas. The future is now.",
        "Stallion. A little bit to fast..."};
    plate_label(canvas, font, descriptions[model], {7, 450, 626, 17});

    const int width = assets.vehicle_preview_width;
    const int height = assets.vehicle_preview_height;
    if (width <= 0 || height <= 0 ||
        assets.vehicle_preview.size() <
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U)
        return;
    // Template control 0x51F (412,238,171,93); the original draws it 10
    // pixels lower (0x4022b2..0x4022df).
    for (int y = 0; y < std::min(height, 93); ++y)
        for (int x = 0; x < std::min(width, 171); ++x) {
            const auto i = static_cast<std::size_t>(y * width + x) * 4U;
            if (assets.vehicle_preview[i + 3U] < 128U) continue;
            // The original writes only rasterized pixels, so the cleared
            // black background must not cover the price plate below.
            if ((assets.vehicle_preview[i] | assets.vehicle_preview[i + 1U] |
                 assets.vehicle_preview[i + 2U]) == 0U)
                continue;
            canvas.put(412 + x, 248 + y,
                       static_cast<std::uint16_t>(((assets.vehicle_preview[i] >> 3U) << 11U) |
                                                  ((assets.vehicle_preview[i + 1U] >> 2U) << 5U) |
                                                  (assets.vehicle_preview[i + 2U] >> 3U)));
        }
}

} // namespace mcr::app::frontend::screens

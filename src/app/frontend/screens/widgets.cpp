#include "screens.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_skin.hpp"

#include <algorithm>

namespace mcr::app::frontend::screens {

[[nodiscard]] std::string_view slot_name(const FrontendNavigationState &state, std::size_t slot,
                                         std::string_view fallback) noexcept {
    if (slot < state.driver_names.size() && !state.driver_names[slot].empty())
        return state.driver_names[slot];
    return fallback;
}

// The driver of the player at the current screen.
[[nodiscard]] std::string_view driver_name(const FrontendNavigationState &state) noexcept {
    return slot_name(state, frontend_active_driver_slot(state), "Player");
}

[[nodiscard]] std::string league_name(const FrontendNavigationState &state) {
    return std::string("League ") + static_cast<char>('A' + state.selected_course / 5U);
}

// Strings 0x146..0x14D, indexed by championship league.
[[nodiscard]] std::string championship_league_name(std::uint8_t league) {
    return league >= 7U ? std::string{"Moon"}
                        : std::string("League ") + static_cast<char>('A' + league);
}

[[nodiscard]] const formats::SystemFont &small(const FrontendComposeAssets &assets) noexcept {
    return assets.small_font != nullptr ? *assets.small_font : *assets.font;
}

// Blend with `coverage` of 8 parts of `color`, per RGB565 channel.
[[nodiscard]] std::uint16_t mix_rgb565(std::uint16_t under, std::uint16_t color,
                                       unsigned coverage) noexcept {
    const auto channel = [&](unsigned shift, unsigned mask) {
        const unsigned a = (under >> shift) & mask;
        const unsigned b = (color >> shift) & mask;
        return ((a * (8U - coverage) + b * coverage) / 8U) << shift;
    };
    return static_cast<std::uint16_t>(channel(11U, 31U) | channel(5U, 63U) | channel(0U, 31U));
}

// A caption on a darkened plate (static controls with SS_NOTIFY).
void plate_label(Canvas &canvas, const formats::SystemFont &font, std::string_view text,
                 Rect area) {
    const int width = Canvas::text_width(font, text);
    // A plate under an over-long caption follows the text instead of the
    // control (observed on the About screen).
    if (width > area.width) {
        const int left = area.x - (1 + width - area.width) / 2 - 4;
        canvas.plate({left, area.y, width + 5, area.height});
    } else {
        canvas.plate(area);
    }
    canvas.label(font, text, area);
}

namespace {

void check_indicator(Canvas &canvas, const FrontendComposeAssets &assets, int x, int y,
                     bool selected) {
    if (assets.checkbox.size() < 288U) return;
    for (int row = 0; row < 12; ++row)
        for (int column = 0; column < 12; ++column)
            canvas.put(x + column, y + row,
                       render::frontend_checkbox_tint_rgb565(
                           assets.checkbox[static_cast<std::size_t>((selected ? 144 : 0) +
                                                                    row * 12 + column)],
                           selected));
}

// Text on 57x31 and tab art moves one pixel down-right while focused.
void pushed_label(Canvas &canvas, const formats::SystemFont &font, std::string_view text, Rect area,
                  bool focused) {
    if (focused) {
        ++area.x;
        ++area.y;
    }
    canvas.label(font, text, area, white, focused ? 1 : 2);
}

} // namespace

void draw_widget(Canvas &canvas, const FrontendComposeAssets &assets,
                 const FrontendWidget &widget) {
    const auto &font = *assets.font;
    const auto &rect = widget.rect;
    const Rect face{rect.x, rect.y, rect.width, render::frontend_button_art_height};
    switch (widget.kind) {
    case FrontendWidgetKind::button:
    case FrontendWidgetKind::radio:
        canvas.button(assets.widgets, font, widget.label, rect.x, rect.y, rect.width,
                      widget.focused, widget.pressed);
        if (!widget.enabled) canvas.plate(face);
        if (widget.kind == FrontendWidgetKind::radio)
            check_indicator(canvas, assets, rect.x + 6, rect.y + 6, widget.selected);
        break;
    case FrontendWidgetKind::arrow:
        // A held arrow shows the recessed DAT 121 art (observed).
        canvas.blit(widget.pressed ? assets.special_selected : assets.special,
                    frontend_arrow_art_width, frontend_arrow_art_height, rect.x, rect.y);
        // Arrow captions are centred over a width of 58.
        pushed_label(canvas, font, widget.label,
                     {rect.x, rect.y, frontend_arrow_art_width + 1, frontend_arrow_art_height},
                     widget.focused);
        // A disabled arrow is darkened over its 56x32 template rectangle
        // (Fun-track league arrows, fitted to the original at zero residual).
        if (!widget.enabled) canvas.plate({rect.x, rect.y, 56, 32});
        break;
    case FrontendWidgetKind::special:
    case FrontendWidgetKind::special_small:
        // Held "Ok" (garage) and "Quit" (game menu) recess like arrows
        // (observed).
        canvas.blit(widget.selected || widget.pressed ? assets.special_selected : assets.special,
                    frontend_arrow_art_width, frontend_arrow_art_height, rect.x, rect.y);
        pushed_label(
            canvas, widget.kind == FrontendWidgetKind::special ? font : small(assets), widget.label,
            {rect.x, rect.y, frontend_arrow_art_width, frontend_arrow_art_height}, widget.focused);
        break;
    case FrontendWidgetKind::tab:
        canvas.blit(widget.selected ? assets.tab_selected : assets.tab, 112, 23, rect.x, rect.y);
        pushed_label(canvas, font, widget.label, {rect.x, rect.y, 111, 20}, widget.focused);
        break;
    case FrontendWidgetKind::slider:
    case FrontendWidgetKind::hidden:
    case FrontendWidgetKind::edit:
    case FrontendWidgetKind::list: break;
    }
}

// Black field with the DAT 115 frame; used by the name edit and combo boxes.
void text_field(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view value,
                Rect area) {
    canvas.strip(assets.text_field, area);
    canvas.text(*assets.font, value, area.x + 24, area.y + 4, white);
}

// Driver list box (templates 0x69 and 0xD4).
void driver_list(Canvas &canvas, const FrontendComposeAssets &assets,
                 const FrontendNavigationState &state, Rect area, int selected,
                 std::span<const FrontendWidget> widgets) {
    // The mark is brighter while the list has the focus (observed).
    const bool focused =
        std::any_of(widgets.begin(), widgets.end(), [](const FrontendWidget &widget) {
            return widget.kind == FrontendWidgetKind::list && widget.focused;
        });
    canvas.fill({area.x + 1, area.y + 1, area.width - 2, area.height - 2}, black);
    canvas.frame(assets.widgets, area);
    constexpr int row_height = 16;
    const std::uint16_t highlight = focused ? 0xf800U : 0xa000U;
    constexpr std::uint16_t separator = 0x4208U;
    const int top = area.y + 5;
    // The startup first-run prompt covers an unfilled list, and a sliding
    // panel carries an empty box without rows or mark (observed).
    if (state.startup_driver_prompt || assets.panel_arriving) return;
    if (selected >= 0 && selected < 8)
        canvas.fill({area.x + 5, top + row_height * selected, area.width - 10, row_height},
                    highlight);
    for (int i = 0; i < 8; ++i) {
        const auto &name = state.driver_names[static_cast<std::size_t>(i)];
        const int y = top + row_height * i;
        canvas.fill({area.x + 5, y + row_height, area.width - 10, 1}, separator);
        canvas.text(*assets.font,
                    name.empty() ? std::string_view("<Empty>") : std::string_view(name),
                    area.x + 12, y, white);
    }
}

// A local player's 62x44 emblem at the origin of its control.
void player_emblem(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::size_t player, int x, int y) {
    canvas.blit(assets.emblems[frontend_emblem_art_index(state.player_emblems[player])], 62, 44, x,
                y);
}

} // namespace mcr::app::frontend::screens

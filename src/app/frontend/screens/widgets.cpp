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
    canvas.blit(assets.checkbox.subspan(selected ? 144U : 0U, 144U), 12, 12, x, y);
    // The shifts of render::frontend_checkbox_tint_rgb565.
    if (selected) canvas.darken({x, y, 12, 12}, 1U, 0U, 1U);
    else canvas.plate({x, y, 12, 12});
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
    case FrontendWidgetKind::radio: {
        // A held radio button only pushes its caption. The original chooses the
        // art from the focus alone (0x4463c0, caption at 0x446637).
        auto art = assets.widgets;
        if (widget.kind == FrontendWidgetKind::radio) art.button_pressed = art.button_focused;
        canvas.button(art, font, widget.label, rect.x, rect.y, rect.width, widget.focused,
                      widget.pressed);
        if (!widget.enabled) canvas.plate(face);
        if (widget.kind == FrontendWidgetKind::radio)
            check_indicator(canvas, assets, rect.x + 6, rect.y + 6, widget.selected);
        break;
    }
    case FrontendWidgetKind::sign: {
        // A narrow radio button. The chosen race stays pressed in.
        canvas.button(assets.widgets, font, "", rect.x, rect.y, rect.width, widget.focused,
                      widget.pressed || (widget.selected && !widget.focused));
        if (!widget.enabled) {
            // Locked. The name stays readable, unlike on other dark buttons,
            // because it tells where the road leads.
            constexpr std::uint16_t gray = 0x8c71U;
            canvas.plate(face);
            canvas.label(font, widget.label, face, gray, 1);
            break;
        }
        pushed_label(canvas, font, widget.label,
                     {rect.x + 16, rect.y, rect.width - 18, render::frontend_button_art_height},
                     widget.pressed || widget.selected);
        check_indicator(canvas, assets, rect.x + 6, rect.y + 6,
                        widget.lamp == FrontendLamp::lit ||
                            (widget.lamp == FrontendLamp::next && assets.emblem_hint_visible));
        break;
    }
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

// As many letters as fit. Names of drivers can be as wide as the panel.
std::string fitted(const formats::SystemFont &font, std::string_view text, int width) {
    if (Canvas::text_width(font, text) <= width) return std::string(text);
    std::string cut(text);
    while (!cut.empty() && Canvas::text_width(font, cut + "...") > width) cut.pop_back();
    return cut + "...";
}

void screen_title(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text,
                  int left) {
    const Rect plate{left, 15, render::frontend_width - left, 37};
    // The original centres its titles a little right of its long plate.
    const int middle = left < 300 ? 474 : left + plate.width / 2;
    draw_shadow(canvas, plate);
    canvas.plate(plate);
    canvas.label(*assets.font, text, {middle - 160, 23, 320, 19});
}

// Text that begins at a line instead of standing in the middle.
void left_text(Canvas &canvas, const formats::SystemFont &font, std::string_view text, int x, int y,
               std::uint16_t color) {
    canvas.text(font, text, x + 1, y + 1, black);
    canvas.text(font, text, x, y, color);
}

// The line at the bottom, where the car selector describes its cars.
void bottom_line(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text) {
    constexpr Rect plate{7, 458, 626, 17};
    canvas.plate(plate);
    canvas.label(*assets.font, text, plate);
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
        std::string_view text = name.empty() ? std::string_view("<Empty>") : std::string_view(name);
        std::string cut;
        // On the original's own screens a wide name runs out of the box.
        if (state.screen == FrontendScreen::stats_drivers)
            text = cut = fitted(*assets.font, text, area.width - 24);
        canvas.text(*assets.font, text, area.x + 12, y, white);
    }
}

// A local player's 62x44 emblem at the origin of its control.
void player_emblem(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::size_t player, int x, int y) {
    canvas.blit(assets.emblems[frontend_emblem_art_index(state.player_emblems[player])], 62, 44, x,
                y);
}

} // namespace mcr::app::frontend::screens

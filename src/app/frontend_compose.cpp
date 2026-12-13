#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_profile.hpp"

#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <tuple>

namespace mcr::app {
[[nodiscard]] std::string frontend_binding_key_name(std::uint16_t scancode);

namespace {

// Static control rectangles are the RT_DIALOG rectangles of the pinned
// executable (see formats/ASPHALT-DUELL-DIALOGS.md); captions are the English
// column of its string table. Placement rules were fitted to original English
// captures.
using Canvas = render::FrontendCanvas;
using Rect = render::FrontendRect;
using S = FrontendScreen;

constexpr std::uint16_t white = 0xffffU;
constexpr std::uint16_t black = 0x0000U;

[[nodiscard]] std::string_view slot_name(const FrontendNavigationState& state,
                                         std::size_t slot,
                                         std::string_view fallback) noexcept {
    if (slot < state.driver_names.size() && !state.driver_names[slot].empty())
        return state.driver_names[slot];
    return fallback;
}

// The driver of the player at the current screen.
[[nodiscard]] std::string_view driver_name(
    const FrontendNavigationState& state) noexcept {
    return slot_name(state, frontend_active_driver_slot(state), "Player");
}

[[nodiscard]] std::string league_name(const FrontendNavigationState& state) {
    return std::string("League ") +
           static_cast<char>('A' + state.selected_course / 5U);
}

// Strings 0x146..0x14D, indexed by championship league.
[[nodiscard]] std::string championship_league_name(std::uint8_t league) {
    return league >= 7U ? std::string{"Moon"}
                        : std::string("League ") +
                              static_cast<char>('A' + league);
}

[[nodiscard]] const formats::SystemFont& small(
    const FrontendComposeAssets& assets) noexcept {
    return assets.small_font != nullptr ? *assets.small_font : *assets.font;
}

// Blend with `coverage` of 8 parts of `color`, per RGB565 channel.
[[nodiscard]] std::uint16_t mix_rgb565(std::uint16_t under,
                                       std::uint16_t color,
                                       unsigned coverage) noexcept {
    const auto channel = [&](unsigned shift, unsigned mask) {
        const unsigned a = (under >> shift) & mask;
        const unsigned b = (color >> shift) & mask;
        return ((a * (8U - coverage) + b * coverage) / 8U) << shift;
    };
    return static_cast<std::uint16_t>(channel(11U, 31U) | channel(5U, 63U) |
                                      channel(0U, 31U));
}

// A caption on a darkened plate (static controls with SS_NOTIFY).
void plate_label(Canvas& canvas, const formats::SystemFont& font,
                 std::string_view text, Rect area) {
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

void check_indicator(Canvas& canvas, const FrontendComposeAssets& assets, int x,
                     int y, bool selected) {
    if (assets.checkbox.size() < 288U) return;
    for (int row = 0; row < 12; ++row)
        for (int column = 0; column < 12; ++column)
            canvas.put(x + column, y + row,
                       render::frontend_checkbox_tint_rgb565(
                           assets.checkbox[static_cast<std::size_t>(
                               (selected ? 144 : 0) + row * 12 + column)],
                           selected));
}

// Text on 57x31 and tab art moves one pixel down-right while focused.
void pushed_label(Canvas& canvas, const formats::SystemFont& font,
                  std::string_view text, Rect area, bool focused) {
    if (focused) {
        ++area.x;
        ++area.y;
    }
    canvas.label(font, text, area, white, focused ? 1 : 2);
}

void draw_widget(Canvas& canvas, const FrontendComposeAssets& assets,
                 const FrontendWidget& widget) {
    const auto& font = *assets.font;
    const auto& rect = widget.rect;
    const Rect face{rect.x, rect.y, rect.width,
                    render::frontend_button_art_height};
    switch (widget.kind) {
    case FrontendWidgetKind::button:
    case FrontendWidgetKind::radio:
        canvas.button(assets.widgets, font, widget.label, rect.x, rect.y,
                      rect.width, widget.focused, widget.pressed);
        if (!widget.enabled) canvas.plate(face);
        if (widget.kind == FrontendWidgetKind::radio)
            check_indicator(canvas, assets, rect.x + 6, rect.y + 6,
                            widget.selected);
        break;
    case FrontendWidgetKind::arrow:
        // A held arrow shows the recessed DAT 121 art (observed).
        canvas.blit(widget.pressed ? assets.special_selected : assets.special,
                    frontend_arrow_art_width, frontend_arrow_art_height,
                    rect.x, rect.y);
        // Arrow captions are centred over a width of 58.
        pushed_label(canvas, font, widget.label,
                     {rect.x, rect.y, frontend_arrow_art_width + 1,
                      frontend_arrow_art_height},
                     widget.focused);
        // A disabled arrow is darkened over its 56x32 template rectangle
        // (Fun-track league arrows, fitted to the original at zero residual).
        if (!widget.enabled) canvas.plate({rect.x, rect.y, 56, 32});
        break;
    case FrontendWidgetKind::special:
    case FrontendWidgetKind::special_small:
        // Held "Ok" (garage) and "Quit" (game menu) recess like arrows
        // (observed).
        canvas.blit(widget.selected || widget.pressed ? assets.special_selected
                                                      : assets.special,
                    frontend_arrow_art_width, frontend_arrow_art_height,
                    rect.x, rect.y);
        pushed_label(canvas,
                     widget.kind == FrontendWidgetKind::special ? font
                                                                : small(assets),
                     widget.label,
                     {rect.x, rect.y, frontend_arrow_art_width,
                      frontend_arrow_art_height},
                     widget.focused);
        break;
    case FrontendWidgetKind::tab:
        canvas.blit(widget.selected ? assets.tab_selected : assets.tab, 112,
                    23, rect.x, rect.y);
        pushed_label(canvas, font, widget.label, {rect.x, rect.y, 111, 20},
                     widget.focused);
        break;
    case FrontendWidgetKind::slider:
    case FrontendWidgetKind::hidden:
    case FrontendWidgetKind::edit:
    case FrontendWidgetKind::list:
        break;
    }
}

// Black field with the DAT 115 frame; used by the name edit and combo boxes.
void text_field(Canvas& canvas, const FrontendComposeAssets& assets,
                std::string_view value, Rect area) {
    canvas.strip(assets.text_field, area);
    canvas.text(*assets.font, value, area.x + 24, area.y + 4, white);
}

// Driver list box (templates 0x69 and 0xD4).
void driver_list(Canvas& canvas, const FrontendComposeAssets& assets,
                 const FrontendNavigationState& state, Rect area,
                 int selected, std::span<const FrontendWidget> widgets) {
    // The mark is brighter while the list has the focus (observed).
    const bool focused = std::any_of(
        widgets.begin(), widgets.end(), [](const FrontendWidget& widget) {
            return widget.kind == FrontendWidgetKind::list && widget.focused;
        });
    canvas.fill({area.x + 1, area.y + 1, area.width - 2, area.height - 2},
                black);
    canvas.frame(assets.widgets, area);
    constexpr int row_height = 16;
    const std::uint16_t highlight = focused ? 0xf800U : 0xa000U;
    constexpr std::uint16_t separator = 0x4208U;
    const int top = area.y + 5;
    // The startup first-run prompt covers an unfilled list, and a sliding
    // panel carries an empty box without rows or mark (observed).
    if (state.startup_driver_prompt || assets.panel_arriving) return;
    if (selected >= 0 && selected < 8)
        canvas.fill({area.x + 5, top + row_height * selected, area.width - 10,
                     row_height},
                    highlight);
    for (int i = 0; i < 8; ++i) {
        const auto& name = state.driver_names[static_cast<std::size_t>(i)];
        const int y = top + row_height * i;
        canvas.fill({area.x + 5, y + row_height, area.width - 10, 1},
                    separator);
        canvas.text(*assets.font,
                    name.empty() ? std::string_view("<Empty>")
                                 : std::string_view(name),
                    area.x + 12, y, white);
    }
}

void compose_about(Canvas& canvas, const FrontendComposeAssets& assets) {
    const auto& font = *assets.font;
    // Template 0xDE.
    constexpr Rect panel{80, 169, 478, 297};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Programming", {214, 189, 213, 16});
    canvas.label(font, "Oliver Groth, Christian Muth, Martin Schlott",
                 {214, 208, 213, 16});
    plate_label(canvas, font, "Renderings", {214, 236, 213, 16});
    canvas.label(font, "Oliver Groth", {214, 254, 213, 16});
    plate_label(canvas, font, "Graphics", {214, 283, 213, 16});
    canvas.label(font, "Andreas Hartmann", {214, 303, 213, 16});
    plate_label(canvas, font, "Music", {214, 333, 213, 16});
    canvas.label(font, "Rainer Nickel", {214, 354, 213, 16});
    plate_label(canvas, font,
                "Beta Tester: Alexander Hutsch, Arthur Kanz, Andreas Hartmann",
                {97, 387, 446, 16});
    // CP1252 'a umlaut', as stored in the executable.
    plate_label(canvas, font, "Stefan Holl\xe4nder, Henri Schmidhuber",
                {97, 407, 446, 16});
}

void compose_options(Canvas& canvas, const FrontendComposeAssets& assets,
                     const FrontendNavigationState& state,
                     std::span<const FrontendWidget> widgets) {
    const auto& font = *assets.font;
    // Template 0xDB.
    if (!assets.panel_arriving) {
        canvas.label(font, "Car Graphics", {7, 85, 170, 25});
        canvas.label(font, "Sound-Volume", {7, 278, 170, 25});
    }
    for (const auto& widget : widgets) {
        if (widget.kind != FrontendWidgetKind::slider) continue;
        const auto& rect = widget.rect;
        canvas.strip(assets.slider_track, rect);
        const int thumb =
            rect.x + 23 +
            (rect.width - 48) * static_cast<int>(state.pending_sound_volume) /
                255;
        canvas.blit(assets.slider_thumb, 9, 25, thumb, rect.y);
        if (widget.focused && assets.checkbox.size() >= 144U)
            canvas.blit(assets.checkbox.first(144U), 12, 12, rect.x + 6,
                        rect.y + 6);
    }
}

void compose_controls(Canvas& canvas, const FrontendComposeAssets& assets,
                      const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0xCF: title and one key name under each binding button.
    // All are static-class controls, which a sliding panel leaves out.
    if (assets.panel_arriving) return;
    // A new driver is not in the list yet; the title names the typed text.
    const auto name = state.pending_new_driver
                          ? std::string_view(state.edited_driver_name)
                          : driver_name(state);
    plate_label(canvas, font, "Configuration for " + std::string(name),
                {0, 91, 314, 25});
    constexpr std::array<Rect, 9U> fields{{{130, 150, 115, 25},
                                           {20, 205, 115, 25},
                                           {230, 205, 115, 25},
                                           {130, 260, 115, 25},
                                           {30, 325, 115, 25},
                                           {235, 325, 115, 25},
                                           {402, 148, 128, 25},
                                           {402, 210, 128, 25},
                                           {402, 270, 128, 25}}};
    for (std::size_t i = 0U; i < fields.size(); ++i) {
        canvas.label(font, frontend_binding_key_name(state.driver_bindings[i]),
                     fields[i]);
    }
}

void value_box(Canvas& canvas, const formats::SystemFont& font,
               std::string_view value, Rect area);

// Chat controls 0x579, 0x4E6 and 0x4EF..0x4F4 of a network game. No chat is
// modelled: the five lines and the field stay empty.
// A local player's 62x44 emblem at the origin of its control.
void player_emblem(Canvas& canvas, const FrontendComposeAssets& assets,
                   const FrontendNavigationState& state, std::size_t player,
                   int x, int y) {
    canvas.blit(assets.emblems[frontend_emblem_art_index(
                    state.player_emblems[player])],
                62, 44, x, y);
}

void chat_panel(Canvas& canvas, const FrontendComposeAssets& assets, Rect box,
                int line_x, int edit_y) {
    canvas.tint(box);
    canvas.frame(assets.widgets, box);
    for (int line = 0; line < 5; ++line)
        canvas.fill({line_x, edit_y - 90 + 18 * line, 516, 16}, black);
    canvas.strip(assets.text_field, {line_x, edit_y, 515, 25});
}

void compose_network_sessions(Canvas& canvas,
                              const FrontendComposeAssets& assets) {
    // Template 0x80.
    canvas.label(*assets.font, "Sessions:", {61, 120, 125, 19});
    canvas.fill({62, 150, 299, 210}, black);
    canvas.frame(assets.widgets, {61, 149, 301, 212});
}

void compose_network_lobby(Canvas& canvas, const FrontendComposeAssets& assets,
                           const FrontendNavigationState& state) {
    // Template 0x82 with the host alone. Unused emblem frames are black.
    canvas.label(*assets.font, "Network", {354, 9, 256, 26});
    canvas.label(small(assets), driver_name(state), {75, 104, 96, 18});
    player_emblem(canvas, assets, state, 0U, 239, 90);
    // Template rectangles 0x43A..0x440, as far as the art leaves them open.
    for (const auto& [x, y] : {std::pair{173, 125}, std::pair{239, 159},
                               std::pair{173, 194}, std::pair{564, 90},
                               std::pair{498, 125}, std::pair{564, 159},
                               std::pair{498, 194}})
        canvas.fill({x, y, 60, 44}, black);
    chat_panel(canvas, assets, {42, 259, 555, 138}, 62, 362);
}

// Templates 0x85 and 0x8A, centred (472x382 at 84,49). The 16x16 player
// emblems are not drawn; their source art is not identified.
void compose_network_panel(Canvas& canvas, const FrontendComposeAssets& assets,
                           const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    constexpr Rect panel{84, 49, 472, 382};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    int y = 65;
    for (const auto& row : state.network_panel.rows) {
        canvas.fill({231, y, 173, 17}, black);
        canvas.centered_text(font, row.name, {231, y, 172, 16}, white);
        canvas.fill({425, y, 105, 17}, black);
        canvas.centered_text(font, row.status, {425, y, 104, 16}, white);
        y += 25;
    }
    for (int line = 0; line < 5; ++line)
        canvas.fill({116, 266 + 20 * line, 408, 15}, black);
    canvas.strip(assets.text_field, {116, 364, 407, 25});
}

// Template rectangles 0x42B..0x42E.
[[nodiscard]] constexpr int multiplayer_combo_y(std::size_t player) noexcept {
    return 114 + 42 * static_cast<int>(player);
}

void compose_multiplayer(Canvas& canvas, const FrontendComposeAssets& assets,
                         const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0x67.
    if (!assets.panel_arriving) {
        canvas.label(font, "Local Players:", {7, 86, 147, 18});
        canvas.label(font, "Network Connection:", {7, 275, 151, 18});
    }
    std::array<std::pair<int, std::string_view>, 5U> boxes{};
    for (std::size_t player = 0U; player < state.player_combos.size();
         ++player)
        boxes[player] = {multiplayer_combo_y(player),
                         slot_name(state, state.player_combos[player],
                                   "<No Player>")};
    boxes[4] = {300, state.network_tcp_ip ? "TCP/IP" : "No network"};
    for (std::size_t i = 0U; i < boxes.size(); ++i) {
        const auto& [y, value] = boxes[i];
        // Combo values do not travel with a sliding panel (observed).
        text_field(canvas, assets,
                   assets.panel_arriving ? std::string_view() : value,
                   {7, y, 149, 25});
        const bool open = i == 4U ? state.network_combo_open
                                  : state.open_player_combo == i;
        if (assets.combo_arrow.size() >= 196U)
            // The second frame marks the open combo.
            canvas.blit_keyed(assets.combo_arrow.subspan(open ? 196U : 0U, 196U),
                              14, 14, 12, y + 5);
    }
}

void compose_split_screen(Canvas& canvas, const FrontendComposeAssets& assets,
                          const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0x73. Unused player thumbnails are black.
    canvas.label(font, "Multiplayer Splitscreen", {357, 12, 275, 24});
    // Controls 0x423..0x426 and 0x439..0x43C.
    constexpr std::array<int, 4U> name_y{92, 127, 161, 196};
    constexpr std::array<std::pair<int, int>, 4U> emblem{
        {{256, 77}, {190, 112}, {256, 146}, {190, 181}}};
    for (std::size_t player = 0U; player < emblem.size(); ++player) {
        const auto [x, y] = emblem[player];
        if (player >= state.local_player_count) {
            canvas.fill({x, y, 61, 45}, black);
            continue;
        }
        canvas.label(font,
                     slot_name(state, frontend_player_slot(state, player),
                               "Player"),
                     {64, name_y[player], 96, 18});
        player_emblem(canvas, assets, state, player, x, y);
    }
}

void compose_setup(Canvas& canvas, const FrontendComposeAssets& assets,
                   const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0x8C.
    canvas.label(font, "Single Player", {400, 13, 210, 24});
    canvas.label(font, driver_name(state), {40, 148, 140, 20});
    canvas.label(font, "League", {31, 207, 136, 18});
    canvas.label(font, "Credits", {31, 231, 136, 18});
    player_emblem(canvas, assets, state, 0U, 205, 137);
    // League and money of the driver's saved championship (RVA 0x2e547).
    if (frontend_can_load_championship(state)) {
        const auto& save =
            state.saved_championships[state.selected_driver_slot];
        canvas.label(font, championship_league_name(save.league),
                     {168, 207, 140, 18});
        canvas.label(font, std::to_string(save.credits), {168, 231, 140, 18});
    }
    // Red FONT6 hint over the emblem; position read from the capture.
    if (!state.emblem_hint || !assets.emblem_hint_visible) return;
    constexpr std::uint16_t hint_red = 0xf882U;
    canvas.text(small(assets), "Click here!", 211, 154, black);
    canvas.text(small(assets), "Click here!", 210, 153, hint_red);
}

void compose_championship_options(Canvas& canvas,
                                  const FrontendComposeAssets& assets) {
    const auto& font = *assets.font;
    // Template 0x89.
    constexpr Rect panel{166, 75, 308, 250};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    constexpr Rect title{170, 99, 299, 35};
    canvas.fill({title.x, title.y, title.width + 1, title.height + 1}, black);
    canvas.centered_text(font, "Championship Options", title, white);
    canvas.label(font, "Difficulty", {224, 150, 192, 19});
}

// Black value box of the Versus and Fun-mode options (no caption shadow).
void value_box(Canvas& canvas, const formats::SystemFont& font,
               std::string_view value, Rect area) {
    canvas.fill({area.x, area.y, area.width + 1, area.height + 1}, black);
    canvas.centered_text(font, value, area, white);
}

// Templates 0x7E and 0x79. Their chat controls are not shown locally.
void compose_mode_options(Canvas& canvas, const FrontendComposeAssets& assets,
                          const FrontendNavigationState& state,
                          std::span<const FrontendWidget> widgets) {
    const auto& font = *assets.font;
    const bool versus = state.screen == S::versus_options;
    const Rect panel = versus ? Rect{88, 5, 465, 325} : Rect{53, 4, 535, 325};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    if (versus) {
        value_box(canvas, font, "Versus Options", {186, 19, 268, 24});
        canvas.label(font, "Difficulty", {224, 52, 192, 19});
        canvas.label(font, "Laps", {131, 191, 99, 20});
        canvas.label(font, "Computer", {131, 224, 99, 20});
        canvas.label(font, "Money", {131, 257, 99, 20});
        value_box(canvas, font, std::to_string(state.versus_laps),
                  {242, 191, 99, 20});
        value_box(canvas, font, std::to_string(state.versus_computer),
                  {242, 224, 99, 20});
        value_box(canvas, font,
                  std::to_string(frontend_mode_money(state.versus_money_step)),
                  {242, 257, 99, 20});
    } else {
        value_box(canvas, font, "Funmode", {181, 13, 276, 23});
        canvas.label(font, "Options", {181, 44, 276, 29});
        canvas.label(font, "Limit", {68, 201, 68, 17});
        value_box(canvas, font, std::to_string(state.fun_limit),
                  {263, 202, 80, 19});
        value_box(canvas, font, state.fun_time_limit ? "Minutes" : "Points",
                  {345, 202, 80, 19});
        canvas.label(font, "Money", {167, 249, 80, 19});
        value_box(canvas, font,
                  std::to_string(frontend_mode_money(state.fun_money_step)),
                  {270, 249, 80, 19});
    }
    for (const auto& widget : widgets) {
        if (!widget.option_slider) continue;
        const auto& rect = widget.rect;
        canvas.strip(assets.slider_track, rect);
        canvas.blit(assets.slider_thumb, 9, 25,
                    rect.x + 23 +
                        frontend_option_slider_position(
                            state, *widget.option_slider, rect.width),
                    rect.y);
        if (widget.focused && assets.checkbox.size() >= 144U)
            canvas.blit(assets.checkbox.first(144U), 12, 12, rect.x + 6,
                        rect.y + 6);
    }
}

void compose_course_selector(Canvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0x7A.
    canvas.label(font, "Select a course", {380, 23, 253, 24});
    if (frontend_fun_course_selector(state)) {
        // String 0x150; the record captions are hidden and no record drawn.
        canvas.label(font, "Fun tracks", {427, 64, 118, 18});
        canvas.blit(assets.course_preview, 256, 128, 354, 87);
        return;
    }
    canvas.label(font, league_name(state), {427, 64, 118, 18});
    canvas.label(font, "Best Driver:", {37, 118, 96, 17});
    canvas.label(font, "Best Time:", {37, 143, 96, 17});
    const auto record = state.course_record_ticks.at(state.selected_course);
    if (record > 0) {
        canvas.label(font,
                     state.course_record_drivers.at(state.selected_course),
                     {170, 118, 96, 17});
        const auto time = simulation::format_original_race_time(record);
        canvas.label(font, time.data(), {170, 143, 96, 17});
    } else {
        canvas.label(font, "---", {170, 118, 96, 17});
        canvas.label(font, "--:--:--", {170, 143, 96, 17});
    }
    canvas.blit(assets.course_preview, 256, 128, 354, 87);
}

// FUN_00440080: filled width is value / maximum of the control; the colour
// runs red-yellow-green over (value - minimum) / (maximum - minimum). The
// remainder of the control is black.
void gauge(Canvas& canvas, Rect area, float minimum, float maximum,
           float value) {
    const double normalized =
        (static_cast<double>(value) - minimum) /
        (static_cast<double>(maximum) - minimum);
    const double doubled = std::clamp(normalized + normalized, 0.0, 2.0);
    const int segment = std::min(static_cast<int>(doubled), 1);
    const auto weight = static_cast<unsigned>((doubled - segment) * 255.0);
    constexpr std::array<std::uint32_t, 3U> stops{0xff0000U, 0xffff00U,
                                                  0x00ff00U};
    const auto from = stops[static_cast<std::size_t>(segment)];
    const auto to = stops[static_cast<std::size_t>(segment) + 1U];
    const auto mix = [&](unsigned shift) {
        return (((to >> shift) & 255U) * weight +
                ((from >> shift) & 255U) * (255U - weight)) >>
               8U;
    };
    const auto color = static_cast<std::uint16_t>(
        ((mix(16U) >> 3U) << 11U) | ((mix(8U) >> 2U) << 5U) | (mix(0U) >> 3U));
    const int filled = std::clamp(
        static_cast<int>(static_cast<double>(value) / maximum * area.width +
                         0.5),
        0, area.width);
    canvas.fill(area, black);
    canvas.fill({area.x, area.y, filled, area.height}, color);
}

void vehicle_gauges(Canvas& canvas, std::size_t model) {
    std::array<float, 8U> speed{}, traction{}, acceleration{};
    float armor = 0.0F;
    for (std::size_t i = 0U; i < speed.size(); ++i) {
        const auto row = simulation::original_vehicle_attributes(i);
        const auto stats = simulation::original_vehicle_attributes(model);
        if (!row || !stats) return;
        // Captions in the original: "Speed" is the FUN_0044fc20 metric,
        // "Traction" the FUN_00402aa6 score, "Acceleration" table word 0.
        speed[i] = static_cast<float>(row->ui_speed_metric);
        traction[i] = static_cast<float>(
            static_cast<double>(row->raw_acceleration) /
            std::pow(row->ui_speed_metric * 0.5, 1.1));
        acceleration[i] = row->drive_power_or_speed;
        armor = static_cast<float>(stats->armor_units);
    }
    const auto draw = [&](int y, const std::array<float, 8U>& values) {
        const auto [low, high] =
            std::minmax_element(values.begin(), values.end());
        gauge(canvas, {140, y, 84, 10}, *low, *high, values[model]);
    };
    gauge(canvas, {140, 332, 84, 10}, 3.0F, 5.0F, armor);
    draw(356, speed);
    draw(380, traction);
    draw(404, acceleration);
}

void equipment_icons(Canvas& canvas, const FrontendComposeAssets& assets,
                     std::size_t model) {
    const auto& table = frontend_vehicle_equipment[model];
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

void compose_vehicle_selector(Canvas& canvas,
                              const FrontendComposeAssets& assets,
                              const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    const std::size_t model =
        std::min<std::size_t>(state.selected_vehicle, 7U);
    // Template 0x78.
    canvas.label(font, "Choose your car", {312, 27, 320, 22});
    canvas.label(font, driver_name(state), {466, 52, 158, 27});
    // Time Trial shows no money; every championship or local-mode selector
    // does (split-screen Championship rows are inferred).
    const bool owned_car = state.screen == S::championship_car_selector;
    const bool championship =
        owned_car || state.vehicle_purchase_return == S::championship_menu;
    if (championship) {
        const std::int32_t trade_in =
            owned_car ? garage_trade_in_value(state.loadout) : 0;
        const std::array<std::pair<std::string_view, std::int32_t>, 3U> rows{{
            {"Old car", trade_in},
            {"Money", state.championship_credits},
            {"Total money", state.championship_credits + trade_in}}};
        constexpr std::array<int, 3U> label_y{120, 144, 166};
        constexpr std::array<int, 3U> value_y{120, 144, 168};
        for (std::size_t i = 0U; i < rows.size(); ++i) {
            canvas.label(font, rows[i].first, {418, label_y[i], 90, 20});
            canvas.label(font, std::to_string(rows[i].second),
                         {516, value_y[i], 78, 19});
        }
    }
    // The first plate is centred over 90 pixels, not the template's 96.
    canvas.label(small(assets), "Front weapon", {38, 304, 90, 20});
    canvas.label(small(assets), "Armor", {38, 327, 96, 20});
    canvas.label(small(assets), "Speed", {38, 351, 96, 20});
    canvas.label(small(assets), "Traction", {38, 375, 96, 20});
    canvas.label(small(assets), "Acceleration", {38, 399, 96, 20});
    canvas.label(font, std::to_string(frontend_vehicle_front_mounts[model]),
                 {170, 306, 26, 16});
    vehicle_gauges(canvas, model);
    equipment_icons(canvas, assets, model);
    canvas.label(font,
                 championship
                     ? std::to_string(frontend_vehicle_prices[model])
                     : std::string("---"),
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
            static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height) * 4U)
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
                 assets.vehicle_preview[i + 2U]) == 0U) continue;
            canvas.put(412 + x, 248 + y,
                       static_cast<std::uint16_t>(
                           ((assets.vehicle_preview[i] >> 3U) << 11U) |
                           ((assets.vehicle_preview[i + 1U] >> 2U) << 5U) |
                           (assets.vehicle_preview[i + 2U] >> 3U)));
        }
}

void compose_championship_menu(Canvas& canvas,
                               const FrontendComposeAssets& assets,
                               const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0xC3.
    canvas.label(font, "Gamemenu", {378, 23, 192, 19});
    canvas.label(font, driver_name(state), {467, 47, 160, 28});
    // A single-player championship shows the rank line; the split screen shows
    // the points needed (RVA 0x1c513 tests the game mode, not the difficulty).
    // Race progress is not modelled, so this is the first race.
    const bool ranked = !state.split_championship;
    const std::array<std::pair<std::string_view, std::string>, 4U> rows{{
        {"Credits", std::to_string(state.championship_credits) + " $"},
        {"Points", "0"},
        {ranked ? "Rank" : "Needed", ranked ? "1/1. race" : "1800"},
        {"League", championship_league_name(state.championship_league)}}};
    constexpr std::array<int, 4U> row_y{107, 131, 154, 179};
    // After Versus or Fun only Credits is filled (observed); the "?" picture
    // shown there is part of the background art.
    const std::size_t shown = state.local_mode_session ? 1U : rows.size();
    for (std::size_t i = 0U; i < shown; ++i) {
        canvas.label(font, rows[i].first, {67, row_y[i], 96, 18});
        canvas.label(font, rows[i].second, {168, row_y[i], 96, 18});
    }
    if (!state.local_mode_session)
        canvas.blit(assets.course_preview, 256, 128, 332, 93);
}

void garage_item(Canvas& canvas, const FrontendComposeAssets& assets,
                 std::uint16_t bank, int x, int y, bool animated = true) {
    const auto index =
        static_cast<std::size_t>(bank - frontend_first_garage_bank);
    if (index >= assets.garage_items.size()) return;
    constexpr std::size_t pixels = 64U * 48U;
    const auto bank_frames = assets.garage_items[index];
    const std::size_t count = bank_frames.size() / pixels;
    if (count == 0U) return;
    const auto control = animated ? garage_animated_control(x, y)
                                  : std::nullopt;
    const std::size_t counter = control ? assets.garage_frames[*control] : 0U;
    canvas.blit(bank_frames.subspan(counter % count * pixels, pixels), 64, 48,
                x, y);
}

void garage_slot(Canvas& canvas, const FrontendComposeAssets& assets, int x,
                 int y, std::uint16_t bank,
                 std::optional<std::size_t> level) {
    canvas.blit(assets.garage_slot, 68, 52, x - 2, y - 2);
    canvas.fill({x, y, 64, 48}, black);
    if (bank != 0U) garage_item(canvas, assets, bank, x, y);
    if (level)
        canvas.blit(assets.garage_levels[std::min<std::size_t>(
                        *level, frontend_garage_level_count - 1U)],
                    65, 7, x, y + 50);
}

[[nodiscard]] std::uint16_t garage_bank(GarageCategory category,
                                        std::size_t cell) noexcept {
    return category == GarageCategory::weapons ? frontend_weapon_banks[cell]
           : category == GarageCategory::defense
               ? frontend_defense_banks[cell]
               : frontend_special_banks[cell];
}

void compose_garage(Canvas& canvas, const FrontendComposeAssets& assets,
                    const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    const auto& loadout = state.loadout;
    const std::size_t model = std::min<std::size_t>(loadout.model, 7U);
    // Template 0x74. The player name is centred without shadow; an even
    // leftover is rounded left (fits the "Player" and "Bravo" captures).
    const auto name = driver_name(state);
    canvas.text(font, name,
                8 + (135 - Canvas::text_width(font, name)) / 2, 12, white);
    canvas.label(font, std::to_string(state.championship_credits) + " $",
                 {21, 40, 109, 22});

    for (const auto& [x, y] : {std::pair{152, 82}, std::pair{428, 82},
                               std::pair{152, 263}, std::pair{428, 263}})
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
                              : i >= 4U ? GarageCategory::special
                                        : GarageCategory::weapons;
        const auto item = garage_slot_item(loadout, slot);
        std::optional<std::size_t> level;
        if (slot != GarageSlot::special)
            level = garage_slot_level(loadout, slot);
        garage_slot(canvas, assets, positions[i].first, positions[i].second,
                    item ? garage_bank(category, item->cell)
                         : std::uint16_t{0U},
                    level);
    }
    // Swap buttons (templates 0x44F and 0x450), DAT 124 keyed on black.
    for (std::size_t i = 0U; i + 1U < frontend_vehicle_front_mounts[model]; ++i)
        canvas.blit_keyed(assets.swap_icon, 16, 20, 59,
                          153 + 64 * static_cast<int>(i));

    const auto category = state.garage_category;
    const std::size_t count = garage_item_count(category);
    for (std::size_t i = 0U; i < garage_list_cells; ++i) {
        const int x = 22 + 66 * static_cast<int>(i);
        canvas.fill({x, 378, 64, 48}, black);
        if (i >= count) continue;
        // An unavailable item is drawn from frame 0 and shaded.
        const bool available = garage_item_available(model, category, i);
        garage_item(canvas, assets, garage_bank(category, i), x, 378,
                    available);
        if (!available)
            canvas.darken({x, 378, 64, 48}, 1U, 2U, 2U);
    }

    if (const auto text = garage_line_text(state.garage_line); !text.empty())
        canvas.label(small(assets), text, {15, 448, 538, 19});
}

// Templates 0x7C and 0x87.
void compose_race_results(Canvas& canvas, const FrontendComposeAssets& assets,
                          const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    constexpr Rect panel{6, 43, 627, 379};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Race results", {174, 62, 291, 24});
    if (state.post_race.rows.empty()) return;
    canvas.label(font, std::to_string(state.post_race.race) + ". race",
                 {272, 94, 96, 23});
    if (state.post_race.fun_result && state.post_race.fun_deathmatch_result) {
        for (const Rect plate : {Rect{27, 148, 35, 12}, Rect{83, 148, 73, 12},
                                 Rect{163, 148, 50, 12}, Rect{548, 148, 65, 12}})
            canvas.plate(plate);
        canvas.label(small(assets), "Rank", {27, 148, 35, 12});
        canvas.label(small(assets), "Player", {83, 148, 73, 12});
        canvas.label(small(assets), "1.", {163, 148, 50, 12});
        canvas.label(small(assets), "Total", {548, 148, 65, 12});
        for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 9U; ++i) {
            const auto& row = state.post_race.rows[i];
            const int y = 178 + 20 * static_cast<int>(i);
            canvas.label(small(assets), std::to_string(row.rank) + ".", {27, y, 35, 12});
            canvas.label(small(assets), row.name, {83, y, 73, 12});
            canvas.label(small(assets), std::to_string(row.kills), {163, y, 50, 12});
            canvas.label(small(assets), std::to_string(row.total), {548, y, 65, 12});
        }
        return;
    }
    if (state.post_race.fun_result) {
        for (const Rect plate : {Rect{213, 148, 50, 12},
                                 Rect{263, 148, 140, 12},
                                 Rect{403, 148, 60, 12}}) canvas.plate(plate);
        canvas.label(small(assets), "Rank", {213, 148, 50, 12});
        canvas.label(small(assets), "Player", {263, 148, 140, 12});
        canvas.label(small(assets), "Points", {403, 148, 60, 12});
        for (std::size_t i = 0; i < state.post_race.rows.size() && i < 9U; ++i) {
            const auto& row = state.post_race.rows[i];
            const int y = 178 + 20 * static_cast<int>(i);
            canvas.label(small(assets), std::to_string(i + 1U) + ".", {213, y, 50, 12});
            canvas.label(small(assets), row.name, {263, y, 140, 12});
            canvas.label(small(assets), std::to_string(row.points), {403, y, 60, 12});
        }
        return;
    }
    // 0x447611..657 measures every static control in font 0, including
    // those painted in the small font at 0x4477c3. An expanded control
    // shades its whole rectangle, even where it overlaps another one.
    const auto column = [&](int x, int y, std::string_view text) {
        Rect rect{x, y, x == 27 ? 35 : x == 83 ? 73 : 50, 12};
        const int width = Canvas::text_width(font, text);
        if (width > rect.width + 2) {
            rect.x = std::clamp(x - 5 - (width - rect.width) / 2, 0,
                                std::max(0, 640 - (width + 5)));
            rect.width = width + 5;
        }
        if (y == 148) canvas.plate(rect);
        canvas.label(small(assets), text, rect);
    };
    // Template 0x7c includes blank static controls between the headings.
    for (const auto& [x, caption] :
         {std::pair{27, ""}, std::pair{83, ""}, std::pair{163, ""},
          std::pair{213, "Kills"}, std::pair{263, "Accidents"},
          std::pair{313, ""}, std::pair{363, "Extras"}, std::pair{413, "Rank"},
          std::pair{463, "Total"}, std::pair{513, ""}, std::pair{563, "Points"}})
        column(x, 148, caption);
    for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 9U; ++i) {
        const auto& row = state.post_race.rows[i];
        const int y = 178 + 20 * static_cast<int>(i);
        const auto cell = [&](int x, const std::string& text) { column(x, y, text); };
        cell(27, std::to_string(i + 1U) + ".");
        cell(83, row.name);
        cell(213, std::to_string(row.kills));
        cell(263, std::to_string(row.accidents));
        cell(363, std::to_string(row.extras));
        cell(413, std::to_string(row.rank));
        cell(463, std::to_string(row.total));
        cell(563, std::to_string(row.points));
    }
}

void compose_overall_rating(Canvas& canvas,
                            const FrontendComposeAssets& assets,
                            const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    constexpr Rect panel{22, 39, 596, 376};
    constexpr std::uint16_t qualified = 0x2504U;
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Overall Rating", {174, 52, 291, 23});
    if (state.post_race.rows.empty()) return;
    const bool local = state.post_race.fun_result || state.post_race.versus_result;
    canvas.label(font,
                 "Ranking after " + std::to_string(state.post_race.race) +
                     (local ? " races" : " of 10 races"),
                 {174, 80, 291, 23});
    if (!local)
        canvas.label(font, "League: " + league_name(state), {174, 108, 291, 23});
    for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 8U; ++i) {
        const auto& row = state.post_race.rows[i];
        const int y = 144 + 25 * static_cast<int>(i);
        const auto color =
            i < state.post_race.qualifying_places ? qualified : white;
        canvas.label(font, std::to_string(i + 1U) + ".", {76, y, 60, 16},
                     color);
        canvas.label(font, row.name, {241, y, 160, 16}, color);
        // 0x437440..447 uses "%7i" at 0x464044 before centering.
        auto points = std::to_string(row.points);
        if (points.size() < 7U) points.insert(0, 7U - points.size(), ' ');
        canvas.label(font, points, {419, y, 160, 16}, color);
        // 0x436ec7 selects bank 138. 0x43758a..bc passes the sorted
        // participant's paint directly to the 16x16 frame reader.
        if (row.emblem < assets.rating_emblems.size()) {
            const auto icon = assets.rating_emblems[row.emblem];
            if (icon.size() == 16U * 16U) canvas.blit(icon, 16, 16, 162, y);
        }
    }
}

// Template 0x91; "GAME OVER" is part of DAT 157.
void compose_not_qualified(Canvas& canvas, const FrontendComposeAssets& assets,
                           const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    plate_label(canvas, font, "You haven't qualified!", {184, 334, 273, 27});
    plate_label(canvas, font, driver_name(state), {184, 367, 273, 27});
}

// Template 0x93 over DAT 154 with the 200x200 DAT 155 title.
void compose_new_league(Canvas& canvas, const FrontendComposeAssets& assets,
                        const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    if (assets.new_league_title.size() >= 200U * 200U) {
        // Black copy at +4 from the white one, which starts 2 pixels above and
        // left of the control (fitted to the capture).
        for (const auto& [origin_x, origin_y, color] :
             {std::tuple{222, 114, black}, std::tuple{218, 110, white}}) {
            for (int y = 0; y < 200; ++y) {
                for (int x = 0; x < 200; ++x) {
                    unsigned coverage = assets.new_league_title
                        [static_cast<std::size_t>(y * 200 + x)];
                    if (coverage == 0U) continue;
                    // As in the HUD blitter (RVA 0x3f760), a partial run has
                    // source weight 8 - coverage; coverage 8 is solid.
                    if (coverage < 8U) coverage = 8U - coverage;
                    const int px = origin_x + x;
                    const int py = origin_y + y;
                    canvas.put(px, py,
                               mix_rgb565(canvas.at(px, py), color, coverage));
                }
            }
        }
    }
    plate_label(canvas, font, "Qualified for a new league!",
                {172, 337, 295, 23});
    const char next = static_cast<char>('A' + state.selected_course / 5U + 1U);
    plate_label(canvas, font, std::string("Next league: League ") + next,
                {218, 368, 204, 22});
}

}  // namespace

// English key names of the original, indexed by DirectInput code: the table
// built by the instructions around RVA 0x2a444 and read at 0x2be6b, which
// shows "???" for a code without an entry. Observed on screen: the nine
// default keys and some letters; the other names are static.
std::string frontend_binding_key_name(std::uint16_t scancode) {
    // A driver confirmed without a name has no bindings (observed).
    if (scancode == 0U) return "n/a";
    static constexpr std::pair<std::uint8_t, std::string_view> names[] = {
        {0x02, "1"}, {0x03, "2"}, {0x04, "3"}, {0x05, "4"}, {0x06, "5"},
        {0x07, "6"}, {0x08, "7"}, {0x09, "8"}, {0x0a, "9"}, {0x0b, "0"},
        {0x0c, "-"}, {0x0d, "="}, {0x0e, "Backspace"}, {0x0f, "Tab"}, {0x10, "Q"},
        {0x11, "W"}, {0x12, "E"}, {0x13, "R"}, {0x14, "T"}, {0x15, "Y"},
        {0x16, "U"}, {0x17, "I"}, {0x18, "O"}, {0x19, "P"}, {0x1a, "["},
        {0x1b, "]"}, {0x1c, "Enter"}, {0x1d, "LCTRL"}, {0x1e, "A"}, {0x1f, "S"},
        {0x20, "D"}, {0x21, "F"}, {0x22, "G"}, {0x23, "H"}, {0x24, "J"},
        {0x25, "K"}, {0x26, "L"}, {0x27, ";"}, {0x28, "'"}, {0x29, "`"},
        {0x2a, "LSHIFT"}, {0x2b, "\\"}, {0x2c, "Z"}, {0x2d, "X"}, {0x2e, "C"},
        {0x2f, "V"}, {0x30, "B"}, {0x31, "N"}, {0x32, "M"}, {0x33, ","},
        {0x34, "."}, {0x35, "/"}, {0x36, "RSHIFT"}, {0x37, "Pad *"},
        {0x38, "LALT"}, {0x39, "SPACE"}, {0x3a, "CAPS"}, {0x45, "NumLock"},
        {0x47, "Pad 7"}, {0x48, "Pad 8"}, {0x49, "Pad 9"}, {0x4a, "Pad -"},
        {0x4b, "Pad 4"}, {0x4c, "Pad 5"}, {0x4d, "Pad 6"}, {0x4e, "Pad +"},
        {0x4f, "Pad 1"}, {0x50, "Pad 2"}, {0x51, "Pad 3"}, {0x52, "Pad 0"},
        {0x53, "Pad ."}, {0x56, "<"}, {0x70, "KANA"}, {0x79, "Conv"},
        {0x7b, "NoCo"}, {0x7d, "Yen"}, {0x8d, "PAD="}, {0x90, "CF"}, {0x91, "AT"},
        {0x92, "Colo"}, {0x93, "UnLi"}, {0x94, "KANJI"}, {0x95, "Stop"},
        {0x96, "AX"}, {0x97, "Unlab"}, {0x9c, "Pad Enter"}, {0x9d, "RCTRL"},
        {0xb3, "PAD,"}, {0xb5, "Pad /"}, {0xb8, "RALT"}, {0xc7, "HOME"},
        {0xc8, "UP"}, {0xc9, "PGUP"}, {0xcb, "LEFT"}, {0xcd, "RIGHT"},
        {0xcf, "END"}, {0xd0, "DOWN"}, {0xd1, "PGDN"}, {0xd2, "INS"},
        {0xd3, "DEL"}, {0xdb, "LWIN"}, {0xdc, "RWIN"}, {0xdd, "APPS"}
    };
    if (const auto code = directinput_from_sdl_scancode(scancode)) {
        for (const auto& [dik, name] : names)
            if (dik == *code) return std::string(name);
    }
    return "???";
}


int frontend_panel_width(FrontendScreen screen) noexcept {
    switch (screen) {
    case S::main_menu:
    case S::driver_name_editor:
    case S::first_run_name_editor: return 185;
    case S::drivers: return 181;
    case S::driver_picker: return 203;
    case S::driver_configuration:
    case S::first_run_driver_configuration: return 551;
    case S::options:
    case S::championship_options_menu: return 205;
    case S::multiplayer_entry: return 187;
    case S::network_sessions: return 459;
    default: return 0;
    }
}

void compose_frontend_slide_frame(render::FrontendCanvas& frame,
                                  const render::FrontendCanvas& final,
                                  std::span<const std::uint16_t> scene,
                                  int width, int step) noexcept {
    constexpr int w = render::frontend_width;
    constexpr int h = render::frontend_height;
    if (width < 14 || width > w ||
        scene.size() < static_cast<std::size_t>(w) * h)
        return;
    // Position is trunc(step * 0.1f * travel) over eleven frames. The travel
    // (RVA 0x47500: m + m % 20 + 10 over the rightmost control edge m) is one
    // less than the width of the window drawn with it.
    const int travel = width - 1;
    const int position =
        static_cast<int>(static_cast<double>(std::clamp(step, 0, 10)) *
                         static_cast<double>(0.1F) * travel);
    frame.blit(scene, w, h, 0, 0);
    frame.tint({0, 75, position, 368});
    render::FrontendCanvas background;
    background.blit(scene, w, h, 0, 0);
    background.tint({0, 86, width - 14, 347});
    const int offset = position - travel;
    for (int y = 0; y < h; ++y)
        for (int x = std::max(0, -offset); x < width; ++x)
            if (final.at(x, y) != background.at(x, y))
                frame.put(x + offset, y, final.at(x, y));
}

void compose_frontend_slide_panel(render::FrontendCanvas& canvas,
                                  FrontendComposeAssets assets,
                                  FrontendNavigationState state,
                                  std::span<const FrontendWidget> widgets) {
    std::vector<FrontendWidget> arriving(widgets.begin(), widgets.end());
    const bool name_editor = state.screen == S::driver_name_editor ||
                             state.screen == S::first_run_name_editor;
    for (auto& widget : arriving) {
        widget.focused = false;
        widget.selected = false;
        // The name editor travels with "Ok" and reads "Done!" once in place
        // (observed from Drivers; the first-run route is inferred).
        if (name_editor && widget.label == "Done!") widget.label = "Ok";
    }
    assets.panel_arriving = true;
    state.pending_sound_volume = 0;
    compose_frontend_screen(canvas, assets, state, arriving);
}

void compose_frontend_screen(render::FrontendCanvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state,
                             std::span<const FrontendWidget> widgets) {
    canvas.blit(assets.scene, render::frontend_width, render::frontend_height,
                0, 0);
    if (assets.font == nullptr) return;
    const auto& font = *assets.font;
    switch (state.screen) {
    case S::main_menu:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        break;
    case S::about:
        compose_about(canvas, assets);
        break;
    case S::drivers:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel.
        if (!assets.panel_arriving)
            canvas.label(font, "Drivers:", {7, 89, 158, 19});
        driver_list(canvas, assets, state, {7, 110, 158, 187},
                    state.drivers_row, widgets);
        break;
    case S::driver_picker:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel.
        if (!assets.panel_arriving)
            canvas.label(font, "Choose driver:", {7, 97, 166, 19});
        driver_list(canvas, assets, state, {7, 123, 158, 173},
                    state.selected_driver_slot, widgets);
        break;
    case S::driver_name_editor:
    case S::first_run_name_editor:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel. The name
        // field travels empty, its channels darkened to a quarter (observed).
        if (assets.panel_arriving) {
            text_field(canvas, assets, {}, {7, 126, 150, 25});
            canvas.plate({7, 126, 150, 25});
            break;
        }
        canvas.label(font, "Driver's name:", {7, 96, 150, 25});
        // The caret leaves with the focus (observed).
        text_field(canvas, assets,
                   std::any_of(widgets.begin(), widgets.end(),
                               [](const FrontendWidget& widget) {
                                   return widget.kind ==
                                              FrontendWidgetKind::edit &&
                                          !widget.focused;
                               })
                       ? state.edited_driver_name
                       : state.edited_driver_name + "|",
                   {7, 126, 150, 25});
        break;
    case S::driver_configuration:
    case S::first_run_driver_configuration:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        compose_controls(canvas, assets, state);
        break;
    case S::options:
    case S::championship_options_menu:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        compose_options(canvas, assets, state, widgets);
        break;
    case S::multiplayer_entry:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        compose_multiplayer(canvas, assets, state);
        break;
    case S::split_screen:
        compose_split_screen(canvas, assets, state);
        break;
    case S::single_player_setup:
        compose_setup(canvas, assets, state);
        break;
    case S::championship_options:
        compose_championship_options(canvas, assets);
        break;
    case S::versus_options:
    case S::fun_options:
        compose_mode_options(canvas, assets, state, widgets);
        break;
    case S::network_sessions:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        compose_network_sessions(canvas, assets);
        break;
    case S::network_lobby:
        compose_network_lobby(canvas, assets, state);
        break;
    case S::network_race_panel:
    case S::network_status_panel:
        compose_network_panel(canvas, assets, state);
        break;
    case S::course_selector:
        compose_course_selector(canvas, assets, state);
        break;
    case S::vehicle_selector:
    case S::championship_car_selector:
        compose_vehicle_selector(canvas, assets, state);
        break;
    case S::championship_menu:
        compose_championship_menu(canvas, assets, state);
        break;
    case S::championship_garage:
        compose_garage(canvas, assets, state);
        break;
    case S::race_results:
        compose_race_results(canvas, assets, state);
        break;
    case S::overall_rating:
        compose_overall_rating(canvas, assets, state);
        break;
    case S::not_qualified:
        compose_not_qualified(canvas, assets, state);
        break;
    case S::new_league:
        compose_new_league(canvas, assets, state);
        break;
    case S::championship_pause: {  // Template 0x65.
        canvas.tint(render::pause_box);
        canvas.frame(assets.widgets, render::pause_box);
        canvas.plate(render::pause_box_title);
        canvas.label(font, "Pause", render::pause_box_title);
        break;
    }
    default:
        break;
    }
    if (state.network_session) {
        if (state.screen == S::championship_options)
            chat_panel(canvas, assets, {40, 335, 555, 140}, 60, 440);
        else if (state.screen == S::versus_options)
            chat_panel(canvas, assets, {40, 337, 555, 138}, 60, 442);
        else if (state.screen == S::fun_options)
            chat_panel(canvas, assets, {43, 337, 555, 138}, 63, 440);
        else if (state.screen == S::championship_menu)
            chat_panel(canvas, assets, {43, 272, 555, 138}, 63, 375);
    }
    for (const auto& widget : widgets) draw_widget(canvas, assets, widget);
    if (state.screen == S::multiplayer_entry && state.network_combo_open) {
        // The open list covers the buttons below it; box, colours and text
        // origin read from the original capture.
        canvas.fill({28, 322, 123, 34}, 0x7befU);
        canvas.fill({29, 322, 121, 33}, black);
        const bool tcp = state.combo_highlight
                             ? *state.combo_highlight == 1U
                             : state.network_tcp_ip;
        canvas.fill({29, tcp ? 339 : 322, 121, tcp ? 16 : 17}, 0xa800U);
        canvas.text(font, "No network", 29, 322, white);
        canvas.text(font, "TCP/IP", 29, 338, white);
    }
    if (state.screen == S::multiplayer_entry &&
        state.open_player_combo < state.player_combos.size()) {
        // One row per driver and <No Player>; the selected one is highlighted,
        // not the one under the pointer (observed).
        const int top = multiplayer_combo_y(state.open_player_combo) + 22;
        const auto drivers = frontend_driver_count(state);
        const int rows = static_cast<int>(drivers) + 1;
        canvas.fill({28, top, 123, 16 * rows + 2}, 0x7befU);
        canvas.fill({29, top + 1, 121, 16 * rows}, black);
        const auto selected = std::min<std::size_t>(
            state.combo_highlight
                ? *state.combo_highlight
                : state.player_combos[state.open_player_combo],
            drivers);
        // The 17-row mark covers the top border on the first row.
        canvas.fill({29, top + 16 * static_cast<int>(selected), 121, 17},
                    0xa800U);
        for (int row = 0; row < rows; ++row)
            canvas.text(font,
                        slot_name(state, static_cast<std::size_t>(row),
                                  "<No Player>"),
                        29, top + 1 + 16 * row, white);
    }
}

void compose_frontend_modal(render::FrontendCanvas& canvas,
                            const FrontendComposeAssets& assets,
                            const FrontendNavigationState& state,
                            std::string_view focused_label,
                            std::string_view pressed_label) {
    if (assets.font == nullptr) return;
    const auto& font = *assets.font;
    const int yes_no_focus = focused_label == "Yes"  ? 0
                             : focused_label == "No" ? 1
                                                     : -1;
    const bool ok_focused = focused_label == "Ok";
    const int yes_no_pressed = pressed_label == "Yes"  ? 0
                               : pressed_label == "No" ? 1
                                                       : -1;
    const bool ok_pressed = pressed_label == "Ok";
    switch (state.screen) {
    case S::exit_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                "Really exit game?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::binding_cancel_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                "Cancel changes?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::savegame_lost_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                "Savegame will be lost! Continue?",
                                yes_no_focus,
                                yes_no_pressed);
        break;
    case S::driver_delete_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                "Really delete driver?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::first_run_driver_prompt:
        render::draw_message_box(canvas, assets.widgets, font,
                                 "Please create your first driver!",
                                 ok_focused, ok_pressed);
        break;
    case S::championship_garage:
    case S::vehicle_selector:
    case S::championship_car_selector:
        render::draw_message_box(canvas, assets.widgets, font,
                                 "Not enough money!", ok_focused, ok_pressed);
        break;
    case S::multiplayer_entry:
        render::draw_message_box(
            canvas, assets.widgets, font,
            state.multiplayer_error == MultiplayerError::no_driver
                ? "Please select at least one driver!"
                : "You cannot select a driver twice!",
            ok_focused, ok_pressed);
        break;
    case S::time_trial_pause:
        render::draw_pause_box(canvas, assets.widgets, font,
                               focused_label == "Start again"   ? 0
                               : focused_label == "Cancel race" ? 1
                               : ok_focused                     ? 2
                                                                : -1,
                               pressed_label == "Start again"   ? 0
                               : pressed_label == "Cancel race" ? 1
                               : ok_pressed                     ? 2
                                                                : -1);
        break;
    case S::unsupported_mode_notice:  // Native-only boundary notice.
        render::draw_message_box(canvas, assets.widgets, font,
                                 "Game backend unavailable for this mode", ok_focused, ok_pressed);
        break;
    default:
        break;
    }
}

}  // namespace mcr::app

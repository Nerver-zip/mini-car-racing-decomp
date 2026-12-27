#include "frontend/screens/screens.hpp"

#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/mode_menu.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mcr::app {

namespace screens = frontend::screens;
using S = FrontendScreen;

// English key names of the original, indexed by DirectInput code: the table
// built by the instructions around RVA 0x2a444 and read at 0x2be6b, which
// shows "???" for a code without an entry. Observed on screen: the nine
// default keys and some letters; the other names are static.
std::string frontend_binding_key_name(std::uint16_t scancode) {
    // A driver confirmed without a name has no bindings (observed).
    if (scancode == 0U) return "n/a";
    static constexpr std::pair<std::uint8_t, std::string_view> names[] = {
        {0x02, "1"},         {0x03, "2"},     {0x04, "3"},         {0x05, "4"},     {0x06, "5"},
        {0x07, "6"},         {0x08, "7"},     {0x09, "8"},         {0x0a, "9"},     {0x0b, "0"},
        {0x0c, "-"},         {0x0d, "="},     {0x0e, "Backspace"}, {0x0f, "Tab"},   {0x10, "Q"},
        {0x11, "W"},         {0x12, "E"},     {0x13, "R"},         {0x14, "T"},     {0x15, "Y"},
        {0x16, "U"},         {0x17, "I"},     {0x18, "O"},         {0x19, "P"},     {0x1a, "["},
        {0x1b, "]"},         {0x1c, "Enter"}, {0x1d, "LCTRL"},     {0x1e, "A"},     {0x1f, "S"},
        {0x20, "D"},         {0x21, "F"},     {0x22, "G"},         {0x23, "H"},     {0x24, "J"},
        {0x25, "K"},         {0x26, "L"},     {0x27, ";"},         {0x28, "'"},     {0x29, "`"},
        {0x2a, "LSHIFT"},    {0x2b, "\\"},    {0x2c, "Z"},         {0x2d, "X"},     {0x2e, "C"},
        {0x2f, "V"},         {0x30, "B"},     {0x31, "N"},         {0x32, "M"},     {0x33, ","},
        {0x34, "."},         {0x35, "/"},     {0x36, "RSHIFT"},    {0x37, "Pad *"}, {0x38, "LALT"},
        {0x39, "SPACE"},     {0x3a, "CAPS"},  {0x45, "NumLock"},   {0x47, "Pad 7"}, {0x48, "Pad 8"},
        {0x49, "Pad 9"},     {0x4a, "Pad -"}, {0x4b, "Pad 4"},     {0x4c, "Pad 5"}, {0x4d, "Pad 6"},
        {0x4e, "Pad +"},     {0x4f, "Pad 1"}, {0x50, "Pad 2"},     {0x51, "Pad 3"}, {0x52, "Pad 0"},
        {0x53, "Pad ."},     {0x56, "<"},     {0x70, "KANA"},      {0x79, "Conv"},  {0x7b, "NoCo"},
        {0x7d, "Yen"},       {0x8d, "PAD="},  {0x90, "CF"},        {0x91, "AT"},    {0x92, "Colo"},
        {0x93, "UnLi"},      {0x94, "KANJI"}, {0x95, "Stop"},      {0x96, "AX"},    {0x97, "Unlab"},
        {0x9c, "Pad Enter"}, {0x9d, "RCTRL"}, {0xb3, "PAD,"},      {0xb5, "Pad /"}, {0xb8, "RALT"},
        {0xc7, "HOME"},      {0xc8, "UP"},    {0xc9, "PGUP"},      {0xcb, "LEFT"},  {0xcd, "RIGHT"},
        {0xcf, "END"},       {0xd0, "DOWN"},  {0xd1, "PGDN"},      {0xd2, "INS"},   {0xd3, "DEL"},
        {0xdb, "LWIN"},      {0xdc, "RWIN"},  {0xdd, "APPS"}};
    if (const auto code = directinput_from_sdl_scancode(scancode)) {
        for (const auto &[dik, name] : names)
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
    case S::driver_picker:
    case S::stats_drivers: return 203;
    case S::driver_configuration:
    case S::first_run_driver_configuration: return 551;
    case S::options:
    case S::championship_options_menu: return 205;
    case S::multiplayer_entry: return 187;
    case S::network_sessions: return 459;
    default: return 0;
    }
}

void compose_frontend_slide_frame(render::FrontendCanvas &frame,
                                  const render::FrontendCanvas &final,
                                  std::span<const std::uint16_t> scene, int width,
                                  int step) noexcept {
    constexpr int w = render::frontend_width;
    constexpr int h = render::frontend_height;
    if (width < 14 || width > w || scene.size() < static_cast<std::size_t>(w) * h) return;
    // Position is trunc(step * 0.1f * travel) over eleven frames. The travel
    // (RVA 0x47500: m + m % 20 + 10 over the rightmost control edge m) is one
    // less than the width of the window drawn with it.
    const int travel = width - 1;
    const int position = static_cast<int>(static_cast<double>(std::clamp(step, 0, 10)) *
                                          static_cast<double>(0.1F) * travel);
    frame.blit(scene, w, h, 0, 0);
    frame.tint({0, 75, position, 368});
    render::FrontendCanvas background;
    background.blit(scene, w, h, 0, 0);
    background.tint({0, 86, width - 14, 347});
    const int offset = position - travel;
    // The panel's own steps follow its scene and its tinted inside.
    for (std::size_t i = 2U; i < final.steps().size(); ++i) {
        auto step = final.steps()[i];
        step.to.x += offset;
        frame.note(std::move(step));
    }
    for (int y = 0; y < h; ++y)
        for (int x = std::max(0, -offset); x < width; ++x)
            if (final.at(x, y) != background.at(x, y)) frame.put(x + offset, y, final.at(x, y));
}

void compose_frontend_slide_panel(render::FrontendCanvas &canvas, FrontendComposeAssets assets,
                                  FrontendNavigationState state,
                                  std::span<const FrontendWidget> widgets) {
    std::vector<FrontendWidget> arriving(widgets.begin(), widgets.end());
    const bool name_editor =
        state.screen == S::driver_name_editor || state.screen == S::first_run_name_editor;
    for (auto &widget : arriving) {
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

void compose_frontend_screen(render::FrontendCanvas &canvas, const FrontendComposeAssets &assets,
                             const FrontendNavigationState &state,
                             std::span<const FrontendWidget> widgets) {
    canvas.blit(assets.scene, render::frontend_width, render::frontend_height, 0, 0);
    if (assets.font == nullptr) return;
    const auto &font = *assets.font;
    switch (state.screen) {
    case S::main_menu: canvas.window(assets.window, frontend_panel_width(state.screen)); break;
    case S::about: screens::compose_about(canvas, assets); break;
    case S::drivers:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel.
        if (!assets.panel_arriving) canvas.label(font, "Drivers:", {7, 89, 158, 19});
        screens::driver_list(canvas, assets, state, {7, 110, 158, 187}, state.drivers_row, widgets);
        break;
    case S::driver_picker:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel.
        if (!assets.panel_arriving) canvas.label(font, "Choose driver:", {7, 97, 166, 19});
        screens::driver_list(canvas, assets, state, {7, 123, 158, 173}, state.selected_driver_slot,
                             widgets);
        break;
    case S::stats_drivers: screens::compose_stats_drivers(canvas, assets, state, widgets); break;
    case S::stats: screens::compose_stats(canvas, assets, state, widgets); break;
    case S::driver_name_editor:
    case S::first_run_name_editor:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        // Static-class controls do not travel with a sliding panel. The name
        // field travels empty, its channels darkened to a quarter (observed).
        if (assets.panel_arriving) {
            screens::text_field(canvas, assets, {}, {7, 126, 150, 25});
            canvas.plate({7, 126, 150, 25});
            break;
        }
        canvas.label(font, "Driver's name:", {7, 96, 150, 25});
        // The caret leaves with the focus (observed).
        screens::text_field(canvas, assets,
                            std::any_of(widgets.begin(), widgets.end(),
                                        [](const FrontendWidget &widget) {
                                            return widget.kind == FrontendWidgetKind::edit &&
                                                   !widget.focused;
                                        })
                                ? state.edited_driver_name
                                : state.edited_driver_name + "|",
                            {7, 126, 150, 25});
        break;
    case S::driver_configuration:
    case S::first_run_driver_configuration:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        screens::compose_controls(canvas, assets, state);
        break;
    case S::options:
    case S::championship_options_menu:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        screens::compose_options(canvas, assets, state, widgets);
        break;
    case S::multiplayer_entry:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        screens::compose_multiplayer(canvas, assets, state);
        break;
    case S::split_screen: screens::compose_split_screen(canvas, assets, state); break;
    case S::single_player_setup:
        if (frontend_mode_menu(state)) screens::compose_modes(canvas, assets, state, widgets);
        else screens::compose_setup(canvas, assets, state);
        break;
    case S::championship_options:
        screens::compose_championship_options(canvas, assets, state);
        break;
    case S::versus_options:
    case S::fun_options: screens::compose_mode_options(canvas, assets, state, widgets); break;
    case S::network_sessions:
        canvas.window(assets.window, frontend_panel_width(state.screen));
        screens::compose_network_sessions(canvas, assets, state);
        break;
    case S::network_lobby: screens::compose_network_lobby(canvas, assets, state); break;
    case S::network_race_panel:
    case S::network_status_panel: screens::compose_network_panel(canvas, assets, state); break;
    case S::course_selector:
        screens::compose_course_selector(canvas, assets, state, widgets);
        break;
    case S::vehicle_selector:
    case S::championship_car_selector:
        screens::compose_vehicle_selector(canvas, assets, state);
        break;
    case S::championship_menu: screens::compose_championship_menu(canvas, assets, state); break;
    case S::tour_map: screens::compose_tour_map(canvas, assets, state, widgets); break;
    case S::tour_league: screens::compose_tour_league(canvas, assets, state, widgets); break;
    case S::tour_result: screens::compose_tour_result(canvas, assets, state); break;
    case S::tour_league_completed:
        screens::compose_tour_league_completed(canvas, assets, state, widgets);
        break;
    case S::championship_garage: screens::compose_garage(canvas, assets, state); break;
    case S::race_results: screens::compose_race_results(canvas, assets, state); break;
    case S::overall_rating: screens::compose_overall_rating(canvas, assets, state); break;
    case S::not_qualified: screens::compose_not_qualified(canvas, assets, state); break;
    case S::new_league: screens::compose_new_league(canvas, assets, state); break;
    case S::championship_pause: { // Template 0x65.
        canvas.tint(render::pause_box);
        canvas.frame(assets.widgets, render::pause_box);
        canvas.plate(render::pause_box_title);
        canvas.label(font, "Pause", render::pause_box_title);
        break;
    }
    default: break;
    }
    if (state.network_session && (state.lan.live || state.screen != S::course_selector))
        screens::compose_chat(canvas, assets, state);
    for (const auto &widget : widgets) screens::draw_widget(canvas, assets, widget);
    if (state.screen == S::multiplayer_entry && state.network_combo_open) {
        // The open list covers the buttons below it; box, colours and text
        // origin read from the original capture.
        canvas.fill({28, 322, 123, 34}, 0x7befU);
        canvas.fill({29, 322, 121, 33}, screens::black);
        const bool tcp =
            state.combo_highlight ? *state.combo_highlight == 1U : state.network_tcp_ip;
        canvas.fill({29, tcp ? 339 : 322, 121, tcp ? 16 : 17}, 0xa800U);
        canvas.text(font, "No network", 29, 322, screens::white);
        canvas.text(font, "TCP/IP", 29, 338, screens::white);
    }
    if (state.screen == S::multiplayer_entry &&
        state.open_player_combo < state.player_combos.size()) {
        // One row per driver and <No Player>; the selected one is highlighted,
        // not the one under the pointer (observed).
        const int top = screens::multiplayer_combo_y(state.open_player_combo) + 22;
        const auto drivers = frontend_driver_count(state);
        const int rows = static_cast<int>(drivers) + 1;
        canvas.fill({28, top, 123, 16 * rows + 2}, 0x7befU);
        canvas.fill({29, top + 1, 121, 16 * rows}, screens::black);
        const auto selected = std::min<std::size_t>(
            state.combo_highlight ? *state.combo_highlight
                                  : state.player_combos[state.open_player_combo],
            drivers);
        // The 17-row mark covers the top border on the first row.
        canvas.fill({29, top + 16 * static_cast<int>(selected), 121, 17}, 0xa800U);
        for (int row = 0; row < rows; ++row)
            canvas.text(font,
                        screens::slot_name(state, static_cast<std::size_t>(row), "<No Player>"), 29,
                        top + 1 + 16 * row, screens::white);
    }
}

void compose_frontend_modal(render::FrontendCanvas &canvas, const FrontendComposeAssets &assets,
                            const FrontendNavigationState &state, std::string_view focused_label,
                            std::string_view pressed_label) {
    if (assets.font == nullptr) return;
    const auto &font = *assets.font;
    const int yes_no_focus = focused_label == "Yes" ? 0 : focused_label == "No" ? 1 : -1;
    const bool ok_focused = focused_label == "Ok";
    const int yes_no_pressed = pressed_label == "Yes" ? 0 : pressed_label == "No" ? 1 : -1;
    const bool ok_pressed = pressed_label == "Ok";
    switch (state.screen) {
    case S::network_notice:
        render::draw_message_box(canvas, assets.widgets, font, state.lan.error, ok_focused,
                                 ok_pressed);
        break;
    case S::exit_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                state.lan.kick_peer ? "Really kick " + state.lan.kick_name + "?"
                                                    : "Really exit game?",
                                yes_no_focus, yes_no_pressed);
        break;
    case S::binding_cancel_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font, "Cancel changes?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::savegame_lost_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font, "Savegame will be lost! Continue?",
                                yes_no_focus, yes_no_pressed);
        break;
    case S::stats:
        render::draw_yes_no_box(canvas, assets.widgets, font,
                                "Add the earlier statistics of this name?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::driver_delete_confirmation:
        render::draw_yes_no_box(canvas, assets.widgets, font, "Really delete driver?", yes_no_focus,
                                yes_no_pressed);
        break;
    case S::first_run_driver_prompt:
        render::draw_message_box(canvas, assets.widgets, font, "Please create your first driver!",
                                 ok_focused, ok_pressed);
        break;
    case S::championship_garage:
    case S::vehicle_selector:
    case S::championship_car_selector:
        render::draw_message_box(canvas, assets.widgets, font, "Not enough money!", ok_focused,
                                 ok_pressed);
        break;
    case S::multiplayer_entry:
        render::draw_message_box(canvas, assets.widgets, font,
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
    case S::unsupported_mode_notice: // Native-only boundary notice.
        render::draw_message_box(canvas, assets.widgets, font,
                                 state.notice_return == S::single_player_setup
                                     ? "World Tour is not installed! See the launcher!"
                                     : "Game backend unavailable for this mode",
                                 ok_focused, ok_pressed);
        break;
    default: break;
    }
}

} // namespace mcr::app

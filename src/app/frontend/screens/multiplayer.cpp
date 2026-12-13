#include "screens.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <array>
#include <utility>

namespace mcr::app::frontend::screens {

// Chat controls 0x579, 0x4E6 and 0x4EF..0x4F4 of a network game. No chat is
// modelled: the five lines and the field stay empty.
void chat_panel(Canvas &canvas, const FrontendComposeAssets &assets, Rect box, int line_x,
                int edit_y) {
    canvas.tint(box);
    canvas.frame(assets.widgets, box);
    for (int line = 0; line < 5; ++line)
        canvas.fill({line_x, edit_y - 90 + 18 * line, 516, 16}, black);
    canvas.strip(assets.text_field, {line_x, edit_y, 515, 25});
}

void compose_network_sessions(Canvas &canvas, const FrontendComposeAssets &assets) {
    // Template 0x80.
    canvas.label(*assets.font, "Sessions:", {61, 120, 125, 19});
    canvas.fill({62, 150, 299, 210}, black);
    canvas.frame(assets.widgets, {61, 149, 301, 212});
}

void compose_network_lobby(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state) {
    // Template 0x82 with the host alone. Unused emblem frames are black.
    canvas.label(*assets.font, "Network", {354, 9, 256, 26});
    canvas.label(small(assets), driver_name(state), {75, 104, 96, 18});
    player_emblem(canvas, assets, state, 0U, 239, 90);
    // Template rectangles 0x43A..0x440, as far as the art leaves them open.
    for (const auto &[x, y] :
         {std::pair{173, 125}, std::pair{239, 159}, std::pair{173, 194}, std::pair{564, 90},
          std::pair{498, 125}, std::pair{564, 159}, std::pair{498, 194}})
        canvas.fill({x, y, 60, 44}, black);
    chat_panel(canvas, assets, {42, 259, 555, 138}, 62, 362);
}

// Templates 0x85 and 0x8A, centred (472x382 at 84,49). The 16x16 player
// emblems are not drawn; their source art is not identified.
void compose_network_panel(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    constexpr Rect panel{84, 49, 472, 382};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    int y = 65;
    for (const auto &row : state.network_panel.rows) {
        canvas.fill({231, y, 173, 17}, black);
        canvas.centered_text(font, row.name, {231, y, 172, 16}, white);
        canvas.fill({425, y, 105, 17}, black);
        canvas.centered_text(font, row.status, {425, y, 104, 16}, white);
        y += 25;
    }
    for (int line = 0; line < 5; ++line) canvas.fill({116, 266 + 20 * line, 408, 15}, black);
    canvas.strip(assets.text_field, {116, 364, 407, 25});
}

void compose_multiplayer(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    // Template 0x67.
    if (!assets.panel_arriving) {
        canvas.label(font, "Local Players:", {7, 86, 147, 18});
        canvas.label(font, "Network Connection:", {7, 275, 151, 18});
    }
    std::array<std::pair<int, std::string_view>, 5U> boxes{};
    for (std::size_t player = 0U; player < state.player_combos.size(); ++player)
        boxes[player] = {multiplayer_combo_y(player),
                         slot_name(state, state.player_combos[player], "<No Player>")};
    boxes[4] = {300, state.network_tcp_ip ? "TCP/IP" : "No network"};
    for (std::size_t i = 0U; i < boxes.size(); ++i) {
        const auto &[y, value] = boxes[i];
        // Combo values do not travel with a sliding panel (observed).
        text_field(canvas, assets, assets.panel_arriving ? std::string_view() : value,
                   {7, y, 149, 25});
        const bool open = i == 4U ? state.network_combo_open : state.open_player_combo == i;
        if (assets.combo_arrow.size() >= 196U)
            // The second frame marks the open combo.
            canvas.blit_keyed(assets.combo_arrow.subspan(open ? 196U : 0U, 196U), 14, 14, 12,
                              y + 5);
    }
}

void compose_split_screen(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state) {
    const auto &font = *assets.font;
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
        canvas.label(font, slot_name(state, frontend_player_slot(state, player), "Player"),
                     {64, name_y[player], 96, 18});
        player_emblem(canvas, assets, state, player, x, y);
    }
}

} // namespace mcr::app::frontend::screens

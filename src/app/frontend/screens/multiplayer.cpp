#include "../network_layout.hpp"
#include "screens.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <array>
#include <utility>

namespace mcr::app::frontend::screens {

namespace {
void caption(Canvas &canvas, const formats::SystemFont &font, std::string_view text, Rect area,
             std::uint16_t colour = white) {
    while (!text.empty() && Canvas::text_width(font, text) > area.width)
        text.remove_suffix(1);
    canvas.centered_text(font, text, area, colour);
}
} // namespace

void compose_chat(Canvas &canvas, const FrontendComposeAssets &assets,
                  const FrontendNavigationState &state) {
    const auto [outer, edit] = frontend::chat_panel(state.screen);
    if (!edit.width)
        return;
    if (outer.width) {
        canvas.tint(outer);
        canvas.frame(assets.widgets, outer);
    }
    const auto &messages = state.lan.chat;
    for (int i = 0; i < 5; ++i) {
        const Rect line{edit.x, outer.width ? edit.y - 90 + i * 18 : 266 + i * 20, edit.width + 1,
                        outer.width ? 16 : 15};
        canvas.fill(line, black);
        const auto index = static_cast<int>(messages.size()) - 5 + i;
        if (index >= 0)
            caption(canvas, small(assets), messages[static_cast<std::size_t>(index)], line);
    }
    text_field(canvas, assets, state.lan.edit + (state.lan.typing ? "|" : ""), edit);
}

void compose_network_sessions(Canvas &canvas, const FrontendComposeAssets &assets,
                              const FrontendNavigationState &state) {
    canvas.label(*assets.font, "Sessions:", {61, 120, 125, 19});
    canvas.fill({62, 150, 299, 210}, black);
    canvas.frame(assets.widgets, {61, 149, 301, 212});
    const auto &lan = state.lan;
    if (!lan.live)
        return;
    caption(canvas, small(assets), lan.interface, {142, 120, 284, 19});
    std::string_view info = lan.connecting ? "Connecting..." : std::string_view(lan.error);
    const int h = frontend::listing_height(lan.games.size());
    int y = 154;
    for (const auto &g : lan.games) {
        if (g.generation == lan.selected) {
            canvas.fill({66, y, 291, h}, 0xa800U);
            if (info.empty())
                info = g.detail;
        }
        canvas.text(h == 17 ? *assets.font : small(assets), g.name, 73, y + (h == 17 ? 1 : 0),
                    g.available ? white : 0xbdf7U);
        y += h;
    }
    if (info.empty() && lan.games.empty())
        info = "Searching for games...";
    caption(canvas, small(assets), info, {12, 363, 420, 18});
}

void compose_network_lobby(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state) {
    canvas.label(*assets.font, "Network", {354, 9, 256, 26});
    for (int i = 0; i < 8; ++i) {
        const auto [emblem, kick, name] = frontend::lobby_row(i);
        if (static_cast<std::size_t>(i) < state.network_panel.rows.size()) {
            const auto &row = state.network_panel.rows[static_cast<std::size_t>(i)];
            canvas.fill(name, black);
            caption(canvas, small(assets), row.name, name,
                    !state.network_panel.client && row.status == "Chatting" ? 0xf800U : white);
            canvas.blit(assets.emblems[frontend_emblem_art_index(row.emblem)], 62, 44, emblem.x,
                        emblem.y);
        } else if (!state.lan.live && i == 0) {
            canvas.label(small(assets), driver_name(state), {75, 104, 96, 18});
            player_emblem(canvas, assets, state, 0U, emblem.x, emblem.y);
        } else
            canvas.fill(emblem, black);
    }
}

// Templates 0x85 and 0x8A. Use the rating bank for small emblems.
void compose_network_panel(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    constexpr Rect panel{84, 49, 472, 382};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    int y = 65;
    for (const auto &row : state.network_panel.rows) {
        canvas.fill({231, y, 173, 17}, black);
        caption(canvas, font, row.name, {231, y, 172, 16});
        canvas.fill({425, y, 105, 17}, black);
        caption(canvas, font, row.status, {425, y, 104, 16});
        if (state.lan.live && row.emblem < assets.rating_emblems.size()) {
            const auto icon = assets.rating_emblems[row.emblem];
            if (icon.size() == 256)
                canvas.blit(icon, 16, 16, 197, y);
        }
        y += 25;
    }
    if (state.lan.live) {
        for (; y < 265; y += 25) {
            canvas.fill({231, y, 173, 17}, black);
            canvas.fill({425, y, 105, 17}, black);
        }
    } else
        compose_chat(canvas, assets, state);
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

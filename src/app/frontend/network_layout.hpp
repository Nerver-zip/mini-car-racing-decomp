#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/render/frontend_canvas.hpp"

namespace mcr::app::frontend {

struct LobbyRow {
    render::FrontendRect emblem;
    render::FrontendRect kick;
    render::FrontendRect name;
};

constexpr LobbyRow lobby_row(int i) {
    const auto x = i < 4 ? 0 : 325;
    const int row = i % 4;
    const int y = (69 * row + 1) / 2;
    return {{x + (i % 2 ? 173 : 239), 90 + y, 60, 44},
            {x + 7, 98 + 34 * row, 57, 31},
            {x + 71, 104 + 34 * row, 96, 18}};
}

constexpr int listing_height(std::size_t count) { return count > 12 ? 12 : 17; }

struct ChatPanel {
    render::FrontendRect outer;
    render::FrontendRect edit;
};

constexpr ChatPanel chat_panel(FrontendScreen screen) {
    using S = FrontendScreen;
    switch (screen) {
    case S::network_lobby:
        return {{42, 259, 555, 138}, {62, 362, 515, 25}};
    case S::championship_options:
        return {{40, 335, 555, 140}, {60, 440, 515, 25}};
    case S::versus_options:
        return {{40, 337, 555, 138}, {60, 442, 515, 25}};
    case S::fun_options:
        return {{43, 337, 555, 138}, {63, 440, 515, 25}};
    case S::championship_menu:
        return {{43, 272, 555, 138}, {63, 375, 515, 25}};
    case S::course_selector:
        return {{43, 287, 555, 138}, {63, 389, 515, 25}};
    case S::network_race_panel:
    case S::network_status_panel:
        return {{}, {116, 364, 407, 25}};
    default:
        return {};
    }
}
} // namespace mcr::app::frontend

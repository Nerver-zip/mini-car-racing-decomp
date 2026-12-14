#include "mcr/app/championship_viewports.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mcr::app;

void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
} // namespace

int main() {
    ChampionshipLocalInputMap two{};
    two[0] = {2, 0};
    two[1] = {5, 1};
    const auto split = championship_viewports(two);
    check(split && split->count == 2U, "two active local views");
    check(split->players[0].race_row == 2U && split->players[1].race_row == 5U,
          "viewports retain nonzero race rows");
    check(split->players[0].target.y == 20 && split->players[0].target.status_y == 0 &&
              split->players[1].target.status_y == 460 && split->players[1].target.y == 240 &&
              split->players[0].target.world_height == 220 &&
              split->players[1].target.status_height == 20,
          "observed two-player viewport and status bands");
    check(split->players[1].target.last(),
          "later viewport preserves the previous viewport");
    std::array<bool, 8U> active_rows{};
    active_rows[5U] = true;
    check(championship_local_race_row(two, active_rows.size(), active_rows) == 5U,
          "active nonzero local participant is preferred");
    active_rows.fill(false);
    check(championship_local_race_row(two, active_rows.size(), active_rows) == 2U,
          "eliminated local view retains its first assigned row");

    ChampionshipLocalInputMap after_elimination{};
    after_elimination[0] = {6, 3};
    const auto one_left = championship_viewports(after_elimination);
    check(one_left && one_left->count == 1U && one_left->players[0].race_row == 6U,
          "remaining local player keeps its participant row");
    check(one_left->players[0].target.world_height == 460 &&
              one_left->players[0].target.y == 0 && one_left->players[0].target.status_y == 460,
          "a nonzero remaining row receives a full-height view");

    ChampionshipLocalInputMap four{};
    four[0] = {1, 0};
    four[1] = {3, 1};
    four[2] = {5, 2};
    const auto three = championship_viewports(four);
    check(three && three->count == 3U, "three active cameras on a four-rectangle grid");
    four[3] = {7, 3};
    const auto grid = championship_viewports(four);
    check(grid && grid->count == 4U, "four active cameras");
    for (const auto *views : {&*three, &*grid}) {
        for (std::size_t i = 0; i < views->count; ++i) {
            const auto &view = views->players[i].target;
            check(view.width == 320 && view.world_height == 220 &&
                  view.x == (i % 2 ? 320 : 0) && view.y == (i < 2 ? 20 : 240) &&
                  view.status_y == (i < 2 ? 0 : 460) && view.index == i &&
                  view.last() == (i + 1 == views->count),
                  "shared three/four-player rectangles and outer status strips");
        }
    }
    check(grid->players[3].race_row == 7U && grid->players[3].target.x == 320 &&
              grid->players[3].target.y == 240,
          "four-player views keep local ownership order");

    std::vector<std::uint16_t> raster(640 * 480);
    std::vector<std::uint16_t> screen;
    for (const auto *views : {&*split, &*grid, &*three}) {
        for (std::size_t i = 0; i < views->count; ++i) {
            for (std::size_t j = 0; j < raster.size(); ++j)
                raster[j] = static_cast<std::uint16_t>(1000 * i + j % 640 + j / 640);
            const auto &view = views->players[i].target;
            mcr::render::compose_race_view(screen, raster, view);
            screen.at(view.status_y * 640 + view.x) = 42;
        }
        for (std::size_t i = 0; i < views->count; ++i) {
            const auto &view = views->players[i].target;
            check(screen.at(view.status_y * 640 + view.x) == 42, "previous HUD retained");
            for (int y = 0; y < 220; ++y)
                for (int x = 0; x < view.width; ++x)
                    check(screen.at((view.y + y) * 640 + view.x + x) ==
                              1000 * i + (640 - view.width) / 2 + x + y,
                          "world crop preserves pixel scale");
        }
    }
    check(screen[360 * 640 + 480] == 0 && screen.back() == 0, "unused quadrant cleared");

    four[3].race_row = 5;
    check(!championship_viewports(four), "duplicate race rows are rejected");
    std::cout << "Championship viewport mapping passed\n";
}

#include "navigation.hpp"

#include "mcr/app/stats_view.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

// The statistics only change `state.stats`: looking at a driver, a car or a
// course chooses nothing for the next race.
namespace mcr::app::frontend {
namespace {

constexpr int offset(FrontendAction action, FrontendAction first) noexcept {
    return static_cast<int>(action) - static_cast<int>(first);
}

// Moves the list as little as possible to show the chosen row.
void keep_visible(FrontendStats &view, const std::vector<std::uint8_t> &rows) {
    const auto chosen = static_cast<int>(
        std::find(rows.begin(), rows.end(), stats_row_chosen(view)) - rows.begin());
    constexpr int shown = static_cast<int>(stats_list_rows);
    const int last = std::max(0, static_cast<int>(rows.size()) - shown);
    view.top = static_cast<std::uint8_t>(
        std::clamp(std::clamp<int>(view.top, chosen - shown + 1, std::max(0, chosen)), 0, last));
}

void choose(FrontendStats &view, const std::vector<std::uint8_t> &rows, std::size_t row) {
    auto &chosen = view.page == StatsPage::vehicles ? view.vehicle
                   : view.page == StatsPage::arenas ? view.arena
                                                    : view.course;
    chosen = rows[row];
    keep_visible(view, rows);
}

} // namespace

FrontendTransitionResult Navigation::stats_drivers() {
    const int row = action == FrontendAction::select_existing_driver
                        ? 0
                        : offset(action, FrontendAction::select_empty_driver_1) + 1;
    if (row >= 0 && row < static_cast<int>(state.driver_names.size())) {
        state.stats.driver = static_cast<std::uint8_t>(row);
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::stats_open) {
        if (state.stats.driver >= state.driver_names.size() ||
            state.driver_names[state.stats.driver].empty())
            return result(FrontendTransitionStatus::ignored);
        state.screen = FrontendScreen::stats;
        state.stats.take_over = false;
        // The lists begin with what this driver likes best.
        if (const auto *history = stats_shown(state.stats)) {
            const auto &stats = history->stats;
            state.stats.vehicle = static_cast<std::uint8_t>(favorite_vehicle(stats).value_or(0));
            state.stats.course = static_cast<std::uint8_t>(favorite_course(stats).value_or(0));
            state.stats.arena = static_cast<std::uint8_t>(favorite_arena(stats).value_or(0));
        }
        state.stats.league = state.stats.top = 0;
        keep_visible(state.stats, stats_rows(state.stats));
        return changed();
    }
    if (action == FrontendAction::close_panel) {
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::stats() {
    auto &view = state.stats;
    const auto updated = [this] { return result(FrontendTransitionStatus::selection_updated); };
    if (view.take_over) {
        if (action != FrontendAction::stats_take_over_yes &&
            action != FrontendAction::stats_take_over_no)
            return result(FrontendTransitionStatus::ignored);
        view.take_over = false; // the statistics follow the answer, see StatsKeeper
        return updated();
    }
    if (action == FrontendAction::stats_take_over) {
        if (!stats_to_take_over(state, view.driver))
            return result(FrontendTransitionStatus::ignored);
        view.take_over = true;
        return updated();
    }
    if (action == FrontendAction::close_panel) {
        state.screen = FrontendScreen::stats_drivers;
        return changed();
    }
    const int page = offset(action, FrontendAction::stats_page_1);
    if (page >= 0 && page < static_cast<int>(StatsPage::count)) {
        view.page = static_cast<StatsPage>(page);
        view.top = 0;
        keep_visible(view, stats_rows(view));
        return updated();
    }
    if (action == FrontendAction::stats_sort || action == FrontendAction::stats_league) {
        if (view.page != StatsPage::tracks) return result(FrontendTransitionStatus::ignored);
        if (action == FrontendAction::stats_sort)
            view.sort = static_cast<StatsSort>((static_cast<int>(view.sort) + 1) %
                                               static_cast<int>(StatsSort::count));
        else
            view.league = static_cast<std::uint8_t>((view.league + 1U) % 9U);
        // The first one of the new list, with the list at its beginning.
        view.top = 0;
        choose(view, stats_rows(view), 0);
        return updated();
    }
    const auto rows = stats_rows(view);
    const auto chosen = static_cast<int>(
        std::find(rows.begin(), rows.end(), stats_row_chosen(view)) - rows.begin());
    const int row = action == FrontendAction::stats_previous ? chosen - 1
                    : action == FrontendAction::stats_next
                        ? chosen + 1
                        : view.top + offset(action, FrontendAction::stats_row_1);
    const bool on_list = action == FrontendAction::stats_previous ||
                         action == FrontendAction::stats_next ||
                         (action >= FrontendAction::stats_row_1 &&
                          offset(action, FrontendAction::stats_row_1) <
                              static_cast<int>(stats_list_rows));
    if (!on_list) return result(FrontendTransitionStatus::not_modelled);
    if (row < 0 || row >= static_cast<int>(rows.size()))
        return result(FrontendTransitionStatus::ignored);
    choose(view, rows, static_cast<std::size_t>(row));
    return updated();
}

} // namespace mcr::app::frontend

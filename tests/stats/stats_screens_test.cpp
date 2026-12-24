// The statistics screens without a window: how numbers are written, that every
// control can be reached with keys, and that looking changes nothing else.
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/stats_view.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using A = FrontendAction;
using S = FrontendScreen;

#define CHECK(condition) \
    do { \
        if (!(condition)) \
            throw std::runtime_error(std::to_string(__LINE__) + ": " #condition); \
    } while (false)

void texts() {
    CHECK(stat_number(0) == "0" && stat_number(999) == "999" && stat_number(1000) == "1 000");
    CHECK(stat_number(9999999) == "9 999 999" && stat_number(12345678) == "12.3 M");
    CHECK(stat_number(stat_limit).size() <= 9 && stat_money(stat_limit).size() <= 11);
    CHECK(stat_percent(0, 0) == "-" && stat_percent(1, 3) == "33%" && stat_percent(3, 3) == "100%");
    CHECK(stat_percent(stat_limit, stat_limit) == "100%");
    CHECK(stat_average(0, 0) == "-" && stat_average(7, 2) == "3.5");
    CHECK(stat_ratio(0, 0) == "-" && stat_ratio(3, 0) == "3.00" && stat_ratio(1, 3) == "0.33");
    CHECK(stat_ratio(stat_limit, 1).size() <= 9);
    CHECK(stat_duration(0) == "0 s" && stat_duration(120 * 59) == "59 s" &&
          stat_duration(120 * 61) == "1 min 1 s" && stat_duration(120 * 3600 * 2) == "2 h 0 min");
    CHECK(stat_distance(0) == "0 u" && stat_distance(12345) == "12.3 u" &&
          stat_distance(12345678) == "12 345 u" && stat_distance(stat_limit).size() <= 12);
    CHECK(stat_speed(2394) == "2.39 u/s" && stat_speed(0) == "0.00 u/s" &&
          stat_speed(stat_limit).size() <= 12);
    CHECK(stat_clock(0) == "--:--:--" && stat_clock(stat_limit).size() == 8 && stat_date(0) == "-" && stat_date(1'798'113'600).size() == 10);
    CHECK(stat_course_name(0) == "League A 1" && stat_course_name(34) == "League G 5" &&
          stat_course_name(39) == "Moon 5" && stat_course_short(6) == "B 2");
    CHECK(stat_arena_name(10) == "Fun track 11" && stat_vehicle_name(200) == "Not known");
    // The original's small font draws a capital U without its right side.
    for (const auto &mode : stat_modes) CHECK(mode.name.find('U') == std::string_view::npos);
    // Nothing of the original font's comma, which looks like its point.
    DriverHistory full;
    for (const auto &field : stat_total_fields) full.stats.totals.*field.value = stat_limit;
    for (auto &row : full.stats.modes)
        for (const auto &field : stat_activity_fields) row.*field.value = stat_limit;
    for (auto &row : full.stats.vehicles)
        for (const auto &field : stat_activity_fields) row.*field.value = stat_limit;
    for (const auto &history : {DriverHistory{}, full}) {
        const auto facts = stats_facts(history);
        CHECK(!facts.empty());
        for (const auto &fact : facts) {
            CHECK(!fact.empty() && fact.size() < 82); // one line of the screen
            CHECK(fact.find(',') == std::string::npos);
        }
    }
}

FrontendNavigationState at(StatsPage page) {
    FrontendNavigationState state;
    state.driver_names = {"Alpha", "Bravo"};
    state.stats.enabled = true;
    DriverHistory history{std::string(32, 'a'), 5, {}};
    history.stats.courses[3].started = 4;
    history.stats.courses[3].wins = 1;
    history.stats.courses[17].started = 9;
    history.stats.courses[17].last_played = 100;
    history.stats.courses[17].drive_ticks = 50;
    history.stats.courses[36].last_played = 200;
    history.stats.vehicles[6].drive_ticks = 70;
    history.stats.arenas[4].drive_ticks = 60;
    history.stats.offer({9, 0, StatMode::tour, 1, 1500, 7, false});
    history.stats.offer({9, 0, StatMode::time_trial, 2, 1400, 7, false});
    history.stats.offer({30, 0, StatMode::tour, 1, 1450, 7, false});
    state.stats.drivers[0] = std::make_shared<const DriverHistory>(history);
    history.id = std::string(32, 'c');
    state.stats.unclaimed = std::make_shared<const std::vector<StatUnclaimed>>(
        std::vector<StatUnclaimed>{{"Alpha", std::make_shared<const DriverHistory>(history)}});
    state.stats.drivers[1] = std::make_shared<const DriverHistory>(DriverHistory{std::string(32, 'b'), 6, {}});
    state.screen = S::main_menu;
    CHECK(apply_frontend_action(state, A::open_statistics).to == S::stats_drivers);
    CHECK(apply_frontend_action(state, A::stats_open).to == S::stats);
    CHECK(state.stats.vehicle == 6 && state.stats.course == 17 && state.stats.arena == 4);
    (void)apply_frontend_action(
        state, static_cast<A>(static_cast<int>(A::stats_page_1) + static_cast<int>(page)));
    CHECK(state.stats.page == page);
    return state;
}

void entry() {
    FrontendNavigationState state;
    state.driver_names[0] = "Alpha";
    state.screen = S::main_menu;
    const auto shown = [&] {
        const auto controls = frontend_controls(state);
        return std::ranges::any_of(controls, [](const auto &c) { return c.action == A::open_statistics; });
    };
    CHECK(!shown());
    CHECK(apply_frontend_action(state, A::open_statistics).status != FrontendTransitionStatus::transitioned);
    state.stats.enabled = true;
    CHECK(shown());
    // Nobody to show anything of.
    state.driver_names[0].clear();
    CHECK(apply_frontend_action(state, A::open_statistics).to == S::stats_drivers);
    CHECK(apply_frontend_action(state, A::stats_open).status == FrontendTransitionStatus::ignored);
    CHECK(apply_frontend_action(state, A::close_panel).to == S::main_menu);
}

void lists() {
    auto state = at(StatsPage::tracks);
    auto &view = state.stats;
    CHECK(stats_rows(view).size() == stat_course_count && stats_rows(view).front() == 0);
    const auto first = [&](StatsSort sort) {
        view.sort = sort;
        return stats_rows(view).front();
    };
    CHECK(first(StatsSort::races) == 17 && first(StatsSort::wins) == 3 &&
          first(StatsSort::best_lap) == 9 && first(StatsSort::last_race) == 36);
    // Nothing disappears when the order changes.
    for (int sort = 0; sort < static_cast<int>(StatsSort::count); ++sort) {
        view.sort = static_cast<StatsSort>(sort);
        const auto rows = stats_rows(view);
        CHECK(std::set(rows.begin(), rows.end()).size() == stat_course_count);
    }
    view.sort = StatsSort::catalog;
    for (int league = 0; league < 9; ++league) {
        CHECK(view.league == league);
        const auto rows = stats_rows(view);
        CHECK(rows.size() == (league == 0 ? stat_course_count : 5U));
        if (league > 0) CHECK(rows.front() == (league - 1) * 5 && view.course == rows.front());
        (void)apply_frontend_action(state, A::stats_league);
    }
    CHECK(view.league == 0 && view.course == 0 && view.top == 0);
    // The chosen course is always one of those on the screen.
    for (std::size_t i = 1; i < stat_course_count; ++i) {
        (void)apply_frontend_action(state, A::stats_next);
        CHECK(view.course == i && view.top <= i && i < view.top + stats_list_rows);
    }
    CHECK(apply_frontend_action(state, A::stats_next).status == FrontendTransitionStatus::ignored);
    CHECK(view.top == stat_course_count - stats_list_rows);
    (void)apply_frontend_action(state, A::stats_row_1);
    CHECK(view.course == stat_course_count - stats_list_rows);
    // The list of another page is shorter.
    (void)apply_frontend_action(state, static_cast<A>(static_cast<int>(A::stats_page_1) + 6));
    CHECK(view.page == StatsPage::arenas && view.top == 0 && stats_rows(view).size() == stat_arena_count);
    CHECK(apply_frontend_action(state, A::stats_row_18).status == FrontendTransitionStatus::ignored);
}

// From the first control every other one is found with the keys, on every page.
void keys() {
    for (int page = 0; page < static_cast<int>(StatsPage::count); ++page) {
        const auto start = at(static_cast<StatsPage>(page));
        const auto controls = frontend_controls(start);
        std::set<A> seen;
        struct Place {
            FrontendNavigationState state;
            int focus;
        };
        std::set<std::vector<int>> known;
        const auto key_of = [](const Place &p) {
            return std::vector<int>{p.focus, static_cast<int>(p.state.stats.page), p.state.stats.course,
                                    p.state.stats.vehicle, p.state.stats.arena};
        };
        std::vector<Place> open{{start, frontend_default_focus(start, controls)}};
        while (!open.empty()) {
            auto place = std::move(open.back());
            open.pop_back();
            if (!known.insert(key_of(place)).second) continue;
            const auto here = frontend_controls(place.state);
            CHECK(place.focus >= 0 && place.focus < static_cast<int>(here.size()));
            if (static_cast<int>(place.state.stats.page) == page)
                seen.insert(here[static_cast<std::size_t>(place.focus)].action);
            else continue;
            for (const auto key : {FrontendKey::left, FrontendKey::right, FrontendKey::up, FrontendKey::down}) {
                auto next = place;
                const auto step = step_frontend_stats(place.state, here, place.focus, key);
                next.focus = step.focused;
                if (step.action) (void)apply_frontend_action(next.state, *step.action);
                open.push_back(std::move(next));
            }
        }
        for (const auto &control : controls) {
            const bool row = control.action >= A::stats_row_1 && control.action <= A::stats_row_18;
            const bool other = control.action >= A::stats_page_1 && control.action <= A::stats_page_8;
            // Back is above the first page and below the last. Every step on
            // the way there opens another page.
            const bool back = control.action == A::close_panel && page > 0 &&
                              page + 1 < static_cast<int>(StatsPage::count);
            if (!row && !other && !back && !seen.contains(control.action))
                throw std::runtime_error("page " + std::to_string(page) + ": no way to " + control.label);
        }
    }
}

// Looking at statistics chooses nothing for the next race.
void nothing_else() {
    for (int page = 0; page < static_cast<int>(StatsPage::count); ++page) {
        auto state = at(static_cast<StatsPage>(page));
        state.selected_driver_slot = 1;
        state.loadout.model = 3;
        state.selected_course = 21;
        for (const auto &control : frontend_controls(state)) {
            const auto result = apply_frontend_action(state, control.action);
            CHECK(result.effect == FrontendEffect::none);
            CHECK(state.selected_driver_slot == 1 && state.loadout.model == 3 && state.selected_course == 21);
            if (state.stats.take_over) (void)apply_frontend_action(state, A::stats_take_over_no);
            if (state.screen == S::stats_drivers) (void)apply_frontend_action(state, A::stats_open);
            CHECK(state.screen == S::stats);
        }
    }
}

} // namespace

int main() {
    try {
        texts();
        entry();
        lists();
        keys();
        nothing_else();
    } catch (const std::exception &error) {
        std::cerr << "stats screens: " << error.what() << '\n';
        return 1;
    }
    std::cout << "stats screens: passed\n";
}

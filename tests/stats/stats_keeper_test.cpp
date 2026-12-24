// The statistics of whole campaigns, driven through the menus and RaceSession
// as the game does. Finishing orders are prepared; the cars are not simulated.
#include "mcr/app/stats_keeper.hpp"

#include "mcr/app/championship_tour_store.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/stats_view.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace mcr::app;
using namespace mcr::simulation;
using A = FrontendAction;
using S = FrontendScreen;

#define CHECK(condition) \
    do { \
        if (!(condition)) \
            throw std::runtime_error(std::to_string(__LINE__) + ": " #condition); \
    } while (false)

struct Folder {
    fs::path path = fs::temp_directory_path() / ("mcr-stats-keeper-" + new_stats_id());
    Folder() { fs::create_directories(path); }
    ~Folder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    [[nodiscard]] fs::path profile() const { return path / "AsphaltDuell.ini"; }
};

struct Game {
    FrontendNavigationState state;
    RaceSession races;
    StatsKeeper stats;
    mcr::formats::AsphaltDuellSaveFile file = mcr::formats::AsphaltDuellSaveFile::defaults(0U);
    std::uint32_t seed{10000};
    fs::path path;

    // With names it is another profile in the same place, otherwise the one
    // that the last game saved.
    explicit Game(const Folder &folder, std::vector<std::string> names = {}, bool collect = true)
        : stats(folder.profile(), collect), path(folder.profile()) {
        if (const auto saved = names.empty() ? read_frontend_profile(path) : std::nullopt) {
            file = *saved;
            load_frontend_profile(file, state);
        } else {
            if (names.empty()) names = {"Alpha", "Bravo"};
            for (std::size_t i = 0; i < names.size(); ++i) state.driver_names[i] = names[i];
        }
        state.tour_enabled = true;
        state.tour_places = std::make_shared<const TourPlaces>();
        state.stats.enabled = true;
        state.screen = S::main_menu;
        CHECK(stats.open(state, bytes()));
    }
    std::span<const std::byte> bytes() {
        store_frontend_profile(state, file);
        return file.bytes();
    }
    void save() {
        stats.save(state, bytes());
        CHECK(write_frontend_profile(path, file));
    }
    void close() {
        stats.close(state, bytes());
        CHECK(write_frontend_profile(path, file));
    }
    // What Menu::activate_control does with an action.
    FrontendTransitionResult act(A action) {
        const auto before = StatsKeeper::before(state);
        const auto transition = apply_frontend_action(state, action);
        if (transition.effect == FrontendEffect::begin_tour) races.begin_tour(state, seed);
        if (transition.effect == FrontendEffect::resume_tour) races.resume_tour(seed);
        if ((transition.from == S::championship_options && transition.to == S::vehicle_selector) ||
            (transition.from == S::single_player_setup && transition.to == S::championship_menu))
            races.begin_championship(state, seed);
        stats.acted(state, races, before, action);
        return transition;
    }
    void begin(A kind) {
        state.screen = S::main_menu;
        (void)act(A::open_single_player);
        (void)act(A::confirm_selected_driver);
        (void)act(kind);
        (void)act(A::confirm_single_player_setup);
        if (state.screen == S::savegame_lost_confirmation) (void)act(A::confirm_prompt_yes);
        (void)act(A::select_championship_easy);
        (void)act(A::confirm_championship_options);
        CHECK(state.screen == S::vehicle_selector);
        (void)act(A::buy_selected_vehicle);
    }
    // What play_race does, with a prepared result.
    void drive(std::size_t place, unsigned pickups = 2, RaceExit exit = RaceExit::finished) {
        if (state.screen == S::tour_map) (void)act(A::tour_continue);
        CHECK(act(A::start_championship).effect == FrontendEffect::launch_championship);
        auto race = races.prepare(state);
        auto watch = make_race_stats(race, state.selected_driver_slot);
        CHECK(watch && watch->seats().size() == 1);
        auto &game = *race.record.championship;
        std::array<bool, 8> cpu{false, true, true, true, true, true, true, true};
        VersusResults results(cpu);
        results.record_destruction(3, 0);
        std::vector<std::size_t> order{1, 2, 3, 4, 5, 6, 7};
        order.insert(order.begin() + static_cast<std::ptrdiff_t>(place - 1), 0);
        for (std::size_t i = 0; i < order.size(); ++i) {
            game.starts.slots[order[i]] = i;
            race.record.circuit_finish.push_back(
                {order[i],
                 results.award({order[i], i, cpu[order[i]]}, order[i] == 0 ? pickups : 0), "CPU"});
        }
        ++game.objects_rng;
        const auto pay = stat_pay(race, watch->seats(), exit, state.championship_credits);
        (void)races.complete(state, std::move(race), exit);
        auto taken = watch->finish();
        stats.raced(state, std::move(taken), pay, state.post_race);
        if (exit != RaceExit::finished) return;
        (void)act(A::championship_results_ok);
        if (state.screen == S::overall_rating) (void)act(A::overall_rating_ok);
        if (state.screen == S::not_qualified) (void)act(A::not_qualified_ok);
        if (state.screen == S::new_league) (void)act(A::new_league_ok);
    }
    [[nodiscard]] const DriverStats &of(std::size_t slot = 0) const {
        return state.stats.drivers.at(slot)->stats;
    }
    [[nodiscard]] const StatLedger &pending(StatCampaign campaign) const {
        return of().pending[static_cast<std::size_t>(campaign)];
    }
    [[nodiscard]] const StatSeasons &season(StatCampaign campaign) const {
        return of().seasons[static_cast<std::size_t>(campaign)];
    }
};
constexpr auto tour = StatCampaign::tour, championship = StatCampaign::championship;

void league(Game &game, std::size_t place) {
    for (int race = 0; race < 10; ++race) game.drive(place);
}

// The money of a league counts when the league is passed, and the player's
// purse always is what the statistics say.
void campaign_money(A kind, StatCampaign campaign) {
    Folder folder;
    Game game(folder);
    game.begin(kind);
    const auto car = game.state.loadout.model;
    CHECK(game.season(campaign).started == 1);
    CHECK(game.pending(campaign).bought[car] == 1 && game.pending(campaign).sold == decltype(StatLedger::sold){});
    CHECK(game.pending(campaign).vehicles ==
          static_cast<StatValue>(frontend_vehicle_prices[car]));
    const auto start = static_cast<StatValue>(game.state.championship_credits) + game.pending(campaign).spent();
    const auto purse = [&] {
        const auto &stats = game.of();
        return start + stats.settled.earned() - stats.settled.spent() +
               game.pending(campaign).earned() - game.pending(campaign).spent();
    };
    for (int race = 0; race < 9; ++race) {
        game.drive(1);
        CHECK(game.of().settled == StatLedger{});
        CHECK(purse() == static_cast<StatValue>(game.state.championship_credits));
    }
    CHECK(game.pending(campaign).places > 0 && game.pending(campaign).kills > 0 &&
          game.pending(campaign).pickups > 0);
    game.drive(1);
    CHECK(game.season(campaign).qualified == 1 && game.season(campaign).failed == 0);
    CHECK(game.pending(campaign) == StatLedger{} && game.of().settled.bought[car] == 1);
    CHECK(purse() == static_cast<StatValue>(game.state.championship_credits));
    CHECK(game.of().totals.best_league == 1);
    CHECK(game.of().totals.highest_balance == static_cast<StatValue>(game.state.championship_credits));

    // Fail the second league again and again: nothing is earned with it.
    const auto settled = game.of().settled;
    for (StatValue attempt = 1; attempt <= 3; ++attempt) {
        const auto lost = game.of().lost.earned();
        league(game, 8);
        CHECK(game.season(campaign).failed == attempt && game.of().settled == settled);
        CHECK(game.pending(campaign) == StatLedger{} && game.of().lost.earned() > lost);
        if (campaign != tour) break; // the original ends with the first failure
        CHECK(purse() == static_cast<StatValue>(game.state.championship_credits));
    }
    CHECK(game.of().totals.best_league == 2 && game.of(1).empty());
}

void whole_tour() {
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_tour);
    for (int i = 0; i < 8; ++i) league(game, 1);
    CHECK(game.season(tour).started == 1 && game.season(tour).qualified == 8 && game.season(tour).won == 1);
    CHECK(game.of().totals.moon_titles == 1 && game.of().totals.best_league == 8);
    CHECK(game.pending(tour) == StatLedger{} && game.of().lost == StatLedger{});
    // An unranked race counts as a race and pays nothing.
    const auto money = game.of().settled;
    const auto seasons = game.of().seasons;
    const auto best = game.of().totals.best_reward;
    (void)game.act(A::tour_league_1);
    (void)game.act(A::tour_stage_1);
    game.drive(1, 60);
    CHECK(game.of().settled == money && game.of().seasons == seasons && game.of().totals.best_reward == best);
    CHECK(game.pending(tour) == StatLedger{});
}

// The Tour waits for the next start of the game, the Championship does not.
void restarts() {
    Folder folder;
    {
        Game game(folder);
        game.begin(A::select_new_tour);
        game.drive(1);
        game.save();
        game.close();
    }
    Game game(folder);
    CHECK(game.pending(tour).places > 0 && game.of().lost == StatLedger{});
    game.begin(A::select_new_championship);
    game.drive(1);
    CHECK(game.pending(championship).places > 0);
    game.save(); // between two races
    CHECK(game.pending(championship).places > 0);
    game.state.screen = S::main_menu;
    game.save();
    CHECK(game.pending(championship) == StatLedger{} && game.of().lost.places > 0);
    CHECK(game.pending(tour).places > 0);
    // Another Tour takes the place of the first.
    const auto waiting = game.pending(tour).places, lost = game.of().lost.places;
    game.begin(A::select_new_tour);
    CHECK(game.of().lost.places == lost + waiting && game.pending(tour).places == 0);
    CHECK(game.season(tour).started == 2 && game.pending(tour).vehicles > 0);
}

void cancelled() {
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_tour);
    // Leaving the race pays by the present place, as in the original.
    game.drive(3, 0, RaceExit::cancelled);
    CHECK(game.pending(tour).places > 0);
    const auto money = game.pending(tour);
    game.state.screen = S::tour_league;
    game.drive(3, 0, RaceExit::failed);
    CHECK(game.pending(tour) == money);
}

void purchases() {
    VehicleLoadout before, after;
    before.model = 0, after.model = 2;
    const auto price = frontend_vehicle_prices[2];
    auto money = stat_purchase(before, 90000, after, 90000 - price, true);
    CHECK(money.vehicles == static_cast<StatValue>(price) && money.sold_vehicles == 0 &&
          money.bought[2] == 1 && money.sold[0] == 0);
    money = stat_purchase(before, 90000, after, 90000 - price + 1200, true);
    CHECK(money.sold_vehicles == 1200 && money.sold[0] == 1 &&
          money.earned() + money.sales() + 90000 == money.spent() + static_cast<StatValue>(90000 - price + 1200));
    CHECK(stat_purchase(before, 10, before, 10, true) == StatLedger{});
    after = before;
    after.motor = static_cast<decltype(after.motor)>(before.motor + 1);
    CHECK(stat_purchase(before, 900, after, 400, false).upgrades == 500);
    CHECK(stat_purchase(before, 900, before, 800, false).equipment == 100);
    CHECK(stat_purchase(before, 900, before, 950, false).sold_equipment == 50);
}

// Drivers come and go in the menus.
void drivers() {
    Folder folder;
    Game game(folder);
    game.state.selected_driver_slot = 1;
    game.begin(A::select_new_tour);
    game.state.screen = S::main_menu;
    game.save();
    const auto bravo = game.state.stats.drivers[1]->id;
    CHECK(!game.of(1).empty() && game.of(0).empty());
    (void)game.act(A::open_drivers);
    (void)game.act(A::select_existing_driver);
    (void)game.act(A::open_driver_delete_confirmation);
    (void)game.act(A::confirm_driver_delete_yes);
    CHECK(game.state.driver_names[0] == "Bravo" && game.state.stats.drivers[0]->id == bravo);
    CHECK(!game.state.stats.drivers[1]);
    (void)game.act(A::open_new_driver);
    game.state.edited_driver_name = "Alpha";
    (void)game.act(A::save_driver_name);
    (void)game.act(A::confirm_driver_configuration);
    game.save();
    CHECK(game.state.stats.drivers[1] && game.of(1).empty());
    const auto alpha = game.state.stats.drivers[1]->id;
    game.close();
    Game next(folder);
    CHECK(next.state.driver_names[0] == "Bravo" && next.state.driver_names[1] == "Alpha");
    CHECK(next.state.stats.drivers[0]->id == bravo && next.state.stats.drivers[1]->id == alpha);

    // The last driver is deleted and made again without a save in between.
    (void)next.act(A::open_drivers);
    (void)next.act(A::select_existing_driver);
    (void)next.act(A::open_driver_delete_confirmation);
    (void)next.act(A::confirm_driver_delete_yes);
    (void)next.act(A::open_new_driver);
    next.state.edited_driver_name = "Bravo";
    (void)next.act(A::save_driver_name);
    (void)next.act(A::confirm_driver_configuration);
    next.save();
    CHECK(next.state.driver_names[1] == "Bravo" && next.of(1).empty() &&
          next.state.stats.drivers[1]->id != bravo);
}

// The old record table is read once, for names that say who it was.
void old_records() {
    Folder folder;
    const auto classic = [&](std::vector<std::string> names, std::size_t course, std::int32_t ticks,
                             const std::string &holder) {
        auto file = read_frontend_profile(folder.profile())
                        .value_or(mcr::formats::AsphaltDuellSaveFile::defaults(0U));
        FrontendNavigationState state;
        load_frontend_profile(file, state);
        for (std::size_t i = 0; i < names.size(); ++i) state.driver_names[i] = names[i];
        state.course_record_ticks[course] = ticks;
        state.course_record_drivers[course] = holder;
        store_frontend_profile(state, file);
        CHECK(write_frontend_profile(folder.profile(), file));
    };
    classic({"Alpha", "Twin", "Twin"}, 4, 1800, "Alpha");
    classic({}, 5, 1700, "Twin");
    classic({}, 6, 1600, "Somebody");
    {
        Game game(folder);
        CHECK(game.of(0).best(4, 1, true) && game.of(1).times.empty() && game.of(2).times.empty());
        for (const auto &time : game.of(0).times)
            CHECK(time.imported && time.date == 0 && time.vehicle == StatTime::unknown_vehicle &&
                  time.course == 4 && time.ticks == 1800);
        game.close();
    }
    classic({}, 7, 1500, "Alpha"); // maybe from another Alpha
    Game game(folder);
    CHECK(game.of(0).best(4, 1, true) && !game.of(0).best(7, 1, true));
}

void earlier_statistics() {
    Folder folder;
    std::string old;
    {
        Game game(folder);
        game.begin(A::select_new_tour);
        old = game.state.stats.drivers[0]->id;
        game.close();
    }
    // Classic knows nothing of the statistics. There, all drivers were
    // deleted and one with an old name was made.
    {
        Game other(folder, {"Zoe"});
        other.close();
    }
    Game game(folder, {"Alpha"});
    CHECK(game.of(0).empty() && stats_to_take_over(game.state, 0));
    CHECK(stats_to_take_over(game.state, 0)->history->id == old);
    (void)game.act(A::open_statistics);
    (void)game.act(A::stats_open);
    CHECK(game.state.screen == S::stats);
    (void)game.act(A::stats_take_over);
    (void)game.act(A::stats_take_over_no);
    game.save();
    CHECK(game.of(0).empty() && stats_to_take_over(game.state, 0));
    (void)game.act(A::stats_take_over);
    (void)game.act(A::stats_take_over_yes);
    game.save();
    CHECK(game.season(tour).started == 1 && !stats_to_take_over(game.state, 0));
}

void collecting() {
    Folder folder;
    Game game(folder, {"Alpha"}, false);
    game.begin(A::select_new_tour);
    game.drive(1);
    game.close();
    CHECK(game.of(0).empty() && !fs::exists(driver_stats_file(folder.profile())));

    const auto on = [](std::vector<std::string_view> environment) { return stats_collected(environment); };
    CHECK(on({}) && on({"PATH=/bin", "MCR_FRONTEND_STATE_LOG=x", "QA=1"}));
    CHECK(!on({"MCR_QA_VERSUS_SEED=1"}) && !on({"MCR_DEBUG_X="}) && !on({"MCR_LAN_INPUTS=f"}));
    CHECK(on({"MCR_QA_VERSUS_SEED=1", "MCR_QA_DRIVER_STATS=1"}) &&
          !on({"MCR_QA_DRIVER_STATS=0"}));
}

} // namespace

int main() {
    try {
        campaign_money(A::select_new_tour, tour);
        campaign_money(A::select_new_championship, championship);
        whole_tour();
        restarts();
        cancelled();
        purchases();
        drivers();
        old_records();
        earlier_statistics();
        collecting();
    } catch (const std::exception &error) {
        std::cerr << "stats keeper: " << error.what() << '\n';
        return 1;
    }
    std::cout << "stats keeper: passed\n";
}

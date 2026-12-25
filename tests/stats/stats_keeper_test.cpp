// The statistics of whole campaigns, driven through the menus and RaceSession
// as the game does. Finishing orders are prepared; the cars are not simulated.
#include "mcr/app/stats_keeper.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_tour.hpp"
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
        state.tour.enabled = true;
        state.tour.places = std::make_shared<const TourPlaces>();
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
    void drive(std::size_t place, unsigned pickups = 2, RaceExit exit = RaceExit::finished,
               bool through = false) {
        if (state.screen == S::tour_map) (void)act(A::tour_continue);
        const bool world = state.tour.session == TourSession::running;
        CHECK(act(world ? A::tour_start : A::start_championship).effect ==
              (world ? FrontendEffect::launch_tour : FrontendEffect::launch_championship));
        auto race = races.prepare(state);
        auto watch = make_race_stats(race, state.selected_driver_slot);
        CHECK(watch && watch->seats().size() == 1);
        CHECK(watch->race().mode == (!world ? StatMode::championship
                                     : race.world() == world_tour::WorldState::completed
                                         ? StatMode::tour_unranked
                                         : StatMode::tour));
        VersusGridState unused;
        std::uint32_t random{};
        auto &starts = world ? unused : race.record.championship->starts;
        std::array<bool, 8> cpu{false, true, true, true, true, true, true, true};
        VersusResults results(cpu);
        results.record_destruction(3, 0);
        std::vector<std::size_t> order{1, 2, 3, 4, 5, 6, 7};
        order.insert(order.begin() + static_cast<std::ptrdiff_t>(place - 1), 0);
        for (std::size_t i = 0; i < order.size(); ++i) {
            starts.slots[order[i]] = i;
            race.record.circuit_finish.push_back(
                {order[i],
                 results.award({order[i], i, cpu[order[i]]}, order[i] == 0 ? pickups : 0), "CPU"});
        }
        ++(world ? random : race.record.championship->objects_rng);
        race.record.player_finish = {through || exit == RaceExit::finished, 12000, 2900};
        const auto pay = stat_pay(race, watch->seats(), exit, state.championship_credits);
        const auto outcome = races.complete(state, std::move(race), exit);
        auto taken = watch->finish();
        stats.raced(state, std::move(taken), pay, state.post_race,
                    outcome.world ? &*outcome.world : nullptr);
        if (exit != RaceExit::finished) return;
        if (world) {
            (void)act(A::tour_continue);
            if (state.screen == S::tour_league_completed) (void)act(A::tour_continue);
            return;
        }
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
void championship_money() {
    constexpr auto campaign = championship;
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_championship);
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

    // Fail the second league: nothing is earned with it.
    const auto settled = game.of().settled;
    const auto lost = game.of().lost.earned();
    league(game, 8);
    CHECK(game.season(campaign).failed == 1 && game.of().settled == settled);
    CHECK(game.pending(campaign) == StatLedger{} && game.of().lost.earned() > lost);
    CHECK(game.of().totals.best_league == 2 && game.of(1).empty());
}

// The World Tour takes nothing back, so its money counts at once. The purse is
// what the statistics say after every race, with replays and missed goals too.
void world_tour_money() {
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_tour);
    const auto car = game.state.loadout.model;
    CHECK(game.season(tour).started == 1 && game.of().settled.bought[car] == 1);
    const auto start =
        static_cast<StatValue>(game.state.championship_credits) + game.of().settled.spent();
    const auto check_purse = [&] {
        const auto &money = game.of().settled;
        CHECK(game.pending(tour) == StatLedger{} && game.of().lost == StatLedger{});
        CHECK(start + money.earned() - money.spent() ==
              static_cast<StatValue>(game.state.championship_credits));
    };
    StatValue rewards = 0;
    for (const auto &league : game.state.tour.content->leagues) {
        for (const auto &world : league.worlds) {
            game.drive(1);
            rewards += static_cast<StatValue>(world.rewards.first_completion);
            check_purse();
        }
        rewards += static_cast<StatValue>(league.completion_reward);
        CHECK(game.of().settled.rewards == rewards);
    }
    CHECK(game.season(tour).qualified == 8 && game.season(tour).won == 1);
    CHECK(game.season(tour).failed == 0 && game.of().totals.best_league == 8);
    // Races of the World Tour are not Championship titles.
    CHECK(game.of().totals.moon_titles == 0);

    // A replay counts for what it pays, however the race went.
    (void)game.act(tour_sign_action(0));
    (void)game.act(tour_sign_action(2));
    const auto &world = *frontend_tour_world(game.state);
    auto before = game.of().settled;
    game.drive(1, 60);
    const auto paid = game.of().settled;
    CHECK(paid.rewards == before.rewards + static_cast<StatValue>(world.rewards.replay_bonus));
    CHECK(paid.places > before.places && paid.pickups > before.pickups && paid.kills > before.kills);
    check_purse();
    before = paid;
    game.drive(8);
    CHECK(game.of().settled == before && game.season(tour).qualified == 8);
    check_purse();
}

// The World Tour goes on after the game was closed. The Championship does not.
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
    CHECK(game.of().settled.places > 0 && game.of().lost == StatLedger{});
    const auto tour_money = game.of().settled;
    game.begin(A::select_new_championship);
    game.drive(1);
    CHECK(game.pending(championship).places > 0);
    game.save(); // between two races
    CHECK(game.pending(championship).places > 0);
    game.state.screen = S::main_menu;
    game.save();
    CHECK(game.pending(championship) == StatLedger{} && game.of().lost.places > 0);
    CHECK(game.of().settled == tour_money);
    // Another World Tour takes the place of the first. What was earned was earned.
    const auto lost = game.of().lost;
    game.begin(A::select_new_tour);
    CHECK(game.of().lost == lost && game.of().settled.places == tour_money.places);
    CHECK(game.season(tour).started == 2 && game.of().settled.vehicles > tour_money.vehicles);
}

// The Championship Tour settled its money with the league. What was still
// waiting when the World Tour took over belongs to the driver.
void championship_tour_money() {
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_tour);
    auto history = *game.state.stats.drivers[0];
    history.stats.pending[static_cast<std::size_t>(tour)].places = 777;
    game.state.stats.drivers[0] = std::make_shared<const DriverHistory>(history);
    DriverStats pay;
    world_tour::Settlement settled;
    pay = stat_reward(StatPay::Row{}, settled);
    history.stats.merge(pay);
    CHECK(history.stats.pending[static_cast<std::size_t>(tour)] == StatLedger{});
    CHECK(history.stats.settled.places == 777 && history.stats.lost == StatLedger{});
}

// A race that was left leaves nothing: no race, no time, no money.
void cancelled() {
    Folder folder;
    Game game(folder);
    game.begin(A::select_new_tour);
    const auto before = game.of();
    for (const auto exit : {RaceExit::cancelled, RaceExit::failed, RaceExit::window_closed}) {
        game.drive(3, 2, exit);
        CHECK(game.of() == before && game.state.screen == S::tour_league);
    }
    // Unless the driver was through already.
    auto money = game.of().settled.earned();
    for (const auto exit : {RaceExit::cancelled, RaceExit::window_closed}) {
        game.drive(1, 2, exit, true);
        CHECK(game.state.screen == S::tour_result && game.of().settled.earned() > money);
        money = game.of().settled.earned();
        (void)game.act(A::tour_continue);
    }
    // In the Championship, leaving pays by the present place, as in the original.
    game.begin(A::select_new_championship);
    game.drive(3, 0, RaceExit::cancelled);
    CHECK(game.pending(championship).places > 0);
    const auto waiting = game.pending(championship);
    game.state.screen = S::championship_menu;
    game.drive(3, 0, RaceExit::failed);
    CHECK(game.pending(championship) == waiting);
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
        championship_money();
        world_tour_money();
        championship_tour_money();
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

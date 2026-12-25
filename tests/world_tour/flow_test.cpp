// The World Tour as it is played: through the menus and RaceSession, the way
// the game does it. Finishing orders are prepared; the cars are not simulated.
#include "check.hpp"
#include "extra_league.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/race_read_ahead.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/app/world_tour/save.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using namespace mcr::app::world_tour;
using namespace mcr::simulation;
using A = FrontendAction;
using S = FrontendScreen;

struct Game {
    FrontendNavigationState state;
    RaceSession races{[] { return std::uint64_t{1'800'000'000}; }};
    std::uint32_t seed{10000};

    Game() {
        state.driver_names = {"Alpha", "Bravo"};
        state.tour.enabled = true;
        state.tour.places = std::make_shared<const TourPlaces>();
    }
    // What Menu::activate_control does with an action.
    FrontendTransitionResult act(A action) {
        const auto transition = apply_frontend_action(state, action);
        if (transition.effect == FrontendEffect::begin_tour) races.begin_tour(state, seed);
        if (transition.effect == FrontendEffect::resume_tour) races.resume_tour(seed);
        if ((transition.from == S::championship_options && transition.to == S::vehicle_selector) ||
            (transition.from == S::single_player_setup && transition.to == S::championship_menu))
            races.begin_championship(state, seed);
        return transition;
    }
    void setup() {
        state.screen = S::main_menu;
        (void)act(A::open_single_player);
        (void)act(A::confirm_selected_driver);
        CHECK(state.screen == S::single_player_setup);
    }
    void begin(A difficulty = A::select_championship_easy) {
        setup();
        (void)act(A::select_new_tour);
        (void)act(A::confirm_single_player_setup);
        if (state.screen == S::savegame_lost_confirmation) (void)act(A::confirm_prompt_yes);
        (void)act(difficulty);
        (void)act(A::confirm_championship_options);
        CHECK(state.screen == S::vehicle_selector);
        (void)act(A::buy_selected_vehicle);
        CHECK(state.screen == S::tour_map && state.tour.session == TourSession::running);
    }
    void resume() {
        setup();
        CHECK(state.single_player_choice == SinglePlayerChoice::continue_tour);
        (void)act(A::confirm_single_player_setup);
        CHECK(state.screen == S::tour_map && state.tour.session == TourSession::running);
    }
    const Campaign &campaign() const { return *frontend_campaign(state); }
    void select(WorldRef ref) {
        if (state.screen == S::tour_league) (void)act(A::tour_open_map);
        CHECK(state.screen == S::tour_map);
        (void)act(tour_sign_action(ref.league));
        CHECK(state.screen == S::tour_league && state.tour.world.league == ref.league);
        (void)act(tour_sign_action(ref.world));
        CHECK(state.tour.world == ref);
    }
    RaceLaunch launch() {
        const auto transition = act(A::tour_start);
        CHECK(transition.effect == FrontendEffect::launch_tour && state.screen == S::tour_race);
        return races.prepare(state);
    }
    // The player finishes on `place` (1..8), the others follow in order.
    static void finish(RaceLaunch &race, std::size_t place, bool all_laps = true) {
        std::array<bool, 8> cpu{false, true, true, true, true, true, true, true};
        VersusResults results(cpu);
        results.record_destruction(3, 0);
        std::vector<std::size_t> order{1, 2, 3, 4, 5, 6, 7};
        order.insert(order.begin() + static_cast<std::ptrdiff_t>(place - 1), 0);
        race.record.circuit_finish.clear();
        for (std::size_t i = 0; i < order.size(); ++i) {
            const auto id = order[i];
            race.record.circuit_finish.push_back(
                {id, results.award({id, i, cpu[id]}, id == 0 ? 2U : 0U), "CPU"});
        }
        race.record.player_finish = {all_laps, 12000, 2900};
    }
    RaceReturn drive(std::size_t place, RaceExit exit = RaceExit::finished) {
        auto race = launch();
        finish(race, place);
        return races.complete(state, std::move(race), exit);
    }
};

// What the player owns and has reached, as it would be saved.
std::string everything(const Game &game) {
    std::vector<SavedCampaign> saved;
    for (std::uint8_t i = 0; i < 8U; ++i)
        if (const auto &campaign = game.state.tour.campaigns[i])
            saved.push_back({game.state.driver_names[i], i, campaign});
    return format(saved);
}

// Before Start, the menu already knows which pictures the race will show.
void next_pictures() {
    Game game;
    const auto pictures = [&] { return next_race_pictures(game.state, game.races); };
    CHECK(!pictures());
    game.begin(A::select_championship_medium);
    const auto map = pictures(); // Continue leads to the first world
    CHECK(map && map->front() == content().leagues[0].worlds[0].course);
    (void)game.act(A::tour_continue);
    CHECK(pictures() == map);
    // The same cars as in the race
    const auto race = game.launch();
    CHECK(!pictures() && race.course == map->front());
    for (const auto &driver : race.record.circuit->drivers) {
        if (!driver.cpu) continue;
        CHECK(std::ranges::find(*map, driver.cpu->vehicle_resource_id) != map->end());
    }

    // The Championship leads to its own race.
    Game other;
    other.setup();
    (void)other.act(A::select_new_championship);
    (void)other.act(A::confirm_single_player_setup);
    (void)other.act(A::confirm_championship_options);
    (void)other.act(A::buy_selected_vehicle);
    CHECK(other.state.screen == S::championship_menu);
    const auto first = next_race_pictures(other.state, other.races);
    CHECK(first && first->front() == other.races.championship()->course());
    CHECK(first->size() == map->size());
}

// The race gets the player's car, the world's course and its fixed drivers.
void a_race() {
    Game game;
    game.begin(A::select_championship_hard);
    const auto purse = content().starting_money - frontend_vehicle_prices[game.state.loadout.model];
    CHECK(game.campaign().difficulty == CpuDifficulty::hard && game.campaign().credits == purse);
    (void)game.act(A::tour_continue);
    CHECK(game.state.screen == S::tour_league && (game.state.tour.world == WorldRef{0, 0}));
    auto race = game.launch();
    const auto &record = race.record;
    CHECK(record.circuit && !record.championship && !record.versus && !race.time_trial());
    CHECK(record.has_driver_scenes() && race.world() == WorldState::unlocked);
    CHECK(race.course == 0 && record.circuit->laps == 4 &&
          record.circuit->difficulty == CpuDifficulty::hard);
    CHECK(record.circuit->drivers[0].car == game.state.loadout && !record.circuit->drivers[0].cpu);
    CHECK(record.local_inputs[0].race_row == 0 && record.local_names[0] == "Alpha");
    const auto grid = record.circuit->drivers;
    for (std::size_t i = 1; i < grid.size(); ++i)
        CHECK(grid[i].cpu && grid[i].cpu->participant_slot == i);
    const auto before = everything(game);
    CHECK(throws([&] { (void)game.races.prepare(game.state); })); // one race at a time
    CHECK(everything(game) == before);

    Game::finish(race, 2);
    const auto result = game.races.complete(game.state, std::move(race), RaceExit::finished);
    CHECK(result.keep_running && result.save_profile && result.world);
    CHECK(game.state.screen == S::tour_result && game.state.tour.result);
    const auto &settled = *game.state.tour.result;
    CHECK(settled.outcome.place == 2 && settled.outcome.rows.size() == 8);
    CHECK(settled.outcome.rows[1].participant == 0 && settled.outcome.rows[1].name == "Alpha" &&
          settled.outcome.rows[1].kills == 1 && settled.outcome.rows[0].name == "CPU");
    CHECK(settled.outcome.race_ticks == 12000 && settled.outcome.date == 1'800'000'000);
    CHECK(settled.outcome.earnings() > 0 && settled.race_money == settled.outcome.earnings());
    CHECK(game.state.championship_credits == game.campaign().credits &&
          game.campaign().credits == purse + settled.paid());

    // The same world again, with a better car: the same opponents.
    (void)game.act(A::open_championship_garage);
    (void)game.act(A::close_garage);
    CHECK(game.state.screen == S::tour_league);
    game.state.loadout.motor = 5;
    game.select({0, 0});
    auto second = game.launch();
    CHECK(second.world() == WorldState::completed);
    CHECK(second.record.circuit->drivers[0].car.motor == 5);
    for (std::size_t i = 1; i < grid.size(); ++i)
        CHECK(second.record.circuit->drivers[i].cpu->model_index == grid[i].cpu->model_index &&
              second.record.circuit->drivers[i].cpu->front_ids == grid[i].cpu->front_ids &&
              second.record.circuit->drivers[i].cpu->motor == grid[i].cpu->motor);
    CHECK(second.record.circuit->objects_rng != 0);
    (void)game.races.complete(game.state, std::move(second), RaceExit::cancelled);
}

// A race that was not driven to the end never happened, however it ended.
void cancelled() {
    Game game;
    game.begin();
    (void)game.act(A::tour_continue);
    CHECK(game.drive(3).save_profile);
    (void)game.act(A::tour_continue);
    CHECK((game.state.tour.world == WorldRef{0, 1})); // on to the next world
    const auto before = everything(game);
    for (const auto exit : {RaceExit::cancelled, RaceExit::failed, RaceExit::window_closed}) {
        game.state.screen = S::tour_league;
        auto race = game.launch();
        Game::finish(race, 8, false);
        const auto result = game.races.complete(game.state, std::move(race), exit);
        CHECK(!result.save_profile && !result.world);
        CHECK(result.keep_running == (exit != RaceExit::window_closed));
        CHECK(game.state.screen == S::tour_league && !game.state.tour.result);
        CHECK((game.state.tour.world == WorldRef{0, 1}) && everything(game) == before);
        CHECK(game.state.post_race.rows.empty());
    }
    // Left after the finish, while others are still driving: it counts.
    for (const auto exit : {RaceExit::cancelled, RaceExit::window_closed}) {
        auto race = game.launch();
        Game::finish(race, 1);
        const auto result = game.races.complete(game.state, std::move(race), exit);
        CHECK(result.save_profile && result.world && result.world->first_completion);
        CHECK(result.keep_running == (exit != RaceExit::window_closed));
        CHECK(game.state.screen == S::tour_result);
        (void)game.act(A::tour_continue);
    }
}

// Nothing can settle a race twice: not the race itself, not the menus, and not
// a save that is loaded between them.
void settled_once() {
    Game game;
    game.begin();
    (void)game.act(A::tour_continue);
    (void)game.drive(1);
    const auto after = everything(game);
    for (const auto action : {A::championship_results_ok, A::overall_rating_ok, A::new_league_ok,
                              A::start_championship, tour_sign_action(3)}) {
        (void)game.act(action);
        CHECK(game.state.screen == S::tour_result && everything(game) == after);
    }
    (void)game.act(A::tour_continue);
    CHECK(everything(game) == after);
    // A saved campaign that is opened again pays for no old race.
    auto file = parse(after);
    Game reloaded;
    reloaded.state.tour.campaigns[0] = file.campaigns.at(0).campaign;
    reloaded.resume();
    CHECK(everything(reloaded) == after && !reloaded.state.tour.result);
    CHECK((reloaded.state.tour.world == WorldRef{0, 1}));
    // A launch that was already used cannot be completed again.
    (void)game.act(A::tour_open_map);
    game.select({0, 0});
    auto race = game.launch();
    Game::finish(race, 1);
    auto copy = race;
    (void)game.races.complete(game.state, std::move(race), RaceExit::finished);
    const auto paid = everything(game);
    CHECK(throws([&] { (void)game.races.complete(game.state, std::move(copy), RaceExit::finished); }));
    CHECK(everything(game) == paid);
}

// Without the goal the world waits, and "Race again" is one press away.
void not_reached() {
    Game game;
    game.begin();
    (void)game.act(A::tour_continue);
    (void)game.drive(1);
    (void)game.act(A::tour_continue);
    const auto credits = game.campaign().credits;
    const auto result = game.drive(8);
    CHECK(result.save_profile && result.world && !result.world->objective_met);
    CHECK(game.campaign().credits == credits && game.state.screen == S::tour_result);
    CHECK(game.campaign().record(*find(content(), {0, 1}))->races == 1);
    auto again = game.launch(); // from the result screen
    CHECK((game.state.tour.world == WorldRef{0, 1}) && !game.state.tour.result);
    Game::finish(again, 1);
    (void)game.races.complete(game.state, std::move(again), RaceExit::finished);
    CHECK(game.state.tour.result->first_completion);
}

// The whole campaign and the league behind it, through the menus alone.
void campaign(const Content &definition, bool only_continue) {
    Game game;
    game.state.tour.content = &definition;
    game.begin(A::select_championship_medium);
    std::size_t done = 0;
    for (std::uint8_t i = 0; i < definition.leagues.size(); ++i) {
        const auto &league = definition.leagues[i];
        CHECK(game.state.screen == S::tour_map);
        if (i + 1U < definition.leagues.size())
            CHECK(game.act(tour_sign_action(i + 1U)).status == FrontendTransitionStatus::ignored);
        (void)game.act(only_continue ? A::tour_continue : tour_sign_action(i));
        for (std::uint8_t j = 0; j < league.worlds.size(); ++j) {
            CHECK(game.state.screen == S::tour_league && (game.state.tour.world == WorldRef{i, j}));
            if (j + 1U < league.worlds.size())
                CHECK(game.act(tour_sign_action(j + 1U)).status ==
                      FrontendTransitionStatus::ignored);
            (void)game.drive(1);
            ++done;
            CHECK(completed_worlds(definition, game.campaign()) == done);
            CHECK(game.state.tour.result->league_completed == (j + 1U == league.worlds.size()));
            (void)game.act(A::tour_continue);
        }
        CHECK(game.state.screen == S::tour_league_completed);
        const auto before = everything(game);
        (void)game.act(A::tour_continue);
        CHECK(everything(game) == before && game.state.screen == S::tour_map);
    }
    // It goes on after the end, and the original's ending is not part of it.
    CHECK(!next(definition, game.campaign()) && game.state.post_race.ending_playbacks == 0);
    game.select({0, 2});
    CHECK(game.drive(1).world->paid() > 0);
    (void)game.act(A::tour_continue);
    CHECK((game.state.screen == S::tour_league && game.state.tour.world == WorldRef{0, 2}));
}

void setup_screen() {
    Game game;
    game.setup();
    CHECK(game.state.single_player_choice == SinglePlayerChoice::new_championship);
    CHECK(game.act(A::select_continue_tour).status == FrontendTransitionStatus::ignored);
    game.begin();
    const auto first = everything(game);
    (void)game.act(A::quit_championship);
    CHECK(game.state.screen == S::exit_confirmation);
    (void)game.act(A::confirm_prompt_no);
    CHECK(game.state.screen == S::tour_map);
    (void)game.act(A::quit_championship);
    (void)game.act(A::confirm_prompt_yes);
    CHECK(game.state.screen == S::main_menu && game.state.tour.session == TourSession::none);

    // Giving up a new World Tour before its first car keeps the old one.
    game.setup();
    (void)game.act(A::select_new_tour);
    (void)game.act(A::confirm_single_player_setup);
    CHECK(game.state.screen == S::savegame_lost_confirmation);
    (void)game.act(A::confirm_prompt_yes);
    (void)game.act(A::select_championship_hard);
    (void)game.act(A::confirm_championship_options);
    CHECK(game.state.tour.session == TourSession::buying_car && everything(game) == first);
    (void)game.act(A::cancel_vehicle_selector);
    (void)game.act(A::confirm_prompt_yes);
    CHECK(game.state.screen == S::main_menu && everything(game) == first);
}

// The original Championship and the World Tour of one driver, side by side.
void beside_the_championship() {
    Game game;
    game.begin();
    (void)game.act(A::tour_continue);
    (void)game.drive(1);
    const auto tour = everything(game);
    game.setup();
    (void)game.act(A::select_new_championship);
    (void)game.act(A::confirm_single_player_setup);
    (void)game.act(A::confirm_championship_options);
    (void)game.act(A::vehicle_next);
    (void)game.act(A::buy_selected_vehicle);
    CHECK(game.state.screen == S::championship_menu &&
          game.state.tour.session == TourSession::none);
    for (int number = 0; number < 10; ++number) {
        const auto transition = game.act(A::start_championship);
        CHECK(transition.effect == FrontendEffect::launch_championship);
        auto race = game.races.prepare(game.state);
        CHECK(race.record.championship && !race.record.circuit && !race.world());
        Game::finish(race, 1);
        const auto result = game.races.complete(game.state, std::move(race), RaceExit::finished);
        CHECK(!result.world && game.state.screen == S::race_results);
        (void)game.act(A::championship_results_ok);
        CHECK(game.state.screen == S::overall_rating);
        (void)game.act(A::overall_rating_ok);
        CHECK(everything(game) == tour);
    }
    CHECK(game.state.screen == S::new_league); // the original's own promotion
    (void)game.act(A::new_league_ok);
    CHECK(game.state.screen == S::championship_menu && game.state.championship_league == 1U);
    const auto money = game.state.championship_credits;
    game.resume();
    CHECK(everything(game) == tour && game.state.championship_credits == game.campaign().credits &&
          game.state.championship_credits != money);
}

void other_screens() {
    Game game;
    game.begin();
    // From either screen they return to that screen.
    for (const auto home : {S::tour_map, S::tour_league}) {
        if (home == S::tour_league) (void)game.act(A::tour_continue);
        for (const auto &[open, close] : {std::pair{A::open_championship_car_selector,
                                                    A::close_championship_car_selector},
                                          std::pair{A::open_driver_configuration,
                                                    A::cancel_driver_configuration},
                                          std::pair{A::open_championship_options,
                                                    A::championship_options_done},
                                          std::pair{A::open_championship_garage, A::close_garage}}) {
            (void)game.act(open);
            CHECK(game.state.screen != home);
            (void)game.act(close);
            CHECK(game.state.screen == home);
        }
    }
    // What is bought belongs to the campaign at once.
    const auto credits = game.campaign().credits;
    (void)game.act(A::open_championship_garage);
    (void)game.act(A::garage_slot_tire);
    (void)game.act(A::garage_slot_tire);
    CHECK(game.campaign().car == game.state.loadout &&
          game.campaign().credits == game.state.championship_credits);
    CHECK(game.campaign().credits <= credits);
}

void drivers() {
    Game game;
    game.begin();
    game.state.selected_driver_slot = 1;
    game.begin(A::select_championship_hard);
    auto &campaigns = game.state.tour.campaigns;
    const auto bravo = campaigns[1];
    CHECK(campaigns[0] && campaigns[0] != bravo);
    game.state.screen = S::main_menu;
    (void)game.act(A::open_drivers);
    (void)game.act(A::select_existing_driver);
    (void)game.act(A::open_driver_delete_confirmation);
    (void)game.act(A::confirm_driver_delete_yes);
    // A campaign moves with its driver, and the deleted driver's is gone.
    CHECK(game.state.driver_names[0] == "Bravo" && campaigns[0] == bravo && !campaigns[1]);
    (void)game.act(A::open_new_driver);
    game.state.edited_driver_name = "Charlie";
    (void)game.act(A::save_driver_name);
    (void)game.act(A::confirm_driver_configuration);
    CHECK(game.state.driver_names[1] == "Charlie" && !campaigns[1]);
}

} // namespace

int main() {
    return run_checks([] {
        next_pictures();
        a_race();
        cancelled();
        settled_once();
        not_reached();
        campaign(content(), true);
        campaign(content(), false);
        const auto extra = with_extra_league();
        campaign(extra, true);
        setup_screen();
        beside_the_championship();
        other_screens();
        drivers();
    });
}

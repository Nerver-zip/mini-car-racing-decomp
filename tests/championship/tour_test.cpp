// Championship Tour: progress, prize money, race access and the save file,
// driven through the menus and RaceSession as the game does. Finishing
// orders are prepared; the cars are not simulated.
#include "mcr/app/championship_tour_store.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/core/vehicle_catalog.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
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

template <typename Call> bool throws(Call &&call) {
    try {
        call();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}

struct Game {
    FrontendNavigationState state;
    RaceSession races;
    std::uint32_t seed{10000};

    Game() {
        state.driver_names = {"Alpha", "Bravo"};
        state.tour_enabled = true;
        state.tour_places = std::make_shared<const TourPlaces>();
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
        CHECK(state.screen == S::tour_map && state.tour == TourSession::running);
    }
    void resume() {
        setup();
        CHECK(state.single_player_choice == SinglePlayerChoice::continue_tour);
        (void)act(A::confirm_single_player_setup);
        CHECK(state.screen == S::tour_map && state.tour == TourSession::running);
    }
    const ChampionshipTour &tour() const { return *frontend_tour(state); }
    void select(TourStop stop) {
        if (state.screen == S::tour_league) (void)act(A::tour_open_map);
        CHECK(state.screen == S::tour_map);
        (void)act(static_cast<A>(static_cast<int>(A::tour_league_1) + stop.league));
        CHECK(state.screen == S::tour_league && state.tour_league == stop.league);
        (void)act(stop.race < 5U ? A::tour_round_1 : A::tour_round_2);
        (void)act(static_cast<A>(static_cast<int>(A::tour_stage_1) + stop.race % 5U));
        CHECK(frontend_tour_selection(state) == stop);
    }
    RaceLaunch launch() {
        const auto transition = act(A::start_championship);
        CHECK(transition.effect == FrontendEffect::launch_championship);
        return races.prepare(state);
    }
    // The player finishes on `place` (1..8), the others follow in order.
    static void finish(RaceLaunch &race, std::size_t place, unsigned pickups = 2) {
        auto &game = *race.record.championship;
        std::array<bool, 8> cpu{false, true, true, true, true, true, true, true};
        VersusResults results(cpu);
        results.record_destruction(3, 0);
        std::vector<std::size_t> order{1, 2, 3, 4, 5, 6, 7};
        order.insert(order.begin() + static_cast<std::ptrdiff_t>(place - 1), 0);
        for (std::size_t i = 0; i < order.size(); ++i) {
            const auto id = order[i];
            game.starts.slots[id] = i;
            race.record.circuit_finish.push_back(
                {id, results.award({id, i, cpu[id]}, id == 0 ? pickups : 0), "CPU"});
        }
        ++game.objects_rng;
    }
    RaceReturn drive(std::size_t place) {
        auto race = launch();
        finish(race, place);
        return races.complete(state, std::move(race), RaceExit::finished);
    }
    // Leave the results as a player does.
    void results() {
        CHECK(state.screen == S::race_results);
        const bool unranked = state.post_race.unranked;
        (void)act(A::championship_results_ok);
        if (unranked) return;
        CHECK(state.screen == S::overall_rating);
        (void)act(A::overall_rating_ok);
        if (state.screen == S::not_qualified) (void)act(A::not_qualified_ok);
        if (state.screen == S::new_league) (void)act(A::new_league_ok);
    }
    void campaign(std::size_t place) {
        if (state.screen == S::tour_map) (void)act(A::tour_continue);
        CHECK(frontend_tour_access(state, frontend_tour_selection(state)) == TourAccess::campaign);
        CHECK(drive(place).save_profile);
        results();
    }
};

// Everything a player owns or has achieved, apart from best places.
std::string campaign_state(const ChampionshipTour &tour) {
    ChampionshipTour copy = tour;
    for (auto &record : copy.records) record.best = record.line_up ? 1 : 0;
    return format_tours({{"", 0, std::make_shared<const ChampionshipTour>(std::move(copy))}});
}

void same_players(const ChampionshipSession &a, const ChampionshipSession &b) {
    CHECK(a.roster() == b.roster());
    CHECK(a.objects_rng == b.objects_rng && a.paint_cursor == b.paint_cursor);
    CHECK(a.progress.league == b.progress.league && a.progress.race == b.progress.race);
    for (std::size_t i = 0; i < 8; ++i) CHECK(a.progress.ledger[i].points == b.progress.ledger[i].points);
}

ChampionshipTour reload(const ChampionshipTour &tour) {
    const auto text = format_tours({{"Alpha", 0, std::make_shared<const ChampionshipTour>(tour)}});
    const auto file = parse_tours(text);
    CHECK(file.status == TourFile::Status::good && file.tours.size() == 1);
    CHECK(format_tours(file.tours) == text);
    return *file.tours[0].tour;
}

// The campaign of a Tour is the original Championship: the same results give
// the same rivals, money, points and random stream after every race, also
// when the Tour is saved and opened again between races and unranked races
// are driven on the way.
void same_as_the_original(bool reopen, bool replay) {
    Game original, tour;
    original.setup();
    (void)original.act(A::select_new_championship);
    (void)original.act(A::confirm_single_player_setup);
    (void)original.act(A::select_championship_easy);
    (void)original.act(A::confirm_championship_options);
    (void)original.act(A::buy_selected_vehicle);
    CHECK(original.state.screen == S::championship_menu);
    tour.begin();
    for (std::size_t index = 0; index < tour_race_count; ++index) {
        const auto stop = TourStop::at(index);
        // Only first place wins on the Moon.
        const auto place = stop.league == 7 ? 1 : 1 + index % 3;
        CHECK(tour.tour().next() == stop);
        CHECK(tour.state.championship_credits == original.state.championship_credits);
        CHECK(tour.state.championship_points[0] == original.state.championship_points[0]);
        CHECK(tour.state.championship_menu_rank == original.state.championship_menu_rank);
        // The original copies the garage into the session when a race starts.
        auto session = *original.races.championship();
        session.participants[0].car = original.state.loadout;
        session.progress.ledger[0].credits = original.state.championship_credits;
        same_players(tour.tour().campaign, session);
        (void)original.act(A::start_championship);
        auto race = original.races.prepare(original.state);
        if (tour.state.screen == S::tour_map) (void)tour.act(A::tour_continue);
        auto same = tour.launch();
        CHECK(race.course == same.course && race.model == same.model && race.paint == same.paint);
        CHECK(race.course == championship_course(stop.league, stop.race));
        same_players(*race.record.championship, *same.record.championship);
        Game::finish(race, place);
        Game::finish(same, place);
        (void)original.races.complete(original.state, std::move(race), RaceExit::finished);
        (void)tour.races.complete(tour.state, std::move(same), RaceExit::finished);
        CHECK(!tour.state.post_race.promotion && !tour.state.post_race.unranked);
        CHECK(tour.state.post_race.outcome == original.state.post_race.outcome);
        CHECK(tour.state.post_race.rows.size() == 8);
        for (std::size_t i = 0; i < 8; ++i) {
            CHECK(tour.state.post_race.rows[i].total == original.state.post_race.rows[i].total);
            CHECK(tour.state.post_race.rows[i].rating_points ==
                  original.state.post_race.rows[i].rating_points);
        }
        original.results();
        tour.results();
        CHECK(!tour.state.saved_championships[0].present);
        if (index + 1 == tour_race_count) break;
        CHECK(tour.state.screen == (stop.race == 9 ? S::tour_map : S::tour_league));
        CHECK(tour.state.championship_league == original.state.championship_league);
        CHECK(tour.state.championship_race == original.state.championship_race);
        if (replay) {
            tour.select(TourStop::at(index * 7 % (index + 1)));
            (void)tour.drive(8);
            tour.results();
            tour.select(*tour.tour().next());
        }
        if (reopen) {
            const auto saved = reload(tour.tour());
            CHECK(campaign_state(saved) == campaign_state(tour.tour()));
            tour.state.tours[0] = std::make_shared<const ChampionshipTour>(saved);
            tour.resume();
            // A new process has no traces of the last race in its cars.
            CHECK(tour.state.championship_credits == original.state.championship_credits);
        }
    }
    CHECK(original.state.screen == S::main_menu && original.state.post_race.ending_playbacks == 1);
    CHECK(tour.state.screen == S::tour_map && tour.state.post_race.ending_playbacks == 1);
    CHECK(tour.tour().won && !tour.tour().next());
    for (std::uint8_t league = 0; league < championship_leagues; ++league) {
        CHECK(tour.tour().league(league) == TourLeague::completed);
        CHECK(tour.tour().league_rank[league] == (league == 7 ? 1 : 2));
    }
    // After the victory every race is an unranked race, the Moon included.
    const auto won = campaign_state(reload(tour.tour()));
    for (std::size_t index = 0; index < tour_race_count; index += 13) {
        tour.select(TourStop::at(index));
        CHECK(frontend_tour_access(tour.state, TourStop::at(index)) == TourAccess::unranked);
        (void)tour.drive(1);
        tour.results();
        CHECK(campaign_state(tour.tour()) == won);
    }
    tour.select(TourStop::at(79));
    CHECK(tour.launch().course == 39);
}

void access() {
    Game game;
    game.begin();
    CHECK(game.tour().league(0) == TourLeague::current);
    CHECK(game.tour().league(1) == TourLeague::locked);
    CHECK(game.act(A::tour_league_2).status == FrontendTransitionStatus::ignored);
    CHECK(game.state.screen == S::tour_map);
    game.select({0, 0});
    CHECK(game.act(A::tour_round_2).status == FrontendTransitionStatus::ignored);
    CHECK(game.act(A::tour_stage_2).status == FrontendTransitionStatus::ignored);
    CHECK(game.act(A::start_championship).effect == FrontendEffect::launch_championship);
    // Even a wrong selection cannot start a locked race.
    game.state.tour_race = 1;
    CHECK(throws([&] { (void)game.races.prepare(game.state); }));
    game.state.tour_race = 200;
    CHECK(throws([&] { (void)game.races.prepare(game.state); }));
    game.state.tour_race = 0;
    game.state.tour_league = 255;
    CHECK(throws([&] { (void)game.races.prepare(game.state); }));
    game.state.tour_league = 0;
    game.state.screen = S::tour_league;
    game.campaign(4);
    CHECK(game.state.screen == S::tour_league && game.state.tour_race == 1);
    CHECK(game.tour().access({0, 0}) == TourAccess::unranked);
    CHECK(game.tour().access({0, 1}) == TourAccess::campaign);
    CHECK(game.tour().access({0, 2}) == TourAccess::locked);
    CHECK(game.tour().records[0].place == 4 && game.tour().records[0].best == 4);
    CHECK(throws([&] { (void)game.tour().unranked({0, 1}, 1); }));
    CHECK(throws([&] { (void)game.tour().unranked({0, 5}, 1); }));
}

// Try to earn, unlock or skip something with races that were driven before.
void unranked_pays_nothing() {
    Game game;
    game.begin();
    for (int race = 0; race < 3; ++race) game.campaign(5);
    const auto before = campaign_state(game.tour());
    const auto credits = game.state.championship_credits;
    for (int i = 0; i < 50; ++i) {
        game.select({0, static_cast<std::uint8_t>(i % 3)});
        auto race = game.launch();
        CHECK(race.course == static_cast<std::size_t>(i % 3));
        CHECK(race.record.championship->participants[0].car == game.state.loadout);
        // Destruction, extras and lapping are counted but not paid.
        Game::finish(race, 1, 50);
        auto &ledger = race.record.championship->progress.ledger[0];
        ledger.credits = ledger.points = 1000000;
        const auto exit = i % 4 == 1 ? RaceExit::cancelled
                        : i % 4 == 2 ? RaceExit::failed
                                     : RaceExit::finished;
        const auto outcome = game.races.complete(game.state, std::move(race), exit);
        CHECK(outcome.keep_running && !outcome.settled_accounts);
        CHECK(outcome.save_profile == (exit == RaceExit::finished));
        if (exit == RaceExit::finished) {
            const auto &report = game.state.post_race;
            CHECK(report.unranked && report.rows.size() == 8 && report.rows[0].kills == 1);
            for (const auto &row : report.rows)
                CHECK(row.total == 0 && row.points == 0 && row.rank == 0 && row.extras == 0);
            game.results();
        }
        CHECK(game.state.screen == S::tour_league);
        CHECK(game.state.championship_credits == credits);
        CHECK(game.state.championship_league == 0 && game.state.championship_race == 3);
        CHECK(campaign_state(game.tour()) == before);
        CHECK(game.tour().next() == (TourStop{0, 3}));
    }
    CHECK(game.tour().records[0].best == 1 && game.tour().records[0].place == 5);
    // The rivals are those of the campaign race; what they do is not fixed.
    game.select({0, 1});
    auto first = game.launch();
    const auto rivals = first.record.championship->roster();
    const auto stream = first.record.championship->objects_rng;
    CHECK(std::equal(rivals.cars.begin() + 1, rivals.cars.end(),
                     game.tour().records[1].line_up->cars.begin() + 1));
    CHECK(rivals.driver_ids == game.tour().records[1].line_up->driver_ids);
    CHECK(rivals.order == game.tour().records[1].line_up->order);
    Game::finish(first, 2);
    (void)game.races.complete(game.state, std::move(first), RaceExit::finished);
    game.results();
    auto second = game.launch();
    CHECK(second.record.championship->roster() == rivals);
    CHECK(second.record.championship->objects_rng != stream);
}

void settled_once() {
    Game game;
    game.begin();
    (void)game.act(A::tour_continue);
    auto race = game.launch();
    Game::finish(race, 1);
    const auto copy = race;
    CHECK(throws([&] { (void)game.races.prepare(game.state); }));
    (void)game.races.complete(game.state, std::move(race), RaceExit::finished);
    const auto after = campaign_state(game.tour());
    const auto credits = game.state.championship_credits;
    CHECK(throws([&] { (void)game.races.complete(game.state, copy, RaceExit::finished); }));
    CHECK(campaign_state(game.tour()) == after && game.state.championship_credits == credits);
    game.results();

    // A closed window or a failed launch leaves the race still to be driven.
    for (const auto exit : {RaceExit::window_closed, RaceExit::failed}) {
        const auto before = campaign_state(game.tour());
        auto open = game.launch();
        Game::finish(open, 1);
        const auto outcome = game.races.complete(game.state, std::move(open), exit);
        CHECK(outcome.keep_running == (exit == RaceExit::failed) && !outcome.save_profile);
        CHECK(campaign_state(game.tour()) == before && game.state.screen == S::tour_league);
    }
    // Cancelling a campaign race awards the interrupted order, as before.
    auto cancelled = game.launch();
    Game::finish(cancelled, 8);
    (void)game.races.complete(game.state, std::move(cancelled), RaceExit::cancelled);
    CHECK(game.tour().next() == (TourStop{0, 2}) && game.tour().records[1].place == 8);
}

// A failed league starts again with the car, the money and the rivals it was
// entered with. Its races stay open, and nothing earned in it is kept.
void failed_league() {
    Game game;
    game.begin();
    for (int race = 0; race < 10; ++race) game.campaign(1);
    CHECK(game.state.screen == S::tour_map && game.tour().next() == (TourStop{1, 0}));
    CHECK(game.tour().league_rank[0] == 1 && game.tour().league(0) == TourLeague::completed);
    const auto credits = game.state.championship_credits;
    const auto car = game.state.loadout;
    const auto entry = game.tour().league_start.roster();
    std::uint32_t stream = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        (void)game.act(A::tour_continue);
        // Spend everything in the garage first; it comes back too.
        (void)game.act(A::open_championship_garage);
        CHECK(game.state.screen == S::championship_garage);
        (void)game.act(A::garage_slot_motor);
        CHECK(game.state.championship_credits < credits);
        CHECK(game.tour().campaign.progress.ledger[0].credits == game.state.championship_credits);
        (void)game.act(A::close_garage);
        CHECK(game.state.screen == S::tour_league);
        for (int race = 0; race < 10; ++race) {
            CHECK(game.tour().next() == (TourStop{1, static_cast<std::uint8_t>(race)}));
            CHECK(game.state.championship_credits > 0);
            (void)game.drive(8);
            if (race == 9) {
                CHECK(game.state.post_race.outcome == PostRaceOutcome::not_qualified);
                CHECK(game.state.post_race.eliminated == std::vector<std::string>{"Alpha"});
            }
            game.results();
            CHECK(game.state.screen == S::tour_league);
        }
        CHECK(game.tour().next() == (TourStop{1, 0}) && game.state.tour_league == 1);
        CHECK(game.state.championship_credits == credits && game.state.loadout == car);
        CHECK(game.state.championship_points[0] == 0);
        CHECK(game.tour().campaign.roster() == entry && game.tour().league_start.roster() == entry);
        CHECK(game.tour().campaign.objects_rng != stream);
        stream = game.tour().campaign.objects_rng;
        for (std::uint8_t race = 0; race < 10; ++race) {
            const auto &record = game.tour().records[TourStop{1, race}.index()];
            CHECK(record.place == 0 && record.line_up);
            CHECK(record.best == (race == 7 && attempt > 0 ? 1 : 8));
            CHECK(game.tour().access({1, race}) ==
                  (race == 0 ? TourAccess::campaign : TourAccess::unranked));
        }
        CHECK(game.tour().league(2) == TourLeague::locked);
        CHECK(campaign_state(reload(game.tour())) == campaign_state(game.tour()));
        // A race further down the failed league is only an unranked race.
        game.select({1, 7});
        (void)game.drive(1);
        CHECK(game.state.post_race.unranked);
        game.results();
        CHECK(game.tour().next() == (TourStop{1, 0}) &&
              game.state.championship_credits == credits);
        (void)game.act(A::tour_open_map);
    }
}

void setup_screen() {
    // Switched off, no new choice exists and the original flow is untouched.
    Game off;
    off.state.tour_enabled = false;
    off.setup();
    CHECK(off.state.single_player_choice == SinglePlayerChoice::new_championship);
    CHECK(off.act(A::select_new_tour).status == FrontendTransitionStatus::not_modelled);
    CHECK(off.act(A::select_continue_tour).status == FrontendTransitionStatus::ignored);
    CHECK(off.state.single_player_choice == SinglePlayerChoice::new_championship);

    Game game;
    game.setup();
    CHECK(game.state.single_player_choice == SinglePlayerChoice::new_championship);
    CHECK(game.act(A::select_continue_tour).status == FrontendTransitionStatus::ignored);
    game.begin();
    const auto first = campaign_state(game.tour());
    (void)game.act(A::quit_championship);
    CHECK(game.state.screen == S::exit_confirmation);
    (void)game.act(A::confirm_prompt_no);
    CHECK(game.state.screen == S::tour_map);
    (void)game.act(A::quit_championship);
    (void)game.act(A::confirm_prompt_yes);
    CHECK(game.state.screen == S::main_menu && game.state.tour == TourSession::none);

    // Giving up a new Tour before its first car keeps the old one.
    game.setup();
    (void)game.act(A::select_new_tour);
    (void)game.act(A::confirm_single_player_setup);
    CHECK(game.state.screen == S::savegame_lost_confirmation);
    (void)game.act(A::confirm_prompt_yes);
    (void)game.act(A::select_championship_hard);
    (void)game.act(A::confirm_championship_options);
    CHECK(game.state.tour == TourSession::buying_car);
    CHECK(campaign_state(game.tour()) == first);
    (void)game.act(A::cancel_vehicle_selector);
    (void)game.act(A::confirm_prompt_yes);
    CHECK(game.state.screen == S::main_menu && campaign_state(game.tour()) == first);

    // The original Championship beside a Tour changes nothing in it.
    game.setup();
    (void)game.act(A::select_new_championship);
    (void)game.act(A::confirm_single_player_setup);
    CHECK(game.state.screen == S::championship_options);
    (void)game.act(A::confirm_championship_options);
    (void)game.act(A::vehicle_next);
    (void)game.act(A::buy_selected_vehicle);
    CHECK(game.state.screen == S::championship_menu && game.state.tour == TourSession::none);
    (void)game.act(A::start_championship);
    auto race = game.races.prepare(game.state);
    Game::finish(race, 1);
    (void)game.races.complete(game.state, std::move(race), RaceExit::finished);
    CHECK(!game.state.post_race.tour && campaign_state(game.tour()) == first);
    (void)game.act(A::championship_results_ok);
    (void)game.act(A::overall_rating_ok);
    CHECK(game.state.screen == S::championship_menu);

    game.resume();
    CHECK(campaign_state(game.tour()) == first);
    CHECK(game.state.championship_difficulty == ChampionshipDifficulty::easy);

    // Another car, from either Tour screen, returns to that screen.
    (void)game.act(A::open_championship_car_selector);
    CHECK(game.state.screen == S::championship_car_selector);
    (void)game.act(A::close_championship_car_selector);
    CHECK(game.state.screen == S::tour_map);
    (void)game.act(A::tour_continue);
    (void)game.act(A::open_driver_configuration);
    CHECK(game.state.screen == S::driver_configuration);
    (void)game.act(A::cancel_driver_configuration);
    CHECK(game.state.screen == S::tour_league);
    (void)game.act(A::open_championship_options);
    CHECK(game.state.screen == S::championship_options_menu);
    (void)game.act(A::championship_options_done);
    CHECK(game.state.screen == S::tour_league);
}

void drivers() {
    Game game;
    game.begin();
    game.state.selected_driver_slot = 1;
    game.begin(A::select_championship_hard);
    const auto bravo = game.state.tours[1];
    CHECK(game.state.tours[0] && game.state.tours[0] != bravo);
    game.state.screen = S::main_menu;
    (void)game.act(A::open_drivers);
    (void)game.act(A::select_existing_driver);
    (void)game.act(A::open_driver_delete_confirmation);
    (void)game.act(A::confirm_driver_delete_yes);
    // The Tour moves with its driver, and the deleted driver's is gone.
    CHECK(game.state.driver_names[0] == "Bravo" && game.state.tours[0] == bravo);
    CHECK(!game.state.tours[1]);
    (void)game.act(A::open_new_driver);
    game.state.edited_driver_name = "Charlie";
    (void)game.act(A::save_driver_name);
    (void)game.act(A::confirm_driver_configuration);
    CHECK(game.state.driver_names[1] == "Charlie" && !game.state.tours[1]);
}

void write(const fs::path &path, std::string_view text) { mcr::platform::write_durable(path, text); }
std::string read(const fs::path &path) { return mcr::platform::read_text(path, 1U << 24U).value(); }

void files(const fs::path &dir) {
    const auto profile = dir / "AsphaltDuell.ini";
    const auto path = championship_tour_file(profile);
    CHECK(path == dir / "ChampionshipTour.json");
    Game game;
    TourStore store(path);
    CHECK(store.load(game.state));
    store.save(game.state);
    CHECK(!fs::exists(path)); // nothing to keep yet
    game.begin();
    game.campaign(2);
    store.save(game.state);
    const auto text = read(path);
    const auto stamp = fs::last_write_time(path);
    store.save(game.state);
    CHECK(fs::last_write_time(path) == stamp);

    // Names decide who a Tour belongs to, then the place in the list.
    Game other;
    other.state.driver_names = {"Zoe", "Alpha", "Alpha"};
    TourStore moved(path);
    CHECK(moved.load(other.state) && !other.state.tours[0] && other.state.tours[1] &&
          !other.state.tours[2]);
    CHECK(campaign_state(*other.state.tours[1]) == campaign_state(game.tour()));

    // A Tour without its driver stays in the file and comes back with them.
    Game stranger;
    stranger.state.driver_names = {"Zoe"};
    TourStore kept(path);
    CHECK(kept.load(stranger.state) && !stranger.state.tours[0]);
    stranger.begin();
    kept.save(stranger.state);
    Game back;
    back.state.driver_names = {"Zoe", "Alpha"};
    TourStore again(path);
    CHECK(again.load(back.state) && back.state.tours[0] && back.state.tours[1]);
    CHECK(campaign_state(*back.state.tours[1]) == campaign_state(game.tour()));

    // Letters outside ASCII are stored as readable UTF-8.
    Game accent;
    accent.state.driver_names = {"J\xf6rg\x80"};
    write(path, text);
    TourStore letters(path);
    CHECK(letters.load(accent.state));
    accent.begin();
    letters.save(accent.state);
    CHECK(read(path).find("J\xc3\xb6rg") != std::string::npos);
    Game same;
    same.state.driver_names = accent.state.driver_names;
    TourStore reopened(path);
    CHECK(reopened.load(same.state) && same.state.tours[0]);

    // A newer version's file is not touched, a damaged one is put aside.
    auto json = nlohmann::ordered_json::parse(text);
    json["version"] = tour_file_version + 1;
    write(path, json.dump());
    Game newer;
    TourStore closed(path);
    CHECK(!closed.load(newer.state) && read(path) == json.dump());
    for (int n = 1; n <= 2; ++n) {
        const auto broken = text.substr(0, text.size() / 2);
        write(path, broken);
        Game damaged;
        TourStore store_damaged(path);
        CHECK(store_damaged.load(damaged.state) && !damaged.state.tours[0]);
        const auto aside = dir / ("ChampionshipTour.damaged-" + std::to_string(n) + ".json");
        CHECK(store_damaged.damaged() == aside && read(aside) == broken && !fs::exists(path));
        damaged.begin();
        store_damaged.save(damaged.state);
        CHECK(fs::exists(path) && read(aside) == broken);
        fs::remove(path);
    }
}

// Loading a line-up rebuilds each rival's shopping list, which fails when a
// mount is empty and no weapon is left for it. That must stay out of reach, or
// a valid Tour could not be opened again.
void every_rival_can_be_loaded() {
    for (std::uint32_t model = 0; model < 8; ++model) {
        const auto &allowed = mcr::vehicle_catalog::equipment[model][0];
        const auto mounts = mcr::vehicle_catalog::front_mounts[model];
        for (std::uint32_t installed = 0; installed < 1U << 9U; ++installed) {
            OriginalVersusCpuParticipant cpu;
            cpu.participant_slot = 1;
            cpu.model_index = model;
            std::size_t count = 0;
            bool possible = true;
            for (std::uint32_t id = 0; id < 9; ++id) {
                if (!(installed >> id & 1U)) continue;
                possible = possible && allowed[id] == '1' && count < mounts;
                if (!possible) break;
                cpu.front_ids[count] = static_cast<std::int32_t>(id);
                cpu.front_levels[count++] = 1U + (installed + id) % 5U;
            }
            if (!possible) continue;
            for (std::uint32_t seed = 0; seed < 8; ++seed)
                CHECK(original_cpu_rebuild_purchase_queue(cpu, seed * 0x1234567U));
        }
    }
}

// Each edit makes the file impossible. None may load, crash or be repaired
// into something else.
void impossible_files() {
    using Json = nlohmann::ordered_json;
    Game game;
    game.begin();
    for (int race = 0; race < 12; ++race) game.campaign(1);
    const auto text = format_tours({{"Alpha", 0, game.state.tours[0]}});
    const std::vector<std::function<void(Json &)>> edits{
        [](Json &t) { t["campaign"]["league"] = 9; },
        [](Json &t) { t["campaign"]["league"] = 5; },
        [](Json &t) { t["campaign"]["league"] = -1; },
        [](Json &t) { t["campaign"]["race"] = 10; },
        [](Json &t) { t["campaign"]["race"] = 9; },
        [](Json &t) { t["campaign"]["race"] = 1.5; },
        [](Json &t) { t["campaign"]["random"] = 4294967296; },
        [](Json &t) { t["campaign"]["random"] = 18446744073709551615ULL; },
        [](Json &t) { t["campaign"]["next_driver"] = 65; },
        [](Json &t) { t["campaign"]["next_paint"] = 13; },
        [](Json &t) { t["campaign"]["points"][3] = -5; },
        [](Json &t) { t["campaign"]["points"].erase(0); },
        [](Json &t) { t["campaign"]["drivers"][0][1] = -1; },
        [](Json &t) { t["campaign"]["drivers"][0][3] = 8; },
        [](Json &t) { t["campaign"]["drivers"][0][8] = 6; },
        [](Json &t) { t["campaign"]["drivers"][0][0] = 3; },
        [](Json &t) { t["campaign"]["drivers"][2][0] = -1; },
        [](Json &t) { t["campaign"]["drivers"][2][0] = 64; },
        [](Json &t) { t["campaign"]["drivers"][2][2] = t["campaign"]["drivers"][3][2]; },
        [](Json &t) { t["campaign"]["drivers"][2].push_back(0); },
        [](Json &t) { t["campaign"]["drivers"].push_back(t["campaign"]["drivers"][2]); },
        [](Json &t) { t["campaign"]["purchases"][0].push_back({1, 0, 0}); },
        [](Json &t) { t["campaign"]["purchases"][1].push_back({5, 0, 0}); },
        [](Json &t) { t["campaign"]["purchases"][1].push_back({1, 9, 0}); },
        [](Json &t) { t["league_start"]["race"] = 1; },
        [](Json &t) { t["league_start"]["league"] = 0; },
        [](Json &t) { t.erase("league_start"); },
        [](Json &t) { t["won"] = true; },
        [](Json &t) { t["won"] = 1; },
        [](Json &t) { t["difficulty"] = 3; },
        [](Json &t) { t["league_ranks"][0] = 0; },
        [](Json &t) { t["league_ranks"][4] = 1; },
        [](Json &t) { t["races"].erase(4); },
        [](Json &t) { t["races"][4]["stop"] = 80; },
        [](Json &t) { t["races"][4]["stop"] = 3; },
        [](Json &t) { t["races"][4]["place"] = 9; },
        [](Json &t) { t["races"][4]["place"] = 0; },
        [](Json &t) { t["races"][4]["best"] = 0; },
        [](Json &t) { t["slot"] = 8; },
        [](Json &t) { t["driver"] = nullptr; },
    };
    CHECK(parse_tours(text).status == TourFile::Status::good);
    for (std::size_t i = 0; i < edits.size(); ++i) {
        auto root = Json::parse(text);
        edits[i](root["tours"][0]);
        const auto file = parse_tours(root.dump());
        if (file.status != TourFile::Status::damaged || !file.tours.empty())
            throw std::runtime_error("edit " + std::to_string(i) + " was accepted");
    }
    for (const auto *other : {"", "[]", "{}", "null", R"({"format":"x","version":1,"tours":[]})"})
        CHECK(parse_tours(other).status == TourFile::Status::damaged);
}

} // namespace

int main() try {
    const auto dir = fs::temp_directory_path() /
                     ("mcr-tour-" + std::to_string(mcr::platform::process_id()));
    fs::create_directories(dir);
    struct Remove {
        fs::path path;
        ~Remove() { std::error_code error; fs::remove_all(path, error); }
    } remove{dir};
    setup_screen();
    access();
    unranked_pays_nothing();
    settled_once();
    failed_league();
    drivers();
    files(dir);
    every_rival_can_be_loaded();
    impossible_files();
    same_as_the_original(false, false);
    same_as_the_original(false, true);
    same_as_the_original(true, true);
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}

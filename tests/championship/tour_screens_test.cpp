// The Championship Tour screens without a window: where the signs are, what each
// control is allowed to do, and that every control can be reached with the
// arrow keys at every stage of the campaign.
#include "mcr/app/championship_tour.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/tour_art.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/render/frontend_course_preview.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using mcr::render::FrontendRect;
using A = FrontendAction;
using K = FrontendWidgetKind;
using S = FrontendScreen;

#define CHECK(condition) \
    do { \
        if (!(condition)) \
            throw std::runtime_error(std::to_string(__LINE__) + ": " #condition); \
    } while (false)

// Of the asset package in this repository.
std::shared_ptr<const TourPlaces> places;

bool overlap(FrontendRect a, FrontendRect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

// A Tour whose next race is number `stop`, or that has been won at 80.
FrontendNavigationState at_stage(std::size_t stop, S screen, std::uint8_t league) {
    ChampionshipTour tour;
    const auto next = TourStop::at(std::min(stop, tour_race_count - 1U));
    tour.campaign.progress.league = next.league;
    tour.campaign.progress.race = next.race;
    tour.won = stop == tour_race_count;
    for (std::size_t i = 0; i < std::min(stop, tour_race_count); ++i)
        tour.records[i] = {static_cast<std::uint8_t>(1 + i % 8), 1, TourLineUp{}};
    for (std::size_t i = 0; i < 8U; ++i)
        if (i < next.league || tour.won) tour.league_rank[i] = static_cast<std::uint8_t>(1 + i % 3);
    FrontendNavigationState state;
    state.tour_enabled = true;
    state.tour_places = places;
    state.driver_names[0] = "Alpha";
    state.tours[0] = std::make_shared<const ChampionshipTour>(tour);
    state.tour = TourSession::running;
    show_frontend_tour(state);
    state.screen = screen;
    if (screen == S::tour_league && state.tour_league != league)
        state.tour_league = league, state.tour_race = 0;
    return state;
}

void layout() {
    std::array<std::vector<FrontendRect>, tour_picture_count> pictures;
    const auto add = [&](std::size_t picture, FrontendRect sign, std::vector<FrontendRect> plates) {
        CHECK(sign.x >= 0 && sign.x + sign.width + 3 <= 640 && sign.y >= 0);
        for (auto &plate : plates) {
            CHECK(plate.y + plate.height < 430); // above the row of buttons
            CHECK(!overlap(plate, sign));
            pictures[picture].push_back(plate);
        }
        pictures[picture].push_back(sign);
    };
    for (std::uint8_t i = 0; i < 8U; ++i)
        add(0, tour_league_sign(*places, i), {tour_sign_plate(tour_league_sign(*places, i))});
    for (std::uint8_t league = 0; league < 8U; ++league) {
        pictures[league + 1U].push_back(tour_course_map);
        for (std::uint8_t stage = 0; stage < tour_stage_count; ++stage) {
            const auto sign = tour_stage_sign(*places, league, stage);
            add(league + 1U, sign, {tour_round_plate(sign, 0), tour_round_plate(sign, 1)});
        }
        for (const auto &control : frontend_controls(at_stage(80, S::tour_league, league)))
            if (control.kind == K::radio) pictures[league + 1U].push_back(control.bounds);
    }
    for (const auto &things : pictures)
        for (std::size_t i = 0; i < things.size(); ++i)
            for (std::size_t j = i + 1U; j < things.size(); ++j) CHECK(!overlap(things[i], things[j]));
    // The course map has the shape of the original's.
    CHECK(tour_course_map.width == 2 * tour_course_map.height);
    // The dots over the Earth leave no gap, and lead from sign to sign.
    auto last = tour_race_dot(*places, 0);
    for (std::size_t race = 0; race <= 70U; ++race) {
        const auto dot = tour_race_dot(*places, race);
        CHECK(dot.x > 1 && dot.x < 638 && dot.y > 1 && dot.y < 430);
        CHECK(std::hypot(dot.x - last.x, dot.y - last.y) < 30);
        if (race % 10U == 0 && race < 70U)
            CHECK(tour_league_sign(*places, static_cast<std::uint8_t>(race / 10U)).contains(dot.x, dot.y));
        last = dot;
    }
}

void pictures(const TourArt &art) {
    std::set<std::vector<std::uint16_t>> different;
    for (std::size_t i = 0; i < tour_picture_count; ++i) {
        const auto picture = art.picture(i);
        CHECK(picture.size() == 640U * 480U);
        CHECK(art.master(i, 1).size() == 1280U * 960U * 4U);
        different.insert(picture);
    }
    CHECK(different.size() == tour_picture_count);
}

// A package that does not work is passed over, never half used.
void packages(const std::filesystem::path &good) {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "mcr-tour-packages";
    fs::remove_all(root);
    const auto folder = root / "championship-tour";
    std::string problem;
    CHECK(!find_tour_art(root, problem) && problem.empty());
    fs::create_directories(folder);
    fs::copy(good, folder / "1.0.0");
    CHECK(find_tour_art(root, problem) && problem.empty());
    // A newer one with a sign outside the picture.
    const auto rewrite = [](const fs::path &file, const std::string &from, const std::string &to) {
        std::ifstream in(file, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(in), {}};
        in.close();
        const auto at = text.find(from);
        CHECK(at != std::string::npos);
        text.replace(at, from.size(), to);
        std::ofstream(file, std::ios::binary) << text;
    };
    fs::copy(good, folder / "1.0.1");
    rewrite(folder / "1.0.1" / "manifest.json", "\"version\": \"1.0.0\"", "\"version\": \"1.0.1\"");
    rewrite(folder / "1.0.1" / "places.json", "[156.3, ", "[956.3, ");
    CHECK(find_tour_art(root, problem) && problem.starts_with("1.0.1: places.json"));
    fs::remove_all(folder / "1.0.0");
    CHECK(!find_tour_art(root, problem) && !problem.empty());
    fs::remove_all(root);
}

// Without the package the choice stays, says why, and changes nothing.
void missing() {
    auto state = at_stage(23, S::single_player_setup, 0);
    state.tour = TourSession::none;
    state.tour_places.reset();
    const auto saved = state.tours[0];
    for (const auto choice : {A::select_new_tour, A::select_continue_tour}) {
        CHECK(apply_frontend_action(state, choice).status ==
              FrontendTransitionStatus::selection_updated);
        CHECK(apply_frontend_action(state, A::confirm_single_player_setup).to ==
              S::unsupported_mode_notice);
        CHECK(state.tour == TourSession::none && state.tours[0] == saved);
        CHECK(apply_frontend_action(state, A::confirm_unsupported_boundary).to ==
              S::single_player_setup);
    }
    // The original Championship does not need it.
    (void)apply_frontend_action(state, A::select_new_championship);
    CHECK(apply_frontend_action(state, A::confirm_single_player_setup).to ==
          S::championship_options);
}

// Every control that can be used is reached with the arrow keys from the one
// that a screen opens with, and does something.
void reachable(const FrontendNavigationState &state) {
    const auto controls = frontend_controls(state);
    const int first = frontend_default_focus(state, controls);
    CHECK(first >= 0 && controls[static_cast<std::size_t>(first)].enabled);
    std::set<int> seen{first};
    for (std::vector<int> open{first}; !open.empty();) {
        const int from = open.back();
        open.pop_back();
        for (const auto key :
             {FrontendKey::left, FrontendKey::right, FrontendKey::up, FrontendKey::down}) {
            const int to = step_frontend_road_focus(controls, from, key);
            CHECK(controls[static_cast<std::size_t>(to)].enabled);
            // Left and right stay among the signs, the rounds, or the buttons.
            const auto group = [&](int control) {
                const auto kind = controls[static_cast<std::size_t>(control)].kind;
                return kind == K::sign || kind == K::radio ? kind : K::button;
            };
            CHECK(key == FrontendKey::up || key == FrontendKey::down || group(to) == group(from));
            if (seen.insert(to).second) open.push_back(to);
        }
    }
    for (std::size_t i = 0; i < controls.size(); ++i) {
        CHECK(seen.contains(static_cast<int>(i)) == controls[i].enabled);
        auto copy = state;
        const auto result = apply_frontend_action(copy, controls[i].action);
        const bool chosen = frontend_widgets(state, controls, -1)[i].selected &&
                            result.status == FrontendTransitionStatus::ignored;
        const bool acts = result.status == FrontendTransitionStatus::transitioned ||
                          result.status == FrontendTransitionStatus::selection_updated;
        // A locked sign does nothing, even when its action arrives anyway.
        CHECK(controls[i].enabled ? acts || chosen
                                  : result.status == FrontendTransitionStatus::ignored &&
                                        copy.screen == state.screen);
    }
}

void stages() {
    for (std::size_t stop = 0; stop <= tour_race_count; ++stop) {
        const auto next = std::min(stop, tour_race_count - 1U);
        const auto map = at_stage(stop, S::tour_map, 0);
        reachable(map);
        const auto signs = frontend_widgets(map, frontend_controls(map), -1);
        // The Moon shows no sign before the player gets there.
        const std::size_t leagues = stop >= 70U ? 8U : 7U;
        CHECK(std::ranges::count(signs, K::sign, &FrontendWidget::kind) ==
              static_cast<std::ptrdiff_t>(leagues));
        CHECK((frontend_controls(map).back().action == A::tour_league_8) == (leagues == 8U));
        for (std::size_t league = 0; league < 7U; ++league) {
            const bool done = league < next / 10U || stop == tour_race_count;
            const bool here = !done && league == next / 10U;
            CHECK(signs[league].kind == K::sign && signs[league].enabled == (done || here));
            CHECK(signs[league].lamp == (done   ? FrontendLamp::lit
                                         : here ? FrontendLamp::next
                                                : FrontendLamp::dark));
        }
        for (std::uint8_t league = 0; league <= next / 10U; ++league)
            for (const std::size_t round : {0U, 1U}) {
                auto state = at_stage(stop, S::tour_league, league);
                const std::size_t first = league * 10U + round * 5U;
                const auto choice = apply_frontend_action(state, round == 0 ? A::tour_round_1 : A::tour_round_2);
                if (first > next) {
                    CHECK(choice.status == FrontendTransitionStatus::ignored);
                    CHECK(state.tour_race < 5U);
                    continue;
                }
                CHECK(state.tour_race / 5U == round);
                CHECK(frontend_tour_access(state, frontend_tour_selection(state)) !=
                      TourAccess::locked);
                reachable(state);
                const auto widgets = frontend_widgets(state, frontend_controls(state), -1);
                CHECK(std::ranges::count(widgets, K::sign, &FrontendWidget::kind) == 5);
                int chosen = 0;
                for (std::size_t stage = 0; stage < 5U; ++stage) {
                    const auto index = first + stage;
                    CHECK(widgets[stage].kind == K::sign);
                    CHECK(widgets[stage].enabled == (index <= next));
                    CHECK(widgets[stage].lamp == (index < stop    ? FrontendLamp::lit
                                                  : index == stop ? FrontendLamp::next
                                                                  : FrontendLamp::dark));
                    chosen += widgets[stage].selected;
                }
                CHECK(chosen == 1);
                CHECK(widgets[5].kind == K::radio && widgets[6].kind == K::radio);
                CHECK(widgets[5].selected == (round == 0) && widgets[6].selected == (round == 1));
                CHECK(widgets[5].enabled && widgets[6].enabled == (league * 10U + 5U <= next));
            }
    }
}

// Changing the round keeps the stage. Where the second round has not come that
// far, the race that continues the campaign is chosen.
void rounds() {
    auto state = at_stage(17, S::tour_league, 1);
    CHECK(state.tour_race == 7);
    (void)apply_frontend_action(state, A::tour_round_1);
    CHECK(state.tour_race == 2);
    (void)apply_frontend_action(state, A::tour_round_2);
    CHECK(state.tour_race == 7);
    (void)apply_frontend_action(state, A::tour_round_1);
    (void)apply_frontend_action(state, A::tour_stage_5);
    CHECK(state.tour_race == 4);
    (void)apply_frontend_action(state, A::tour_round_2);
    CHECK(state.tour_race == 7);
    (void)apply_frontend_action(state, A::tour_stage_1);
    CHECK(state.tour_race == 5);
    CHECK(apply_frontend_action(state, A::tour_stage_4).status == FrontendTransitionStatus::ignored);
}

// The Moon's sign appears with the first race there. It is the last control, so
// that the others keep their places in the list.
void moon() {
    const auto before = at_stage(69, S::tour_map, 0), after = at_stage(70, S::tour_map, 0);
    const auto without = frontend_controls(before), with = frontend_controls(after);
    CHECK(with.size() == without.size() + 1U);
    CHECK(std::ranges::equal(without, std::span(with).first(without.size()), {},
                             &FrontendControl::action, &FrontendControl::action));
    CHECK(with.back().action == A::tour_league_8);
    CHECK(frontend_widgets(after, with, -1).back().lamp == FrontendLamp::next);
    auto early = before;
    CHECK(apply_frontend_action(early, A::tour_league_8).status == FrontendTransitionStatus::ignored);
}

// The course map is drawn from its start whenever a league is opened.
void course_map() {
    auto state = at_stage(23, S::tour_map, 0);
    const auto restarts = state.course_preview_restarts;
    (void)apply_frontend_action(state, A::tour_continue);
    CHECK(state.screen == S::tour_league && state.course_preview_restarts == restarts + 1U);
    (void)apply_frontend_action(state, A::tour_open_map);
    (void)apply_frontend_action(state, A::tour_league_1);
    CHECK(state.screen == S::tour_league && state.course_preview_restarts == restarts + 2U);

    // The smaller route: its line covers the same part of the picture, ahead in
    // one color and drawn in the other.
    mcr::render::FrontendCourseSprite line{256, 4, {}};
    for (int x = 0; x < 256; ++x)
        for (std::uint8_t y = 0; y < 4U; ++y)
            line.pixels.push_back({static_cast<std::uint8_t>(x), y, 128,
                                   static_cast<std::uint8_t>(x)});
    std::vector<std::uint16_t> small(128U * 64U, 0x0000U);
    mcr::render::overlay_small_course_sprite(small, 128, 64, line, 128, true, {1.0F, 0.0F});
    CHECK(small[31U * 128U + 10U] == 0x423bU && small[32U * 128U + 10U] == 0x423bU);
    CHECK(small[31U * 128U + 100U] == 0xffffU);
    CHECK(small[30U * 128U + 10U] == 0 && small[33U * 128U + 10U] == 0);
    const auto before = small;
    mcr::render::overlay_small_course_sprite(small, 128, 63, line, 0, true, {}); // wrong size
    CHECK(small == before);
}

// The setup screen of the original only changes while the Tour is on.
void setup() {
    FrontendNavigationState state;
    state.driver_names[0] = "Alpha";
    state.screen = S::single_player_setup;
    const auto labels = [&] {
        std::vector<std::string> result;
        for (const auto &control : frontend_controls(state)) result.push_back(control.label);
        return result;
    };
    const std::vector<std::string> original{"",           "New Championship", "Load Championship",
                                            "Time Trial", "Ok",               "Cancel"};
    CHECK(labels() == original);
    CHECK(apply_frontend_action(state, A::select_new_tour).status !=
          FrontendTransitionStatus::selection_updated);
    CHECK(state.single_player_choice != SinglePlayerChoice::new_tour);
    state.tour_enabled = true;
    CHECK(labels().size() == original.size() + 2U);
    const auto controls = frontend_controls(state);
    for (std::size_t i = 0; i < controls.size(); ++i)
        for (std::size_t j = i + 1U; j < controls.size(); ++j)
            CHECK(!overlap(controls[i].bounds, controls[j].bounds));
    const auto resume = std::ranges::find(controls, A::select_continue_tour,
                                          &FrontendControl::action);
    CHECK(resume != controls.end() && !resume->enabled);
}

// Composing must not fail without art or without a Tour.
void compose() {
    mcr::formats::SystemFont font;
    font.line_height = 14;
    FrontendComposeAssets assets;
    assets.font = &font;
    const std::vector<std::uint16_t> scene(640U * 480U, 0x7befU);
    assets.scene = scene;
    assets.game_menu = scene;
    const auto picture = [&](const FrontendNavigationState &state) {
        mcr::render::FrontendCanvas canvas;
        compose_frontend_screen(canvas, assets, state,
                                frontend_widgets(state, frontend_controls(state), -1));
        return std::vector<std::uint16_t>(canvas.pixels().begin(), canvas.pixels().end());
    };
    for (const std::size_t stop : {0U, 23U, 69U, 75U, 80U}) {
        CHECK(picture(at_stage(stop, S::tour_map, 0)) != scene);
        CHECK(picture(at_stage(stop, S::tour_league, 0)) != scene);
    }
    FrontendNavigationState none;
    none.tour_enabled = true;
    none.screen = S::tour_map;
    (void)picture(none);
    none.screen = S::tour_league;
    (void)picture(none);
}

} // namespace

// The argument is the manifest of the package.
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    try {
        const auto package = std::filesystem::path(argv[1]).parent_path();
        const TourArt art(package);
        places = art.places;
        layout();
        pictures(art);
        packages(package);
        missing();
        stages();
        rounds();
        moon();
        course_map();
        setup();
        compose();
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}

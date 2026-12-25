// The World Tour screens without a window: where the signs are, what each
// control is allowed to do, and that every control can be reached with the
// arrow keys at every stage of the campaign.
#include "check.hpp"
#include "extra_league.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/tour_art.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/render/frontend_course_preview.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using namespace mcr::app::world_tour;
using mcr::render::FrontendRect;
using A = FrontendAction;
using K = FrontendWidgetKind;
using S = FrontendScreen;

// Of the asset package in this repository.
std::shared_ptr<const TourPlaces> places;
const Content extra = with_extra_league();

bool overlap(FrontendRect a, FrontendRect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

RaceOutcome race(std::size_t place) {
    RaceOutcome outcome;
    outcome.finished = true;
    outcome.place = static_cast<std::uint8_t>(place);
    outcome.race_ticks = 12345;
    outcome.best_lap = 2987;
    outcome.place_money = 900;
    outcome.extra_money = 1250;
    for (std::size_t i = 0; i < 8U; ++i)
        outcome.rows.push_back({(i + 9U - place) % 8U, "Player " + std::to_string(i),
                                static_cast<std::uint8_t>(i), 1, 2});
    return outcome;
}

WorldRef at(const Content &content, std::size_t number) {
    for (std::uint8_t league = 0; league < content.leagues.size(); ++league) {
        const auto worlds = content.leagues[league].worlds.size();
        if (number < worlds) return {league, static_cast<std::uint8_t>(number)};
        number -= worlds;
    }
    throw std::out_of_range("world");
}

// A campaign in which this many worlds are completed.
FrontendNavigationState at_stage(const Content &content, std::size_t done, S screen,
                                 std::optional<std::uint8_t> league = {}) {
    auto campaign = begin(content, mcr::simulation::CpuDifficulty::medium, {}, 0, 1500);
    FrontendNavigationState state;
    state.tour.content = &content;
    for (std::size_t i = 0; i < done; ++i)
        state.tour.result = settle(content, campaign, at(content, i), race(1));
    state.tour.enabled = true;
    state.tour.places = places;
    state.driver_names[0] = "Alpha";
    state.tour.campaigns[0] = std::make_shared<const Campaign>(campaign);
    state.tour.session = TourSession::running;
    show_frontend_campaign(state);
    mark_next_world(state);
    state.screen = screen;
    state.tour.home = screen == S::tour_map ? S::tour_map : S::tour_league;
    if (league && *league != state.tour.world.league) state.tour.world = {*league, 0};
    return state;
}

void layout(const Content &content) {
    // The Earth, then every league.
    std::vector<std::vector<FrontendRect>> pictures(1U + content.leagues.size());
    const auto add = [&](std::size_t picture, FrontendRect sign) {
        const auto plate = tour_sign_plate(sign);
        CHECK(sign.x >= 0 && sign.x + sign.width + 3 <= 640 && sign.y >= 0);
        CHECK(plate.y + plate.height < 430 && !overlap(plate, sign)); // above the buttons
        pictures[picture].push_back(plate);
        pictures[picture].push_back(sign);
    };
    for (std::uint8_t i = 0; i < content.leagues.size(); ++i) {
        add(0, tour_league_sign(*places, content, i));
        // The course, its facts, and what stands above them.
        pictures[i + 1U].push_back({292, 15, 348, 37});
        pictures[i + 1U].push_back(tour_course_map);
        pictures[i + 1U].push_back(tour_world_facts);
        pictures[i + 1U].push_back({14, 48, 200, 105});
        for (std::uint8_t j = 0; j < content.leagues[i].worlds.size(); ++j)
            add(i + 1U, tour_world_sign(*places, content, {i, j}));
    }
    pictures[0].push_back({430, 15, 210, 112});
    for (const auto &things : pictures)
        for (std::size_t i = 0; i < things.size(); ++i)
            for (std::size_t j = i + 1U; j < things.size(); ++j)
                if (overlap(things[i], things[j]))
                    throw std::runtime_error(
                        "picture " + std::to_string(&things - pictures.data()) + ": " +
                        std::to_string(things[i].x) + "," + std::to_string(things[i].y) + " and " +
                        std::to_string(things[j].x) + "," + std::to_string(things[j].y));
    // The course map has the shape of the original's.
    CHECK(tour_course_map.width == 2 * tour_course_map.height);
    // The dots over the Earth leave no gap, and lead from sign to sign.
    auto last = tour_road_dot(*places, 0);
    for (std::size_t i = 0; i <= tour_road_dots; ++i) {
        const auto dot = tour_road_dot(*places, i);
        CHECK(dot.x > 1 && dot.x < 638 && dot.y > 1 && dot.y < 430);
        CHECK(std::hypot(dot.x - last.x, dot.y - last.y) < 30);
        if (i % tour_dots_per_league == 0 && i < tour_road_dots)
            CHECK(tour_league_sign(*places, content, i / tour_dots_per_league).contains(dot.x, dot.y));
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
    auto state = at_stage(content(), 12, S::single_player_setup);
    state.tour.session = TourSession::none;
    state.tour.places.reset();
    const auto saved = state.tour.campaigns[0];
    for (const auto choice : {A::select_new_tour, A::select_continue_tour}) {
        CHECK(apply_frontend_action(state, choice).status ==
              FrontendTransitionStatus::selection_updated);
        CHECK(apply_frontend_action(state, A::confirm_single_player_setup).to ==
              S::unsupported_mode_notice);
        CHECK(state.tour.session == TourSession::none && state.tour.campaigns[0] == saved);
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
    const bool road = state.screen == S::tour_map || state.screen == S::tour_league;
    for (std::vector<int> open{first}; !open.empty();) {
        const int from = open.back();
        open.pop_back();
        for (const auto key :
             {FrontendKey::left, FrontendKey::right, FrontendKey::up, FrontendKey::down}) {
            const int to = road ? step_frontend_road_focus(state, controls, from, key)
                                : step_frontend_control_focus(controls, from,
                                                              frontend_focus_direction(key));
            CHECK(controls[static_cast<std::size_t>(to)].enabled);
            const auto sign = [&](int control) {
                return controls[static_cast<std::size_t>(control)].kind == K::sign;
            };
            // Left and right stay among the signs, or among the buttons.
            CHECK(key == FrontendKey::up || key == FrontendKey::down || sign(to) == sign(from));
            // Down leads to Continue or Start, and up to the chosen sign.
            if (road && sign(from) && !sign(to)) CHECK(to == first);
            if (road && !sign(from) && sign(to))
                CHECK(tour_sign(controls[static_cast<std::size_t>(to)].action) ==
                      (state.screen == S::tour_map ? state.tour.world.league
                                                   : state.tour.world.world));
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

void stages(const Content &content) {
    const auto all = world_count(content);
    for (std::size_t done = 0; done <= all; ++done) {
        const auto map = at_stage(content, done, S::tour_map);
        const auto &campaign = *frontend_campaign(map);
        const auto here = next(content, campaign);
        reachable(map);
        const auto controls = frontend_controls(map); // the signs show its labels
        const auto signs = frontend_widgets(map, controls, -1);
        std::size_t shown = 0;
        for (std::size_t league = 0; league < content.leagues.size(); ++league) {
            // Past the Earth there is no sign before the player gets there.
            if (league >= 7U && !open(content, campaign, league)) continue;
            const auto &sign = signs[shown++];
            const bool complete = completed(content, campaign, league);
            CHECK(sign.kind == K::sign && sign.label == content.leagues[league].label);
            CHECK(sign.enabled == open(content, campaign, league));
            CHECK(sign.lamp == (complete                          ? FrontendLamp::lit
                                : here && here->league == league ? FrontendLamp::next
                                                                  : FrontendLamp::dark));
        }
        CHECK(std::ranges::count(signs, K::sign, &FrontendWidget::kind) ==
              static_cast<std::ptrdiff_t>(shown));
        std::size_t first = 0;
        for (std::uint8_t league = 0; league < content.leagues.size(); ++league) {
            const auto worlds = content.leagues[league].worlds.size();
            if (open(content, campaign, league)) {
                const auto state = at_stage(content, done, S::tour_league, league);
                reachable(state);
                const auto widgets = frontend_widgets(state, frontend_controls(state), -1);
                int chosen = 0;
                for (std::size_t i = 0; i < worlds; ++i) {
                    CHECK(widgets[i].kind == K::sign && widgets[i].enabled == (first + i <= done));
                    CHECK(widgets[i].lamp == (first + i < done    ? FrontendLamp::lit
                                              : first + i == done ? FrontendLamp::next
                                                                  : FrontendLamp::dark));
                    chosen += widgets[i].selected;
                }
                CHECK(chosen == 1);
            }
            first += worlds;
        }
    }
}

// The screens after a race: no control is a dead end, Escape goes on, and the
// button that a screen opens with is the one that makes sense there.
void results() {
    auto state = at_stage(content(), 3, S::tour_result);
    const auto label = [&] {
        const auto controls = frontend_controls(state);
        return controls.at(static_cast<std::size_t>(frontend_default_focus(state, controls))).label;
    };
    reachable(state);
    CHECK(label() == "Continue" && frontend_escape_action(state) == A::tour_continue);
    state.tour.result->objective_met = state.tour.result->first_completion = false;
    CHECK(label() == "Race again");
    reachable(state);
    state = at_stage(content(), 5, S::tour_result);
    CHECK(state.tour.result->league_completed);
    CHECK(apply_frontend_action(state, A::tour_continue).to == S::tour_league_completed);
    reachable(state);
    CHECK(label() == "Continue" && frontend_escape_action(state) == A::tour_continue);
    CHECK(apply_frontend_action(state, A::tour_continue).to == S::tour_map);
    CHECK((state.tour.world == WorldRef{1, 0}) && state.tour.result);
    // The road to the new league lights up once.
    CHECK(apply_frontend_action(state, A::tour_continue).to == S::tour_league && !state.tour.result);
}

// The course map is drawn from its start whenever a league is opened.
void course_map() {
    auto state = at_stage(content(), 12, S::tour_map);
    const auto restarts = state.course_preview_restarts;
    (void)apply_frontend_action(state, A::tour_continue);
    CHECK(state.screen == S::tour_league && state.course_preview_restarts == restarts + 1U);
    (void)apply_frontend_action(state, A::tour_open_map);
    (void)apply_frontend_action(state, tour_sign_action(0));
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

// The setup screen of the original only changes while the World Tour is on.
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
    state.tour.enabled = true;
    CHECK(labels().size() == original.size() + 2U);
    const auto controls = frontend_controls(state);
    for (std::size_t i = 0; i < controls.size(); ++i)
        for (std::size_t j = i + 1U; j < controls.size(); ++j)
            CHECK(!overlap(controls[i].bounds, controls[j].bounds));
    const auto resume = std::ranges::find(controls, A::select_continue_tour,
                                          &FrontendControl::action);
    CHECK(resume != controls.end() && !resume->enabled);
}

// Composing must not fail without art, without a campaign or without a result.
void compose() {
    mcr::formats::SystemFont font;
    font.line_height = 14;
    FrontendComposeAssets assets;
    assets.font = &font;
    const std::vector<std::uint16_t> scene(640U * 480U, 0x7befU);
    assets.scene = scene;
    assets.game_menu = scene;
    // The lamps are the indicator of a radio button: dark, then lit.
    std::vector<std::uint16_t> lamps(144U, 0x2104U);
    lamps.resize(288U, 0x07e0U);
    assets.checkbox = lamps;
    const auto picture = [&](const FrontendNavigationState &state) {
        mcr::render::FrontendCanvas canvas;
        compose_frontend_screen(canvas, assets, state,
                                frontend_widgets(state, frontend_controls(state), -1));
        return std::vector<std::uint16_t>(canvas.pixels().begin(), canvas.pixels().end());
    };
    constexpr std::array screens{S::tour_map, S::tour_league, S::tour_result,
                                 S::tour_league_completed};
    for (const auto *content : {&mcr::app::world_tour::content(), &extra})
        for (const std::size_t done : {0U, 1U, 5U, 23U, 35U, 39U, 40U})
            for (const auto screen : screens)
                if (done != 0 || screen == S::tour_map || screen == S::tour_league)
                    CHECK(picture(at_stage(*content, done, screen)) != scene);
    // The signs of a finished league light up one after the other.
    const auto finished = at_stage(content(), 5, S::tour_league_completed);
    const auto lit = picture(finished);
    assets.tour_lights = 0;
    CHECK(picture(finished) != lit);
    assets.tour_lights = 5;
    CHECK(picture(finished) == lit);
    // And the road to the next, dot by dot.
    const auto map = at_stage(content(), 5, S::tour_map);
    const auto road = picture(map);
    assets.tour_road = std::pair{std::uint8_t{0}, std::size_t{4}};
    CHECK(picture(map) != road);
    assets.tour_road = std::pair{std::uint8_t{0}, std::size_t{99}};
    CHECK(picture(map) == road);
    FrontendNavigationState none;
    none.tour.enabled = true;
    for (const auto screen : screens) {
        none.screen = screen;
        (void)picture(none);
    }
}

} // namespace

// The argument is the manifest of the package.
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    return run_checks([&] {
        const auto package = std::filesystem::path(argv[1]).parent_path();
        const TourArt art(package);
        places = art.places;
        layout(content());
        layout(extra);
        pictures(art);
        packages(package);
        missing();
        stages(content());
        stages(extra);
        results();
        course_map();
        setup();
        compose();
    });
}

#include "screens.hpp"

#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/stats_view.hpp"
#include "mcr/app/tour_layout.hpp"

#include <algorithm>
#include <string>

// The screens of the World Tour. They are new, but put together from the
// original's own parts: the metal plates of the game menu (DAT 149), its
// buttons, radio lamps, frames and fonts, and the routes of its course maps.
namespace mcr::app::frontend::screens {
namespace {
using namespace world_tour;

// Parts of DAT 149 without the background around them.
constexpr Rect label_plate{65, 106, 97, 19};
constexpr Rect driver_plate{467, 48, 161, 28};
constexpr std::uint16_t faded = 0x8c71U;
constexpr std::uint16_t gold = 0xfe60U;
constexpr std::uint16_t green = 0x5fe8U;

void part(Canvas &canvas, const FrontendComposeAssets &assets, Rect from, int x, int y) {
    draw_shadow(canvas, {x, y, from.width, from.height});
    canvas.blit_part(assets.game_menu, render::frontend_width, from, x, y);
}

void title(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text, int left) {
    const Rect plate{left, 15, render::frontend_width - left, 37};
    // The original centres its titles a little right of its long plate.
    const int middle = left < 300 ? 474 : left + plate.width / 2;
    draw_shadow(canvas, plate);
    canvas.plate(plate);
    canvas.label(*assets.font, text, {middle - 160, 23, 320, 19});
}

void driver(Canvas &canvas, const FrontendComposeAssets &assets,
            const FrontendNavigationState &state, int x, int y) {
    part(canvas, assets, driver_plate, x, y);
    canvas.label(*assets.font, driver_name(state),
                 {x, y - 1, driver_plate.width - 1, driver_plate.height});
}

// A caption and its value, like the rows of the game menu.
void row(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view caption,
         std::string_view value, int x, int y) {
    const Rect box{x + 101, y, 96, 19};
    draw_shadow(canvas, box);
    canvas.plate(box);
    part(canvas, assets, label_plate, x, y);
    canvas.label(*assets.font, caption, {x + 2, y + 1, 96, 18});
    canvas.label(*assets.font, value, {x + 103, y + 1, 96, 18});
}

[[nodiscard]] std::string ordinal(unsigned place) {
    return std::to_string(place) + (place == 1U   ? "st"
                                    : place == 2U ? "nd"
                                    : place == 3U ? "rd"
                                                  : "th");
}

[[nodiscard]] std::string money(std::int32_t amount) { return std::to_string(amount) + " $"; }

[[nodiscard]] std::string share(std::size_t done, std::size_t all) {
    return std::to_string(done) + "/" + std::to_string(all);
}

// Text that ends or begins at a line instead of standing in the middle.
void left_text(Canvas &canvas, const formats::SystemFont &font, std::string_view text, int x, int y,
               std::uint16_t color = white) {
    canvas.text(font, text, x + 1, y + 1, black);
    canvas.text(font, text, x, y, color);
}
void right_text(Canvas &canvas, const formats::SystemFont &font, std::string_view text, int end,
                int y, std::uint16_t color = white) {
    left_text(canvas, font, text, end - Canvas::text_width(font, text), y, color);
}

// The line at the bottom, where the car selector describes its cars.
void line(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text) {
    constexpr Rect plate{7, 458, 626, 17};
    canvas.plate(plate);
    canvas.label(*assets.font, text, plate);
}

void shadows(Canvas &canvas, std::span<const FrontendWidget> widgets) {
    for (const auto &widget : widgets)
        draw_shadow(canvas, {widget.rect.x, widget.rect.y, widget.rect.width,
                             widget.kind == FrontendWidgetKind::special_small
                                 ? frontend_arrow_art_height
                                 : render::frontend_button_art_height});
}

void dot(Canvas &canvas, TourPoint at, bool done) {
    canvas.fill({at.x, at.y, 3, 3}, black);
    canvas.fill({at.x - 1, at.y - 1, 3, 3}, done ? white : faded);
}

// Ten dots to the next league, two for each world of the usual five.
void road(Canvas &canvas, const FrontendComposeAssets &assets, const TourPlaces &places,
          const Content &content, const Campaign &campaign) {
    for (std::size_t i = 0; i < tour_road_dots; ++i) {
        const auto league = i / tour_dots_per_league, step = i % tour_dots_per_league;
        if (step == 0 || league + 1U >= content.leagues.size()) continue;
        // The way to the Moon only appears once it can be reached.
        if (league + 1U == tour_earth_leagues && !open(content, campaign, tour_earth_leagues)) continue;
        const auto worlds = content.leagues[league].worlds.size();
        auto lit = completed(content, campaign, league)
                       ? tour_dots_per_league
                       : completed_worlds(content, campaign, league) * tour_dots_per_league / worlds;
        // The road to a league that has just opened lights up dot by dot.
        if (assets.tour_road && assets.tour_road->first == league)
            lit = std::min(lit, assets.tour_road->second);
        dot(canvas, tour_road_dot(places, i), step <= lit && lit != 0);
    }
}

[[nodiscard]] std::string league_text(const Content &content, const Campaign &campaign,
                                      std::size_t league) {
    const auto &definition = content.leagues[league];
    const auto name = definition.name + ". ";
    if (completed(content, campaign, league)) return name + "Completed! Race again?";
    if (!open(content, campaign, league))
        return name + "Complete " + content.leagues[league - 1U].name + " to open it!";
    return name + "Complete all " + std::to_string(definition.worlds.size()) + " worlds for " +
           money(definition.completion_reward) + "!";
}

[[nodiscard]] std::string world_text(const FrontendNavigationState &state, WorldRef ref) {
    const auto &content = *state.tour.content;
    const auto &world = *find(content, ref);
    const auto name = world.name + ". ";
    switch (frontend_world_state(state, ref)) {
    case WorldState::completed: {
        auto pay = "Completed! Race again for " + std::to_string(world.rewards.replay_percent) +
                   "% of the money";
        if (world.rewards.replay_bonus != 0) pay += " and " + money(world.rewards.replay_bonus);
        return name + pay + "!";
    }
    case WorldState::unlocked:
        return name + objective_text(world.objective) + " for " +
               money(world.rewards.first_completion) + "!";
    case WorldState::locked: break;
    }
    return name + "Complete " +
           (ref.world != 0 ? content.leagues[ref.league].worlds[ref.world - 1U].name
                           : content.leagues[ref.league - 1U].name) +
           " to open it!";
}

// What the player should know before the race, beside the course.
void world_card(Canvas &canvas, const FrontendComposeAssets &assets,
                const FrontendNavigationState &state, WorldRef ref) {
    const auto &world = *find(*state.tour.content, ref);
    const auto status = frontend_world_state(state, ref);
    constexpr auto map = tour_course_map, facts = tour_world_facts;
    draw_shadow(canvas, map);
    canvas.blit(assets.course_preview, map.width, map.height, map.x, map.y);
    draw_shadow(canvas, facts);
    canvas.plate(facts);
    canvas.label(*assets.font, world.name + ": " + objective_text(world.objective),
                 {facts.x, facts.y + 3, facts.width, 18}, white, 1);
    canvas.fill({facts.x + 8, facts.y + 22, facts.width - 16, 1}, faded);
    const auto *campaign = frontend_campaign(state);
    const auto *record = campaign ? campaign->record(world) : nullptr;
    const auto fact = [&](int column, int line, std::string_view caption, std::string_view value,
                          std::uint16_t color = white) {
        const int x = facts.x + 8 + 119 * column, y = facts.y + 28 + 17 * line;
        left_text(canvas, small(assets), caption, x, y, faded);
        right_text(canvas, small(assets), value, x + 111, y, color);
    };
    if (status == WorldState::completed) fact(0, 0, "Reward", "Paid", green);
    else fact(0, 0, "Reward", money(world.rewards.first_completion), gold);
    fact(0, 1, "Best place", record && record->best_place != 0 ? ordinal(record->best_place) : "-");
    fact(0, 2, "Races", std::to_string(record ? record->races : 0U));
    fact(1, 0, "Laps", std::to_string(world.laps));
    fact(1, 1, "Best time",
         record && record->race.ticks != 0 ? stat_clock(record->race.ticks) : "-");
    fact(1, 2, "Best lap", record && record->lap.ticks != 0 ? stat_clock(record->lap.ticks) : "-");
}

// The panel of the original's race results.
constexpr Rect panel{6, 43, 627, 379};

} // namespace

// The soft edge that the plates of the original's pictures throw.
void draw_shadow(Canvas &canvas, Rect area) {
    for (const int size : {3, 1}) {
        canvas.darken({area.x + 3, area.y + area.height, area.width - 3 + size, size}, 1U, 1U, 1U);
        canvas.darken({area.x + area.width, area.y + 3, size, area.height - 3}, 1U, 1U, 1U);
    }
}

void compose_tour_map(Canvas &canvas, const FrontendComposeAssets &assets,
                      const FrontendNavigationState &state,
                      std::span<const FrontendWidget> widgets) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign || !state.tour.places) return;
    const auto &content = *state.tour.content;
    const auto &places = *state.tour.places;
    title(canvas, assets, "World Tour", 377);
    driver(canvas, assets, state, 467, 48);
    row(canvas, assets, "Credits", money(state.championship_credits), 430, 84);
    row(canvas, assets, "Worlds",
        share(completed_worlds(content, *campaign), world_count(content)), 430, 108);
    road(canvas, assets, places, content, *campaign);
    shadows(canvas, widgets);
    for (std::size_t league = 0; league < content.leagues.size(); ++league) {
        if (!open(content, *campaign, league)) continue;
        const auto plate = tour_sign_plate(tour_league_sign(places, content, league));
        canvas.plate(plate);
        canvas.label(small(assets),
                     share(completed_worlds(content, *campaign, league),
                           content.leagues[league].worlds.size()),
                     plate, white, 1);
    }
    const auto ref = next(content, *campaign);
    line(canvas, assets,
         assets.tour_sign && *assets.tour_sign < content.leagues.size()
             ? league_text(content, *campaign, *assets.tour_sign)
         : ref ? league_text(content, *campaign, ref->league)
               : "World Tour completed! Every world stays open.");
}

void compose_tour_league(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state,
                         std::span<const FrontendWidget> widgets) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign || !frontend_tour_world(state) || !state.tour.places) return;
    const auto &content = *state.tour.content;
    const auto &places = *state.tour.places;
    const auto league = state.tour.world.league;
    const auto &definition = content.leagues[league];
    title(canvas, assets, definition.name, 292);
    driver(canvas, assets, state, 14, 48);
    row(canvas, assets, "Credits", money(state.championship_credits), 14, 86);
    row(canvas, assets, "Worlds",
        share(completed_worlds(content, *campaign, league), definition.worlds.size()), 14, 110);
    row(canvas, assets, "Bonus",
        completed(content, *campaign, league) ? "Paid" : money(definition.completion_reward), 14,
        134);
    // The world under the pointer, else the one that Start would start.
    const WorldRef shown{league, assets.tour_sign && *assets.tour_sign < definition.worlds.size()
                                     ? *assets.tour_sign
                                     : state.tour.world.world};
    world_card(canvas, assets, state, shown);
    shadows(canvas, widgets);
    // Below every world what to reach there, then the best place.
    for (std::uint8_t i = 0; i < definition.worlds.size(); ++i) {
        const auto plate = tour_sign_plate(tour_world_sign(places, content, {league, i}));
        const auto &world = definition.worlds[i];
        const auto *record = campaign->record(world);
        const bool done = frontend_world_state(state, {league, i}) == WorldState::completed;
        canvas.plate(plate);
        canvas.label(small(assets),
                     !done                              ? objective_label(world.objective)
                     : record && record->best_place != 0 ? ordinal(record->best_place)
                                                         : "Done",
                     plate, state.tour.world.world == i ? white : faded, 1);
    }
    line(canvas, assets, world_text(state, shown));
}

// One screen for the three ways a race can end. It says first what was
// reached and never what was lost.
void compose_tour_result(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state) {
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    if (!state.tour.result) return;
    const auto &settled = *state.tour.result;
    const auto &race = settled.outcome;
    const auto &content = *state.tour.content;
    const auto *world = find(content, settled.world);
    if (!world) return;
    const auto &font = *assets.font;
    const auto &tiny = small(assets);
    const auto goal = objective_text(world->objective);
    plate_label(canvas, font,
                settled.first_completion ? "World completed!"
                : settled.objective_met  ? "Goal reached again!"
                                         : "Race finished",
                {174, 58, 291, 24});
    canvas.label(font, content.leagues[settled.world.league].name + ", " + world->name,
                 {174, 86, 291, 20});

    // Who came where, on the left. The places that were enough are green.
    constexpr Rect board{26, 118, 270, 192};
    canvas.plate(board);
    const std::size_t enough = world->objective.kind == Objective::Kind::finish
                                   ? race.rows.size()
                                   : world->objective.places;
    for (std::size_t i = 0; i < race.rows.size() && i < 8U; ++i) {
        const auto &driver = race.rows[i];
        const int y = board.y + 8 + 23 * static_cast<int>(i);
        const bool self = driver.participant == 0;
        const auto color = self ? white : faded;
        if (self) canvas.plate({board.x + 2, y - 4, board.width - 4, 22});
        right_text(canvas, font, std::to_string(i + 1U) + ".", board.x + 36, y,
                   i < enough ? green : color);
        if (driver.paint < assets.rating_emblems.size() &&
            assets.rating_emblems[driver.paint].size() == 16U * 16U)
            canvas.blit(assets.rating_emblems[driver.paint], 16, 16, board.x + 48, y - 1);
        left_text(canvas, font, driver.name, board.x + 76, y, color);
    }

    // The player's race, then the money, on the right.
    constexpr int left = 318, end = 612;
    int y = 122;
    const auto fact = [&](std::string_view caption, std::string_view value, bool best = false,
                          std::uint16_t color = white) {
        left_text(canvas, font, caption, left, y, faded);
        right_text(canvas, font, value, end, y, color);
        if (best) left_text(canvas, tiny, "New best!", left + 108, y + 2, gold);
        y += 20;
    };
    fact("Goal", goal, false, settled.objective_met ? green : white);
    fact("Place", ordinal(race.place), settled.new_place);
    fact("Race time", stat_clock(race.race_ticks), settled.new_time);
    fact("Best lap", race.best_lap != 0 ? stat_clock(race.best_lap) : std::string("-"),
         settled.new_lap);
    y += 6;
    canvas.fill({left, y - 5, end - left, 1}, faded);
    y += 2;
    if (settled.objective_met) {
        const auto percent = std::to_string(world->rewards.replay_percent);
        fact(settled.first_completion ? std::string("Race money") : "Race money, " + percent + "%",
             money(settled.race_money));
        if (settled.first_completion) fact("World reward", money(settled.completion_reward));
        else if (settled.replay_bonus != 0) fact("Replay bonus", money(settled.replay_bonus));
        if (settled.league_completed) fact("League bonus", money(settled.league_reward));
        fact("Total", money(settled.paid()), false, gold);
    } else {
        fact("Race money", money(0));
    }
    fact("Credits", money(state.championship_credits));

    std::string news;
    if (settled.league_completed)
        news = content.leagues[settled.world.league].name + " is complete!";
    else if (settled.first_completion && settled.opened)
        news = find(content, *settled.opened)->name + " is open!";
    else if (settled.first_completion) news = "This world is complete!";
    else if (settled.objective_met) news = "Replays pay less than the first time.";
    else if (frontend_world_state(state, settled.world) == WorldState::completed)
        news = "This world stays complete. " + goal + " for money!";
    else news = goal + " to complete this world!";
    plate_label(canvas, font, news, {100, 324, 440, 22});
}

// The landscape of the league, or the Earth after the last one.
void compose_tour_league_completed(Canvas &canvas, const FrontendComposeAssets &assets,
                                   const FrontendNavigationState &state,
                                   std::span<const FrontendWidget> widgets) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign || !state.tour.places || !state.tour.result) return;
    const auto &settled = *state.tour.result;
    const auto &content = *state.tour.content;
    const auto &places = *state.tour.places;
    const auto league = settled.world.league;
    const auto &definition = content.leagues[league];
    const bool all = settled.campaign_completed;
    const Rect head = all ? Rect{110, 24, 420, 34} : Rect{60, 24, 520, 34};
    draw_shadow(canvas, head);
    canvas.plate(head);
    canvas.label(*assets.font, all ? "World Tour completed!" : definition.name + " completed!",
                 {head.x, head.y + 7, head.width, 20}, gold);
    if (all) road(canvas, assets, places, content, *campaign);
    // The signs light up one after the other.
    const auto count = all ? content.leagues.size() : definition.worlds.size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto place = all ? tour_league_sign(places, content, i)
                               : tour_world_sign(places, content,
                                                 {league, static_cast<std::uint8_t>(i)});
        const auto name = all ? content.leagues[i].label : std::to_string(i + 1U);
        draw_shadow(canvas, {place.x, place.y, place.width, render::frontend_button_art_height});
        draw_widget(canvas, assets,
                    {name, place, FrontendWidgetKind::sign, false, true, false, {}, false,
                     i < assets.tour_lights ? FrontendLamp::lit : FrontendLamp::dark});
    }
    const auto say = [&](std::string_view text, int y, std::uint16_t color = white) {
        const Rect plate{150, y, 340, 23};
        draw_shadow(canvas, plate);
        canvas.plate(plate);
        canvas.label(*assets.font, text, {plate.x, plate.y + 3, plate.width, 19}, color);
    };
    shadows(canvas, widgets);
    const int y = all ? 372 : 338; // below League C
    say("League bonus: " + money(settled.league_reward), y, gold);
    if (all) {
        say("All " + std::to_string(world_count(content)) + " worlds stay open.", y + 26);
    } else if (settled.opened && settled.opened->league != league) {
        say(content.leagues[settled.opened->league].name + " is open!", y + 28);
    }
}

} // namespace mcr::app::frontend::screens

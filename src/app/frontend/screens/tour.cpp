#include "screens.hpp"

#include "mcr/app/championship_tour.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/simulation/championship.hpp"

#include <algorithm>
#include <string>

// The two screens of the Championship Tour. They are new, but put together
// from the original's own parts: the metal plates of the game menu (DAT 149),
// its buttons, radio lamps and fonts, and the routes of its course maps.
namespace mcr::app::frontend::screens {
namespace {

// Parts of DAT 149 without the background around them.
constexpr Rect label_plate{65, 106, 97, 19};
constexpr Rect driver_plate{467, 48, 161, 28};
constexpr std::uint16_t faded = 0x8c71U;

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
    canvas.label(*assets.font, text, {middle - 96, 23, 192, 19});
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

// Short, like the original's words for its cars.
[[nodiscard]] std::string league_text(const ChampionshipTour &tour, std::uint8_t league) {
    const auto name = championship_league_name(league) + ". ";
    const auto &progress = tour.campaign.progress;
    switch (tour.league(league)) {
    case TourLeague::completed: return name + "Finished " + ordinal(tour.league_rank[league]) + "!";
    case TourLeague::current: {
        const auto places = simulation::championship_highlight_count(
            simulation::ChampionshipMode::single, league, progress.difficulty, {});
        return name + std::to_string(progress.race) + " of 10 races. " +
               (places == 1U ? "Winner takes all!" : "Best " + std::to_string(places) + " qualify!");
    }
    case TourLeague::open: return name + "Race again?";
    case TourLeague::locked: break;
    }
    return name + "Locked!";
}

[[nodiscard]] std::string race_text(const ChampionshipTour &tour, TourStop stop) {
    const auto name = "Stage " + std::to_string(stop.race % tour_stage_count + 1U) + ". ";
    const unsigned best = tour.records[stop.index()].best;
    switch (tour.access(stop)) {
    case TourAccess::campaign: return name + "Next race!";
    case TourAccess::unranked:
        return name + "Unranked race." + (best != 0 ? " Best place: " + ordinal(best) : "");
    case TourAccess::locked: break;
    }
    return name + "Locked!";
}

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
    const auto *tour = frontend_tour(state);
    if (!tour || !state.tour_places) return;
    const auto &places = *state.tour_places;
    title(canvas, assets, "Championship Tour", 377);
    driver(canvas, assets, state, 467, 48);
    const auto &progress = tour->campaign.progress;
    const auto next = tour->next();
    row(canvas, assets, "Credits", std::to_string(state.championship_credits) + " $", 430, 84);
    row(canvas, assets, "League",
        next ? championship_league_name(next->league) : std::string("Champion"), 430, 108);
    if (next)
        row(canvas, assets, "Rank",
            std::to_string(state.championship_menu_rank) + "/" + std::to_string(progress.race + 1) +
                ". race",
            430, 132);
    // The way to the Moon only appears once it can be reached.
    const auto driven = next ? next->index() : tour_race_count;
    const std::size_t dots = tour->league(7) == TourLeague::locked ? 60U : 70U;
    for (std::size_t race = 0; race < dots; ++race)
        if (race % 10U != 0) dot(canvas, tour_race_dot(places, race), race <= driven);
    shadows(canvas, widgets);
    for (std::uint8_t league = 0; league < 8U; ++league) {
        if (tour->league(league) != TourLeague::completed) continue;
        const auto plate = tour_sign_plate(tour_league_sign(places, league));
        canvas.plate(plate);
        canvas.label(small(assets), ordinal(tour->league_rank[league]), plate, white, 1);
    }
    line(canvas, assets,
         assets.tour_sign && *assets.tour_sign < 8U ? league_text(*tour, *assets.tour_sign)
         : next                                     ? league_text(*tour, next->league)
                : "Champion! Race again?");
}

void compose_tour_league(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state,
                         std::span<const FrontendWidget> widgets) {
    const auto *tour = frontend_tour(state);
    if (!tour || !state.tour_places) return;
    const auto &places = *state.tour_places;
    const auto league = state.tour_league;
    title(canvas, assets, championship_league_name(league), 292);
    driver(canvas, assets, state, 14, 48);
    const auto next = tour->next();
    const bool current = next && next->league == league;
    constexpr int left = 14;
    row(canvas, assets, "Credits", std::to_string(state.championship_credits) + " $", left, 86);
    if (current) {
        row(canvas, assets, "Points", std::to_string(state.championship_points[0]), left, 110);
        row(canvas, assets, "Rank",
            std::to_string(state.championship_menu_rank) + "/" + std::to_string(next->race + 1) +
                ". race",
            left, 134);
    } else if (tour->league_rank[league] != 0) {
        row(canvas, assets, "Rank", ordinal(tour->league_rank[league]), left, 110);
    }
    constexpr auto map = tour_course_map;
    draw_shadow(canvas, map);
    canvas.blit(assets.course_preview, map.width, map.height, map.x, map.y);
    shadows(canvas, widgets);
    // Below every stage its place in each round. The round that is chosen
    // above stands out.
    for (std::uint8_t stage = 0; stage < tour_stage_count; ++stage)
        for (std::uint8_t round = 0; round < tour_round_count; ++round) {
            const auto race = static_cast<std::uint8_t>(round * tour_stage_count + stage);
            const auto place = tour->records[TourStop{league, race}.index()].place;
            const auto plate = tour_round_plate(tour_stage_sign(places, league, stage), round);
            canvas.plate(plate);
            canvas.label(small(assets), place != 0 ? ordinal(place) : "-", plate,
                         state.tour_race / tour_stage_count == round ? white : faded, 1);
        }
    line(canvas, assets,
         race_text(*tour, {league, assets.tour_sign && *assets.tour_sign < tour_stage_count
                                       ? static_cast<std::uint8_t>(state.tour_race / tour_stage_count *
                                                                       tour_stage_count +
                                                                   *assets.tour_sign)
                                       : state.tour_race}));
}

} // namespace mcr::app::frontend::screens

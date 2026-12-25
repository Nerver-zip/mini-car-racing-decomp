#include "screens.hpp"

#include "mcr/app/stats_view.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>

// The statistics of a driver. New screens, put together from the original's
// own parts: its sliding window, tabs, buttons, list box, plates and fonts,
// the course maps, the turning car and the weapon icons of the garage.
namespace mcr::app::frontend::screens {
namespace {

using Font = formats::SystemFont;

constexpr std::uint16_t pale = 0xbdf7U;  // captions
constexpr std::uint16_t faded = 0x8c71U; // nothing to show
constexpr std::uint16_t gold = 0xfe60U;  // wins and records
constexpr std::uint16_t orange = 0xfb80U;
constexpr std::uint16_t separator = 0x4208U;
constexpr int line_height = 16;

void left(Canvas &canvas, const Font &font, std::string_view text, int x, int y,
          std::uint16_t color = white) {
    canvas.text(font, text, x + 1, y + 1, black);
    canvas.text(font, text, x, y, color);
}

void right(Canvas &canvas, const Font &font, std::string_view text, int x, int y,
           std::uint16_t color = white) {
    left(canvas, font, text, x - Canvas::text_width(font, text), y, color);
}

struct Pair {
    std::string_view caption;
    std::string value;
    std::uint16_t color = white;
};

// Captions on the left, values on the right, and a fine line below each.
int pairs(Canvas &canvas, const FrontendComposeAssets &assets, int x, int y, int width,
          std::initializer_list<Pair> rows) {
    const auto &font = small(assets);
    for (const auto &row : rows) {
        const bool none =
            row.value == stat_nothing || row.value == "0" || row.value.starts_with("0 ");
        left(canvas, font, row.caption, x + 2, y + 1, pale);
        right(canvas, font, row.value, x + width - 3, y + 1, none ? faded : row.color);
        canvas.fill({x, y + line_height - 1, width, 1}, separator);
        y += line_height;
    }
    return y;
}

void heading(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text, Rect at) {
    canvas.plate(at);
    canvas.label(*assets.font, text, at, white, 1);
}

// A number that deserves a place of its own.
void tile(Canvas &canvas, const FrontendComposeAssets &assets, Rect at, std::string_view caption,
          std::string_view value, std::uint16_t color = white) {
    draw_shadow(canvas, at);
    canvas.plate(at);
    canvas.label(small(assets), caption, {at.x, at.y + 6, at.width, 12}, pale, 1);
    canvas.label(*assets.font, value, {at.x, at.y + 24, at.width, 18}, color, 1);
}

void bar(Canvas &canvas, Rect at, StatValue part, StatValue whole, std::uint16_t color) {
    canvas.fill(at, black);
    if (whole == 0 || part == 0) return;
    const auto filled = static_cast<int>(static_cast<double>(part) / static_cast<double>(whole) *
                                             at.width + 0.5);
    canvas.fill({at.x, at.y, std::clamp(filled, 1, at.width), at.height}, color);
}

void picture_box(Canvas &canvas) {
    draw_shadow(canvas, stats_picture);
    canvas.fill(stats_picture, black);
}

void map(Canvas &canvas, const FrontendComposeAssets &assets, const std::string &name) {
    picture_box(canvas);
    canvas.blit(assets.course_preview, stats_picture.width, stats_picture.height, stats_picture.x,
                stats_picture.y);
    heading(canvas, assets, name,
            {stats_picture.x, stats_picture.y + stats_picture.height - 20, stats_picture.width, 20});
}

void car(Canvas &canvas, const FrontendComposeAssets &assets, const std::string &name) {
    picture_box(canvas);
    canvas.cutout(assets.vehicle_preview, assets.vehicle_preview_width,
                  assets.vehicle_preview_height, stats_car);
    heading(canvas, assets, name,
            {stats_picture.x, stats_picture.y + stats_picture.height - 20, stats_picture.width, 20});
}

struct Column {
    std::string_view caption;
    int x{}; // the right edge, inside the list
};

// The box of the driver lists, with columns. Returns the inside of each row.
template <typename Row>
void list(Canvas &canvas, const FrontendComposeAssets &assets, const FrontendNavigationState &state,
          std::span<const FrontendWidget> widgets, std::string_view first,
          std::initializer_list<Column> columns, Row &&row) {
    const auto rows = stats_rows(state.stats);
    const auto shown = static_cast<int>(std::min(rows.size(), stats_list_rows));
    const Rect box{stats_list.x, stats_list.y, stats_list.width, shown * stats_row_height + 10};
    const bool focused = std::any_of(widgets.begin(), widgets.end(), [](const auto &widget) {
        return widget.kind == FrontendWidgetKind::list && widget.focused;
    });
    left(canvas, small(assets), first, box.x + 8, box.y - 14, pale);
    for (const auto &column : columns)
        right(canvas, small(assets), column.caption, box.x + column.x, box.y - 14, pale);
    canvas.fill({box.x + 1, box.y + 1, box.width - 2, box.height - 2}, black);
    canvas.frame(assets.widgets, box);
    for (int i = 0; i < shown; ++i) {
        const auto index = rows[static_cast<std::size_t>(state.stats.top + i)];
        const Rect inside{box.x + 5, box.y + 5 + i * stats_row_height, box.width - 10,
                          stats_row_height};
        if (index == stats_row_chosen(state.stats))
            canvas.fill(inside, focused ? 0xf800U : 0xa000U);
        canvas.fill({inside.x, inside.y + inside.height, inside.width, 1}, separator);
        row(index, inside);
    }
    if (static_cast<int>(rows.size()) > shown) {
        // How much of the list is shown, and which part.
        const int height = box.height - 10, all = static_cast<int>(rows.size());
        canvas.fill({box.x + box.width - 8, box.y + 5, 3, height}, separator);
        canvas.fill({box.x + box.width - 8, box.y + 5 + state.stats.top * height / all, 3,
                     shown * height / all},
                    pale);
    }
}

[[nodiscard]] std::uint16_t played(StatValue times) { return times == 0 ? faded : white; }

void overview(Canvas &canvas, const FrontendComposeAssets &assets, const DriverHistory &history) {
    const auto &stats = history.stats;
    const auto all = stat_sum(stats), races = stat_sum(stats, StatScope::races),
               matches = stat_sum(stats, StatScope::matches);
    const std::array<std::pair<std::string_view, std::pair<std::string, std::uint16_t>>, 12> tiles{{
        {"Races", {stat_number(races.started), white}},
        {"Races won", {stat_number(races.wins), gold}},
        {"Win rate", {stat_percent(races.wins, races.placed), white}},
        {"Podiums", {stat_number(races.podiums), white}},
        {"Fun matches", {stat_number(matches.started), white}},
        {"Matches won", {stat_number(matches.wins), gold}},
        {"Cars destroyed", {stat_number(all.kills), white}},
        {"Destroyed / lost", {stat_ratio(all.kills, all.deaths), white}},
        {"Time played", {stat_duration(all.play_ticks), white}},
        {"Distance", {stat_distance(all.distance), white}},
        {"Money earned", {stat_money(stats.settled.earned()), white}},
        {"Wins in a row", {stat_number(stats.races.best), gold}},
    }};
    for (std::size_t i = 0; i < tiles.size(); ++i)
        tile(canvas, assets,
             {150 + static_cast<int>(i % 2U) * 108, 92 + static_cast<int>(i / 2U) * 58, 103, 48},
             tiles[i].first, tiles[i].second.first, tiles[i].second.second);
    const auto vehicle = favorite_vehicle(stats);
    const auto course = favorite_course(stats);
    const auto weapon = favorite_weapon(stats);
    if (vehicle) {
        car(canvas, assets, std::string(stat_vehicle_name(*vehicle)));
        left(canvas, small(assets), "Favourite car", stats_picture.x + 6, stats_picture.y + 5, pale);
    } else {
        picture_box(canvas);
        canvas.label(*assets.font, "No races yet!", stats_picture, faded, 1);
    }
    const auto *lap = course ? stats_best_lap(stats, *course) : nullptr;
    const auto league = stats.totals.best_league;
    pairs(canvas, assets, stats_picture.x, 228, stats_picture.width,
          {{"Favourite track", course ? stat_course_name(*course) : std::string(stat_nothing)},
           {"Best lap there", lap ? stat_clock(lap->ticks) : std::string(stat_nothing), gold},
           {"Favourite weapon",
            weapon ? std::string(stat_weapons[*weapon].name) : std::string(stat_nothing)},
           {"Top speed", all.top_speed ? stat_speed(all.top_speed) : std::string(stat_nothing)},
           {"Laps", stat_number(all.laps)},
           {"Highest league", league ? championship_league_name(static_cast<std::uint8_t>(league - 1U))
                                     : std::string(stat_nothing)},
           {"Titles on the Moon", stat_number(stats.totals.moon_titles), gold},
           {"Practice", stat_duration(stats.modes[static_cast<std::size_t>(StatMode::practice)]
                                          .play_ticks)},
           {"Statistics since", stat_date(history.since)},
           {"Last race", stat_date(all.last_played)}});
}

void racing(Canvas &canvas, const FrontendComposeAssets &assets, const DriverStats &stats) {
    const auto races = stat_sum(stats, StatScope::races), all = stat_sum(stats);
    const auto &totals = stats.totals;
    heading(canvas, assets, "Races", {150, 92, 212, 20});
    pairs(canvas, assets, 150, 116, 212,
          {{"Started", stat_number(races.started)},
           {"Finished", stat_number(races.finished)},
           {"Not finished", stat_number(races.abandoned)},
           {"Won", stat_number(races.wins), gold},
           {"Win rate", stat_percent(races.wins, races.placed)},
           {"Podiums", stat_number(races.podiums)},
           {"Average place", stat_average(races.place_sum, races.placed)},
           {"Laps", stat_number(races.laps)},
           {"Wins in a row now", stat_number(stats.races.last)},
           {"Most wins in a row", stat_number(stats.races.best), gold},
           {"Races without a loss", stat_number(totals.clean_races)},
           {"Drivers lapped", stat_number(totals.lappings)},
           {"Best comeback", totals.comeback ? "+" + stat_number(totals.comeback)
                                             : std::string(stat_nothing)},
           {"Time in front", stat_duration(totals.lead_ticks)},
           {"Least armor at a win", totals.narrowest_win
                                        ? std::to_string(totals.narrowest_win) + "%"
                                        : std::string(stat_nothing)},
           {"Longest race", totals.longest_race ? stat_clock(totals.longest_race)
                                                : std::string(stat_nothing)},
           {"False starts", stat_number(totals.false_starts)}});
    heading(canvas, assets, "Places", {370, 92, 256, 20});
    const auto most = *std::max_element(stats.places.begin(), stats.places.end());
    for (std::size_t i = 0; i < stats.places.size(); ++i) {
        constexpr int height = 78;
        const int x = 370 + 32 * static_cast<int>(i);
        const Rect box{x + 3, 128, 26, height};
        canvas.fill(box, black);
        const auto count = stats.places[i];
        const int filled = most == 0 || count == 0
                               ? 0
                               : std::max(1, static_cast<int>(static_cast<double>(count) /
                                                              static_cast<double>(most) * height));
        canvas.fill({box.x, box.y + height - filled, box.width, filled},
                    i == 0 ? gold : i < 3 ? orange : 0x8410U);
        canvas.label(small(assets), count < 100'000 ? std::to_string(count) : std::string("+"),
                     {x - 4, 114, 40, 12}, played(count), 1);
        canvas.label(small(assets), std::to_string(i + 1U) + ".", {x, 208, 32, 12}, pale, 1);
    }
    heading(canvas, assets, "Driving", {370, 226, 256, 20});
    pairs(canvas, assets, 370, 250, 256,
          {{"Distance", stat_distance(all.distance)},
           {"Time at the wheel", stat_duration(all.drive_ticks)},
           {"Average speed", all.drive_ticks ? stat_speed(all.distance * 120U / all.drive_ticks)
                                             : std::string(stat_nothing)},
           {"Top speed", all.top_speed ? stat_speed(all.top_speed) : std::string(stat_nothing), gold},
           {"Jumps", stat_number(totals.jumps)},
           {"Longest jump", totals.longest_jump ? stat_distance(totals.longest_jump)
                                                : std::string(stat_nothing), gold},
           {"In the air", stat_duration(totals.air_ticks)},
           {"In reverse", stat_distance(totals.reverse_distance)},
           {"Fastest in reverse", totals.reverse_speed ? stat_speed(totals.reverse_speed)
                                                       : std::string(stat_nothing)},
           {"Nitro used", stat_number(totals.nitros)},
           {"Jumpjets used", stat_number(totals.jumpjets)}});
}

void combat(Canvas &canvas, const FrontendComposeAssets &assets, const DriverStats &stats) {
    const auto all = stat_sum(stats);
    const auto &totals = stats.totals;
    constexpr int width = 152;
    pairs(canvas, assets, 150, 90, width,
          {{"Destroyed", stat_number(all.kills), gold},
           {"  of players", stat_number(totals.human_kills)},
           {"  of the computer", stat_number(totals.computer_kills)},
           {"Destroyed / lost", stat_ratio(all.kills, all.deaths), gold},
           {"Damage done", stat_number(totals.damage_dealt)},
           {"Damage taken", stat_number(totals.damage_taken)}});
    pairs(canvas, assets, 312, 90, width,
          {{"Own cars lost", stat_number(all.deaths)},
           {"  to players", stat_number(totals.deaths_by_human)},
           {"  to the computer", stat_number(totals.deaths_by_computer)},
           {"  to own weapons", stat_number(totals.deaths_by_self)},
           {"  to the track", stat_number(totals.deaths_by_course)},
           {"  by false starts", stat_number(totals.deaths_by_false_start)}});
    pairs(canvas, assets, 474, 90, width,
          {{"Most without a loss", stat_number(totals.best_streak), gold},
           {"Most at one stroke", stat_number(totals.best_multikill), gold},
           {"Most in a race", stat_number(totals.best_race_kills)},
           {"Most in a match", stat_number(totals.best_match_kills)},
           {"Multiple strokes", stat_number(totals.multikills)},
           {"Revenges", stat_number(totals.revenges)}});
    const auto &font = small(assets);
    const auto favorite = favorite_weapon(stats);
    constexpr std::array<Column, 4> columns{
        {{"Shots", 346}, {"Hits", 420}, {"Destroyed", 512}, {"Damage", 616}}};
    canvas.plate({150, 192, 476, 16});
    left(canvas, font, "Weapon", 172, 194, pale);
    for (const auto &column : columns) right(canvas, font, column.caption, column.x, 194, pale);
    for (std::size_t i = 0; i < stat_weapon_count; ++i) {
        const auto &weapon = stats.weapons[i];
        const int y = 209 + 15 * static_cast<int>(i);
        const bool none = weapon == StatWeapon{};
        if (i < stat_ramming) {
            canvas.blit(assets.equipment_icons[i], 16, 16, 151, y);
            if (none) canvas.darken({151, y, 16, 16}, 2U, 2U, 2U);
        }
        const auto color = none ? faded : favorite == i ? gold : white;
        left(canvas, font, stat_weapons[i].name, 172, y + 1, color);
        const std::array<StatValue, 4> values{weapon.uses, weapon.hits, weapon.kills, weapon.damage};
        for (std::size_t c = 0; c < columns.size(); ++c)
            // A car has no trigger for ramming.
            right(canvas, font,
                  c == 0 && i == stat_ramming ? std::string(stat_nothing) : stat_number(values[c]),
                  columns[c].x, y + 1, values[c] == 0 ? faded : color);
        canvas.fill({168, y + 14, 458, 1}, separator);
    }
}

void economy(Canvas &canvas, const FrontendComposeAssets &assets, const DriverStats &stats) {
    const auto &font = small(assets);
    const auto &money = stats.settled;
    const auto account = [&](int x, std::string_view name, StatValue total, std::uint16_t color,
                             std::initializer_list<std::pair<std::string_view, StatValue>> parts) {
        heading(canvas, assets, name, {x, 92, 232, 20});
        canvas.label(*assets.font, stat_money(total), {x, 114, 232, 22}, color, 1);
        int y = 140;
        for (const auto &[caption, value] : parts) {
            left(canvas, font, caption, x + 2, y, pale);
            right(canvas, font, stat_money(value), x + 229, y, played(value));
            bar(canvas, {x + 2, y + 14, 228, 5}, value, total, color);
            y += 25;
        }
    };
    StatValue income = money.earned();
    stat_add(income, money.sales());
    account(150, "Money in", income, gold,
            {{"Places in the finish", money.places},
             {"Destroyed cars", money.kills},
             {"Money bags", money.pickups},
             {"Lapped drivers", money.lappings},
             {"World Tour rewards", money.rewards},
             {"Cars sold", money.sold_vehicles},
             {"Equipment sold", money.sold_equipment}});
    account(394, "Money out", money.spent(), orange,
            {{"Cars", money.vehicles},
             {"Motor and armor and tires", money.upgrades},
             {"Weapons and equipment", money.equipment}});
    StatLedger pending;
    for (const auto &running : stats.pending) pending.merge(running);
    pairs(canvas, assets, 394, 220, 232,
          {{"Most money at once", stat_money(stats.totals.highest_balance), gold},
           {"Best prize of a race", stat_money(stats.totals.best_reward), gold},
           {"Still to be settled", stat_money(pending.earned())},
           {"Lost with a league", stat_money(stats.lost.earned())}});
    canvas.plate({150, 298, 476, 16});
    left(canvas, font, "Car", 158, 300, pale);
    right(canvas, font, "Bought", 300, 300, pale);
    right(canvas, font, "Sold", 362, 300, pale);
    left(canvas, font, "Car", 402, 300, pale);
    right(canvas, font, "Bought", 544, 300, pale);
    right(canvas, font, "Sold", 606, 300, pale);
    for (std::size_t i = 0; i < stat_vehicle_count; ++i) {
        const int x = i < 4 ? 158 : 402, y = 318 + 18 * static_cast<int>(i % 4U);
        left(canvas, font, stat_vehicle_name(i), x, y, played(money.bought[i]));
        right(canvas, font, stat_number(money.bought[i]), x + 142, y, played(money.bought[i]));
        right(canvas, font, stat_number(money.sold[i]), x + 204, y, played(money.sold[i]));
    }
    canvas.plate({150, 398, 476, 34});
    canvas.label(font, "Prizes and purchases of a Championship count with its league.",
                 {150, 402, 476, 12}, pale, 1);
    canvas.label(font, "A league that is failed takes them back.", {150, 416, 476, 12}, pale, 1);
}

void vehicles(Canvas &canvas, const FrontendComposeAssets &assets,
              const FrontendNavigationState &state, std::span<const FrontendWidget> widgets,
              const DriverStats &stats) {
    const auto &font = small(assets);
    const auto chosen = std::min<std::size_t>(state.stats.vehicle, stat_vehicle_count - 1U);
    heading(canvas, assets, "Garage", {150, 92, 212, 20});
    list(canvas, assets, state, widgets, "Car", {{"Races", 150}, {"Wins", 200}},
         [&](std::uint8_t i, Rect at) {
             const auto &row = stats.vehicles[i];
             const auto color = played(row.started);
             left(canvas, font, stat_vehicle_name(i), at.x + 4, at.y + 1, color);
             right(canvas, font, stat_number(row.started), at.x + 145, at.y + 1, color);
             right(canvas, font, stat_number(row.wins), at.x + 195, at.y + 1, color);
         });
    car(canvas, assets, std::string(stat_vehicle_name(chosen)));
    const auto &row = stats.vehicles[chosen];
    const auto x = stats_picture.x;
    pairs(canvas, assets, x, 224, stats_picture.width,
          {{"Races and matches", stat_number(row.started)},
           {"Finished", stat_number(row.finished)},
           {"Won", stat_number(row.wins), gold},
           {"Win rate", stat_percent(row.wins, row.placed)},
           {"Podiums", stat_number(row.podiums)},
           {"Destroyed / lost", stat_number(row.kills) + " / " + stat_number(row.deaths)},
           {"Laps", stat_number(row.laps)},
           {"Time at the wheel", stat_duration(row.drive_ticks)},
           {"Distance", stat_distance(row.distance)},
           {"Top speed", row.top_speed ? stat_speed(row.top_speed) : std::string(stat_nothing), gold},
           {"Bought / sold", stat_number(stats.settled.bought[chosen]) + " / " +
                                 stat_number(stats.settled.sold[chosen])},
           {"Last time", stat_date(row.last_played)}});
    int y = 286;
    heading(canvas, assets, "Best laps with this car", {150, y, 212, 20});
    y += 24;
    std::vector<const StatTime *> laps;
    for (std::size_t course = 0; course < stat_course_count; ++course)
        if (const auto *lap = stats_best_lap(stats, course); lap && lap->vehicle == chosen)
            laps.push_back(lap);
    std::stable_sort(laps.begin(), laps.end(),
                     [](const auto *a, const auto *b) { return a->date > b->date; });
    if (laps.empty())
        canvas.label(font, "None yet. Take it for a drive!", {150, y + 4, 212, 12}, faded, 1);
    for (std::size_t i = 0; i < std::min<std::size_t>(laps.size(), 6); ++i, y += line_height) {
        left(canvas, font, stat_course_name(laps[i]->course), 154, y + 1, white);
        right(canvas, font, stat_clock(laps[i]->ticks), 358, y + 1, gold);
        canvas.fill({150, y + line_height - 1, 212, 1}, separator);
    }
    left(canvas, font, "Time at the wheel", 152, 412, pale);
    right(canvas, font, stat_percent(row.drive_ticks, stat_sum(stats).drive_ticks), 359, 412, white);
    bar(canvas, {152, 426, 208, 6}, row.drive_ticks, stat_sum(stats).drive_ticks, gold);
}

// Two columns of short pairs below a picture.
int details(Canvas &canvas, const FrontendComposeAssets &assets, int y,
            std::initializer_list<Pair> first, std::initializer_list<Pair> second) {
    pairs(canvas, assets, stats_picture.x, y, 124, first);
    return pairs(canvas, assets, stats_picture.x + 132, y, 124, second);
}

void tracks(Canvas &canvas, const FrontendComposeAssets &assets,
            const FrontendNavigationState &state, std::span<const FrontendWidget> widgets,
            const DriverStats &stats) {
    const auto &font = small(assets);
    const auto chosen = std::min<std::size_t>(state.stats.course, stat_course_count - 1U);
    list(canvas, assets, state, widgets, "Track", {{"Races", 100}, {"Wins", 140}, {"Best lap", 201}},
         [&](std::uint8_t i, Rect at) {
             const auto &row = stats.courses[i];
             const auto *lap = stats_best_lap(stats, i);
             const auto color = row.started || lap ? white : faded;
             left(canvas, font, stat_course_short(i), at.x + 4, at.y + 1, color);
             right(canvas, font, stat_number(row.started), at.x + 95, at.y + 1, color);
             right(canvas, font, stat_number(row.wins), at.x + 135, at.y + 1, color);
             right(canvas, font, stat_clock(lap ? lap->ticks : 0), at.x + 196, at.y + 1, color);
         });
    map(canvas, assets, stat_course_name(chosen));
    const auto &row = stats.courses[chosen];
    int y = details(canvas, assets, 224,
                    {{"Races", stat_number(row.started)},
                     {"Finished", stat_number(row.finished)},
                     {"Laps", stat_number(row.laps)},
                     {"Destr. / lost", row.kills || row.deaths ? stat_number(row.kills) + " / " +
                                                                    stat_number(row.deaths)
                                                              : std::string(stat_nothing)},
                     {"Time", stat_duration(row.play_ticks)},
                     {"Top speed", row.top_speed ? stat_speed(row.top_speed)
                                                 : std::string(stat_nothing)}},
                    {{"Won", stat_number(row.wins), gold},
                     {"Podiums", stat_number(row.podiums)},
                     {"Best place", row.best_place ? stat_number(row.best_place) + "."
                                                   : std::string(stat_nothing), gold},
                     {"Average place", stat_average(row.place_sum, row.placed)},
                     {"Distance", stat_distance(row.distance)},
                     {"Last", stat_date(row.last_played)}});
    y += 4;
    heading(canvas, assets, "Personal bests", {stats_picture.x, y, stats_picture.width, 18});
    y += 20;
    std::vector<const StatTime *> bests;
    for (const auto &time : stats.times)
        if (time.course == chosen) bests.push_back(&time);
    // Laps first, then the latest ones.
    std::stable_sort(bests.begin(), bests.end(), [](const auto *a, const auto *b) {
        return std::pair{a->laps != 0, b->date} < std::pair{b->laps != 0, a->date};
    });
    if (bests.empty())
        canvas.label(font, "Not driven yet!", {stats_picture.x, y + 12, stats_picture.width, 12},
                     faded, 1);
    for (std::size_t i = 0; i < std::min<std::size_t>(bests.size(), 3); ++i, y += 28) {
        const auto &time = *bests[i];
        const int end = stats_picture.x + stats_picture.width - 3;
        left(canvas, font, stat_time_name(time), stats_picture.x + 2, y, white);
        right(canvas, font, stat_clock(time.ticks), end, y, gold);
        left(canvas, font,
             time.imported ? std::string_view("From the original's records")
                           : stat_vehicle_name(time.vehicle),
             stats_picture.x + 10, y + 13, pale);
        right(canvas, font, stat_date(time.date), end, y + 13, pale);
        canvas.fill({stats_picture.x, y + 26, stats_picture.width, 1}, separator);
    }
}

void arenas(Canvas &canvas, const FrontendComposeAssets &assets,
            const FrontendNavigationState &state, std::span<const FrontendWidget> widgets,
            const DriverStats &stats) {
    const auto &font = small(assets);
    const auto chosen = std::min<std::size_t>(state.stats.arena, stat_arena_count - 1U);
    heading(canvas, assets, "Fun tracks", {150, 92, 212, 20});
    list(canvas, assets, state, widgets, "Track", {{"Matches", 150}, {"Wins", 200}},
         [&](std::uint8_t i, Rect at) {
             const auto &row = stats.arenas[i];
             const auto color = played(row.started);
             left(canvas, font, stat_arena_name(i), at.x + 4, at.y + 1, color);
             right(canvas, font, stat_number(row.started), at.x + 145, at.y + 1, color);
             right(canvas, font, stat_number(row.wins), at.x + 195, at.y + 1, color);
         });
    map(canvas, assets, stat_arena_name(chosen));
    const auto &row = stats.arenas[chosen];
    details(canvas, assets, 226,
            {{"Matches", stat_number(row.started)},
             {"Finished", stat_number(row.finished)},
             {"Win rate", stat_percent(row.wins, row.placed)},
             {"Destroyed", stat_number(row.kills)},
             {"Ratio", stat_ratio(row.kills, row.deaths)},
             {"Best score", stat_number(row.best_score), gold},
             {"Flags brought", stat_number(row.captures)},
             {"Flag held", stat_duration(row.flag_ticks)},
             {"Time", stat_duration(row.play_ticks)},
             {"Distance", stat_distance(row.distance)}},
            {{"Won", stat_number(row.wins), gold},
             {"Podiums", stat_number(row.podiums)},
             {"Average place", stat_average(row.place_sum, row.placed)},
             {"Lost cars", stat_number(row.deaths)},
             {"Most destr.", stat_number(row.best_kills), gold},
             {"Survived", stat_duration(row.survival)},
             {"Top speed", row.top_speed ? stat_speed(row.top_speed) : std::string(stat_nothing)},
             {"Longest flag", stat_duration(row.longest_flag)},
             {"Driven", stat_duration(row.drive_ticks)},
             {"Last", stat_date(row.last_played)}});
    int y = 336;
    canvas.plate({150, y, 212, 16});
    left(canvas, font, "Fun-Mode", 154, y + 2, pale);
    right(canvas, font, "Matches", 305, y + 2, pale);
    right(canvas, font, "Wins", 355, y + 2, pale);
    y += 20;
    for (const auto mode : {StatMode::lan_deathmatch, StatMode::lan_capture_flag,
                            StatMode::lan_keep_flag, StatMode::practice}) {
        const auto &total = stats.modes[static_cast<std::size_t>(mode)];
        const auto color = played(total.started);
        left(canvas, font, info(mode).name, 154, y, color);
        right(canvas, font, stat_number(total.started), 305, y, color);
        right(canvas, font, info(mode).contest ? stat_number(total.wins) : std::string(stat_nothing),
              355, y, color);
        canvas.fill({150, y + 14, 212, 1}, separator);
        y += line_height;
    }
}

void modes(Canvas &canvas, const FrontendComposeAssets &assets, const DriverStats &stats) {
    const auto &font = small(assets);
    const auto table = [&](int y, std::string_view first, std::span<const Column> columns) {
        canvas.plate({150, y, 476, 16});
        left(canvas, font, first, 154, y + 2, pale);
        for (const auto &column : columns) right(canvas, font, column.caption, column.x, y + 2, pale);
    };
    constexpr std::array<Column, 6> heads{{{"Started", 316},
                                           {"Finished", 374},
                                           {"Won", 420},
                                           {"Win rate", 478},
                                           {"Destroyed", 544},
                                           {"Time played", 622}}};
    table(92, "Mode", heads);
    int y = 111;
    for (std::size_t i = 0; i < stat_mode_count; ++i, y += 17) {
        const auto &row = stats.modes[i];
        const auto &mode = stat_modes[i];
        const auto color = played(row.started);
        const std::array<std::string, 6> values{
            stat_number(row.started),
            stat_number(row.finished),
            mode.contest ? stat_number(row.wins) : std::string(stat_nothing),
            mode.contest ? stat_percent(row.wins, row.placed) : std::string(stat_nothing),
            mode.contest ? stat_number(row.kills) : std::string(stat_nothing),
            stat_duration(row.play_ticks)};
        left(canvas, font, mode.name, 154, y, color);
        for (std::size_t c = 0; c < heads.size(); ++c)
            right(canvas, font, values[c], heads[c].x, y, color);
        canvas.fill({150, y + 14, 476, 1}, separator);
    }
    constexpr std::array<Column, 4> campaign{
        {{"Started", 316}, {"Leagues passed", 420}, {"Leagues failed", 524}, {"Titles", 622}}};
    table(322, "Championship", campaign);
    y = 341;
    for (std::size_t i = 0; i < stat_campaign_count; ++i, y += 17) {
        const auto &row = stats.seasons[i];
        const auto color = played(row.started + row.qualified + row.failed);
        left(canvas, font, stat_campaigns[i].name, 154, y, color);
        const std::array<StatValue, 4> values{row.started, row.qualified, row.failed, row.won};
        for (std::size_t c = 0; c < campaign.size(); ++c)
            right(canvas, font, stat_number(values[c]), campaign[c].x, y,
                  c == 3 && values[c] != 0 ? gold : color);
        canvas.fill({150, y + 14, 476, 1}, separator);
    }
    const auto league = stats.totals.best_league;
    pairs(canvas, assets, 150, 414, 232,
          {{"Highest league", league ? championship_league_name(static_cast<std::uint8_t>(league - 1U))
                                     : std::string(stat_nothing), gold}});
    pairs(canvas, assets, 394, 414, 232, {{"Races on the Moon", stat_number(stats.totals.moon_races)}});
}

} // namespace

void compose_stats_drivers(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state,
                           std::span<const FrontendWidget> widgets) {
    canvas.window(assets.window, frontend_panel_width(state.screen));
    // As on the driver picker, whose panel this is.
    if (!assets.panel_arriving) canvas.label(*assets.font, "Whose statistics?", {7, 97, 166, 19});
    driver_list(canvas, assets, state, {7, 123, 158, 173}, state.stats.driver, widgets);
    const auto *history = stats_shown(state.stats);
    if (assets.panel_arriving || !history) return;
    // The career in short of the driver under the mark.
    constexpr Rect card{352, 196, 262, 192};
    const auto &stats = history->stats;
    const auto all = stat_sum(stats);
    const auto car = favorite_vehicle(stats);
    canvas.tint(card);
    canvas.frame(assets.widgets, card);
    heading(canvas, assets,
            fitted(*assets.font, slot_name(state, state.stats.driver, "Player"), card.width - 24),
            {card.x + 10, card.y + 10, card.width - 20, 24});
    pairs(canvas, assets, card.x + 14, card.y + 42, card.width - 28,
          {{"Races and matches", stat_number(all.started)},
           {"Won", stat_number(all.wins), gold},
           {"Cars destroyed", stat_number(all.kills)},
           {"Distance", stat_distance(all.distance)},
           {"Time played", stat_duration(all.play_ticks)},
           {"Favourite car", car ? std::string(stat_vehicle_name(*car)) : std::string(stat_nothing)},
           {"Statistics since", stat_date(history->since)},
           {"Last race", stat_date(all.last_played)}});
}

void compose_stats(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::span<const FrontendWidget> widgets) {
    static const DriverHistory nobody;
    const auto *shown = stats_shown(state.stats);
    const auto &history = shown ? *shown : nobody;
    canvas.window(assets.window, stats_panel_width);
    canvas.tint(stats_content);
    canvas.frame(assets.widgets, stats_content);
    // The title bar of the Tour, and the driver as on the setup screens.
    constexpr Rect title{377, 15, render::frontend_width - 377, 37};
    draw_shadow(canvas, title);
    canvas.plate(title);
    canvas.label(*assets.font, "Statistics", {title.x + 35, 23, 192, 19});
    const auto paint = state.driver_emblems[std::min<std::size_t>(state.stats.driver, 7U)];
    draw_shadow(canvas, {14, 14, 62, 44});
    canvas.blit(assets.emblems[frontend_emblem_art_index(paint < frontend_emblem_count ? paint : frontend_default_emblem)], 62,
                44, 14, 14);
    constexpr Rect name{82, 22, 176, 27};
    draw_shadow(canvas, name);
    canvas.plate(name);
    canvas.label(*assets.font,
                 fitted(*assets.font, slot_name(state, state.stats.driver, "Player"), name.width - 8),
                 name);
    const auto &stats = history.stats;
    switch (state.stats.page) {
    case StatsPage::overview: overview(canvas, assets, history); break;
    case StatsPage::racing: racing(canvas, assets, stats); break;
    case StatsPage::combat: combat(canvas, assets, stats); break;
    case StatsPage::economy: economy(canvas, assets, stats); break;
    case StatsPage::vehicles: vehicles(canvas, assets, state, widgets, stats); break;
    case StatsPage::tracks: tracks(canvas, assets, state, widgets, stats); break;
    case StatsPage::arenas: arenas(canvas, assets, state, widgets, stats); break;
    case StatsPage::modes: modes(canvas, assets, stats); break;
    case StatsPage::count: break;
    }
    const auto facts = stats_facts(history);
    constexpr Rect line{7, 458, 626, 17};
    canvas.plate(line);
    canvas.label(*assets.font, facts[assets.stats_fact % facts.size()], line);
}

} // namespace mcr::app::frontend::screens

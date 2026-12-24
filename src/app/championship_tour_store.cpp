#include "mcr/app/championship_tour_store.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/platform/files.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {

using Json = nlohmann::ordered_json;
using namespace simulation;

constexpr std::uint64_t file_limit = 8U * 1024U * 1024U;
constexpr std::size_t car_words = 16;

[[noreturn]] void reject(const char *what) { throw std::invalid_argument(what); }

template <typename T> T number(const Json &value, std::int64_t low, std::int64_t high) {
    if (!value.is_number_integer()) reject("not a whole number");
    if (value.is_number_unsigned() &&
        value.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        reject("number out of range");
    const auto n = value.get<std::int64_t>();
    if (n < low || n > high) reject("number out of range");
    return static_cast<T>(n);
}

template <typename T> T number(const Json &object, const char *key, std::int64_t low,
                               std::int64_t high) {
    return number<T>(object.at(key), low, high);
}

const Json &list(const Json &value, std::size_t size) {
    if (!value.is_array() || value.size() != size) reject("unexpected list");
    return value;
}

constexpr std::int64_t int_max = std::numeric_limits<std::int32_t>::max();
constexpr std::int64_t uint_max = std::numeric_limits<std::uint32_t>::max();

// One driver of a line-up: name, credits, starting slot, then the sixteen
// words of the original's car record in their original order.
Json write_line_up(const TourLineUp &line_up) {
    auto rows = Json::array();
    for (std::size_t i = 0; i < line_up.cars.size(); ++i) {
        const auto &c = line_up.cars[i];
        rows.push_back({line_up.driver_ids[i], line_up.money[i], line_up.order[i],
                        c.model, c.emblem, c.armor, c.special, c.tires, c.motor,
                        c.front[0].id, c.front[0].level, c.front[1].id, c.front[1].level,
                        c.front[2].id, c.front[2].level, c.back.id, c.back.level,
                        c.extra.id, c.extra.level});
    }
    return rows;
}

TourLineUp read_line_up(const Json &rows, std::uint8_t league, std::uint8_t difficulty,
                        std::uint32_t next_driver) {
    TourLineUp line_up;
    list(rows, line_up.cars.size());
    line_up.league = league;
    line_up.difficulty = difficulty;
    line_up.next_driver = next_driver;
    unsigned slots = 0;
    for (std::size_t i = 0; i < line_up.cars.size(); ++i) {
        const auto &row = list(rows[i], 3 + car_words);
        // Row zero is the player, the others are computer drivers.
        line_up.driver_ids[i] = number<std::int32_t>(row[0], i == 0 ? -1 : 0, i == 0 ? -1 : 63);
        line_up.money[i] = number<std::int32_t>(row[1], 0, int_max);
        line_up.order[i] = number<std::int32_t>(row[2], 0, 7);
        slots |= 1U << static_cast<unsigned>(line_up.order[i]);
        std::array<std::int32_t, car_words> w{};
        for (std::size_t n = 0; n < w.size(); ++n) w[n] = number<std::int32_t>(row[3 + n], -1, 63);
        line_up.cars[i] = {w[0], w[1], w[2], w[3], w[4], w[5],
                           {{{w[6], w[7]}, {w[8], w[9]}, {w[10], w[11]}}},
                           {w[12], w[13]}, {w[14], w[15]}};
    }
    if (slots != 0xffU) reject("two cars in one starting slot");
    // The original's own limits for models, parts and levels. Its saved
    // record cannot hold League A, which differs in nothing else.
    auto checked = line_up;
    checked.league = 1;
    if (!checked.valid()) reject("invalid line-up");
    return line_up;
}

Json write_session(const ChampionshipSession &game) {
    const auto &progress = game.progress;
    auto points = Json::array();
    auto queues = Json::array();
    for (std::size_t i = 0; i < game.participants.size(); ++i) {
        points.push_back(progress.ledger[i].points);
        auto queue = Json::array();
        if (const auto &cpu = game.participants[i].cpu)
            for (const auto &item : cpu->pending_purchases)
                queue.push_back({item.kind, item.id, item.level});
        queues.push_back(std::move(queue));
    }
    return {{"league", progress.league},
            {"race", progress.race},
            {"next_driver", progress.next_profile},
            {"next_paint", game.paint_cursor},
            {"random", game.objects_rng},
            {"points", std::move(points)},
            {"drivers", write_line_up(game.roster())},
            {"purchases", std::move(queues)}};
}

ChampionshipSession read_session(const Json &value, CpuDifficulty difficulty) {
    const auto league = number<std::uint8_t>(value, "league", 0, championship_leagues);
    const auto next_driver = number<std::uint32_t>(value, "next_driver", 0, 64);
    auto game = ChampionshipSession::from_roster(
        read_line_up(value.at("drivers"), league, static_cast<std::uint8_t>(difficulty),
                     next_driver), 0);
    auto &progress = game.progress;
    progress.difficulty = difficulty;
    progress.league = league;
    progress.race = number<std::uint32_t>(value, "race", 0, championship_races_per_league - 1);
    game.paint_cursor = number<std::uint8_t>(value, "next_paint", 0, 12);
    game.objects_rng = number<std::uint32_t>(value, "random", 0, uint_max);
    const auto &points = list(value.at("points"), game.participants.size());
    const auto &queues = list(value.at("purchases"), game.participants.size());
    for (std::size_t i = 0; i < game.participants.size(); ++i) {
        progress.ledger[i].points = number<std::int32_t>(points[i], 0, int_max);
        auto &cpu = game.participants[i].cpu;
        if (!queues[i].is_array() || queues[i].size() > (cpu ? 128U : 0U))
            reject("unexpected purchases");
        if (!cpu) continue;
        // from_roster drew a new shopping list; this is the real one.
        cpu->pending_purchases.clear();
        for (const auto &item : queues[i]) {
            list(item, 3);
            cpu->pending_purchases.push_back({number<std::uint32_t>(item[0], 1, 4),
                                              number<std::int32_t>(item[1], 0, 8),
                                              number<std::uint32_t>(item[2], 0, 5)});
        }
    }
    return game;
}

Json write_tour(const ChampionshipTour &tour) {
    auto races = Json::array();
    for (std::size_t i = 0; i < tour.records.size(); ++i) {
        const auto &record = tour.records[i];
        if (!record.line_up) continue;
        races.push_back({{"stop", i},
                         {"place", record.place},
                         {"best", record.best},
                         {"drivers", write_line_up(*record.line_up)}});
    }
    auto ranks = Json::array();
    for (const auto rank : tour.league_rank) ranks.push_back(rank);
    return {{"difficulty", static_cast<int>(tour.campaign.progress.difficulty)},
            {"won", tour.won},
            {"league_ranks", std::move(ranks)},
            {"campaign", write_session(tour.campaign)},
            {"league_start", write_session(tour.league_start)},
            {"races", std::move(races)}};
}

ChampionshipTour read_tour(const Json &value) {
    ChampionshipTour tour;
    const auto difficulty = static_cast<CpuDifficulty>(number<int>(value, "difficulty", 0, 2));
    tour.won = value.at("won").get<bool>();
    tour.campaign = read_session(value.at("campaign"), difficulty);
    tour.league_start = read_session(value.at("league_start"), difficulty);
    const auto &ranks = list(value.at("league_ranks"), tour.league_rank.size());
    for (std::size_t i = 0; i < tour.league_rank.size(); ++i)
        tour.league_rank[i] = number<std::uint8_t>(ranks[i], 0, 8);
    const auto &races = value.at("races");
    if (!races.is_array()) reject("unexpected races");
    for (const auto &race : races) {
        const auto stop = TourStop::at(number<std::size_t>(race, "stop", 0, tour_race_count - 1));
        auto &record = tour.records[stop.index()];
        if (record.line_up) reject("the same race twice");
        record.place = number<std::uint8_t>(race, "place", 0, 8);
        record.best = number<std::uint8_t>(race, "best", 1, 8);
        record.line_up = read_line_up(race.at("drivers"), stop.league,
                                      static_cast<std::uint8_t>(difficulty), 0);
    }
    // The way to the current race has no gaps, and every league before it
    // was qualified from.
    const auto &progress = tour.campaign.progress;
    if ((progress.league == championship_leagues) != tour.won ||
        (tour.won ? tour.league_start.progress.league != championship_leagues - 1U
                  : tour.league_start.progress.league != progress.league) ||
        tour.league_start.progress.race != 0)
        reject("inconsistent campaign");
    const auto reached = progress.league * championship_races_per_league + progress.race;
    for (std::size_t i = 0; i < reached; ++i)
        if (!tour.records[i].line_up || tour.records[i].place == 0) reject("a race is missing");
    for (std::size_t i = 0; i < tour.league_rank.size(); ++i)
        if ((tour.league_rank[i] != 0) != (i < progress.league)) reject("inconsistent leagues");
    return tour;
}

// The names in the file are UTF-8; the original stores one byte per letter.
std::string utf8_name(std::string_view name) {
    std::string text;
    for (const auto letter : name) {
        const auto c = static_cast<unsigned char>(letter);
        if (c < 0x80U) text.push_back(letter);
        else {
            text.push_back(static_cast<char>(0xc0U | (c >> 6U)));
            text.push_back(static_cast<char>(0x80U | (c & 0x3fU)));
        }
    }
    return text;
}

std::string profile_name(std::string_view text) {
    std::string name;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80U) name.push_back(text[i]);
        else if ((c == 0xc2U || c == 0xc3U) && i + 1 < text.size())
            name.push_back(static_cast<char>(((c & 3U) << 6U) |
                                             (static_cast<unsigned char>(text[++i]) & 0x3fU)));
        else reject("unexpected letter in a name");
    }
    return name;
}

} // namespace

std::string format_tours(const std::vector<SavedTour> &tours) {
    auto rows = Json::array();
    for (const auto &saved : tours) {
        Json row{{"driver", utf8_name(saved.driver)}, {"slot", saved.slot}};
        row.update(write_tour(*saved.tour));
        rows.push_back(std::move(row));
    }
    return Json{{"format", "mini-car-racing-championship-tour"},
                {"version", tour_file_version},
                {"tours", std::move(rows)}}.dump() + '\n';
}

TourFile parse_tours(std::string_view text) {
    TourFile file;
    try {
        const auto root = Json::parse(text);
        if (root.at("format").get<std::string>() != "mini-car-racing-championship-tour")
            reject("another kind of file");
        const auto version = number<int>(root, "version", 1, int_max);
        if (version > tour_file_version) {
            file.status = TourFile::Status::newer;
            return file;
        }
        const auto &rows = root.at("tours");
        if (!rows.is_array() || rows.size() > 256) reject("unexpected list");
        for (const auto &row : rows)
            file.tours.push_back({profile_name(row.at("driver").get<std::string>()),
                                  number<std::uint8_t>(row, "slot", 0, 7),
                                  std::make_shared<const ChampionshipTour>(read_tour(row))});
    } catch (const std::exception &) {
        file.tours.clear();
        file.status = TourFile::Status::damaged;
    }
    return file;
}

bool TourStore::load(FrontendNavigationState &state) {
    state.tours = {};
    std::error_code error;
    const bool exists = std::filesystem::exists(std::filesystem::symlink_status(path_, error));
    const auto text = platform::read_text(path_, file_limit);
    if (!text && !exists) return true;
    auto file = text ? parse_tours(*text) : TourFile{TourFile::Status::damaged, {}};
    if (file.status == TourFile::Status::newer) return false;
    if (file.status == TourFile::Status::damaged) {
        // Never write over progress that was not understood.
        for (int n = 1; n < 1000; ++n) {
            auto aside = path_;
            aside.replace_filename("ChampionshipTour.damaged-" + std::to_string(n) + ".json");
            if (std::filesystem::exists(std::filesystem::symlink_status(aside, error))) continue;
            platform::rename_durable(path_, aside);
            damaged_ = std::move(aside);
            return true;
        }
        return false;
    }
    written_ = *text;
    // Two drivers may share a name, so the place in the list decides first.
    const auto claim = [&](bool same_slot) {
        std::erase_if(file.tours, [&](SavedTour &saved) {
            for (std::size_t i = 0; i < state.tours.size(); ++i) {
                if (state.tours[i] || state.driver_names[i].empty() ||
                    state.driver_names[i] != saved.driver || (same_slot && i != saved.slot))
                    continue;
                state.tours[i] = std::move(saved.tour);
                return true;
            }
            return false;
        });
    };
    claim(true);
    claim(false);
    unclaimed_ = std::move(file.tours);
    last_ = state.tours;
    names_ = state.driver_names;
    return true;
}

void TourStore::save(const FrontendNavigationState &state) {
    if (state.tours == last_ && state.driver_names == names_) return;
    std::vector<SavedTour> tours;
    for (std::size_t i = 0; i < state.tours.size(); ++i)
        if (state.tours[i])
            tours.push_back({state.driver_names[i], static_cast<std::uint8_t>(i), state.tours[i]});
    tours.insert(tours.end(), unclaimed_.begin(), unclaimed_.end());
    auto text = format_tours(tours);
    // Without any Tour there is nothing to create a file for.
    if (text != written_ && !(written_.empty() && tours.empty())) {
        platform::write_durable(path_, text);
        written_ = std::move(text);
    }
    last_ = state.tours;
    names_ = state.driver_names;
}

} // namespace mcr::app

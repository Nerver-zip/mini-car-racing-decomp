#include "mcr/app/world_tour/save.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/simulation/championship.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

namespace mcr::app::world_tour {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::uint64_t file_limit = 8U * 1024U * 1024U;
constexpr std::int64_t largest = std::int64_t{1} << 53;
constexpr std::int64_t uint_max = std::numeric_limits<std::uint32_t>::max();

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

const Json &list(const Json &value, std::size_t limit) {
    if (!value.is_array() || value.size() > limit) reject("unexpected list");
    return value;
}

std::string text(const Json &value, std::size_t limit) {
    auto result = value.get<std::string>();
    if (result.empty() || result.size() > limit) reject("unexpected text");
    return result;
}

// The names in the file are UTF-8; the original stores one byte per letter.
std::string utf8_name(std::string_view name) {
    std::string result;
    for (const auto letter : name) {
        const auto c = static_cast<unsigned char>(letter);
        if (c < 0x80U) result.push_back(letter);
        else {
            result.push_back(static_cast<char>(0xc0U | (c >> 6U)));
            result.push_back(static_cast<char>(0x80U | (c & 0x3fU)));
        }
    }
    return result;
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

// ---- the car, with the garage's list positions

Json write_item(const GarageItem &item) { return {item.cell, item.level}; }

GarageItem read_item(const Json &value) {
    if (list(value, 2).size() != 2) reject("unexpected part");
    const GarageItem item{number<std::uint8_t>(value[0], 0, garage_list_cells - 1),
                          number<std::uint8_t>(value[1], 0, garage_maximum_level)};
    return item.level == 0 ? GarageItem{} : item;
}

Json write_car(const VehicleLoadout &car) {
    auto front = Json::array();
    for (const auto &item : car.front) front.push_back(write_item(item));
    return {{"model", car.model},
            {"motor", car.motor},
            {"armor", car.armor},
            {"tires", car.tires},
            {"front", std::move(front)},
            {"back", write_item(car.back)},
            {"special", write_item(car.special)},
            {"extra", write_item(car.extra)}};
}

// Only what the garage could have sold.
void check(const VehicleLoadout &car) {
    const auto fits = [&](const GarageItem &item, GarageCategory category, GarageSlot slot) {
        return item.level == 0 || (garage_has_slot(car.model, slot) &&
                                   garage_item_available(car.model, category, item.cell));
    };
    constexpr std::array fronts{GarageSlot::front1, GarageSlot::front2, GarageSlot::front3};
    if (car.model >= frontend_vehicle_prices.size() || car.motor > garage_maximum_level ||
        car.armor > garage_maximum_level || car.tires > garage_maximum_level)
        reject("impossible car");
    for (std::size_t i = 0; i < car.front.size(); ++i)
        if (!fits(car.front[i], GarageCategory::weapons, fronts[i])) reject("impossible weapon");
    if (!fits(car.back, GarageCategory::defense, GarageSlot::back) ||
        !fits(car.special, GarageCategory::special, GarageSlot::special) ||
        !fits(car.extra, GarageCategory::special, GarageSlot::extra) ||
        (car.special.level != 0 && car.special.cell > 1) ||
        (car.extra.level != 0 && car.extra.cell < 2))
        reject("impossible part");
}

VehicleLoadout read_car(const Json &value) {
    VehicleLoadout car;
    car.model = number<std::uint8_t>(value, "model", 0, 7);
    car.motor = number<std::uint8_t>(value, "motor", 0, garage_maximum_level);
    car.armor = number<std::uint8_t>(value, "armor", 0, garage_maximum_level);
    car.tires = number<std::uint8_t>(value, "tires", 0, garage_maximum_level);
    const auto &front = list(value.at("front"), car.front.size());
    for (std::size_t i = 0; i < front.size(); ++i) car.front[i] = read_item(front[i]);
    car.back = read_item(value.at("back"));
    car.special = read_item(value.at("special"));
    car.extra = read_item(value.at("extra"));
    check(car);
    return car;
}

// ---- the campaign

Json write_best(const BestTime &best) {
    Json value{{"ticks", best.ticks}};
    if (best.vehicle != BestTime::unknown_vehicle) value["vehicle"] = best.vehicle;
    if (best.date != 0) value["date"] = best.date;
    return value;
}

BestTime read_best(const Json &record, const char *key) {
    const auto value = record.find(key);
    if (value == record.end()) return {};
    BestTime best;
    best.ticks = number<std::uint32_t>(*value, "ticks", 1, uint_max);
    if (value->contains("vehicle")) best.vehicle = number<std::uint8_t>(*value, "vehicle", 0, 7);
    if (value->contains("date")) best.date = number<std::uint64_t>(*value, "date", 1, largest);
    return best;
}

Json write_campaign(const Campaign &campaign) {
    auto worlds = Json::array();
    for (const auto &progress : campaign.worlds) {
        auto records = Json::array();
        for (const auto &record : progress.records) {
            Json row{{"configuration", record.configuration},
                     {"races", record.races},
                     {"best_place", record.best_place}};
            if (record.race.ticks != 0) row["race"] = write_best(record.race);
            if (record.lap.ticks != 0) row["lap"] = write_best(record.lap);
            records.push_back(std::move(row));
        }
        worlds.push_back({{"id", progress.id},
                          {"completed", progress.completed},
                          {"records", std::move(records)}});
    }
    return {{"difficulty", static_cast<int>(campaign.difficulty)},
            {"credits", campaign.credits},
            {"paint", campaign.paint},
            {"car", write_car(campaign.car)},
            {"worlds", std::move(worlds)},
            {"rewarded_leagues", campaign.leagues}};
}

// What the content no longer has, or does not have yet, is kept as it is.
Campaign read_campaign(const Json &value) {
    Campaign campaign;
    campaign.difficulty =
        static_cast<simulation::CpuDifficulty>(number<int>(value, "difficulty", 0, 2));
    campaign.credits = number<std::int32_t>(value, "credits", 0, credit_limit);
    campaign.paint = number<std::uint8_t>(value, "paint", 0, 12);
    campaign.car = read_car(value.at("car"));
    std::set<std::string> ids;
    for (const auto &row : list(value.at("worlds"), 1024)) {
        Progress progress{text(row.at("id"), 64), row.at("completed").get<bool>(), {}};
        if (!ids.insert(progress.id).second) reject("the same world twice");
        std::set<std::string> configurations;
        for (const auto &line : list(row.at("records"), 64)) {
            Record record;
            record.configuration = text(line.at("configuration"), 128);
            if (!configurations.insert(record.configuration).second) reject("the same record twice");
            record.races = number<std::uint32_t>(line, "races", 0, uint_max);
            record.best_place = number<std::uint8_t>(line, "best_place", 0, 8);
            record.race = read_best(line, "race");
            record.lap = read_best(line, "lap");
            progress.records.push_back(std::move(record));
        }
        campaign.worlds.push_back(std::move(progress));
    }
    ids.clear();
    for (const auto &id : list(value.at("rewarded_leagues"), 256))
        if (!ids.insert(campaign.leagues.emplace_back(text(id, 64))).second)
            reject("the same league twice");
    return campaign;
}

// ---- the Championship Tour, version 1

// The player's row of a line-up: driver, credits, starting slot, then the
// sixteen words of the original's car record.
struct EarlierPlayer {
    std::int32_t credits{};
    formats::AsphaltDuellSavedCar car;
};

EarlierPlayer read_earlier_player(const Json &session) {
    const auto &rows = session.at("drivers");
    if (list(rows, 8).size() != 8 || list(rows[0], 19).size() != 19) reject("unexpected line-up");
    const auto &row = rows[0];
    if (number<int>(row[0], -1, 63) != -1) reject("no player in the line-up");
    std::array<std::int32_t, 16> w{};
    for (std::size_t i = 0; i < w.size(); ++i) w[i] = number<std::int32_t>(row[3 + i], -1, 63);
    EarlierPlayer player{number<std::int32_t>(row[1], 0, std::numeric_limits<std::int32_t>::max()),
                         {w[0], w[1], w[2], w[3], w[4], w[5],
                          {{{w[6], w[7]}, {w[8], w[9]}, {w[10], w[11]}}},
                          {w[12], w[13]}, {w[14], w[15]}}};
    // The original's own limits for models, parts and levels.
    formats::AsphaltDuellSavedChampionship limits;
    limits.league = 1;
    limits.driver_ids = {-1, 0, 1, 2, 3, 4, 5, 6};
    limits.order = {0, 1, 2, 3, 4, 5, 6, 7};
    limits.cars.fill(player.car);
    if (!limits.valid()) reject("impossible car");
    return player;
}

Campaign import_campaign(const Content &content, const Json &value) {
    constexpr auto worlds = simulation::championship_courses_per_league;
    const auto &session = value.at("campaign");
    const auto player = read_earlier_player(session);
    Campaign campaign;
    campaign.difficulty =
        static_cast<simulation::CpuDifficulty>(number<int>(value, "difficulty", 0, 2));
    campaign.credits = std::min(player.credits, credit_limit);
    campaign.car = championship_loadout(player.car);
    campaign.paint = static_cast<std::uint8_t>(player.car.emblem);
    check(campaign.car);

    // Every league had two rounds over its five courses.
    std::array<std::uint8_t, simulation::championship_leagues * worlds> best{};
    for (const auto &race : list(value.at("races"), 80)) {
        const auto stop = number<std::size_t>(race, "stop", 0, 79);
        const auto place = number<std::uint8_t>(race, "best", 1, 8);
        auto &known = best[stop / 10 * worlds + stop % 10 % worlds];
        if (known == 0 || place < known) known = place;
    }
    const auto league =
        number<std::size_t>(session, "league", 0, simulation::championship_leagues);
    if (value.at("won").get<bool>() != (league == simulation::championship_leagues))
        reject("inconsistent campaign");
    // The leagues that were qualified from count as completed. In the league
    // that was still going on, a world counts if its best place would do now.
    // Nothing is paid for either.
    for (std::size_t i = 0; i < simulation::championship_leagues && i < content.leagues.size();
         ++i) {
        const auto &definition = content.leagues[i];
        std::size_t completed = 0;
        for (std::size_t j = 0; j < definition.worlds.size(); ++j) {
            const auto &world = definition.worlds[j];
            const auto place = j < worlds ? best[i * worlds + j] : std::uint8_t{};
            RaceOutcome outcome;
            outcome.finished = place != 0;
            outcome.place = place;
            const bool done = i < league || met(world.objective, outcome);
            completed += done;
            if (!done && place == 0) continue;
            Progress progress{world.id, done, {}};
            if (place != 0)
                progress.records.push_back({world.configuration(), 0, place, {}, {}});
            campaign.worlds.push_back(std::move(progress));
        }
        if (completed == definition.worlds.size()) campaign.leagues.push_back(definition.id);
    }
    return campaign;
}

template <class Read> File read_file(std::string_view source, const char *format, int version,
                                     const char *rows, Read read) {
    File file;
    try {
        const auto root = Json::parse(source);
        if (root.at("format").get<std::string>() != format) reject("another kind of file");
        if (number<int>(root, "version", 1, std::numeric_limits<int>::max()) > version) {
            file.status = File::Status::newer;
            return file;
        }
        for (const auto &row : list(root.at(rows), 256))
            file.campaigns.push_back({profile_name(row.at("driver").get<std::string>()),
                                      number<std::uint8_t>(row, "slot", 0, 7),
                                      std::make_shared<const Campaign>(read(row))});
    } catch (const std::exception &) {
        file.campaigns.clear();
        file.status = File::Status::damaged;
    }
    return file;
}

} // namespace

std::string format(std::span<const SavedCampaign> campaigns) {
    auto rows = Json::array();
    for (const auto &saved : campaigns) {
        Json row{{"driver", utf8_name(saved.driver)}, {"slot", saved.slot}};
        row.update(write_campaign(*saved.campaign));
        rows.push_back(std::move(row));
    }
    return Json{{"format", "mini-car-racing-world-tour"},
                {"version", file_version},
                {"campaigns", std::move(rows)}}.dump() + '\n';
}

File parse(std::string_view source) {
    return read_file(source, "mini-car-racing-world-tour", file_version, "campaigns",
                     read_campaign);
}

File import_championship_tour(const Content &content, std::string_view source) {
    return read_file(source, "mini-car-racing-championship-tour", 1, "tours",
                     [&](const Json &row) { return import_campaign(content, row); });
}

std::shared_ptr<const Campaign> with_times(const Content &content, const Campaign &campaign,
                                           const DriverStats &stats) {
    auto result = std::make_shared<Campaign>(campaign);
    for (const auto &league : content.leagues)
        for (const auto &world : league.worlds)
            for (auto &progress : result->worlds) {
                if (progress.id != world.id) continue;
                for (auto &record : progress.records) {
                    if (record.configuration != world.configuration()) continue;
                    // The statistics keep the best of all modes with
                    // opponents. Only a time from the Tour belongs here.
                    const auto adopt = [&](BestTime &best, int laps) {
                        const auto *time =
                            stats.best(world.course, static_cast<std::size_t>(laps), false);
                        if (best.ticks == 0 && time &&
                            (time->mode == StatMode::tour || time->mode == StatMode::tour_unranked))
                            best = {time->ticks, time->vehicle, time->date};
                    };
                    adopt(record.race, world.laps);
                    adopt(record.lap, 0);
                }
            }
    return result;
}

bool Store::load(const Content &content, const Names &names, Campaigns &campaigns) {
    problem_.clear();
    try {
        if (read(content, names, campaigns)) return true;
    } catch (const std::exception &error) {
        problem_ = error.what();
    }
    campaigns = {};
    return false;
}

bool Store::read(const Content &content, const Names &names, Campaigns &campaigns) {
    campaigns = {};
    std::error_code error;
    const bool exists = std::filesystem::exists(std::filesystem::symlink_status(path_, error));
    const auto source = platform::read_text(path_, file_limit);
    File file;
    if (source || exists)
        file = source ? parse(*source) : File{File::Status::damaged, {}};
    if (file.status == File::Status::newer) {
        problem_ = "it was saved by a newer version";
        return false;
    }
    if (file.status == File::Status::damaged) {
        // Never write over progress that was not understood.
        for (int n = 1; !damaged_; ++n) {
            if (n == 1000) {
                problem_ = "it cannot be read";
                return false;
            }
            auto aside = path_;
            aside.replace_filename("WorldTour.damaged-" + std::to_string(n) + ".json");
            if (std::filesystem::exists(std::filesystem::symlink_status(aside, error))) continue;
            platform::rename_durable(path_, aside);
            damaged_ = std::move(aside);
        }
    }
    if (source && !damaged_) {
        written_ = *source;
    } else {
        const auto old = platform::read_text(earlier_, file_limit);
        if (old) file = import_championship_tour(content, *old);
        imported_ = !file.campaigns.empty();
        if (!imported_) return true;
    }
    // Two drivers may share a name, so the place in the list decides first.
    const auto claim = [&](bool same_slot) {
        std::erase_if(file.campaigns, [&](SavedCampaign &saved) {
            for (std::size_t i = 0; i < campaigns.size(); ++i) {
                if (campaigns[i] || names[i].empty() || names[i] != saved.driver ||
                    (same_slot && i != saved.slot))
                    continue;
                campaigns[i] = std::move(saved.campaign);
                return true;
            }
            return false;
        });
    };
    claim(true);
    claim(false);
    unclaimed_ = std::move(file.campaigns);
    if (!imported_) { // an import still has to be written
        last_ = campaigns;
        names_ = names;
    }
    return true;
}

void Store::save(const Names &names, const Campaigns &campaigns) {
    if (campaigns == last_ && names == names_) return;
    std::vector<SavedCampaign> rows;
    for (std::size_t i = 0; i < campaigns.size(); ++i)
        if (campaigns[i]) rows.push_back({names[i], static_cast<std::uint8_t>(i), campaigns[i]});
    rows.insert(rows.end(), unclaimed_.begin(), unclaimed_.end());
    auto source = format(rows);
    // Without any campaign there is nothing to create a file for.
    if (source != written_ && !(written_.empty() && rows.empty())) {
        platform::write_durable(path_, source);
        written_ = std::move(source);
    }
    last_ = campaigns;
    names_ = names;
}

} // namespace mcr::app::world_tour

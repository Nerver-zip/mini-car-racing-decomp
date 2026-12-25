#include "mcr/app/driver_stats_store.hpp"

#include "mcr/core/sha256.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/platform/file_lock.hpp"
#include "mcr/platform/files.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>

namespace mcr::app {
namespace {

using Json = nlohmann::ordered_json;

constexpr std::string_view format_name = "mini-car-racing-driver-statistics";
constexpr std::uint64_t file_limit = 8U * 1024U * 1024U;
constexpr std::size_t name_limit = 16;
constexpr std::chrono::milliseconds lock_patience{2000};

[[noreturn]] void reject(const char *what) { throw std::invalid_argument(what); }

StatValue number(const Json &value, StatValue high = stat_limit) {
    if (!value.is_number_unsigned()) reject("not a whole number");
    const auto n = value.get<StatValue>();
    if (n > high) reject("number out of range");
    return n;
}

const Json &object(const Json &value) {
    if (!value.is_object()) reject("not an object");
    return value;
}
const Json &list(const Json &value, std::size_t most) {
    if (!value.is_array() || value.size() > most) reject("unexpected list");
    return value;
}

// Nothing is ignored: a value that this version does not know would be lost
// with the next write.
void known_keys(const Json &value, std::initializer_list<std::string_view> keys) {
    for (const auto &[key, unused] : object(value).items())
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) reject("unknown entry");
}

// Zeros are left out.
template <typename T, std::size_t N>
Json write_fields(const T &row, const std::array<StatField<T>, N> &fields) {
    auto json = Json::object();
    for (const auto &field : fields)
        if (const auto value = row.*field.value) json[std::string(field.key)] = value;
    return json;
}
template <typename T, std::size_t N>
void read_fields(const Json &json, T &row, const std::array<StatField<T>, N> &fields) {
    for (const auto &[key, value] : object(json).items()) {
        const auto field = std::find_if(fields.begin(), fields.end(),
                                        [&](const auto &f) { return f.key == key; });
        if (field == fields.end()) reject("unknown number");
        row.*(field->value) = number(value);
    }
}

template <typename T, std::size_t Rows, std::size_t N, typename Key>
Json write_rows(const std::array<T, Rows> &rows, const std::array<StatField<T>, N> &fields,
                Key &&key) {
    auto json = Json::object();
    for (std::size_t i = 0; i < Rows; ++i)
        if (auto row = write_fields(rows[i], fields); !row.empty())
            json[std::string(key(i))] = std::move(row);
    return json;
}
template <std::size_t Rows, typename Key, typename Read>
void read_rows(const Json &json, Key &&key, Read &&read) {
    for (const auto &[name, value] : object(json).items()) {
        std::size_t i = 0;
        while (i < Rows && std::string(key(i)) != name) ++i;
        if (i == Rows) reject("unknown row");
        read(i, value);
    }
}

std::string by_number(std::size_t i) { return std::to_string(i); }
std::string_view mode_key(std::size_t i) { return stat_modes[i].key; }
std::string_view weapon_key(std::size_t i) { return stat_weapons[i].key; }
std::string_view campaign_key(std::size_t i) { return stat_campaigns[i].key; }

Json write_streak(const StatStreak &streak) {
    return {{"first", streak.first},
            {"last", streak.last},
            {"best", streak.best},
            {"broken", streak.broken}};
}
StatStreak read_streak(const Json &json) {
    known_keys(json, {"first", "last", "best", "broken"});
    StatStreak streak{number(json.at("first")), number(json.at("last")), number(json.at("best")),
                      json.at("broken").get<bool>()};
    if (streak.best < std::max(streak.first, streak.last) ||
        (!streak.broken && (streak.first != streak.last || streak.best != streak.last)))
        reject("impossible series");
    return streak;
}

Json write_ledger(const StatLedger &ledger) {
    auto json = write_fields(ledger, stat_ledger_fields);
    if (ledger.bought != decltype(ledger.bought){}) json["bought"] = ledger.bought;
    if (ledger.sold != decltype(ledger.sold){}) json["sold"] = ledger.sold;
    return json;
}
StatLedger read_ledger(const Json &json) {
    StatLedger ledger;
    auto fields = object(json);
    for (const auto &[key, counts] :
         {std::pair{"bought", &ledger.bought}, std::pair{"sold", &ledger.sold}}) {
        if (!fields.contains(key)) continue;
        const auto &row = list(fields.at(key), counts->size());
        if (row.size() != counts->size()) reject("unexpected list");
        for (std::size_t i = 0; i < row.size(); ++i) (*counts)[i] = number(row[i]);
        fields.erase(key);
    }
    read_fields(fields, ledger, stat_ledger_fields);
    return ledger;
}

Json write_history(const DriverHistory &history) {
    const auto &stats = history.stats;
    auto times = Json::array();
    for (const auto &time : stats.times) {
        Json row{{"course", time.course},
                 {"laps", time.laps},
                 {"mode", info(time.mode).key},
                 {"ticks", time.ticks}};
        if (time.vehicle != StatTime::unknown_vehicle) row["vehicle"] = time.vehicle;
        if (time.date != 0) row["date"] = time.date;
        if (time.imported) row["imported"] = true;
        times.push_back(std::move(row));
    }
    auto pending = Json::object();
    for (std::size_t i = 0; i < stats.pending.size(); ++i)
        if (stats.pending[i] != StatLedger{})
            pending[std::string(campaign_key(i))] = write_ledger(stats.pending[i]);
    return {{"id", history.id},
            {"since", history.since},
            {"totals", write_fields(stats.totals, stat_total_fields)},
            {"places", stats.places},
            {"race_wins", write_streak(stats.races)},
            {"match_wins", write_streak(stats.matches)},
            {"modes", write_rows(stats.modes, stat_activity_fields, mode_key)},
            {"vehicles", write_rows(stats.vehicles, stat_activity_fields, by_number)},
            {"courses", write_rows(stats.courses, stat_activity_fields, by_number)},
            {"arenas", write_rows(stats.arenas, stat_activity_fields, by_number)},
            {"weapons", write_rows(stats.weapons, stat_weapon_fields, weapon_key)},
            {"campaigns", write_rows(stats.seasons, stat_season_fields, campaign_key)},
            {"money",
             {{"settled", write_ledger(stats.settled)},
              {"lost", write_ledger(stats.lost)},
              {"pending", std::move(pending)}}},
            {"times", std::move(times)}};
}

std::string read_id(const Json &json) {
    auto id = json.get<std::string>();
    if (id.size() != 32 || id.find_first_not_of("0123456789abcdef") != std::string::npos)
        reject("invalid id");
    return id;
}

StatTime read_time(const Json &json) {
    known_keys(json, {"course", "laps", "mode", "ticks", "vehicle", "date", "imported"});
    StatTime time;
    time.course = static_cast<std::uint8_t>(number(json.at("course"), stat_course_count - 1));
    time.laps = static_cast<std::uint8_t>(number(json.at("laps"), 255));
    const auto key = json.at("mode").get<std::string>();
    const auto mode = std::find_if(stat_modes.begin(), stat_modes.end(),
                                   [&](const auto &m) { return m.key == key; });
    if (mode == stat_modes.end() || !mode->race) reject("unknown mode");
    time.mode = static_cast<StatMode>(mode - stat_modes.begin());
    time.ticks = static_cast<std::uint32_t>(
        number(json.at("ticks"), std::numeric_limits<std::int32_t>::max()));
    if (time.ticks == 0) reject("a time of zero");
    if (json.contains("vehicle"))
        time.vehicle = static_cast<std::uint8_t>(number(json.at("vehicle"), stat_vehicle_count - 1));
    if (json.contains("date")) time.date = number(json.at("date"));
    if (json.contains("imported")) time.imported = json.at("imported").get<bool>();
    return time;
}

std::shared_ptr<const DriverHistory> read_history(const Json &json) {
    known_keys(json, {"id", "since", "totals", "places", "race_wins", "match_wins", "modes",
                      "vehicles", "courses", "arenas", "weapons", "campaigns", "money", "times"});
    auto history = std::make_shared<DriverHistory>();
    history->id = read_id(json.at("id"));
    history->since = number(json.at("since"));
    auto &stats = history->stats;
    read_fields(json.at("totals"), stats.totals, stat_total_fields);
    const auto &places = list(json.at("places"), stats.places.size());
    if (places.size() != stats.places.size()) reject("unexpected list");
    for (std::size_t i = 0; i < places.size(); ++i) stats.places[i] = number(places[i]);
    stats.races = read_streak(json.at("race_wins"));
    stats.matches = read_streak(json.at("match_wins"));
    const auto activity = [](auto &rows) {
        return [&rows](std::size_t i, const Json &row) {
            read_fields(row, rows[i], stat_activity_fields);
        };
    };
    read_rows<stat_mode_count>(json.at("modes"), mode_key, activity(stats.modes));
    read_rows<stat_vehicle_count>(json.at("vehicles"), by_number, activity(stats.vehicles));
    read_rows<stat_course_count>(json.at("courses"), by_number, activity(stats.courses));
    read_rows<stat_arena_count>(json.at("arenas"), by_number, activity(stats.arenas));
    read_rows<stat_weapon_count>(json.at("weapons"), weapon_key,
                                 [&](std::size_t i, const Json &row) {
                                     read_fields(row, stats.weapons[i], stat_weapon_fields);
                                 });
    read_rows<stat_campaign_count>(json.at("campaigns"), campaign_key,
                                   [&](std::size_t i, const Json &row) {
                                       read_fields(row, stats.seasons[i], stat_season_fields);
                                   });
    const auto &money = json.at("money");
    known_keys(money, {"settled", "lost", "pending"});
    stats.settled = read_ledger(money.at("settled"));
    stats.lost = read_ledger(money.at("lost"));
    read_rows<stat_campaign_count>(
        money.at("pending"), campaign_key,
        [&](std::size_t i, const Json &row) { stats.pending[i] = read_ledger(row); });
    for (const auto &row : list(json.at("times"), stat_time_limit)) {
        const auto time = read_time(row);
        const auto before = stats.times.size();
        stats.offer(time);
        if (stats.times.size() == before) reject("the same record twice");
    }
    return history;
}

// The names in the file are UTF-8; the original stores one byte per letter.
std::string utf8_name(std::string_view name) {
    std::string text;
    for (const auto letter : name) {
        const auto c = static_cast<unsigned char>(letter);
        if (c < 0x80U) {
            text.push_back(letter);
        } else {
            text.push_back(static_cast<char>(0xc0U | (c >> 6U)));
            text.push_back(static_cast<char>(0x80U | (c & 0x3fU)));
        }
    }
    return text;
}
std::string profile_name(const Json &json) {
    const auto text = json.get<std::string>();
    std::string name;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80U) {
            name.push_back(text[i]);
        } else if ((c == 0xc2U || c == 0xc3U) && i + 1 < text.size()) {
            name.push_back(static_cast<char>(((c & 3U) << 6U) |
                                             (static_cast<unsigned char>(text[++i]) & 0x3fU)));
        } else {
            reject("unexpected letter in a name");
        }
    }
    if (name.empty() || name.size() > name_limit) reject("unexpected name");
    return name;
}

using Shared = std::shared_ptr<const DriverHistory>;

Shared find(const StatsFile &file, std::string_view id) {
    for (const auto &history : file.histories)
        if (history && history->id == id) return history;
    for (const auto &saved : file.unclaimed)
        if (saved.history->id == id) return saved.history;
    return nullptr;
}

bool holds(const std::array<Shared, 8> &histories, std::string_view id) {
    return std::any_of(histories.begin(), histories.end(),
                       [&](const Shared &history) { return history && history->id == id; });
}

// A bounded number of histories without a driver. The one that was not
// played for the longest time leaves first.
void keep_unclaimed(std::vector<StatUnclaimed> &unclaimed) {
    const auto played = [](const StatUnclaimed &saved) {
        return std::max(stat_sum(saved.history->stats).last_played, saved.history->since);
    };
    while (unclaimed.size() > stats_unclaimed_limit)
        unclaimed.erase(std::min_element(
            unclaimed.begin(), unclaimed.end(),
            [&](const auto &a, const auto &b) { return played(a) < played(b); }));
}

} // namespace

StatDrivers stat_drivers(std::span<const std::byte> profile) {
    StatDrivers drivers;
    const auto file = formats::AsphaltDuellSaveFile::load(profile);
    if (!file) return drivers;
    for (std::size_t i = 0; i < std::min(file->driver_count(), drivers.size()); ++i) {
        const auto record = profile.subspan(formats::asphalt_duell_profile_record_offset +
                                                i * formats::asphalt_duell_profile_record_size,
                                            formats::asphalt_duell_profile_record_size);
        drivers[i] = {file->driver_name(i), sha256_hex(record), file->emblem(i) != 0xffU};
    }
    return drivers;
}

std::array<std::optional<std::size_t>, 8> match_drivers(const StatDrivers &saved,
                                                        const StatDrivers &now) {
    std::array<std::optional<std::size_t>, 8> matches{};
    std::array<bool, 8> taken{};
    const auto open = [&](std::size_t i) { return !matches[i] && !now[i].name.empty(); };
    const auto only = [&](std::size_t i, auto &&same) -> std::optional<std::size_t> {
        std::optional<std::size_t> found;
        for (std::size_t j = 0; j < saved.size(); ++j) {
            if (taken[j] || saved[j].name.empty() || !same(saved[j], now[i])) continue;
            if (found) return std::nullopt;
            found = j;
        }
        // Nobody else in the profile may be the same one.
        for (std::size_t k = 0; found && k < now.size(); ++k)
            if (k != i && open(k) && same(saved[*found], now[k])) return std::nullopt;
        return found;
    };
    const auto pass = [&](auto &&same) {
        auto round = matches;
        for (std::size_t i = 0; i < now.size(); ++i)
            if (open(i)) round[i] = only(i, same);
        matches = round;
        for (const auto &match : matches)
            if (match) taken[*match] = true;
    };
    const bool list_unchanged = std::equal(saved.begin(), saved.end(), now.begin(),
                                           [](const auto &a, const auto &b) { return a.name == b.name; });
    // Nothing of the driver has changed.
    pass([](const StatDriver &a, const StatDriver &b) {
        return a.name == b.name && a.record == b.record;
    });
    // An emblem never goes away. A driver without one is a new driver.
    const auto again = [](const StatDriver &a, const StatDriver &b) {
        return a.emblem && !b.emblem;
    };
    if (list_unchanged) {
        for (std::size_t i = 0; i < now.size(); ++i)
            if (open(i) && !taken[i] && !again(saved[i], now[i])) matches[i] = i, taken[i] = true;
        return matches;
    }
    // The only driver of that name, in the same place or moved up.
    const auto names = [](const StatDrivers &drivers, const std::string &name) {
        return std::count_if(drivers.begin(), drivers.end(),
                             [&](const auto &driver) { return driver.name == name; });
    };
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (!open(i) || names(now, now[i].name) != 1 || names(saved, now[i].name) != 1) continue;
        const auto j = static_cast<std::size_t>(
            std::find_if(saved.begin(), saved.end(),
                         [&](const auto &driver) { return driver.name == now[i].name; }) -
            saved.begin());
        if (!taken[j] && i <= j && !again(saved[j], now[i])) matches[i] = j, taken[j] = true;
    }
    return matches;
}

std::string new_stats_id() {
    std::random_device device;
    std::string id;
    for (int word = 0; word < 4; ++word) {
        const auto bits = static_cast<std::uint32_t>(device());
        for (int shift = 28; shift >= 0; shift -= 4)
            id.push_back("0123456789abcdef"[(bits >> static_cast<unsigned>(shift)) & 15U]);
    }
    return id;
}

namespace {
bool has_rewards(const StatsFile &file) {
    const auto paid = [](const Shared &history) {
        return history && history->stats.settled.rewards != 0;
    };
    return std::any_of(file.histories.begin(), file.histories.end(), paid) ||
           std::any_of(file.unclaimed.begin(), file.unclaimed.end(),
                       [&](const auto &saved) { return paid(saved.history); });
}
} // namespace

std::string format_stats(const StatsFile &file) {
    auto drivers = Json::array();
    for (std::size_t i = 0; i < file.drivers.size(); ++i) {
        if (file.drivers[i].name.empty() || !file.histories[i]) continue;
        drivers.push_back({{"slot", i},
                           {"name", utf8_name(file.drivers[i].name)},
                           {"record", file.drivers[i].record},
                           {"emblem", file.drivers[i].emblem},
                           {"history", write_history(*file.histories[i])}});
    }
    auto unclaimed = Json::array();
    for (const auto &saved : file.unclaimed)
        unclaimed.push_back(
            {{"name", utf8_name(saved.name)}, {"history", write_history(*saved.history)}});
    return Json{{"format", format_name},
                {"version", has_rewards(file) ? stats_file_version : 1},
                {"commits", file.commits},
                {"drivers", std::move(drivers)},
                {"unclaimed", std::move(unclaimed)}}
               .dump() +
           '\n';
}

StatsFile parse_stats(std::string_view text) {
    StatsFile file;
    try {
        const auto root = Json::parse(text, [](int depth, Json::parse_event_t, Json &) {
            if (depth > 16) reject("nested too deeply");
            return true;
        });
        if (root.at("format").get<std::string>() != format_name) reject("another kind of file");
        if (number(root.at("version"), std::numeric_limits<std::int32_t>::max()) >
            stats_file_version) {
            file.status = StatsFile::Status::newer;
            return file;
        }
        known_keys(root, {"format", "version", "commits", "drivers", "unclaimed"});
        for (const auto &commit : list(root.at("commits"), stats_commit_limit))
            file.commits.push_back(read_id(commit));
        std::set<std::string> ids;
        const auto add = [&](const Json &json) {
            auto history = read_history(json);
            if (!ids.insert(history->id).second) reject("the same history twice");
            return history;
        };
        for (const auto &row : list(root.at("drivers"), file.drivers.size())) {
            known_keys(row, {"slot", "name", "record", "emblem", "history"});
            const auto slot = number(row.at("slot"), file.drivers.size() - 1);
            if (file.histories[slot]) reject("two drivers in one place");
            file.drivers[slot] = {profile_name(row.at("name")), row.at("record").get<std::string>(),
                                  row.at("emblem").get<bool>()};
            if (file.drivers[slot].record.size() != 64) reject("invalid checksum");
            file.histories[slot] = add(row.at("history"));
        }
        for (const auto &row : list(root.at("unclaimed"), stats_unclaimed_limit)) {
            known_keys(row, {"name", "history"});
            file.unclaimed.push_back({profile_name(row.at("name")), add(row.at("history"))});
        }
    } catch (const std::exception &) {
        file = {};
        file.status = StatsFile::Status::damaged;
    }
    return file;
}

std::optional<StatsFile> StatsStore::read() {
    std::error_code error;
    on_disk_ = std::filesystem::exists(std::filesystem::symlink_status(path_, error));
    if (!on_disk_) return file_; // whatever is known, which may be nothing
    const auto text = platform::read_text(path_, file_limit);
    auto file = text ? parse_stats(*text) : StatsFile{StatsFile::Status::damaged, {}, {}, {}, {}};
    if (file.status == StatsFile::Status::newer) {
        problem_ = "it was saved by a newer version";
        return std::nullopt;
    }
    if (file.status == StatsFile::Status::good) return file;
    // Never write over statistics that were not understood.
    for (int n = 1; n < 1000; ++n) {
        auto aside = path_;
        aside.replace_filename("DriverStats.damaged-" + std::to_string(n) + ".json");
        if (std::filesystem::exists(std::filesystem::symlink_status(aside, error))) continue;
        platform::rename_durable(path_, aside);
        damaged_ = std::move(aside);
        on_disk_ = false;
        return file_;
    }
    problem_ = "it cannot be read";
    return std::nullopt;
}

bool StatsStore::open(const StatDrivers &drivers, std::uint64_t now) {
    unknown_ = {};
    try {
        auto present = read();
        if (!present) return false;
        auto matches = match_drivers(present->drivers, drivers);
        StatsFile file;
        file.commits = std::move(present->commits);
        file.drivers = drivers;
        file.unclaimed = std::move(present->unclaimed);
        const auto seen = [&](const std::string &name) {
            const auto same = [&](const auto &saved) { return saved.name == name; };
            return std::any_of(present->drivers.begin(), present->drivers.end(), same) ||
                   std::any_of(file.unclaimed.begin(), file.unclaimed.end(), same);
        };
        for (std::size_t i = 0; i < drivers.size(); ++i) {
            if (drivers[i].name.empty()) continue;
            if (matches[i]) {
                file.histories[i] = std::exchange(present->histories[*matches[i]], nullptr);
            } else {
                unknown_[i] = !seen(drivers[i].name);
            }
            if (!file.histories[i])
                file.histories[i] =
                    std::make_shared<const DriverHistory>(DriverHistory{new_stats_id(), now, {}});
        }
        for (std::size_t i = 0; i < present->histories.size(); ++i)
            if (const auto &left = present->histories[i]; left && !left->stats.empty())
                file.unclaimed.push_back({present->drivers[i].name, left});
        keep_unclaimed(file.unclaimed);
        file_ = std::move(file);
        return true;
    } catch (const std::exception &error) {
        problem_ = error.what();
        return false;
    }
}

void StatsStore::Batch::add(std::string_view id, const DriverStats &delta) {
    for (auto &change : changes)
        if (change.id == id) return change.stats.merge(delta);
    changes.push_back({std::string(id), delta});
}

void StatsStore::add(std::string_view id, const DriverStats &delta) { waiting_.add(id, delta); }

void StatsStore::adopt(std::string_view from, std::string_view into) {
    waiting_.adoptions.push_back({std::string(from), std::string(into)});
}

// The present file with everything of `attempted_`, for the drivers of
// `profile`.
StatsFile StatsStore::joined(const StatsFile &present, const StatsProfile &profile) const {
    StatsFile file;
    file.commits = present.commits;
    file.drivers = profile.drivers;
    file.unclaimed = present.unclaimed;
    for (std::size_t i = 0; i < profile.histories.size(); ++i) {
        const auto &known = profile.histories[i];
        if (!known || profile.drivers[i].name.empty()) {
            file.drivers[i] = {};
            continue;
        }
        auto history = find(present, known->id);
        if (!history)
            history = find(file_, known->id);
        if (!history)
            history =
                std::make_shared<const DriverHistory>(DriverHistory{known->id, known->since, {}});
        file.histories[i] = std::move(history);
    }
    std::erase_if(file.unclaimed,
                  [&](const auto &saved) { return holds(file.histories, saved.history->id); });
    for (std::size_t i = 0; i < present.histories.size(); ++i) {
        const auto &left = present.histories[i];
        if (!left || holds(file.histories, left->id) || left->stats.empty()) continue;
        // This game had the driver and has them no more: they were deleted.
        // Any other driver was added by another game.
        if (!holds(file_.histories, left->id)) file.unclaimed.push_back({present.drivers[i].name, left});
    }
    const auto change = [&](std::string_view id, auto &&how) {
        for (auto &history : file.histories) {
            if (!history || history->id != id) continue;
            auto copy = *history;
            how(copy);
            copy.stats.closed = {}; // only a delta needs these
            history = std::make_shared<const DriverHistory>(std::move(copy));
            return;
        }
        for (auto &saved : file.unclaimed) {
            if (saved.history->id != id) continue;
            auto copy = *saved.history;
            how(copy);
            copy.stats.closed = {};
            saved.history = std::make_shared<const DriverHistory>(std::move(copy));
            return;
        }
    };
    for (const auto &[from, into] : attempted_.adoptions) {
        const auto old = std::find_if(file.unclaimed.begin(), file.unclaimed.end(),
                                      [&](const auto &saved) { return saved.history->id == from; });
        if (old == file.unclaimed.end() || !holds(file.histories, into)) continue;
        const auto earlier = old->history;
        file.unclaimed.erase(old);
        change(into, [&](DriverHistory &history) {
            auto stats = earlier->stats;
            stats.merge(history.stats);
            history.stats = std::move(stats);
            history.since = std::min(history.since, earlier->since);
        });
    }
    for (const auto &[id, stats] : attempted_.changes)
        change(id, [&](DriverHistory &history) { history.stats.merge(stats); });
    keep_unclaimed(file.unclaimed);
    return file;
}

bool StatsStore::commit(const StatsProfile &profile) {
    problem_.clear();
    try {
        auto lock_file = path_;
        lock_file.replace_extension(".lock");
        const auto same_drivers = [&](const StatsFile &file) {
            for (std::size_t i = 0; i < file.histories.size(); ++i) {
                const auto &a = file.histories[i], &b = profile.histories[i];
                if (static_cast<bool>(a) != static_cast<bool>(b) || (a && a->id != b->id))
                    return false;
            }
            return file.drivers == profile.drivers;
        };
        if (waiting_.empty() && attempted_.empty()) {
            // Without any statistics there is nothing to create a file for.
            const bool nothing = std::all_of(
                file_.histories.begin(), file_.histories.end(),
                [](const auto &history) { return !history || history->stats.empty(); });
            if ((on_disk_ || nothing) && same_drivers(file_)) return true;
            if (!on_disk_ && nothing && file_.unclaimed.empty()) {
                file_.drivers = profile.drivers;
                file_.histories = profile.histories;
                return true;
            }
        }
        const auto lock = platform::FileLock::wait_lock(
            lock_file, platform::FileLock::Mode::exclusive, lock_patience);
        if (!lock) {
            problem_ = "another game is using it";
            return false;
        }
        const auto present = read();
        if (!present) return false;
        // The last write may have reached the disk before it failed.
        if (std::find(present->commits.begin(), present->commits.end(), attempt_) !=
            present->commits.end())
            attempted_ = {};
        for (auto &change : waiting_.changes) attempted_.add(change.id, change.stats);
        for (auto &adoption : waiting_.adoptions) attempted_.adoptions.push_back(std::move(adoption));
        waiting_ = {};
        attempt_ = new_stats_id();

        auto file = joined(*present, profile);
        file.commits.push_back(attempt_);
        if (file.commits.size() > stats_commit_limit)
            file.commits.erase(file.commits.begin(),
                               file.commits.end() - static_cast<std::ptrdiff_t>(stats_commit_limit));
        platform::write_durable(path_, format_stats(file));
        file_ = std::move(file);
        attempted_ = {};
        on_disk_ = true;
        return true;
    } catch (const std::exception &error) {
        problem_ = error.what();
        return false;
    }
}

std::shared_ptr<const DriverHistory> StatsStore::view(const DriverHistory &known) const {
    const auto written = find(file_, known.id);
    DriverHistory history = written ? *written : DriverHistory{known.id, known.since, {}};
    for (const auto *batch : {&attempted_, &waiting_})
        for (const auto &change : batch->changes)
            if (change.id == known.id) history.stats.merge(change.stats);
    history.stats.closed = {};
    return std::make_shared<const DriverHistory>(std::move(history));
}

} // namespace mcr::app

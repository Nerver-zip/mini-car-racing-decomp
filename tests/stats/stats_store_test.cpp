#include "mcr/app/driver_stats_store.hpp"

#include "mcr/platform/files.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace mcr::app;
namespace fs = std::filesystem;

void check(bool ok, const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}

struct Folder {
    fs::path path = fs::temp_directory_path() / ("mcr-stats-" + new_stats_id());
    Folder() { fs::create_directories(path); }
    ~Folder() {
        std::error_code error;
        fs::remove_all(path, error);
    }
    [[nodiscard]] fs::path file() const { return path / "DriverStats.json"; }
};

StatDriver driver(const std::string &name, char record, bool emblem = true) {
    return {name, std::string(64, record), emblem};
}
DriverStats races(StatValue count) {
    DriverStats stats;
    stats.modes[0].started = count;
    return stats;
}
StatValue started(const StatsStore &store, std::size_t slot) {
    const auto &history = store.file().histories[slot];
    return history ? store.view(*history)->stats.modes[0].started : 0;
}
StatsProfile profile(const StatsStore &store, const StatDrivers &drivers) {
    return {drivers, store.file().histories};
}

void matching() {
    using Match = std::optional<std::size_t>;
    StatDrivers saved, now;
    saved[0] = driver("Ann", '1'), saved[1] = driver("Bob", '2'), saved[2] = driver("Cid", '3');
    now = saved;
    check(match_drivers(saved, now)[1] == Match{1}, "nothing changed");
    now[1].record = std::string(64, '9');
    check(match_drivers(saved, now)[1] == Match{1}, "Classic changed the keys of a driver");
    // The first one was deleted in the original, the others moved up.
    now = {};
    now[0] = driver("Bob", '2'), now[1] = driver("Cid", '8');
    auto m = match_drivers(saved, now);
    check(m[0] == Match{1} && m[1] == Match{2}, "moved up, one of them changed");
    // Deleted and made again with the same name: nobody chose an emblem yet.
    now = saved;
    now[1] = driver("Bob", '7', false);
    check(!match_drivers(saved, now)[1], "a new driver with an old name is somebody else");
    now = {};
    now[0] = driver("Bob", '2'), now[1] = driver("Cid", '3'), now[2] = driver("Ann", '5');
    m = match_drivers(saved, now);
    check(m[0] == Match{1} && m[1] == Match{2} && !m[2], "nobody moves down the list");
    // Two drivers with one name.
    saved = {}, now = {};
    saved[0] = driver("Ann", '1'), saved[1] = driver("Ann", '2');
    now[0] = driver("Ann", '2');
    m = match_drivers(saved, now);
    check(m[0] == Match{1}, "the unchanged part of the profile tells them apart");
    now[0] = driver("Ann", '4');
    check(!match_drivers(saved, now)[0], "it could be either of them, so it is nobody");
    saved[1].record = saved[0].record;
    now[0] = saved[0], now[1] = {};
    check(!match_drivers(saved, now)[0], "two equal drivers cannot be told apart");
}

void round_trip() {
    StatsFile file;
    DriverHistory history{new_stats_id(), 1'700'000'000, races(12)};
    auto &stats = history.stats;
    for (const auto &field : stat_total_fields) stats.totals.*field.value = stat_limit;
    stats.places = {1, 2, 3, 4, 5, 6, 7, 8};
    stats.races.add(true), stats.races.add(false), stats.races.add(true);
    stats.arenas[10].flag_ticks = 9;
    stats.weapons[stat_ramming].kills = 2;
    stats.seasons[2].won = 1;
    stats.settled.bought[7] = 3;
    stats.pending[2].places = 4000;
    stats.offer({39, 0, StatMode::tour, 7, 2000, 5, false});
    stats.offer({3, 1, StatMode::time_trial, StatTime::unknown_vehicle, 1999, 0, true});
    file.drivers[3] = driver(std::string("J\xf6rg"), 'a');
    file.histories[3] = std::make_shared<const DriverHistory>(history);
    file.unclaimed.push_back(
        {"Old", std::make_shared<const DriverHistory>(DriverHistory{new_stats_id(), 5, races(1)})});
    file.commits = {new_stats_id()};
    const auto text = format_stats(file);
    const auto again = parse_stats(text);
    check(again.status == StatsFile::Status::good && again.drivers == file.drivers &&
              *again.histories[3] == history && *again.unclaimed[0].history == *file.unclaimed[0].history &&
              again.commits == file.commits && format_stats(again) == text,
          "written and read again");
    check(text.find("J\xc3\xb6rg") != std::string::npos, "names are UTF-8 in the file");

    // Every shortened file and every changed character is refused or valid,
    // never a crash.
    for (std::size_t length = 0; length < text.size() - 1; length += 37)
        check(parse_stats(std::string_view(text).substr(0, length)).status ==
                  StatsFile::Status::damaged,
              "a part of the file");
    for (std::size_t at = 0; at < text.size(); at += 11) {
        auto changed = text;
        changed[at] = changed[at] == '9' ? '}' : '9';
        (void)parse_stats(changed);
    }
    const auto refused = [&](const std::string &from, const std::string &to, const char *what) {
        auto changed = text;
        const auto at = changed.find(from);
        check(at != std::string::npos, "test text");
        changed.replace(at, from.size(), to);
        check(parse_stats(changed).status == StatsFile::Status::damaged, what);
    };
    refused("\"started\":12", "\"started\":-1", "a negative number");
    refused("\"started\":12", "\"started\":1.5", "half a race");
    refused("\"started\":12", "\"started\":9007199254740992", "a number above the limit");
    refused("\"started\":12", "\"invented\":12", "an unknown number");
    refused("\"slot\":3", "\"slot\":8", "a ninth driver");
    refused("\"course\":39", "\"course\":40", "an unknown track");
    refused("\"mode\":\"tour\"", "\"mode\":\"lan-deathmatch\"", "a lap in an arena");
    refused("\"places\":[1,", "\"places\":[1,1,", "nine places");
    refused("\"best\":1", "\"best\":0", "an impossible series");
    refused("\"version\":1", "\"version\":-1", "a version below zero");
    auto newer = text;
    newer.replace(newer.find("\"version\":1"), 11, "\"version\":3");
    check(parse_stats(newer).status == StatsFile::Status::newer, "a newer version");
    // Earlier versions of the game can open the file until it has rewards of
    // the World Tour, which they do not know.
    history.stats.settled.rewards = 2500;
    file.histories[3] = std::make_shared<const DriverHistory>(history);
    const auto paid = format_stats(file);
    check(paid.find("\"version\":2") != std::string::npos &&
              parse_stats(paid).histories[3]->stats.settled.rewards == 2500,
          "a file with rewards is version 2");
}

void keeping() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1'), drivers[1] = driver("Bob", '2');
    StatsStore store(folder.file());
    check(store.open(drivers, 100) && store.unknown()[0] && !store.unknown()[2], "first start");
    check(!fs::exists(folder.file()), "opening writes nothing");
    check(store.commit(profile(store, drivers)) && !fs::exists(folder.file()),
          "there is nothing to write before the first race");
    const auto ann = store.file().histories[0]->id;
    store.add(ann, races(2));
    check(started(store, 0) == 2, "seen before it is written");
    check(store.commit(profile(store, drivers)) && fs::exists(folder.file()), "first race");
    const auto written = fs::last_write_time(folder.file());
    check(store.commit(profile(store, drivers)) && fs::last_write_time(folder.file()) == written,
          "nothing new, nothing written");

    StatsStore next(folder.file());
    check(next.open(drivers, 200) && started(next, 0) == 2 && next.file().histories[0]->id == ann &&
              next.file().histories[0]->since == 100 && !next.unknown()[0],
          "after a restart");
    // Bob was deleted in this game. Ann stays, and a new Bob starts again.
    auto change = profile(next, drivers);
    next.add(next.file().histories[1]->id, races(9));
    check(next.commit(change), "Bob drives");
    change = profile(next, drivers);
    change.drivers[1] = {}, change.histories[1] = nullptr;
    check(next.commit(change) && next.file().unclaimed.empty(), "deleted with the driver");
    change.drivers[1] = driver("Bob", '4', false);
    change.histories[1] = std::make_shared<const DriverHistory>(DriverHistory{new_stats_id(), 300, {}});
    check(next.commit(change) && started(next, 1) == 0 && started(next, 0) == 2, "another Bob");
}

void left_behind() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1');
    StatsStore store(folder.file());
    check(store.open(drivers, 100), "open");
    store.add(store.file().histories[0]->id, races(5));
    check(store.commit(profile(store, drivers)), "commit");
    // In the original game Ann was deleted and made again.
    drivers[0] = driver("Ann", '6', false);
    StatsStore next(folder.file());
    check(next.open(drivers, 200) && started(next, 0) == 0 && next.file().unclaimed.size() == 1 &&
              !next.unknown()[0],
          "not certain, so kept apart");
    next.add(next.file().histories[0]->id, races(1));
    check(next.commit(profile(next, drivers)), "commit");
    next.adopt(next.file().unclaimed[0].history->id, next.file().histories[0]->id);
    check(next.commit(profile(next, drivers)) && started(next, 0) == 6 && next.file().unclaimed.empty() &&
              next.file().histories[0]->since == 100,
          "joined when the player says so");
}

void damaged_and_newer() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1');
    mcr::platform::write_durable(folder.file(), std::string_view("{\"format\":"));
    StatsStore store(folder.file());
    check(store.open(drivers, 1) && store.damaged() && fs::exists(*store.damaged()) &&
              store.damaged()->filename() == "DriverStats.damaged-1.json",
          "a damaged file is put aside");
    store.add(store.file().histories[0]->id, races(1));
    check(store.commit(profile(store, drivers)), "and a new one begins");
    // Damaged by somebody else while the game runs: nothing is lost.
    mcr::platform::write_durable(folder.file(), std::string_view("?"));
    store.add(store.file().histories[0]->id, races(1));
    check(store.commit(profile(store, drivers)) && started(store, 0) == 2 &&
              fs::exists(folder.path / "DriverStats.damaged-2.json"),
          "what the game still knows is written again");

    auto text = *mcr::platform::read_text(folder.file(), 1U << 20U);
    text.replace(text.find("\"version\":1"), 11, "\"version\":7");
    mcr::platform::write_durable(folder.file(), text);
    StatsStore old(folder.file());
    check(!old.open(drivers, 1) && !old.problem().empty(), "a newer file is left alone");
    store.add(store.file().histories[0]->id, races(1));
    check(!store.commit(profile(store, drivers)) &&
              *mcr::platform::read_text(folder.file(), 1U << 20U) == text,
          "also when it appears later");
}

void failed_write() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1');
    StatsStore store(folder.path / "missing" / "DriverStats.json");
    check(store.open(drivers, 1), "open");
    store.add(store.file().histories[0]->id, races(3));
    check(!store.commit(profile(store, drivers)) && !store.problem().empty() && started(store, 0) == 3,
          "it stays in memory");
    fs::create_directories(folder.path / "missing");
    store.add(store.file().histories[0]->id, races(1));
    check(store.commit(profile(store, drivers)) && started(store, 0) == 4, "and is written later, once");
    check(store.commit(profile(store, drivers)) && started(store, 0) == 4, "not a second time");
}

// The file got a write, but the game never heard of it.
void answer_lost() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1');
    StatsStore first(folder.file());
    check(first.open(drivers, 1), "open");
    first.add(first.file().histories[0]->id, races(1));
    check(first.commit(profile(first, drivers)), "commit");
    const auto file = parse_stats(*mcr::platform::read_text(folder.file(), 1U << 20U));
    check(file.commits.size() == 1, "every write has a number");
    for (int i = 0; i < 40; ++i) {
        first.add(first.file().histories[0]->id, races(1));
        check(first.commit(profile(first, drivers)), "commit");
    }
    check(parse_stats(*mcr::platform::read_text(folder.file(), 1U << 20U)).commits.size() ==
              stats_commit_limit,
          "only the last ones are kept");
}

void two_games() {
    Folder folder;
    StatDrivers drivers;
    drivers[0] = driver("Ann", '1');
    {
        StatsStore store(folder.file());
        check(store.open(drivers, 1), "open");
        store.add(store.file().histories[0]->id, races(1));
        check(store.commit(profile(store, drivers)), "commit");
    }
    std::atomic<int> failures{};
    std::vector<std::thread> games;
    for (int game = 0; game < 4; ++game)
        games.emplace_back([&] {
            StatsStore store(folder.file());
            if (!store.open(drivers, 1)) ++failures;
            // Four games that save without a pause can keep one of them waiting
            // for longer than it has patience, on a slow disk. Its races then
            // stay in memory and are written with a later save.
            const auto saved = [&] {
                if (store.commit(profile(store, drivers))) return true;
                if (store.problem() != "another game is using it") ++failures;
                return false;
            };
            for (int i = 0; i < 25; ++i) {
                store.add(store.file().histories[0]->id, races(1));
                (void)saved();
            }
            int tries = 0;
            while (!saved())
                if (++tries == 30) {
                    ++failures;
                    break;
                }
        });
    for (auto &game : games) game.join();
    StatsStore store(folder.file());
    check(failures == 0 && store.open(drivers, 1) && started(store, 0) == 101,
          "no race of any game is lost or counted twice");
}

void bounded() {
    StatDrivers drivers;
    Folder folder;
    StatsFile file;
    for (std::size_t i = 0; i < stats_unclaimed_limit; ++i)
        file.unclaimed.push_back({"Old", std::make_shared<const DriverHistory>(DriverHistory{
                                             new_stats_id(), 10 + i, races(1)})});
    file.drivers[0] = driver("Ann", '1');
    file.histories[0] =
        std::make_shared<const DriverHistory>(DriverHistory{new_stats_id(), 500, races(1)});
    mcr::platform::write_durable(folder.file(), format_stats(file));
    drivers[0] = driver("Bob", '2');
    StatsStore store(folder.file());
    check(store.open(drivers, 900) && store.file().unclaimed.size() == stats_unclaimed_limit, "bounded");
    check(store.file().unclaimed.front().history->since == 11 &&
              store.file().unclaimed.back().name == "Ann",
          "the oldest one leaves");
}

} // namespace

int main() {
    try {
        matching();
        round_trip();
        keeping();
        left_behind();
        damaged_and_newer();
        failed_write();
        answer_lost();
        two_games();
        bounded();
    } catch (const std::exception &error) {
        std::cerr << "stats store: " << error.what() << '\n';
        return 1;
    }
    std::cout << "stats store: passed\n";
}

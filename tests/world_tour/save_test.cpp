// The file of the World Tour, and what it takes over from the Championship
// Tour. The fixtures were written by version 0.4.0-beta.4.
#include "check.hpp"
#include "extra_league.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/world_tour/save.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace {
namespace fs = std::filesystem;
using namespace mcr::app;
using namespace mcr::app::world_tour;
using Json = nlohmann::ordered_json;

fs::path fixtures;

void write(const fs::path &path, std::string_view text) { mcr::platform::write_durable(path, text); }
std::string read(const fs::path &path) { return mcr::platform::read_text(path, 1U << 24U).value(); }

RaceOutcome race(unsigned place, std::uint32_t ticks) {
    RaceOutcome outcome;
    outcome.finished = true;
    outcome.place = static_cast<std::uint8_t>(place);
    outcome.race_ticks = ticks;
    outcome.best_lap = ticks / 4U;
    outcome.place_money = 900;
    outcome.vehicle = 2;
    outcome.date = 1'800'000'000;
    return outcome;
}

// A campaign with a bit of everything in it.
Campaign played() {
    VehicleLoadout car;
    car.model = 1;
    car.motor = 2;
    car.tires = 5;
    car.front[0] = {0, 3};
    auto campaign = begin(content(), mcr::simulation::CpuDifficulty::hard, car, 7, 1234);
    for (std::uint8_t world = 0; world < 5; ++world)
        (void)settle(content(), campaign, {0, world}, race(1, 12000U + world));
    (void)settle(content(), campaign, {1, 0}, race(8, 15000));
    auto changed = content();
    changed.leagues[0].worlds[2].revision = 2;
    (void)settle(changed, campaign, {0, 2}, race(2, 14000));
    return campaign;
}

std::string saved(const Campaign &campaign, std::string driver = "Alpha", std::uint8_t slot = 0) {
    return format(std::vector<SavedCampaign>{
        {std::move(driver), slot, std::make_shared<const Campaign>(campaign)}});
}

void round_trip() {
    const auto campaign = played();
    const auto text = saved(campaign);
    const auto file = parse(text);
    CHECK(file.status == File::Status::good && file.campaigns.size() == 1);
    CHECK(*file.campaigns[0].campaign == campaign && file.campaigns[0].driver == "Alpha");
    CHECK(format(file.campaigns) == text);
    // Worlds that this version does not have stay in the file.
    auto later = campaign;
    const auto extra = with_extra_league();
    for (std::uint8_t league = 1; league < 9; ++league)
        for (std::uint8_t world = 0; world < extra.leagues[league].worlds.size(); ++world)
            (void)settle(extra, later, {league, world}, race(1, 11000));
    const auto again = *parse(saved(later)).campaigns.at(0).campaign;
    CHECK(again == later && again.progress("test-league-h-world-3")->completed);
    CHECK(completed_worlds(content(), again) == 40 && !next(content(), again));
}

// None of these may load, crash or be repaired into something else.
void impossible() {
    const auto text = saved(played());
    const std::vector<std::function<void(Json &)>> edits{
        [](Json &c) { c["credits"] = -1; },
        [](Json &c) { c["credits"] = 100'000'000; },
        [](Json &c) { c["credits"] = 1.5; },
        [](Json &c) { c["credits"] = 18446744073709551615ULL; },
        [](Json &c) { c["difficulty"] = 3; },
        [](Json &c) { c["paint"] = 13; },
        [](Json &c) { c["slot"] = 8; },
        [](Json &c) { c["driver"] = nullptr; },
        [](Json &c) { c["car"]["model"] = 8; },
        [](Json &c) { c["car"]["motor"] = 6; },
        [](Json &c) { c["car"]["front"][0] = {40, 1}; },
        [](Json &c) { c["car"]["special"] = {3, 1}; },
        [](Json &c) { c["car"].erase("tires"); },
        [](Json &c) { c["worlds"][1]["id"] = c["worlds"][0]["id"]; },
        [](Json &c) { c["worlds"][1]["id"] = ""; },
        [](Json &c) { c["worlds"][1]["completed"] = 1; },
        [](Json &c) { c["worlds"][1]["records"][0]["best_place"] = 9; },
        [](Json &c) { c["worlds"][1]["records"][0]["races"] = -1; },
        [](Json &c) { c["worlds"][1]["records"][0]["race"]["ticks"] = 0; },
        [](Json &c) { c["worlds"][1]["records"][0]["race"]["vehicle"] = 8; },
        [](Json &c) { c["worlds"][1]["records"].push_back(c["worlds"][1]["records"][0]); },
        [](Json &c) { c["rewarded_leagues"].push_back("league-a"); },
        [](Json &c) { c.erase("worlds"); },
    };
    CHECK(parse(text).status == File::Status::good);
    for (std::size_t i = 0; i < edits.size(); ++i) {
        auto root = Json::parse(text);
        edits[i](root["campaigns"][0]);
        const auto file = parse(root.dump());
        if (file.status != File::Status::damaged || !file.campaigns.empty())
            throw std::runtime_error("edit " + std::to_string(i) + " was accepted");
    }
    for (const auto *other : {"", "[]", "{}", "null", R"({"format":"x","version":1,"campaigns":[]})"})
        CHECK(parse(other).status == File::Status::damaged);
    CHECK(parse(read(fixtures / "championship-tour-won.json")).status == File::Status::damaged);
}

void migration() {
    // Just begun: only the money, the car and the first world.
    const auto start = import_championship_tour(content(), read(fixtures / "championship-tour-start.json"));
    CHECK(start.status == File::Status::good && start.campaigns.size() == 1);
    const auto &fresh = *start.campaigns[0].campaign;
    CHECK(completed_worlds(content(), fresh) == 0 && fresh.leagues.empty());
    CHECK(next(content(), fresh) == (WorldRef{0, 0}) && fresh.credits == Json::parse(read(fixtures / "championship-tour-start.json"))
                                  ["tours"][0]["campaign"]["drivers"][0][1].get<int>());

    // In the third league: twenty races won, then places 2, 7 and 2.
    const auto text = read(fixtures / "championship-tour-running.json");
    const auto running = import_championship_tour(content(), text);
    CHECK(running.campaigns.size() == 2);
    const auto old = Json::parse(text)["tours"][0]["campaign"];
    const auto &campaign = *running.campaigns[0].campaign;
    CHECK(running.campaigns[0].driver == "Alpha" && running.campaigns[0].slot == 0);
    CHECK(campaign.difficulty == mcr::simulation::CpuDifficulty::medium);
    CHECK(campaign.credits == old["drivers"][0][1].get<int>());
    CHECK(campaign.car.model == old["drivers"][0][3].get<int>());
    CHECK(completed(content(), campaign, 0) && completed(content(), campaign, 1));
    CHECK((campaign.leagues == std::vector<std::string>{"league-a", "league-b"}));
    CHECK(state(content(), campaign, {2, 0}) == WorldState::completed);
    // Place 7 is not enough there. The world was open and stays open.
    CHECK(state(content(), campaign, {2, 1}) == WorldState::unlocked);
    CHECK(state(content(), campaign, {2, 2}) == WorldState::completed);
    CHECK(state(content(), campaign, {2, 3}) == WorldState::unlocked);
    CHECK(state(content(), campaign, {2, 4}) == WorldState::locked);
    CHECK(state(content(), campaign, {3, 0}) == WorldState::locked);
    // Places are kept. Races and times that nobody counted are not made up.
    const auto *record = campaign.record(*find(content(), {2, 1}));
    CHECK(record && record->best_place == 7 && record->races == 0 && record->race.ticks == 0);
    // The league goes on, with its own reward and nothing for the earlier ones.
    auto later = campaign;
    CHECK(settle(content(), later, {2, 1}, race(1, 12000)).completion_reward > 0);
    CHECK(!settle(content(), later, {1, 4}, race(1, 12000)).first_completion);
    const auto &hard = *running.campaigns[1].campaign;
    CHECK(running.campaigns[1].driver == "Bravo" &&
          hard.difficulty == mcr::simulation::CpuDifficulty::hard);

    // Won: everything is open and nothing is paid.
    const auto won = import_championship_tour(content(), read(fixtures / "championship-tour-won.json"));
    const auto &champion = *won.campaigns.at(0).campaign;
    CHECK(completed_worlds(content(), champion) == 40 && !next(content(), champion));
    CHECK(champion.leagues.size() == 8);
    CHECK(next(with_extra_league(), champion) == (WorldRef{8, 0}));

    // The same file always gives the same campaigns.
    CHECK(format(running.campaigns) == format(import_championship_tour(content(), text).campaigns));
    CHECK(parse(format(running.campaigns)).status == File::Status::good);
    auto broken = Json::parse(text);
    broken["tours"][0]["campaign"]["drivers"][0][3] = 8;
    CHECK(import_championship_tour(content(), broken.dump()).status == File::Status::damaged);
}

// Times come from the statistics, and only those of the Tour.
void times() {
    const auto file = import_championship_tour(content(), read(fixtures / "championship-tour-running.json"));
    DriverStats stats;
    stats.offer({0, 4, StatMode::tour, 1, 11000, 1'700'000'000, false});
    stats.offer({0, 0, StatMode::tour_unranked, 2, 2600, 1'700'000'100, false});
    stats.offer({1, 4, StatMode::versus, 1, 10000, 1'700'000'000, false});
    stats.offer({2, 3, StatMode::tour, 1, 9000, 1'700'000'000, false});
    stats.offer({30, 4, StatMode::tour, 1, 9000, 1'700'000'000, false}); // never driven
    const auto campaign = with_times(content(), *file.campaigns[0].campaign, stats);
    const auto record = [&](WorldRef ref) { return campaign->record(*find(content(), ref)); };
    CHECK((record({0, 0})->race == BestTime{11000, 1, 1'700'000'000}));
    CHECK((record({0, 0})->lap == BestTime{2600, 2, 1'700'000'100}));
    CHECK(record({0, 1})->race.ticks == 0 && record({0, 2})->race.ticks == 0);
    CHECK(!record({6, 0}));
}

struct Player {
    Store::Names names{};
    Store::Campaigns campaigns{};
};

void files(const fs::path &dir) {
    const auto profile = dir / "AsphaltDuell.ini";
    const auto path = world_tour_file(profile), old = championship_tour_file(profile);
    CHECK(path == dir / "WorldTour.json" && old == dir / "ChampionshipTour.json");
    const auto load = [&](Store &store, Player &player) {
        return store.load(content(), player.names, player.campaigns);
    };
    Player alpha{{"Alpha"}, {}};
    Store store(path, old);
    CHECK(load(store, alpha) && !store.imported() && !store.damaged());
    store.save(alpha.names, alpha.campaigns);
    CHECK(!fs::exists(path)); // nothing to keep yet
    const auto campaign = played();
    alpha.campaigns[0] = std::make_shared<const Campaign>(campaign);
    store.save(alpha.names, alpha.campaigns);
    const auto text = read(path);
    const auto stamp = fs::last_write_time(path);
    store.save(alpha.names, alpha.campaigns);
    CHECK(fs::last_write_time(path) == stamp);

    // Names decide who a campaign belongs to, then the place in the list.
    Player other{{"Zoe", "Alpha", "Alpha"}, {}};
    Store moved(path, old);
    CHECK(load(moved, other) && !other.campaigns[0] && other.campaigns[1] && !other.campaigns[2]);
    CHECK(*other.campaigns[1] == campaign);

    // One without its driver stays in the file and comes back with them.
    Player stranger{{"Zoe"}, {}};
    Store kept(path, old);
    CHECK(load(kept, stranger) && !stranger.campaigns[0]);
    stranger.campaigns[0] = std::make_shared<const Campaign>(campaign);
    kept.save(stranger.names, stranger.campaigns);
    Player back{{"Zoe", "Alpha"}, {}};
    Store again(path, old);
    CHECK(load(again, back) && back.campaigns[0] && back.campaigns[1]);

    // A newer version's file is not touched, a damaged one is put aside.
    auto json = Json::parse(text);
    json["version"] = file_version + 1;
    write(path, json.dump());
    Player newer{{"Alpha"}, {}};
    Store closed(path, old);
    CHECK(!load(closed, newer) && read(path) == json.dump());
    CHECK(closed.problem() == "it was saved by a newer version");
    for (int n = 1; n <= 2; ++n) {
        const auto broken = text.substr(0, text.size() / 2);
        write(path, broken);
        Player lost{{"Alpha"}, {}};
        Store damaged(path, old);
        CHECK(load(damaged, lost) && !lost.campaigns[0]);
        const auto aside = dir / ("WorldTour.damaged-" + std::to_string(n) + ".json");
        CHECK(damaged.damaged() == aside && read(aside) == broken && !fs::exists(path));
        lost.campaigns[0] = std::make_shared<const Campaign>(campaign);
        damaged.save(lost.names, lost.campaigns);
        CHECK(fs::exists(path) && read(aside) == broken);
        fs::remove(path);
    }
#ifndef _WIN32
    // One that cannot even be put aside stays where it is, and the mode closed.
    if (::geteuid() != 0) {
        write(path, "{");
        fs::permissions(dir, fs::perms::owner_read | fs::perms::owner_exec);
        Player locked{{"Alpha"}, {}};
        Store stuck(path, old);
        const bool opened = load(stuck, locked);
        fs::permissions(dir, fs::perms::owner_all);
        CHECK(!opened && !stuck.problem().empty() && !stuck.damaged() && read(path) == "{");
        fs::remove(path);
    }
#endif

    // The Championship Tour is taken over once. Its file is never changed.
    const auto earlier = read(fixtures / "championship-tour-running.json");
    write(old, earlier);
    Player first{{"Alpha", "Bravo"}, {}};
    Store import(path, old);
    CHECK(load(import, first) && import.imported() && first.campaigns[0] && first.campaigns[1]);
    // Interrupted before the first save, it happens again with the same result.
    Player repeated{{"Alpha", "Bravo"}, {}};
    Store second(path, old);
    CHECK(load(second, repeated) && *repeated.campaigns[0] == *first.campaigns[0]);
    import.save(first.names, first.campaigns);
    CHECK(fs::exists(path) && read(old) == earlier);
    auto ahead = *first.campaigns[0];
    (void)settle(content(), ahead, {2, 1}, race(1, 12000));
    first.campaigns[0] = std::make_shared<const Campaign>(ahead);
    import.save(first.names, first.campaigns);
    Player later{{"Alpha", "Bravo"}, {}};
    Store third(path, old);
    CHECK(load(third, later) && !third.imported() && *later.campaigns[0] == ahead);
    CHECK(read(old) == earlier);
    // A Championship Tour that cannot be read is left alone and not taken over.
    fs::remove(path);
    write(old, "{");
    Player none{{"Alpha"}, {}};
    Store unreadable(path, old);
    CHECK(load(unreadable, none) && !none.campaigns[0] && read(old) == "{");
}

} // namespace

// The argument is the folder with the fixtures.
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    fixtures = argv[1];
    const auto dir = fs::temp_directory_path() /
                     ("mcr-world-tour-" + std::to_string(mcr::platform::process_id()));
    const int result = run_checks([&] {
        fs::create_directories(dir);
        round_trip();
        impossible();
        migration();
        times();
        files(dir);
    });
    std::error_code error;
    fs::remove_all(dir, error);
    return result;
}

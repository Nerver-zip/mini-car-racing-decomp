// The Experimental League: its package, its records, its place in the Time
// Trial, and that nothing else knows it. Needs no game data.
#include "mcr/app/experimental_league.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/platform/process.hpp"

#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <set>
#include <string>

namespace fs = std::filesystem;
using namespace mcr::app;
using A = FrontendAction;
using S = FrontendScreen;

namespace {

int failures = 0;
void check(bool ok, const std::string &what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

void write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string id_of(int track) { return "track-" + std::to_string(track); }

std::string league_text(int series) {
    std::string text = R"({"name": "Test League", "series": [)";
    for (int s = 0; s < series; ++s) {
        text += (s ? "," : "") + std::string(R"({"name": "Series )") + std::to_string(s + 1) +
                R"(", "tracks": [)";
        for (int t = 0; t < 5; ++t) {
            const int n = s * 5 + t + 1;
            text += (t ? "," : "") + std::string(R"({"id": ")") + id_of(n) +
                    R"(", "name": "Track )" + std::to_string(n) +
                    R"(", "note": "A note", "about": ["One line."], "laps": )" +
                    std::to_string(1 + n % 3) +
                    (n == 4 ? R"(, "seams": [[0, 0, 1, 0, 0.5, -2, 2, -1]])" : "") +
                    R"(, "route": [[0.1, 0.2], [0.3, 0.4]]})";
        }
        text += "]}";
    }
    return text + "]}";
}

void package(const fs::path &folder, int series, const std::string &version = "1.0.0") {
    write(
        folder / "manifest.json",
        R"({"format": 1, "component": "assets", "name": "experimental-league", "layout": 1, "title": "Tracks", "version": ")" +
            version + R"(", "files": []})");
    write(folder / "league.json", league_text(series));
    for (int n = 1; n <= series * 5; ++n)
        write(folder / (id_of(n) + ".course"), "x"), write(folder / (id_of(n) + ".rgb565"), "x");
}

bool refused(const fs::path &folder) {
    try {
        (void)read_experimental_league(folder);
        return false;
    } catch (const std::runtime_error &) {
        return true;
    }
}

void reading(const fs::path &root) {
    std::string problem = "old";
    check(!find_experimental_league(root / "nothing", problem) && problem.empty(),
          "no package is no problem");
    const auto good = root / "assets" / "experimental-league" / "1.0.0";
    package(good, 6);
    const auto league = find_experimental_league(root / "assets", problem);
    check(league && problem.empty(), "the package is found");
    if (!league) return;
    check(league->name == "Test League" && league->series.size() == 6 &&
              league->tracks.size() == 30,
          "30 tracks in six series");
    check(league->tracks[3].seams.size() == 1 && league->tracks[3].seams[0].move[0] == -2.F &&
              league->tracks[4].seams.empty(),
          "seams");
    check(league->tracks[7].laps == 3 && league->tracks[7].course == good / "track-8.course" &&
              league->tracks[7].route.size() == 2,
          "a track");

    // A newer package that does not work leaves the older one in use.
    package(root / "assets" / "experimental-league" / "1.1.0", 6, "1.1.0");
    fs::remove(root / "assets" / "experimental-league" / "1.1.0" / "track-9.course");
    const auto older = find_experimental_league(root / "assets", problem);
    check(older && older->tracks[0].course == good / "track-1.course" && !problem.empty(),
          "an unusable package is reported and passed over");

    const auto bad = root / "bad";
    const auto with = [&](const std::string &from, const std::string &to) {
        package(bad, 6);
        auto text = league_text(6);
        const auto at = text.find(from);
        check(at != std::string::npos, "the test changes something");
        write(bad / "league.json", text.replace(at, from.size(), to));
        return refused(bad);
    };
    check(with("track-2", "track-1"), "an id used twice");
    check(with("track-2", "../track"), "an id that is a path");
    check(with("track-2", "Track2"), "an id with capitals");
    check(with("\"laps\": 2", "\"laps\": 0"), "no laps");
    check(with("A note", "A \\u0001"), "text the menu cannot write");
    check(with("Series 1", ""), "a series without a name");
    check(with("[[0, 0, 1, 0, 0.5, -2, 2, -1]]", "[[0, 0]]"), "half a seam");
    check(with("{\"name\": \"Test", "{\"name\": Test"), "broken JSON");
    package(bad, 7);
    check(refused(bad), "more tracks than the menu shows");
    check(read_experimental_picture(good / "track-1.rgb565").empty(),
          "a picture of the wrong size");
    write(good / "track-1.rgb565", std::string(2U * 1024U * 512U, '\x21'));
    const auto picture = read_experimental_picture(good / "track-1.rgb565");
    check(picture.size() == 1024U * 512U && picture.back() == 0x2121, "a picture");
}

void records(const fs::path &root) {
    const auto league = read_experimental_league(root / "assets" / "experimental-league" / "1.0.0");
    const auto profile = root / "profile" / "Profiles.dat";
    write(profile, "the original's own file");
    const auto file = experimental_records_file(profile);
    check(file.parent_path() == profile.parent_path() && file != profile,
          "a file beside the profile");
    std::vector<ExperimentalRecord> records;
    ExperimentalRecords store(file);
    check(store.load(league, records) && records.size() == 30 && records[0].ticks == 0,
          "no records yet");
    store.save(league, records);
    check(!fs::exists(file), "nothing to keep, nothing written");
    records[4] = {2345, "Zo\xEB"}, records[29] = {999, "Pilot"};
    store.save(league, records);

    // The next start, with a league that has lost its last series.
    auto smaller = league;
    smaller.tracks.resize(25), smaller.series.resize(5);
    std::vector<ExperimentalRecord> again;
    ExperimentalRecords second(file);
    check(second.load(smaller, again) && again.size() == 25 && again[4].ticks == 2345 &&
              again[4].driver == "Zo\xEB",
          "records come back");
    again[0] = {500, "Pilot"};
    second.save(smaller, again);
    ExperimentalRecords third(file);
    check(third.load(league, records) && records[29].ticks == 999 && records[0].ticks == 500,
          "records of absent tracks are kept");
    auto moved = league;
    std::swap(moved.tracks[0], moved.tracks[9]);
    ExperimentalRecords fourth(file);
    check(fourth.load(moved, records) && records[9].ticks == 500 && records[0].ticks == 0,
          "records follow the id, not the place");

    for (const auto *text :
         {R"({"schema": 2, "records": {}})", "broken",
          R"({"schema": 1, "records": {"track-1": {"ticks": -5, "driver": []}}})"}) {
        write(file, text);
        ExperimentalRecords other(file);
        check(!other.load(league, records) && records.size() == 30 && records[0].ticks == 0,
              "a file that cannot be used");
        records[0] = {1, "x"};
        other.save(league, records);
        check(mcr::platform::read_text(file, 4096) == text, "and is left alone");
    }
    check(mcr::platform::read_text(profile, 4096) == "the original's own file",
          "the profile is never touched");
}

FrontendNavigationState at_selector(std::shared_ptr<const ExperimentalLeague> league) {
    FrontendNavigationState state;
    state.selected_driver_slot = 1;
    state.driver_names[1] = "Pilot";
    state.screen = S::course_selector;
    state.selected_course = 0;
    state.experimental.league = std::move(league);
    state.experimental.records.resize(30);
    return state;
}
void press(FrontendNavigationState &state, A action, int times = 1) {
    for (int i = 0; i < times; ++i) (void)apply_frontend_action(state, action);
}

void menu(const std::shared_ptr<const ExperimentalLeague> &league) {
    auto state = at_selector(league);
    press(state, A::course_next_league, 6);
    check(!state.experimental.open && state.selected_course == 30, "League G comes first");
    press(state, A::course_next_league);
    check(frontend_experimental_league(state) == league.get() && state.experimental.track == 0,
          "the league follows League G");
    std::set<int> seen;
    for (int i = 0; i < 40; ++i)
        seen.insert(state.experimental.track), press(state, A::course_next_stage);
    check(seen.size() == 30 && state.experimental.track == 29,
          "the arrows reach all 30, nothing is locked");
    press(state, A::course_next_league);
    check(state.experimental.track == 25 || state.experimental.track == 29,
          "the last series is the end");
    press(state, A::course_previous_league, 2);
    check(state.experimental.open && state.experimental.track % 5 == 0, "series by series");
    for (int i = 0; i < 30; ++i) {
        press(state, static_cast<A>(static_cast<int>(A::experimental_track_1) + i));
        check(state.experimental.track == i, "a click on a name");
    }
    std::set<int> drawn;
    for (int i = 0; i < 400; ++i)
        press(state, A::course_random), drawn.insert(state.experimental.track);
    check(drawn.size() > 25, "Random draws from all");
    press(state, A::experimental_track_1);
    press(state, A::course_previous_league);
    check(!state.experimental.open && state.selected_course == 30, "back to League G");

    // Without the package the selector is the original's.
    auto plain = at_selector(nullptr);
    press(plain, A::course_next_league, 9);
    check(!plain.experimental.open && plain.selected_course == 30, "no package, no league");
    press(plain, A::experimental_track_1);
    check(plain.selected_course == 30 && plain.screen == S::course_selector,
          "nor by a stray action");

    // Split screen and network games share the page but not the league.
    for (const bool network : {false, true})
        for (const auto mode : {SplitScreenMode::versus, SplitScreenMode::fun}) {
            auto other = at_selector(league);
            (network ? other.network_session : other.local_mode_session) = true;
            other.split_screen_mode = mode;
            press(other, A::course_next_league, 9);
            check(!other.experimental.open && !frontend_experimental_league(other),
                  "not in games of several players");
            other.experimental.open = true; // left open from a Time Trial before
            check(!frontend_experimental_league(other), "even if it was open");
        }
}

void race(const std::shared_ptr<const ExperimentalLeague> &league) {
    RaceSession session;
    auto state = at_selector(league);
    state.course_record_ticks[30] = 1234, state.course_record_drivers[30] = "Old";
    const auto times = state.course_record_ticks;
    const auto names = state.course_record_drivers;
    press(state, A::course_next_league, 7);
    press(state, static_cast<A>(static_cast<int>(A::experimental_track_1) + 3));
    check(apply_frontend_action(state, A::confirm_selected_course).effect ==
              FrontendEffect::launch_time_trial,
          "OK starts the race");
    auto launch = session.prepare(state);
    check(launch.time_trial() && launch.experimental &&
              launch.course == experimental_course_base + 3,
          "a Time Trial with a number of its own");
    check(launch.experimental && launch.experimental->file == league->tracks[3].course &&
              launch.experimental->laps == 2 && launch.experimental->seams.size() == 1,
          "with file, laps and seam");
    check(!launch.record.best_ticks, "League G's record is not this track's");
    launch.record.improved = true, launch.record.best_ticks = 3000;
    check(session.complete(state, std::move(launch), RaceExit::finished).keep_running, "finished");
    check(state.experimental.records[3].ticks == 3000 &&
              state.experimental.records[3].driver == "Pilot",
          "the record is kept");
    check(state.course_record_ticks == times && state.course_record_drivers == names,
          "no original record changes");
    check(state.screen != S::time_trial_race && state.experimental.open &&
              state.experimental.track == 3,
          "back at the same track");
    state.screen = S::course_selector;
    auto next = session.prepare(state);
    check(next.record.best_ticks == 3000, "the time to beat");
    (void)session.complete(state, std::move(next), RaceExit::cancelled);
    check(state.experimental.records[3].ticks == 3000, "a race that ends early changes nothing");

    // The original's courses as before.
    state.experimental.open = false, state.selected_course = 30, state.screen = S::course_selector;
    auto original = session.prepare(state);
    check(!original.experimental && original.course == 30 && original.record.best_ticks == 1234,
          "League G as before");
    (void)session.complete(state, std::move(original), RaceExit::cancelled);
}

void layout() {
    for (std::size_t a = 0; a < 30; ++a) {
        const auto r = experimental_row(a);
        check(r.x >= 0 && r.x + r.width <= 348 && r.y >= 0 && r.y + r.height <= 440,
              "a row on the left part of the page");
        for (std::size_t b = 0; b < a; ++b) {
            const auto q = experimental_row(b);
            check(r.x >= q.x + q.width || q.x >= r.x + r.width || r.y >= q.y + q.height ||
                      q.y >= r.y + r.height,
                  "rows do not overlap");
        }
    }
}

} // namespace

int main() {
    const auto root = fs::temp_directory_path() /
                      ("mcr-experimental-league-" + std::to_string(mcr::platform::process_id()));
    fs::remove_all(root);
    try {
        reading(root), records(root);
        const auto league = std::make_shared<const ExperimentalLeague>(
            read_experimental_league(root / "assets" / "experimental-league" / "1.0.0"));
        menu(league), race(league), layout();
    } catch (const std::exception &error) {
        check(false, error.what());
    }
    fs::remove_all(root);
    return failures ? 1 : 0;
}

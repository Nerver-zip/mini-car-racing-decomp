// Install, use, damage, repair, switch and recover one installation, with
// real files and a real child process.
#include "fixtures.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/launcher/profiles.hpp"
#include "mcr/launcher/session.hpp"
#include "mcr/launcher/settings.hpp"
#include "mcr/launcher/setup.hpp"

#include <thread>

#ifndef _WIN32
#include <unistd.h>
#endif

using namespace fixture;
using Kind = LauncherError::Kind;
using namespace std::chrono_literals;

namespace {

GameState play(Installation &installation, const fs::path &user, GameSession **out = nullptr,
               mcr::app::Experience experience = mcr::app::Experience::classic) {
    static std::optional<GameSession> session;
    session.emplace(GameSession::start(installation, {}, user, experience));
    if (out)
        *out = &*session;
    for (int i = 0; i < 2000; ++i) {
        const auto state = session->poll(installation);
        if (state != GameState::starting && !(state == GameState::ready && !out))
            return state;
        std::this_thread::sleep_for(5ms);
    }
    return session->state();
}

struct Interrupted {};

} // namespace

int main() {
    const Folder folder("mcr-life");
    const auto user = folder.path / "user data";
    fs::create_directories(user);
    const auto data = rules();
    const auto media = make_originals(folder.path / "disc");
    const auto packages = folder.path / "packages";
    const auto game = make_package(packages, fake_game(), {});
    const auto launcher =
        make_package(packages, fake_game(), {Component::launcher, "0.1.0", "good", "0.0.0"});
    const std::vector<PackageSource> bundle{{launcher}, {game}};
    const std::vector<Manifest> manifests{read_package({launcher}), read_package({game})};
    const auto needed = needed_space(data, manifests, 2000);
    ProgressSink progress;

    // Finding the originals.
    check(find_originals(data, media).dat.file.filename() == "DATFILE.DAT",
          "upper-case disc names");
    check(find_originals(data, media / "DATFILE.DAT").dat.file.filename() == "DATFILE.DAT",
          "choosing a file means its folder");
    put(folder.path / "half" / "datfile.dat", dat_bytes);
    refuses(Kind::missing_source, "only one file",
            [&] { (void)find_originals(data, folder.path / "half"); });
    refuses(Kind::missing_source, "no such drive",
            [&] { (void)find_originals(data, folder.path / "gone"); });
    put(folder.path / "half" / "AsphaltDuell.exe", "short");
    refuses(Kind::unsupported_data, "another edition",
            [&] { (void)find_originals(data, folder.path / "half"); });
#ifndef _WIN32
    make_originals(folder.path / "twice");
    put(folder.path / "twice" / "datfile.dat", dat_bytes);
    refuses(Kind::unsupported_data, "two spellings",
            [&] { (void)find_originals(data, folder.path / "twice"); });
#endif

    // Destinations.
    const auto busy = folder.path / "Jogos é";
    put(busy / "precious.txt", "mine");
    const auto destination = plan_destination(busy, media, needed);
    check(destination.root == busy / "Mini Car Racing" && !destination.existing,
          "unrelated files get a neighbor, not an owner");
    refuses(Kind::destination, "inside the source",
            [&] { (void)plan_destination(media / "game", media, needed); });
    refuses(Kind::destination, "around the source",
            [&] { (void)plan_destination(media, media, needed); });
    refuses(Kind::destination, "relative path", [&] { (void)plan_destination("games", media, 0); });
    refuses(Kind::destination, "a file",
            [&] { (void)plan_destination(busy / "precious.txt", media, 0); });
    refuses(Kind::no_space, "a full disk",
            [&] { (void)plan_destination(busy, media, std::uint64_t{1} << 60U); });
#ifndef _WIN32
    fs::create_directory_symlink(media, folder.path / "alias");
    refuses(Kind::destination, "a link into the source",
            [&] { (void)plan_destination(folder.path / "alias" / "game", media, needed); });
    if (::geteuid() != 0) {
        fs::create_directories(folder.path / "readonly");
        fs::permissions(folder.path / "readonly", fs::perms::owner_read | fs::perms::owner_exec);
        refuses(Kind::destination, "a read-only folder",
                [&] { (void)plan_destination(folder.path / "readonly", media, needed); });
        std::string said;
        try {
            (void)plan_destination(folder.path / "readonly" / "USB" / "Games", media, needed);
        } catch (const LauncherError &error) {
            said = error.what();
        }
        check(said.find("does not exist") != std::string::npos, "an absent drive is named as such");
    }
#endif

    // A modified file of the right size is refused and nothing is committed.
    SetupRequest request{destination, find_originals(data, media), bundle, user};
    {
        auto wrong = dat_bytes;
        wrong[1234] ^= 1;
        put(folder.path / "modified" / "datfile.dat", wrong);
        put(folder.path / "modified" / "AsphaltDuell.exe", exe_bytes);
        auto bad = request;
        bad.originals = find_originals(data, folder.path / "modified");
        refuses(Kind::unsupported_data, "modified original",
                [&] { (void)install(data, bad, probe_program, progress); });
        check(!Installation::present(destination.root), "no record after a refused import");
        check(!fs::exists(destination.root / "data" / "original" / "datfile.dat"),
              "no data after a refused import");
    }
    // Cancelling at the first safe point of every step, then finishing.
    {
        int steps = 0;
        for (int stop_at = 1; stop_at < 60; ++stop_at) {
            ProgressSink sink;
            int probes = 0;
            const Probe probe = [&](const fs::path &program) {
                if (++probes == stop_at)
                    throw Interrupted();
                return probe_program(program);
            };
            if (stop_at > 2)
                break;
            try {
                (void)install(data, request, probe, sink);
                break;
            } catch (const Interrupted &) {
                ++steps;
            }
            check(plan_destination(busy, media, needed).root == destination.root,
                  "an interrupted setup is resumed in the same folder");
        }
        check(steps == 2, "setup was interrupted in both packages");
        ProgressSink sink;
        sink.cancel();
        try {
            (void)install(data, request, probe_program, sink);
            check(false, "cancelled setup finished");
        } catch (const Cancelled &) {
        }
    }
    auto installation = install(data, request, probe_program, progress);
    const auto &root = destination.root;
    check(installation.record().complete && installation.record().game.active == "1.0.0" &&
              installation.record().launcher.active == "0.1.0",
          "installed versions");
    check(installation.record().find(Component::game, "1.0.0")->lan.arithmetic == "00ff",
          "arithmetic from this computer's own build info");
    check(get(busy / "precious.txt") == "mine", "unrelated file kept");
    check(fs::is_empty(root / "staging"), "staging is empty");
    check(quick_check(data, installation.paths()).good(), "stored originals");
    check(fs::hard_link_count(root / "data" / "original" / "datfile.dat") == 1 &&
              !fs::is_symlink(root / "data" / "original" / "datfile.dat"),
          "an independent copy");
    check(get(media / "DATFILE.DAT") == dat_bytes && get(media / "asphaltduell.EXE") == exe_bytes,
          "source untouched");
    check(parse_record(format_record(installation.record())) == installation.record(),
          "record round trip");
    check(plan_destination(root, {}, needed).existing, "existing installation recognized");

    // The source may go now.
    fs::remove_all(media);
    check(play(installation, user) == GameState::finished, "play without the source");
    check(get(user / "logs" / "experience.txt") == "classic",
          "Classic launch keeps the original command line");
    check(play(installation, user, nullptr, mcr::app::Experience::enhanced) == GameState::finished,
          "Enhanced launch works through the same executable");
    check(get(user / "logs" / "experience.txt") == "enhanced",
          "Enhanced launch selects its execution profile explicitly");
    check(!installation.record().game.trial &&
              installation.record().find(Component::game, "1.0.0")->health == Health::good,
          "a picture confirms the version");

    // Damage to program files is repaired offline; the profile is not touched.
    put(user / "AsphaltDuell.ini", "drivers");
    const auto version_folder = installation.directory(Component::game, "1.0.0");
    put(version_folder / "lib" / "note.txt", "damaged");
    put(version_folder / "my screenshot.png", "keep me");
    auto report = verify(data, installation, progress);
    check(report.versions.size() == 1 && report.versions[0].files.size() == 1 &&
              report.versions[0].package_good && report.originals.good(),
          "damage is located");
    check(repair(data, installation, report, std::nullopt, probe_program, progress).complete(),
          "program repair");
    check(verify(data, installation, progress).good(), "repaired");
    check(get(version_folder / "my screenshot.png") == "keep me",
          "a player's file survives repair");
    check(get(user / "AsphaltDuell.ini") == "drivers", "profile survives repair");

    // A lost package alone cannot be recreated, and is reported.
    const auto package =
        installation.package_file(*installation.record().find(Component::game, "1.0.0"));
    const auto package_bytes = get(package);
    put(package, "x");
    report = verify(data, installation, progress);
    check(report.versions.size() == 1 && !report.versions[0].package_good, "damaged package");
    check(repair(data, installation, report, std::nullopt, probe_program, progress)
                  .unrepaired.size() == 1,
          "a version without its package needs a download");
    put(package, package_bytes);

    // Damaged originals need the disc again, and only then.
    const auto stored = root / "data" / "original" / "datfile.dat";
    fs::permissions(stored, fs::perms::owner_write, fs::perm_options::add);
    auto flipped = dat_bytes;
    flipped[77] ^= 1;
    put(stored, flipped);
    report = verify(data, installation, progress);
    check(report.originals.dat == DataState::damaged &&
              report.originals.executable == DataState::good && report.versions.empty(),
          "damaged original located");
    check(repair(data, installation, report, std::nullopt, probe_program, progress).needs_originals,
          "repair asks for the disc");
    make_originals(media);
    check(repair(data, installation, report, find_originals(data, media), probe_program, progress)
              .complete(),
          "repair from the disc");
    check(verify(data, installation, progress).good(), "original repaired");
    fs::remove_all(media);

    // A damaged record falls back to its copy, then to a rebuild.
    put(installation.paths().record(), "{");
    check(Installation::open(root).record() == installation.record(), "backup record");
    auto backup = installation.paths().record();
    backup += ".bak";
    put(backup, "{");
    refuses(Kind::damaged, "no readable record", [&] { (void)Installation::open(root); });
    auto rebuilt = Installation::rebuild(root);
    check(rebuilt.record().game.active == "1.0.0" && rebuilt.record().launcher.active == "0.1.0",
          "rebuilt record");
    installation.save();
    auto hostile = format_record(installation.record());
    hostile.replace(hostile.find("\"1.0.0\""), 7, "\"../..\"");
    try {
        (void)parse_record(hostile);
        check(false, "a record may not name a path");
    } catch (const std::exception &) {
    }
    auto invalid_requirement = installation.record();
    invalid_requirement.versions.front().min_launcher = "unknown";
    try {
        (void)parse_record(format_record(invalid_requirement));
        check(false, "a malformed launcher requirement cannot sort as an older version");
    } catch (const std::exception &) {
    }

    // New versions: one that cannot run, one that crashes, one that hangs.
    const auto add = [&](const PackageSpec &spec) {
        installation.add({make_package(packages, fake_game(), spec)}, probe_program, progress);
        installation.save();
    };
    refuses(Kind::health, "a program that does not start",
            [&] { add({Component::game, "1.1.0", "broken-probe"}); });
    check(!installation.record().find(Component::game, "1.1.0") &&
              !fs::exists(installation.directory(Component::game, "1.1.0")),
          "a failed health check leaves nothing");
    for (const char *mode : {"crash-early", "refuse"}) {
        const std::string version = mode[0] == 'c' ? "1.2.0" : "1.3.0";
        add({Component::game, version, mode});
        installation.activate(Component::game, version);
        check(installation.record().game.trial == 0U, "on trial");
        check(play(installation, user) == GameState::failed, std::string(mode) + " is a failure");
        check(recover_game(installation, true) == version &&
                  installation.record().game.active == "1.0.0" &&
                  installation.record().find(Component::game, version)->health == Health::failed,
              std::string(mode) + " returns to the last good version");
    }
    check(play(installation, user) == GameState::finished, "the previous version still plays");

    // Cancelling a slow start is the player's choice, not a defect.
    add({Component::game, "1.4.0", "no-signal"});
    installation.activate(Component::game, "1.4.0");
    {
        auto session = GameSession::start(installation, {}, user);
        check(installation.record().game.trial == 1U, "a start is counted before it runs");
        check(session.poll(installation) == GameState::starting, "no picture yet");
        check(session.slow(GameSession::Clock::now() + GameSession::slow_after + 1s), "slow start");
        session.cancel(installation);
        check(session.state() == GameState::cancelled && installation.record().game.trial == 0U &&
                  !recover_game(installation, false),
              "a cancelled start keeps the version");
        auto hung = GameSession::start(installation, {}, user);
        check(hung.poll(installation, GameSession::Clock::now() + GameSession::give_up_after +
                                          1s) == GameState::failed,
              "a start without a picture ends");
        // The computer lost power during the next start.
        installation.begin_trial(Component::game);
        auto after_restart = Installation::open(root);
        check(recover_game(after_restart, false) == "1.4.0" &&
                  after_restart.record().game.active == "1.0.0",
              "two unfinished starts return to the last good version");
    }
    installation.reload();

    // Nothing changes under a running race.
    add({Component::game, "1.5.0", "hold"});
    installation.activate(Component::game, "1.5.0");
    GameSession *race = nullptr;
    check(play(installation, user, &race) == GameState::ready, "race running");
    refuses(Kind::busy, "second game", [&] { (void)GameSession::start(installation, {}, user); });
    refuses(Kind::busy, "switch during a race",
            [&] { installation.activate(Component::game, "1.0.0"); });
    refuses(Kind::busy, "remove during a race",
            [&] { installation.remove(Component::game, "1.4.0"); });
    put(installation.directory(Component::game, "1.5.0") / "stop", "");
    for (int i = 0; i < 1000 && race->poll(installation) == GameState::ready; ++i)
        std::this_thread::sleep_for(5ms);
    check(race->state() == GameState::finished, "race ended");
    check(installation.revert(Component::game, false) &&
              installation.record().game.active == "1.0.0" &&
              installation.record().game.previous == "1.5.0",
          "deliberate rollback");

    // A crash after the first picture is reported, and does not undo it.
    add({Component::game, "1.6.0", "crash-late"});
    installation.activate(Component::game, "1.6.0");
    (void)play(installation, user);
    {
        GameSession *late = nullptr;
        (void)play(installation, user, &late);
        for (int i = 0; i < 1000 && late->state() != GameState::failed; ++i) {
            (void)late->poll(installation);
            std::this_thread::sleep_for(5ms);
        }
        check(late->state() == GameState::failed && !recover_game(installation, true),
              "a later crash is not a failed update");
    }

    const auto lock = installation.lock_for_changes();
    refuses(Kind::busy, "two launchers", [&] { (void)installation.lock_for_changes(); });

    installation.activate(Component::game, "1.0.0");
    installation.prune(0);
    check(installation.record().find(Component::game, "1.0.0") &&
              installation.record().find(Component::game, "1.6.0") &&
              !installation.record().find(Component::game, "1.2.0") &&
              !fs::exists(installation.directory(Component::game, "1.2.0")),
          "pruning keeps the active and previous versions");
    check(get(version_folder / "my screenshot.png") == "keep me", "a player's file survives");

    // Profiles.
    const auto profile = user / "AsphaltDuell.ini";
    const auto enhanced_profile = mcr::app::game_profile(user, mcr::app::Experience::enhanced);
    check(back_up_profile(profile, "1.0.0") && back_up_profile(profile, "1.0.0") &&
              list_backups(profile).size() == 1,
          "an unchanged profile is kept once");
    put(profile, "newer drivers");
    put(mcr::app::profile_schema_file(profile), "2\n");
    check(!profile_compatible(profile, 1) && profile_compatible(profile, 2), "newer save layout");
    installation.record().find(Component::game, "1.6.0")->profile_schema = 1;
    refuses(Kind::profile, "an older build may not open a newer save",
            [&] { switch_game(installation, "1.6.0", profile); });
    check(installation.record().game.active == "1.0.0" && get(profile) == "newer drivers",
          "nothing changed");
    restore_backup(profile, list_backups(profile).back(), "1.0.0");
    check(get(profile) == "drivers" && profile_compatible(profile, 1), "restored backup");
    check(list_backups(profile).size() == 2, "the replaced profile is a backup too");
    switch_game(installation, "1.6.0", profile);
    check(installation.record().game.active == "1.6.0", "compatible after restoring");
    put(enhanced_profile, "enhanced drivers");
    switch_game(installation, "1.0.0", profile, enhanced_profile);
    switch_game(installation, "1.6.0", profile, enhanced_profile);
    check(list_backups(profile).size() >= 2 && list_backups(enhanced_profile).size() == 1 &&
              get(profile) == "drivers" && get(enhanced_profile) == "enhanced drivers",
          "Classic and Enhanced progression and backups use separate namespaces");
    refuses(Kind::other, "a backup cannot cross experience profiles",
            [&] { restore_backup(profile, list_backups(enhanced_profile).front(), "1.6.0"); });

    // Force a single timestamp even on machines where writing ten durable
    // backups would otherwise span more than a second.
    const auto rapid = folder.path / "rapid" / profile.filename();
    for (const auto suffix : {"9", "10"}) {
        const auto path = profile_backups(rapid) / (std::string("2026-12-20T180000Z-") + suffix);
        put(path / profile.filename(), suffix);
        put(path / "backup.json", R"({"taken":"2026-12-20T18:00:00Z","version":"1.0.0"})");
    }
    const auto same_second = list_backups(rapid);
    check(same_second.size() == 2 && get(same_second.front().folder / profile.filename()) == "10",
          "within one second, the tenth backup is newer than the ninth");

    const auto classic_backups = list_backups(profile).size();
    const auto marker = mcr::app::profile_schema_file(enhanced_profile);
    const auto first_enhanced = list_backups(enhanced_profile).front();
    const auto backup_marker =
        mcr::app::profile_schema_file(first_enhanced.folder / enhanced_profile.filename());
    put(enhanced_profile, "more progress");
    put(marker, "1unknown");
    check(!profile_compatible(enhanced_profile, 1), "a malformed schema cannot open as schema 1");
    put(marker, std::string(4097, '1'));
    refuses(Kind::profile, "restoration needs a readable backup of the current marker",
            [&] { restore_backup(enhanced_profile, first_enhanced, "1.6.0"); });
    check(get(enhanced_profile) == "more progress" && fs::exists(marker),
          "a failed backup preserves the file and marker");
    fs::remove(marker);
    put(backup_marker, std::string(4097, '2'));
    refuses(Kind::profile, "a backup must not lose its schema on restoration",
            [&] { restore_backup(enhanced_profile, first_enhanced, "1.6.0"); });
    check(get(enhanced_profile) == "more progress", "failed restore preserves newer progress");
    fs::remove(backup_marker);
#ifndef _WIN32
    const auto alias = profile_backups(enhanced_profile) / "other";
    fs::create_directory_symlink(list_backups(profile).front().folder, alias);
    check(list_backups(enhanced_profile).size() == 1, "a linked Classic backup is ignored");
#endif
    for (int i = 0; i < 14; ++i) {
        put(enhanced_profile, "drivers " + std::to_string(i));
        back_up_profiles(enhanced_profile, profile, "1.6.0");
    }
    const auto recent = list_backups(enhanced_profile);
    check(recent.size() == 10 &&
              get(recent.front().folder / enhanced_profile.filename()) == "drivers 13" &&
              get(recent.back().folder / enhanced_profile.filename()) == "drivers 4" &&
              list_backups(profile).size() == classic_backups && get(profile) == "drivers",
          "retention keeps ten newest Enhanced saves without pruning Classic");

    // Championship Tours travel with the profile that they belong to.
    const auto toured = folder.path / "toured" / profile.filename();
    const auto tours = mcr::app::championship_tour_file(toured);
    put(toured, "drivers");
    check(back_up_profile(toured, "1.0.0") && list_backups(toured).size() == 1, "without Tours");
    put(tours, "first tour");
    check(back_up_profile(toured, "1.0.0") && back_up_profile(toured, "1.0.0") &&
              list_backups(toured).size() == 2,
          "a changed Tour is a changed profile");
    put(tours, "second tour");
    restore_backup(toured, list_backups(toured).front(), "1.0.0");
    check(get(tours) == "first tour" && list_backups(toured).size() == 3, "Tours are restored");
    restore_backup(toured, list_backups(toured).back(), "1.0.0");
    check(get(tours) == "first tour", "an older backup leaves the present Tours alone");
    for (int i = 0; i < 12; ++i) {
        put(tours, "tour " + std::to_string(i));
        (void)back_up_profile(toured, "1.0.0");
    }
    check(std::distance(fs::directory_iterator(profile_backups(toured)), {}) == 10,
          "retention removes the Tours of old backups too");

    // The World Tour has a file of its own beside the one before it.
    const auto world = mcr::app::world_tour_file(toured);
    put(world, "first world");
    check(back_up_profile(toured, "1.0.0"), "a World Tour is saved");
    put(world, "second world");
    restore_backup(toured, list_backups(toured).front(), "1.0.0");
    check(get(world) == "first world" && get(tours) == "tour 11", "a World Tour is restored");
    restore_backup(toured, list_backups(toured).back(), "1.0.0");
    check(get(world) == "first world", "a backup from before it leaves the World Tour alone");

    // So do the statistics.
    const auto counted = folder.path / "counted" / profile.filename();
    const auto stats = mcr::app::driver_stats_file(counted);
    put(counted, "drivers");
    check(back_up_profile(counted, "1.0.0") && list_backups(counted).size() == 1, "without statistics");
    put(stats, "first race");
    check(back_up_profile(counted, "1.0.0") && back_up_profile(counted, "1.0.0") &&
              list_backups(counted).size() == 2,
          "changed statistics are a changed profile");
    put(stats, "second race");
    restore_backup(counted, list_backups(counted).front(), "1.0.0");
    check(get(stats) == "first race" && list_backups(counted).size() == 3 &&
              get(mcr::app::driver_stats_file(list_backups(counted).front().folder /
                                              counted.filename())) == "second race",
          "statistics are restored, and the present ones are kept in a backup");
    restore_backup(counted, list_backups(counted).back(), "1.0.0");
    check(get(stats) == "first race", "a backup without statistics leaves the present ones alone");
    for (int i = 0; i < 12; ++i) {
        put(stats, "race " + std::to_string(i));
        (void)back_up_profile(counted, "1.0.0");
    }
    check(std::distance(fs::directory_iterator(profile_backups(counted)), {}) == 10,
          "retention removes the statistics of old backups too");

    // Settings.
    Settings settings;
    settings.text_scale = 150;
    settings.channel = Channel::experimental;
    remember_installation(settings, root);
    remember_installation(settings, root);
    save_settings(user, settings);
    check(load_settings(user) == settings && settings.installations.size() == 1, "settings");
    put(settings_file(user), "\xff not json");
    check(load_settings(user) == Settings{}, "damaged settings are reset");

    // Running the setup program again with a newer game also preserves both
    // profiles independently, even when only one profile was selected last.
    const auto setup_root = folder.path / "setup-upgrade";
    const auto setup_user = folder.path / "setup-upgrade-user";
    const auto setup_media = make_originals(folder.path / "setup-upgrade-disc");
    const auto setup_launcher =
        make_package(packages, fake_game(), {Component::launcher, "0.1.0", "good", "0.0.0"});
    const auto setup_game = make_package(packages, fake_game(), {Component::game, "1.0.0"});
    (void)install(data,
                  {Destination{setup_root, false, 0},
                   find_originals(data, setup_media),
                   {{setup_launcher}, {setup_game}},
                   setup_user},
                  probe_program, progress);
    put(mcr::app::game_profile(setup_user, mcr::app::Experience::classic), "setup classic");
    put(mcr::app::game_profile(setup_user, mcr::app::Experience::enhanced), "setup enhanced");
    const auto setup_game_next = make_package(packages, fake_game(), {Component::game, "1.1.0"});
    const auto upgraded = install(data,
                                  {Destination{setup_root, true, 0},
                                   std::nullopt,
                                   {{setup_launcher}, {setup_game_next}},
                                   setup_user},
                                  probe_program, progress);
    const auto setup_classic = mcr::app::game_profile(setup_user, mcr::app::Experience::classic);
    const auto setup_enhanced = mcr::app::game_profile(setup_user, mcr::app::Experience::enhanced);
    check(upgraded.record().game.active == "1.1.0" && list_backups(setup_classic).size() == 1 &&
              list_backups(setup_enhanced).size() == 1 && get(setup_classic) == "setup classic" &&
              get(setup_enhanced) == "setup enhanced",
          "setup update backs up and retains Classic and Enhanced independently");

    // A setup bundle can have the same dependency as an online update.
    // A failed launcher trial must leave both the old selection and saves usable.
    const auto newer_game =
        make_package(packages, fake_game(), {Component::game, "1.2.0", "good", "0.2.0"});
    const auto newer_launcher = make_package(packages, fake_game(), {Component::launcher, "0.2.0"});
    const auto setup_with = [&](const fs::path &manager) {
        return install(
            data,
            {Destination{setup_root, true, 0}, std::nullopt, {{newer_game}, {manager}}, setup_user},
            probe_program, progress);
    };
    put(setup_classic, "later classic");
    put(setup_enhanced, "later enhanced");
    refuses(Kind::other, "setup lacks the required launcher",
            [&] { (void)setup_with(setup_launcher); });
    check(Installation::open(setup_root).record() == upgraded.record(),
          "incompatible setup keeps the current versions");
    auto trial = setup_with(newer_launcher);
    check(trial.record().game.active == "1.1.0" && trial.record().pending_game == "1.2.0" &&
              trial.record().launcher.active == "0.2.0" && trial.record().launcher.trial,
          "setup waits for the required launcher's first picture");
    check(trial.revert(Component::launcher, true) && trial.record().game.active == "1.1.0" &&
              trial.record().launcher.active == "0.1.0" && trial.record().pending_game.empty() &&
              list_backups(setup_classic).size() == 1 && list_backups(setup_enhanced).size() == 1,
          "launcher rollback cancels the pending game without backing up or changing saves");
    auto accepted = setup_with(newer_launcher);
    accepted.confirm(Component::launcher);
    if (!accepted.record().pending_game.empty())
        switch_game(accepted, accepted.record().pending_game, setup_classic, setup_enhanced);
    check(accepted.record().game.active == "1.2.0" && accepted.record().pending_game.empty() &&
              list_backups(setup_classic).size() == 2 && list_backups(setup_enhanced).size() == 2 &&
              get(setup_classic) == "later classic" && get(setup_enhanced) == "later enhanced",
          "the confirmed launcher backs up both profiles and selects the staged game");
    accepted.confirm(Component::game);
    accepted.record().pending_game = "1.1.0";
    accepted.save();
    const auto direct_game =
        make_package(packages, fake_game(), {Component::game, "1.3.0", "good", "0.2.0"});
    const auto direct = install(data,
                                {Destination{setup_root, true, 0},
                                 std::nullopt,
                                 {{newer_launcher}, {direct_game}},
                                 setup_user},
                                probe_program, progress);
    check(direct.record().game.active == "1.3.0" && direct.record().pending_game.empty(),
          "direct setup upgrade supersedes a previously queued game switch");
    return failures ? 1 : 0;
}

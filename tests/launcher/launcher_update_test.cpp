// From a signed feed to an activated version, with every transfer and trust
// failure in between.
#include "fixtures.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/launcher/profiles.hpp"
#include "mcr/launcher/setup.hpp"

using namespace fixture;
using Kind = LauncherError::Kind;

int main() {
    const Folder folder("mcr-update");
    const auto user = folder.path / "user";
    const auto profile = user / "AsphaltDuell.ini";
    put(profile, "drivers");
    const auto enhanced_profile = mcr::app::game_profile(user, mcr::app::Experience::enhanced);
    put(enhanced_profile, "enhanced drivers");
    const auto data = rules();
    const auto media = make_originals(folder.path / "disc");
    const auto packages = folder.path / "packages";
    const auto pack = [&](const PackageSpec &spec) {
        return make_package(packages, fake_game(), spec);
    };
    ProgressSink progress;
    auto installation = install(data,
                                {{folder.path / "game folder", false, 0},
                                 find_originals(data, media),
                                 {{pack({Component::launcher, "0.1.0"})}, {pack({})}},
                                 user},
                                probe_program, progress);
    fs::remove_all(media);

    const std::string base = "https://updates.test/mini/";
    MemoryServer server;
    Publisher publisher;
    const UpdateContext context{base, load_root(publisher.sign_root(), true),
                                std::string(mcr::build_target()), "0.1.0", false};
    const auto now = at("2026-12-18T00:00:00Z");
    Feed feed;
    feed.version = 10;
    feed.generated = now;
    feed.expires = at("2027-03-01T00:00:00Z");
    const auto publish = [&] {
        ++feed.version;
        server.files[base + std::string(name(feed.channel)) + ".json"] =
            format_envelope(publisher.sign_feed(feed));
    };
    const auto look = [&](Seconds when) {
        return check_for_updates(installation.paths().root, server, context, Channel::stable, when,
                                 progress);
    };
    const auto before = installation.record();

    // Offline and broken servers change nothing.
    server.offline = true;
    refuses(Kind::network, "offline", [&] { (void)look(now); });
    server.offline = false;
    refuses(Kind::network, "no feed there", [&] { (void)look(now); });
    server.files[base + "stable.json"] = "<html>captive portal</html>";
    refuses(Kind::untrusted, "a web page instead of a feed", [&] { (void)look(now); });
    check(installation.record() == before, "failed checks change nothing");

    // A: installed 1.0.0. B: 1.1.0 for this system, plus distractions.
    feed.releases.push_back(make_release(pack({}), server, base));
    feed.releases.push_back(make_release(pack({Component::game, "1.1.0"}), server, base));
    auto foreign = feed.releases.back();
    foreign.version = "9.0.0";
    foreign.target = "plan9-mips";
    feed.releases.push_back(foreign);
    publish();
    auto found = look(now);
    auto plan = plan_update(found.feed, installation.record(), context);
    check(plan.game && plan.game->version == "1.1.0" && !plan.launcher, "B is offered");

    // Replay of an older, correctly signed feed.
    const auto current = server.files[base + "stable.json"];
    auto old = feed;
    old.version = 5;
    server.files[base + "stable.json"] = format_envelope(publisher.sign_feed(old));
    refuses(Kind::untrusted, "replayed feed", [&] { (void)look(now); });
    server.files[base + "stable.json"] = current;
    check(look(at("2028-01-01T00:00:00Z")).expired, "a stale feed is marked");

    // Transfers: cut, resumed, changed, altered.
    const auto url = base + plan.game->url;
    const auto good = server.files[url];
    server.cut_after = good.size() / 2;
    const Download item{url, installation.paths().downloads() / "x.zip", plan.game->size,
                        plan.game->sha256};
    download(server, item, progress);
    check(server.resumed == 1 && get(item.target) == good, "resumed after a cut");
    fs::remove(item.target);

    ProgressSink stopped;
    int pieces = 0;
    server.during_body = [&] {
        if (++pieces == 3)
            stopped.cancel();
    };
    stopped.phase("download", good.size());
    try {
        download(server, item, stopped);
        check(false, "cancelled download finished");
    } catch (const Cancelled &) {
    }
    server.during_body = nullptr;
    auto part = item.target;
    part += ".part";
    check(fs::exists(part) && !fs::exists(item.target), "a cancelled download waits as .part");
    const auto resumed = server.resumed;
    download(server, item, progress);
    check(server.resumed == resumed + 1 && get(item.target) == good, "continued later");
    fs::remove(item.target);

    server.cut_after = good.size() / 2;
    server.ignore_ranges = true;
    download(server, item, progress);
    check(get(item.target) == good, "a server without ranges starts over");
    server.ignore_ranges = false;
    fs::remove(item.target);

    put(part, std::string(good.size() / 2, 'z')); // leftovers of something else
    fs::remove(folder.path / "x.zip.part.json");
    download(server, item, progress);
    check(get(item.target) == good, "unidentified leftovers are not resumed");
    fs::remove(item.target);

    server.files[url][good.size() / 2] ^= 1;
    refuses(Kind::untrusted, "altered download", [&] { download(server, item, progress); });
    check(!fs::exists(item.target) && !fs::exists(part), "altered bytes are deleted");
    server.files[url] = good + "more";
    refuses(Kind::network, "longer than signed", [&] { download(server, item, progress); });
    server.files[url] = good;
    server.offline = true;
    refuses(Kind::network, "lost connection", [&] { download(server, item, progress); });
    server.offline = false;
    check(installation.record().game.active == "1.0.0", "A still selected");

    // A signed release that does not match its package.
    auto wrong = plan;
    wrong.game->version = "1.1.1";
    refuses(Kind::untrusted, "package of another version",
            [&] { fetch_plan(installation, wrong, context, server, probe_program, progress); });
    wrong = plan;
    wrong.game->url = "http://updates.test/x.zip";
    refuses(Kind::untrusted, "insecure download",
            [&] { fetch_plan(installation, wrong, context, server, probe_program, progress); });

    // While a game runs, B is installed but waits.
    fetch_plan(installation, plan, context, server, probe_program, progress);
    {
        const auto race = mcr::platform::FileLock::try_lock(installation.paths().game_lock(),
                                                            mcr::platform::FileLock::Mode::shared);
        check(race.has_value(), "race lock");
        check(activate_plan(installation, plan, profile, enhanced_profile) ==
                      NextStep::wait_for_game &&
                  installation.record().game.active == "1.0.0" &&
                  installation.record().pending_game == "1.1.0",
              "a race defers the switch");
    }
    switch_game(installation, installation.record().pending_game, profile, enhanced_profile);
    check(installation.record().game.active == "1.1.0" &&
              installation.record().game.previous == "1.0.0" &&
              installation.record().pending_game.empty() && list_backups(profile).size() == 1 &&
              list_backups(enhanced_profile).size() == 1,
          "B active, both profiles backed up");
    check(plan_update(look(now).feed, installation.record(), context).empty(), "nothing newer");
    installation.confirm(Component::game);

    // Updates and rollback use the selected save namespace. Enhanced's
    // backup must never collide with, replace, or count as a Classic backup.
    switch_game(installation, "1.0.0", profile, enhanced_profile);
    switch_game(installation, "1.1.0", profile, enhanced_profile);
    check(list_backups(profile).size() == 1 && list_backups(enhanced_profile).size() == 1 &&
              get(profile) == "drivers" && get(enhanced_profile) == "enhanced drivers",
          "rollback and reactivation keep profile backups isolated");

    // Deliberately choosing A again is not a replayed feed.
    const auto requests = server.requests;
    switch_game(installation, "1.0.0", profile, enhanced_profile);
    check(installation.record().game.active == "1.0.0" && server.requests == requests,
          "A again, offline");
    auto chosen = plan_version(found.feed, installation.record(), context, "1.1.0");
    check(chosen.game && !chosen.launcher, "reselect B");
    fetch_plan(installation, chosen, context, server, probe_program, progress);
    check(activate_plan(installation, chosen, profile, enhanced_profile) == NextStep::done &&
              installation.record().game.active == "1.1.0" && server.requests == requests,
          "B again without a download");

    // Revoked B: marked, and not offered to someone on A.
    for (auto &release : feed.releases)
        if (release.version == "1.1.0")
            release.revoked = "Loses lap times.";
    publish();
    found = look(now);
    check(apply_revocations(installation.record(), found.feed) &&
              !apply_revocations(installation.record(), found.feed),
          "revocation noticed once");
    check(installation.record().find(Component::game, "1.1.0")->revoked == "Loses lap times." &&
              installation.record().game.active == "1.1.0",
          "a revoked version is marked, not removed");
    auto on_a = installation.record();
    on_a.game.active = "1.0.0";
    check(plan_update(found.feed, on_a, context).empty(), "a revoked version is not offered");

    // Combined update: game 2.0.0 needs launcher 0.2.0.
    const auto game2 =
        make_release(pack({Component::game, "2.0.0", "good", "0.2.0"}), server, base);
    feed.releases.push_back(game2);
    publish();
    found = look(now);
    plan = plan_update(found.feed, installation.record(), context);
    check(plan.empty() && !plan.blocked.empty(), "a game without its launcher is explained");
    feed.releases.push_back(make_release(pack({Component::launcher, "0.2.0"}), server, base));
    publish();
    plan = plan_update(look(now).feed, installation.record(), context);
    check(plan.game && plan.launcher && plan.game->version == "2.0.0", "both are offered");
    fetch_plan(installation, plan, context, server, probe_program, progress);
    check(activate_plan(installation, plan, profile, enhanced_profile) ==
                  NextStep::restart_launcher &&
              installation.record().launcher.active == "0.2.0" &&
              installation.record().game.active == "1.1.0" &&
              installation.record().pending_game == "2.0.0",
          "launcher first");
    auto restarted = Installation::open(installation.paths().root); // the new launcher
    restarted.confirm(Component::launcher);
    switch_game(restarted, restarted.record().pending_game, profile, enhanced_profile);
    check(restarted.record().game.active == "2.0.0", "then the game");
    installation.reload();
    // Had the new launcher failed, the bootstrap would have gone back.
    installation.record().pending_game = "2.0.0";
    installation.record().game = {"1.1.0", "1.0.0", {}};
    check(installation.revert(Component::launcher, true) &&
              installation.record().launcher.active == "0.1.0" &&
              installation.record().pending_game.empty() &&
              installation.record().game.active == "1.1.0",
          "a failed launcher takes its game update back");
    const auto after_failure = installation.record();
    const auto retry = plan_update(look(now).feed, after_failure, context);
    check(!retry.launcher && !retry.game &&
              retry.blocked.find("needs launcher 0.2.0") != std::string::npos,
          "a failed prerequisite is explained instead of reporting the game as current");
    refuses(Kind::other, "manual download also needs a working launcher",
            [&] { (void)plan_version(feed, after_failure, context, "2.0.0"); });
    put(profile, "drivers since rollback");
    put(enhanced_profile, "enhanced drivers since rollback");
    const auto classic_count = list_backups(profile).size();
    const auto enhanced_count = list_backups(enhanced_profile).size();
    refuses(Kind::other, "an already downloaded game still needs its launcher",
            [&] { switch_game(installation, "2.0.0", profile, enhanced_profile); });
    check(installation.record() == after_failure &&
              Installation::open(installation.paths().root).record() == after_failure &&
              list_backups(profile).size() == classic_count &&
              list_backups(enhanced_profile).size() == enhanced_count,
          "a refused version switch changes neither the selection nor the backups");
    auto alternatives = feed;
    auto compatible = game2;
    compatible.version = "1.5.0";
    compatible.min_launcher = "0.1.0";
    alternatives.releases.push_back(compatible);
    const auto fallback = plan_update(alternatives, after_failure, context);
    check(!fallback.launcher && fallback.game && fallback.game->version == "1.5.0",
          "a failed launcher does not hide an independent compatible update");

    // Key rotation through the published chain.
    auto successor = publisher;
    successor.root_key = make_key(21);
    successor.feed_key = make_key(22);
    successor.set_keys();
    successor.root.version = 2;
    auto rotation = successor.sign_root();
    sign(rotation, publisher.root_key);
    server.files[base + "root/2.json"] = format_envelope(rotation);
    ++feed.version;
    server.files[base + "stable.json"] = format_envelope(successor.sign_feed(feed));
    (void)look(now);
    check(load_trust_state(installation.paths().root).roots.size() == 1, "rotation remembered");
    publish(); // signed by the retired key
    refuses(Kind::untrusted, "retired key", [&] { (void)look(now); });
    server.files.erase(base + "root/2.json");
    refuses(Kind::untrusted, "hiding the rotation", [&] { (void)look(now); });
    return failures ? 1 : 0;
}

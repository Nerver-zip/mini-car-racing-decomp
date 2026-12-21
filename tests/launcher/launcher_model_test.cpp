// The launcher's own decisions, driven the way the interface drives them.
#include "fixtures.hpp"
#include "iso_image.hpp"

#include "mcr/launcher/model.hpp"

#include <thread>

using namespace fixture;
using namespace std::chrono_literals;

namespace {

template <typename F> bool wait(Model &model, F until) {
    for (int i = 0; i < 4000; ++i) {
        model.update();
        if (until())
            return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}
bool idle(Model &model) {
    return wait(model, [&] { return model.work() == Work::none && !model.checking_folders(); });
}
bool looked(Model &model) {
    return wait(model, [&] { return !model.checking_folders(); });
}
std::string said(const Model &model) { return model.notice() ? model.notice()->text : "nothing"; }

// Several models share one server in memory.
class Shared final : public HttpClient {
  public:
    explicit Shared(MemoryServer &server) : server_(server) {}
    HttpResponse get(const HttpRequest &request, const Head &head, const Body &body) override {
        return server_.get(request, head, body);
    }

  private:
    MemoryServer &server_;
};

} // namespace

int main() {
    const Folder folder("mcr-model");
    const auto user = folder.path / "user";
    const auto media = make_originals(folder.path / "disc");
    const auto packages = folder.path / "packages";
    const auto pack = [&](const PackageSpec &spec) {
        return make_package(packages, fake_game(), spec);
    };
    const auto root = folder.path / "Jogos é" / "corrida";
    const auto data = rules();
    MemoryServer server;
    Publisher publisher;
    const std::string base = "https://updates.test/";
    const auto environment = [&](const fs::path &installed, const std::string &version) {
        Environment result;
        result.user_dir = user;
        result.root = installed;
        result.rules = data;
        result.http = [&server] { return std::make_unique<Shared>(server); };
        result.updates = UpdateContext{base, load_root(publisher.sign_root(), true),
                                       std::string(mcr::build_target()), version, false};
        result.launcher_version = version;
        result.now = [] { return at("2026-12-18T00:00:00Z"); };
        return result;
    };

    {
        auto env = environment({}, "0.1.0");
        env.bundle = {{pack({Component::launcher, "0.1.0"})}, {pack({})}};
        Model setup(env);
        check(setup.start_state() == StartState::no_installation && setup.setup_mode(), "setup");
        setup.play();
        check(!setup.playing() && !setup.select_experience(mcr::app::Experience::enhanced),
              "Play and profile selection are safe without an installation");
        setup.install();
        check(setup.work() == Work::none, "nothing chosen yet");
        setup.choose_source(folder.path / "nowhere");
        check(setup.checking_folders() && looked(setup) && !setup.setup().originals &&
                  !setup.setup().source_problem.empty(),
              "missing source");
        setup.choose_source(media);
        check(looked(setup) && setup.setup().originals.has_value(), "source found");
        setup.choose_destination(media);
        check(looked(setup) && !setup.setup().destination &&
                  !setup.setup().destination_problem.empty(),
              "destination in the source");
        setup.choose_destination(root);
        check(looked(setup) && setup.setup().ready(), "both chosen");
        // The disc is taken out between choosing and installing.
        fs::rename(media, folder.path / "pocket");
        setup.install();
        check(looked(setup) && setup.work() == Work::none && !setup.setup().source_problem.empty(),
              "disc gone");
        fs::rename(folder.path / "pocket", media);
        // Pressed while the folder is still being looked at.
        setup.choose_source(media);
        setup.install();
        check(looked(setup) && setup.work() == Work::installing, "installs after the look");
        setup.cancel();
        check(idle(setup) && setup.notice() && setup.notice()->action == Notice::Action::retry &&
                  !setup.setup().finished,
              "cancelled setup offers retry: " + said(setup));
        setup.retry();
        check(looked(setup) && setup.work() == Work::installing && idle(setup) &&
                  setup.setup().finished,
              "retried setup: " + said(setup));
        check(setup.start_state() == StartState::ready, "installed and ready");
    }
    fs::remove_all(media);

    // The same from a disc image, and a repair from it.
    const auto image = folder.path / "Downloads" / "Asphalt.iso";
    put(image, IsoWriter::write({{"AsphaltDuell.exe", "ASPHAL~1.EXE", exe_bytes, {}, {}},
                                 {"datfile.dat", "DATFILE.DAT", dat_bytes, {}, {}}}));
    {
        auto env = environment({}, "0.1.0");
        env.user_dir = folder.path / "image user";
        env.bundle = {{pack({Component::launcher, "0.1.0"})}, {pack({})}};
        const auto beside = image.parent_path(); // the image is no folder to stay out of
        Model setup(env);
        setup.choose_source(image);
        setup.choose_destination(beside);
        check(looked(setup) && setup.setup().ready() && setup.setup().source == image &&
                  setup.setup().destination->root == beside / "Mini Car Racing",
              "image chosen: " + setup.setup().source_problem + setup.setup().destination_problem);
        setup.install();
        check(looked(setup) && idle(setup) && setup.setup().finished,
              "setup from an image: " + said(setup));
        const auto stored = beside / "Mini Car Racing" / "data" / "original" / "datfile.dat";
        check(get(stored) == dat_bytes, "stored from the image");
        fs::permissions(stored, fs::perms::owner_write, fs::perm_options::add);
        fs::remove(stored);
        env.bundle.clear();
        Model launcher(env);
        check(launcher.start_state() == StartState::damaged_data, "data missing");
        launcher.repair(image);
        check(idle(launcher) && launcher.start_state() == StartState::ready &&
                  get(stored) == dat_bytes,
              "repaired from the image: " + said(launcher));
    }

    {
        // A newer setup program, long after the disc was given away.
        auto env = environment({}, "0.2.0");
        env.bundle = {{pack({Component::launcher, "0.1.0"})}, {pack({})}};
        Model setup(env);
        check(setup.setup_mode() && looked(setup) && setup.setup().has_copy &&
                  setup.setup().ready() && !setup.setup().originals,
              "the installed copy is enough");
        setup.choose_destination(folder.path / "other");
        check(looked(setup) && setup.setup().destination && !setup.setup().ready(),
              "another folder needs the disc");
        setup.choose_destination(root);
        setup.install();
        check(idle(setup) && setup.setup().finished, "setup without the disc: " + said(setup));

        const auto stored = root / "data" / "original" / "datfile.dat";
        auto bytes = get(stored);
        const auto good = bytes;
        bytes[100] ^= 1;
        fs::permissions(stored, fs::perms::owner_write, fs::perm_options::add);
        put(stored, bytes);
        Model damaged(env);
        check(looked(damaged), "looked");
        damaged.install();
        check(idle(damaged) && !damaged.setup().finished && damaged.notice() &&
                  damaged.notice()->action == Notice::Action::locate_source &&
                  !damaged.setup().ready(),
              "a damaged copy asks for the disc: " + said(damaged));
        put(stored, good);
    }

    {
        const auto future_user = folder.path / "future-settings-user";
        const std::string future_settings = "{\"schema\":2,\"experience\":\"enhanced\"}\n";
        put(future_user / "enhancements.json", future_settings);
        auto env = environment(root, "0.1.0");
        env.user_dir = future_user;
        Model future(env);
        check(future.enhancements_read_only(), "future settings schema is read-only");
        future.enhancements.experience = mcr::app::Experience::enhanced;
        check(!future.save_enhancements() &&
                  future.enhancements.experience == mcr::app::Experience::classic &&
                  get(future_user / "enhancements.json") == future_settings,
              "a failed save restores the persisted experience selection");
    }
    {
        // An old installation record may have been rewritten by a launcher
        // that did not know the feature field. The checked package manifest
        // remains authoritative for this active version.
        auto stale_record = Installation::open(root);
        auto *active = stale_record.record().find(Component::game, "1.0.0");
        check(active != nullptr, "baseline game present");
        active->features_declared = true;
        active->features = {"gamepad", "steering", "pedals", "vibration"};
        stale_record.save();
        Model stale(environment(root, "0.1.0"));
        check(!stale.supports_enhanced() && stale.can_play(),
              "stale record cannot advertise unsupported Enhanced features");
        active = stale_record.record().find(Component::game, "1.0.0");
        active->features_declared = false;
        active->features.clear();
        stale_record.save();

        const auto path =
            stale_record.directory(Component::game, active->version) / "manifest.json";
        const auto original = get(path);
        auto altered = parse_manifest(original);
        altered.features_declared = true;
        altered.features = {"gamepad"};
        put(path, format_manifest(altered));
        Model damaged(environment(root, "0.1.0"));
        check(!damaged.supports_enhanced() && !damaged.can_play() &&
                  damaged.start_state() == StartState::damaged,
              "altered manifest cannot upgrade a Classic-only executable");
        ProgressSink progress;
        check(damaged_files(parse_manifest(original), path.parent_path(), progress) ==
                  std::vector<std::string>{"manifest.json"},
              "repair identifies the changed manifest even if all binaries are intact");
        put(path, original);
    }
    {
        Model model(environment({}, "0.1.0")); // finds it through the settings
        check(model.start_state() == StartState::ready && model.can_play(), "found again");
        model.settings.check_on_start = false;
        model.presented();
        model.display.resolution = {1280, 960};
        model.save_display();
        model.play();
        check(model.playing() && !model.can_play(), "playing");
        model.play(); // a second press does nothing
        check(wait(model, [&] { return !model.playing(); }) && !model.notice(),
              "played: " + said(model));

        // An update that does not start here goes back by itself.
        server.files.clear();
        Feed feed;
        feed.version = 1;
        feed.generated = at("2026-12-01T00:00:00Z");
        feed.expires = at("2027-12-01T00:00:00Z");
        const auto publish = [&] {
            ++feed.version;
            server.files[base + "stable.json"] = format_envelope(publisher.sign_feed(feed));
        };
        server.offline = true;
        model.check_updates();
        check(wait(model, [&] { return model.update_state() != UpdateState::checking; }) &&
                  model.update_state() == UpdateState::failed && model.can_play() &&
                  !model.notice(),
              "offline is a status, not an obstacle");
        server.offline = false;
        feed.releases.push_back(
            make_release(pack({Component::game, "1.1.0", "crash-early"}), server, base));
        publish();
        model.check_updates();
        check(wait(model, [&] { return model.update_state() == UpdateState::available; }),
              "update offered: " + model.update_detail());
        model.defer_update();
        check(model.deferred() && model.can_play(), "deferred");
        model.update_now();
        check(idle(model) && model.installation()->record().game.active == "1.1.0",
              "updated: " + said(model));
        model.play();
        check(wait(model, [&] { return !model.playing(); }), "start ended");
        check(model.installation()->record().game.active == "1.0.0" && model.notice() &&
                  model.notice()->kind == Notice::Kind::warning && model.can_play(),
              "back on the working version: " + said(model));

        // A good one, then back and forth.
        feed.releases.push_back(make_release(pack({Component::game, "1.2.0"}), server, base));
        publish();
        model.check_updates();
        check(wait(model, [&] { return model.update_state() != UpdateState::checking; }) &&
                  model.plan().game && model.plan().game->version == "1.2.0",
              "the failed version is skipped");
        model.update_now();
        check(idle(model), "updating");
        model.play();
        check(wait(model, [&] { return !model.playing(); }) &&
                  model.installation()->record().game.active == "1.2.0",
              "1.2.0 works: " + said(model));
        model.roll_back();
        check(model.installation()->record().game.active == "1.0.0", "rolled back: " + said(model));
        server.offline = true;
        model.use_version("1.2.0");
        check(model.installation()->record().game.active == "1.2.0", "reselected offline");
        server.offline = false;

        // Damage found by Play itself leads to repair, then to a game.
        put(model.installation()->directory(Component::game, "1.2.0") / "lib" / "note.txt", "bad");
        model.play();
        check(!model.playing() && model.start_state() == StartState::damaged, "damage stops Play");
        model.repair();
        check(idle(model) && model.start_state() == StartState::ready, "repaired: " + said(model));

        // A lost package is downloaded again.
        fs::remove(model.installation()->package_file(
            *model.installation()->record().find(Component::game, "1.2.0")));
        model.verify();
        check(idle(model) && model.report() && !model.report()->good(), "lost package noticed");
        model.repair();
        check(idle(model) && model.notice() && model.notice()->kind == Notice::Kind::success,
              "downloaded again: " + said(model));

        // Launcher update: switch, leave, continue in the new one.
        feed.releases.push_back(make_release(pack({Component::launcher, "0.2.0"}), server, base));
        feed.releases.push_back(
            make_release(pack({Component::game, "2.0.0", "good", "0.2.0"}), server, base));
        publish();
        model.check_updates();
        check(wait(model, [&] { return model.update_state() == UpdateState::available; }) &&
                  model.plan().launcher && model.plan().game,
              "combined update");
        model.update_now();
        check(idle(model) && model.should_exit() && model.relaunch(), "restart: " + said(model));
    }
    {
        // The old executable is still on disk during a combined update.
        // Only the selected launcher can confirm its trial and switch the game.
        Model old(environment(root, "0.1.0"));
        old.settings.check_on_start = false;
        old.presented();
        old.use_version("2.0.0");
        const auto &record = old.installation()->record();
        check(record.game.active == "1.2.0" && record.pending_game == "2.0.0" &&
                  record.launcher.trial &&
                  said(old).find("needs launcher 0.2.0") != std::string::npos,
              "the old launcher cannot finish or bypass the update");
    }
    {
        Model model(environment(root, "0.2.0"));
        model.settings.check_on_start = false;
        model.presented();
        const auto &record = model.installation()->record();
        check(record.launcher.active == "0.2.0" && !record.launcher.trial &&
                  record.game.active == "2.0.0" && record.pending_game.empty(),
              "the new launcher finished the update: " + said(model));
    }
    {
        Model old(environment(root, "0.1.0"));
        check(!old.can_play(), "a newer active game is unavailable to the old launcher");
        old.play();
        check(!old.playing() && said(old).find("needs launcher 0.2.0") != std::string::npos,
              "even Classic cannot start an incompatible game");
    }
    {
        // MCRE-01 follow-up: a game installed by the released 0.3.0 launcher
        // has its manifest re-serialized without the feature list and a
        // record without it. The new launcher restores both from the package.
        using mcr::app::EnhancedProgress;
        using mcr::app::Experience;
        const std::vector<std::string> all{"gamepad", "steering", "pedals", "vibration",
                                           "classic-progress"};
        ProgressSink progress;
        {
            auto installation = Installation::open(root);
            const auto lock = installation.lock_for_changes();
            installation.add({pack({Component::game, "2.1.0", "good", "0.2.0", 1,
                                    std::string(mcr::build_target()), true, all})},
                             probe_program, progress);
            installation.add({pack({Component::game, "2.2.0", "good", "0.2.0", 1,
                                    std::string(mcr::build_target()), true,
                                    {"gamepad", "steering", "pedals", "vibration"}})},
                             probe_program, progress);
            auto *entry = installation.record().find(Component::game, "2.1.0");
            const auto manifest_path =
                installation.directory(Component::game, "2.1.0") / "manifest.json";
            auto old_format = parse_manifest(get(manifest_path));
            old_format.features.clear();
            old_format.features_declared = false;
            put(manifest_path, format_manifest(old_format));
            entry->features.clear();
            entry->features_declared = false;
            installation.activate(Component::game, "2.1.0");
            installation.save();
        }
        const auto classic = user / "AsphaltDuell.ini";
        const auto enhanced = user / "enhanced" / "AsphaltDuell.ini";
        put(classic, "classic drivers");
        put(enhanced, "enhanced drivers");
        {
            // Another window is changing the installation: wait, never fail.
            const auto busy = platform::FileLock::try_lock(
                Installation::open(root).paths().install_lock(), platform::FileLock::Mode::exclusive);
            Model waiting(environment(root, "0.2.0"));
            check(busy && !waiting.supports_shared_progress() &&
                      !waiting.installation()->record().find(Component::game, "2.1.0")
                           ->features_declared,
                  "the feature list waits for the installation lock");
        }
        {
            Model model(environment(root, "0.2.0"));
            model.settings.check_on_start = false;
            model.presented();
            const auto *entry = model.installation()->record().find(Component::game, "2.1.0");
            check(model.supports_enhanced() && model.supports_shared_progress() && entry &&
                      entry->features == all,
                  "features restored from the package that 0.3.0 installed");
            check(parse_manifest(get(model.installation()->directory(Component::game, "2.1.0") /
                                     "manifest.json"))
                          .features == all,
                  "unpacked manifest restored");
            model.verify();
            check(idle(model) && model.report() && model.report()->good(),
                  "the restored installation verifies");

            // Separate Enhanced progress stays the default.
            check(model.enhancements.progress == EnhancedProgress::separate &&
                      model.profile() == classic,
                  "default after the update");
            check(model.select_experience(Experience::enhanced) && model.profile() == enhanced,
                  "Enhanced defaults to its own save");
            model.play();
            check(wait(model, [&] { return !model.playing(); }) &&
                      get(user / "logs" / "progress.txt") == "none" &&
                      get(user / "logs" / "experience.txt") == "enhanced",
                  "separate progress keeps the original Enhanced command");
            check(model.select_progress(EnhancedProgress::classic) && model.profile() == classic &&
                      model.shares_classic_progress(),
                  "share Classic progress");
            check(mcr::app::load_enhancements(user).settings.progress == EnhancedProgress::classic,
                  "the choice persists");
            model.play();
            check(wait(model, [&] { return !model.playing(); }) &&
                      get(user / "logs" / "progress.txt") == "classic",
                  "Play names the shared save explicitly: " + said(model));
            check(get(classic) == "classic drivers" && get(enhanced) == "enhanced drivers",
                  "switching copies, merges and erases nothing");

            // Version changes back up both saves; Saves manages the one in use.
            const auto classic_backups = list_backups(classic).size();
            const auto enhanced_backups = list_backups(enhanced).size();
            model.use_version("2.2.0");
            check(model.installation()->record().game.active == "2.2.0" &&
                      list_backups(classic).size() == classic_backups + 1 &&
                      list_backups(enhanced).size() == enhanced_backups + 1,
                  "both saves backed up: " + said(model));
            check(!model.supports_shared_progress() && !model.can_play(),
                  "a game without the capability cannot share");
            put(user / "logs" / "progress.txt", "unchanged");
            model.play();
            check(!model.playing() && get(user / "logs" / "progress.txt") == "unchanged" &&
                      said(model).find("cannot share Classic progress") != std::string::npos,
                  "refused rather than redirected to the Enhanced save: " + said(model));
            check(!model.select_progress(EnhancedProgress::classic),
                  "this version cannot be chosen for sharing");
            check(model.select_progress(EnhancedProgress::separate) && model.can_play(),
                  "separate progress plays on that version");
            model.use_version("2.1.0");
            check(model.select_progress(EnhancedProgress::classic), "share again");
            const auto backups = model.backups();
            check(!backups.empty() && backups.front().folder.parent_path() ==
                                          profile_backups(classic),
                  "Saves lists Classic backups while sharing");
            put(classic, "changed in Enhanced");
            model.restore(backups.front());
            check(get(classic) == "classic drivers" && get(enhanced) == "enhanced drivers",
                  "restoring a shared save leaves the Enhanced save alone: " + said(model));
            check(model.select_progress(EnhancedProgress::separate) && model.profile() == enhanced &&
                      get(enhanced) == "enhanced drivers",
                  "returning to separate progress reopens the Enhanced save");
        }
        {
            // Older settings without the field keep separate progress.
            put(user / "enhancements.json", R"({"schema":1,"experience":"enhanced"})");
            Model older(environment(root, "0.2.0"));
            check(older.save_choice_problem().empty() && older.profile() == enhanced &&
                      older.can_play(),
                  "older settings: separate progress");
            // An unreadable choice blocks Play instead of picking a save.
            put(user / "enhancements.json", R"({"schema":1,"experience":"enhanced","progress":"x"})");
            Model unknown(environment(root, "0.2.0"));
            check(!unknown.save_choice_problem().empty() && unknown.enhancements_read_only() &&
                      !unknown.can_play(),
                  "unknown progress value is not guessed");
            put(user / "enhancements.json", "{\"schema\":1,");
            Model malformed(environment(root, "0.2.0"));
            malformed.settings.check_on_start = false;
            malformed.presented();
            check(!malformed.save_choice_problem().empty() && !malformed.can_play(),
                  "malformed settings wait for a choice");
            malformed.play();
            check(!malformed.playing(), "Play refused");
            check(malformed.select_experience(Experience::enhanced) &&
                      malformed.save_choice_problem().empty() && malformed.can_play() &&
                      get(user / "enhancements.json.invalid") == "{\"schema\":1,",
                  "an explicit choice recovers and keeps the damaged copy");
            fs::remove(user / "enhancements.json");
            fs::remove(user / "enhancements.json.invalid");
        }
    }
    {
        // A drive that is not plugged in.
        fs::rename(root, folder.path / "unplugged");
        Model model(environment({}, "0.2.0"));
        check(model.start_state() == StartState::missing_location && model.missing_root() == root,
              "missing drive");
        model.retry_location();
        check(model.start_state() == StartState::missing_location, "still missing");
        model.locate(folder.path / "unplugged");
        check(model.start_state() == StartState::ready, "located");
        // The stored originals vanish.
        const auto stored = folder.path / "unplugged" / "data" / "original" / "datfile.dat";
        fs::permissions(stored, fs::perms::owner_write, fs::perm_options::add);
        fs::remove(stored);
        Model again(environment({}, "0.2.0"));
        check(again.start_state() == StartState::damaged_data && !again.can_play(), "data missing");
        again.repair();
        check(idle(again) && again.notice()->action == Notice::Action::locate_source,
              "asks for it");
        again.repair(make_originals(media));
        check(idle(again) && again.start_state() == StartState::ready, "repaired: " + said(again));
        // Both records unreadable.
        put(folder.path / "unplugged" / "installation.json", "x");
        put(folder.path / "unplugged" / "installation.json.bak", "x");
        Model broken(environment({}, "0.2.0"));
        check(broken.start_state() == StartState::damaged, "unreadable record");
        broken.repair();
        check(idle(broken) && broken.start_state() == StartState::ready,
              "rebuilt: " + said(broken));
    }
    const auto log = get(user / "logs" / "launcher.log");
    check(!log.empty() && log.find(platform::utf8(root)) == std::string::npos,
          "paths are redacted");
    return failures ? 1 : 0;
}

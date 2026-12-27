// Asset packages from the signed feed or a setup program into the folder
// where the game looks for them. A made-up package "paint" stands in, and the
// arguments name the manifests of the packages in this repository.
#include "fixtures.hpp"

#include "mcr/launcher/model.hpp"
#include "mcr/launcher/setup.hpp"

#include <thread>

using namespace fixture;
using namespace std::chrono_literals;
using mcr::app::AssetNeed;
using mcr::app::find_asset_packages;

namespace {

const AssetNeed paint{"paint", 1};

fs::path make_paint(const fs::path &folder, const std::string &version, int layout = 1) {
    Manifest manifest;
    manifest.component = Component::assets;
    manifest.asset = {"paint", layout};
    manifest.title = "New paint";
    manifest.version = version;
    const auto files = folder / ("paint-" + version);
    put(files / "colors" / "red.txt", "red of " + version);
    put(files / "list.json", "{}");
    const auto output = folder / manifest.archive();
    write_package(files, manifest, output);
    return output;
}

Release offer(const fs::path &package, MemoryServer &server, const std::string &base) {
    const auto manifest = read_package({package});
    auto release = make_release(package, server, base);
    release.features = manifest.features;
    release.asset = manifest.asset;
    release.title = manifest.title;
    return release;
}

std::string installed(const Installation &installation, const AssetNeed &need = paint) {
    std::string versions;
    for (const auto &package : find_asset_packages(installation.paths().assets(), need))
        versions += package.version + ' ';
    return versions;
}

template <typename F> bool wait(Model &model, F until) {
    for (int i = 0; i < 4000; ++i) {
        model.update();
        if (until())
            return true;
        std::this_thread::sleep_for(5ms);
    }
    return false;
}

class Shared final : public HttpClient {
  public:
    explicit Shared(MemoryServer &server) : server_(server) {}
    HttpResponse get(const HttpRequest &request, const Head &head, const Body &body) override {
        return server_.get(request, head, body);
    }

  private:
    MemoryServer &server_;
};

// What git holds is what players get: the manifest lists exactly these files.
void in_repository(const fs::path &file, const fs::path &work) {
    const auto folder = file.parent_path();
    const auto manifest = parse_manifest(get(file));
    check(manifest.component == Component::assets && !manifest.title.empty() &&
              folder.filename() == manifest.asset.name,
          "an asset package in " + folder.string());
    check(list_files(folder) == manifest.files,
          manifest.asset.name + ": after a change, raise the version and run mcr_release refresh");
    check(get(file) == format_manifest(manifest), manifest.asset.name + ": manifest as written");
    check(std::ranges::count(manifest.files, "LICENSE.txt", &PackageFile::path) == 1,
          manifest.asset.name + ": its licence travels with it");
    const auto package = work / manifest.archive();
    write_package(folder, manifest, package);
    const auto again = work / "again.zip";
    write_package(folder, manifest, again);
    check(get(package) == get(again) && read_package({package}) == manifest,
          manifest.asset.name + ": packed the same way every time");
}

} // namespace

int main(int argc, char **argv) {
    using Kind = LauncherError::Kind;
    const Folder folder("mcr-assets");
    const auto packages = folder.path / "packages";
    fs::create_directories(packages);
    for (int i = 1; i < argc; ++i)
        in_repository(argv[i], packages);

    // The manifest.
    const auto text = get(make_paint(packages, "1.0.0").parent_path() / "assets-paint-1.0.0.zip");
    const auto manifest = read_package({packages / "assets-paint-1.0.0.zip"});
    check(!text.empty() && manifest.asset == paint && manifest.target == "any" &&
              manifest.files.size() == 2 && parse_manifest(format_manifest(manifest)) == manifest,
          "manifest round trip");
    for (const auto &[from, to] : {std::pair<std::string, std::string>{"\"paint\"", "\"../paint\""},
                                   {"\"paint\"", "\"Paint\""},
                                   {"\"paint\"", "\"\""},
                                   {"\"layout\": 1", "\"layout\": 0"},
                                   {"\"New paint\"", "\"\""},
                                   {"\"path\": \"list.json\"",
                                    "\"executable\": true, \"path\": \"list.json\""},
                                   {"\"path\": \"list.json\"", "\"path\": \"../list.json\""}}) {
        auto changed = format_manifest(manifest);
        changed.replace(changed.find(from), from.size(), to);
        refuses(Kind::untrusted, to, [&] { (void)parse_manifest(changed); });
    }

    const auto media = make_originals(folder.path / "disc");
    const auto user = folder.path / "user";
    const auto pack = [&](Component component, const std::string &version,
                          std::vector<std::string> features = {}) {
        return make_package(packages, fake_game(),
                            {component, version, "good", "0.1.0", 1,
                             std::string(mcr::build_target()), component == Component::game,
                             std::move(features)});
    };
    const auto painted = [&](const std::string &version, int layout) {
        return pack(Component::game, version, {"gamepad", "assets-paint-" + std::to_string(layout)});
    };
    ProgressSink progress;

    // A setup program brings the package, and running it again repairs it.
    const std::vector<PackageSource> bundle{
        {pack(Component::launcher, "0.1.0")}, {painted("1.0.0", 1)}, {make_paint(packages, "1.0.0")}};
    const auto root = folder.path / "game folder";
    const auto set_up = [&] {
        return install(rules(), {{root, false, 0}, find_originals(rules(), media), bundle, user},
                       probe_program, progress);
    };
    auto installation = set_up();
    check(installed(installation) == "1.0.0 " && installation.record().versions.size() == 2 &&
              installation.record().game.active == "1.0.0",
          "installed by the setup program, outside the record");
    // The record stays one that launchers without asset packages can read.
    check(get(installation.paths().record()).find("\"component\": \"assets\"") == std::string::npos,
          "record without asset packages");
    const auto red = root / "assets" / "paint" / "1.0.0" / "colors" / "red.txt";
    fs::remove(red);
    check(installed(installation).empty(), "a package with a missing file is not used");
    installation = set_up();
    check(installed(installation) == "1.0.0 ", "setup repaired it");
    refuses(Kind::other, "a program as an asset package",
            [&] { installation.add_assets(bundle[1], progress); });
    refuses(Kind::other, "an asset package as a program",
            [&] { installation.add(bundle[2], probe_program, progress); });

    // Verify and Repair, with and without the retained zip.
    put(red, "RED of 1.0.0"); // the same size: only Verify sees it
    auto report = verify(rules(), installation, progress);
    check(installed(installation) == "1.0.0 " && report.versions.size() == 1 &&
              report.versions[0].label() == "paint 1.0.0" && report.versions[0].package_good &&
              report.versions[0].files == std::vector<std::string>{"colors/red.txt"},
          "damage found");
    check(repair(rules(), installation, report, {}, probe_program, progress).complete() &&
              verify(rules(), installation, progress).good() && get(red) == "red of 1.0.0",
          "repaired from the retained package");
    fs::remove_all(root / "assets");
    report = verify(rules(), installation, progress);
    check(!report.good() &&
              repair(rules(), installation, report, {}, probe_program, progress).complete() &&
              installed(installation) == "1.0.0 ",
          "a lost folder comes back");
    const auto retained = root / "packages" / "assets-paint-1.0.0.zip";
    put(retained, "no zip");
    fs::remove(red);
    report = verify(rules(), installation, progress);
    const auto left = repair(rules(), installation, report, {}, probe_program, progress);
    check(left.unrepaired == std::vector<std::string>{"paint 1.0.0"}, "needs a download");
    check(Installation::rebuild(root).record().versions.size() == 2, "a lost record is rebuilt");

    // The feed.
    const std::string base = "https://updates.test/";
    MemoryServer server;
    Publisher publisher;
    Feed feed;
    feed.version = 1;
    feed.generated = at("2026-12-18T00:00:00Z");
    feed.expires = at("2027-03-01T00:00:00Z");
    const auto publish = [&] {
        ++feed.version;
        server.files[base + "stable.json"] = format_envelope(publisher.sign_feed(feed));
    };
    feed.releases = {offer(painted("1.0.0", 1), server, base)};
    feed.assets = {offer(make_paint(packages, "1.0.0"), server, base)};
    const auto read = parse_feed(format_feed(feed));
    check(read.releases.size() == 1 && read.assets.size() == 1 && read.assets[0].asset == paint &&
              read.assets[0].title == "New paint" && read.releases[0].features.size() == 2,
          "feed round trip");
    // Where the interface finds the release notes.
    auto noted = feed;
    noted.releases[0].notes_url = "https://example.test/v1.0.0";
    noted.assets[0].notes_url = "https://example.test/paint";
    const std::string target(mcr::build_target());
    const auto page = [&](Component component, const char *version, const char *asset = "") {
        const auto *release = find_release(noted, component, version, target, asset);
        return release ? release->notes_url : "nothing";
    };
    check(page(Component::game, "1.0.0") == "https://example.test/v1.0.0" &&
              page(Component::assets, "1.0.0", "paint") == "https://example.test/paint" &&
              page(Component::assets, "1.0.0", "cars") == "nothing" &&
              page(Component::launcher, "1.0.0") == "nothing" &&
              !find_release(noted, Component::game, "1.0.0", "plan9-mips"),
          "release page of one version");
    UpdatePlan offered;
    check(notes_page(offered).empty(), "no offer, no page");
    offered.assets = noted.assets;
    check(notes_page(offered) == "https://example.test/paint", "page of an asset package alone");
    offered.game = noted.releases[0];
    check(notes_page(offered) == "https://example.test/v1.0.0", "the game comes first");
    // Launchers up to 0.4.0-beta.3 refuse a feed with another component among
    // the releases, and ignore a member that they do not know.
    const auto payload = format_feed(feed);
    check(payload.find("\"assets\"", payload.find("\"releases\"")) == std::string::npos ||
              payload.find("\"component\": \"assets\"") < payload.find("\"releases\""),
          "asset packages stay out of the releases");
    auto mixed = feed;
    mixed.releases.push_back(feed.assets[0]);
    refuses(Kind::untrusted, "an asset package among the programs",
            [&] { (void)parse_feed(format_feed(mixed)); });
    mixed = feed;
    mixed.assets.push_back(feed.releases[0]);
    refuses(Kind::untrusted, "a program among the asset packages",
            [&] { (void)parse_feed(format_feed(mixed)); });
    mixed = feed;
    mixed.assets.push_back(feed.assets[0]);
    refuses(Kind::untrusted, "a package listed twice",
            [&] { (void)parse_feed(format_feed(mixed)); });
    mixed = feed;
    mixed.assets[0].channel = Channel::experimental;
    refuses(Kind::untrusted, "an experimental package in the stable channel",
            [&] { (void)parse_feed(format_feed(mixed)); });

    // The launcher: a repair downloads the package again.
    Environment environment;
    environment.user_dir = user;
    environment.root = root;
    environment.rules = rules();
    environment.http = [&server] { return std::make_unique<Shared>(server); };
    environment.updates = UpdateContext{base, load_root(publisher.sign_root(), true),
                                        std::string(mcr::build_target()), "0.1.0", false};
    environment.launcher_version = "0.1.0";
    environment.now = [] { return at("2026-12-18T00:00:00Z"); };
    publish();
    Model model(environment);
    const auto idle = [&] { return wait(model, [&] { return model.work() == Work::none; }); };
    const auto look = [&] {
        model.check_updates();
        return wait(model, [&] { return model.update_state() != UpdateState::checking; });
    };
    const auto said = [&] { return model.notice() ? model.notice()->text : "nothing"; };
    check(model.start_state() == StartState::ready && model.can_play() &&
              model.missing_assets() == std::vector<std::string>{"paint"},
          "the game starts without its asset package");
    model.repair();
    check(idle() && installed(*model.installation()) == "1.0.0 " && model.missing_assets().empty(),
          "downloaded by Repair: " + said());

    // An update of the package alone, without a new game.
    check(look() && model.update_state() == UpdateState::current, "nothing newer");
    feed.assets.push_back(offer(make_paint(packages, "1.1.0"), server, base));
    feed.assets.push_back(offer(make_paint(packages, "2.0.0", 2), server, base));
    publish();
    check(look() && model.update_state() == UpdateState::available && !model.plan().game &&
              model.plan().assets.size() == 1 && model.plan().assets[0].version == "1.1.0" &&
              model.plan().download_size() == model.plan().assets[0].size,
          "a newer package of the same layout");
    server.files[base + "packages/assets-paint-1.1.0.zip"][100] ^= 1;
    model.update_now();
    check(idle() && model.notice()->kind == Notice::Kind::error &&
              installed(*model.installation()) == "1.0.0 ",
          "a changed download is refused");
    server.files[base + "packages/assets-paint-1.1.0.zip"][100] ^= 1;
    {
        const auto playing = mcr::platform::FileLock::try_lock(
            model.installation()->paths().game_lock(), mcr::platform::FileLock::Mode::shared);
        model.update_now();
        check(playing && idle() && installed(*model.installation()) == "1.0.0 ",
              "not while a game reads the old one");
    }
    model.update_now();
    check(idle() && said() == "New paint is ready." &&
              installed(*model.installation()) == "1.1.0 " && !fs::exists(retained) &&
              model.update_state() == UpdateState::current,
          "updated, and the old version is gone: " + said());

    // Withdrawn: the newest good version takes its place, even an older one.
    feed.assets[1].revoked = "wrong colors";
    publish();
    check(look() && model.plan().assets.size() == 1 && model.plan().assets[0].version == "1.0.0",
          "a withdrawn package is replaced");
    model.update_now();
    check(idle() && installed(*model.installation()) == "1.0.0 ", "back to the good one");

    // A new game brings the layout that it reads. The old game keeps its own.
    feed.releases.push_back(offer(painted("1.1.0", 2), server, base));
    publish();
    check(look() && model.plan().game && model.plan().assets.size() == 1 &&
              model.plan().assets[0].version == "2.0.0",
          "planned together with the game");
    model.update_now();
    check(idle() && model.installation()->record().game.active == "1.1.0" &&
              installed(*model.installation()) == "1.0.0 " &&
              installed(*model.installation(), {"paint", 2}) == "2.0.0 ",
          "both games have their package: " + said());
    model.remove_version("1.0.0");
    model.presented();
    check(model.installation()->assets().size() == 1 && installed(*model.installation()).empty(),
          "a package that no game reads is removed");
    check(idle() && wait(model, [&] { return model.update_state() != UpdateState::checking; }),
          "settled");

    // A large package that the game reads only comes when the player asks.
    const auto large = [&](const std::string &version) {
        const auto content = packages / ("maps " + version);
        put(content / "map.txt", "map of " + version);
        Manifest maps;
        maps.component = Component::assets;
        maps.version = version, maps.title = "Many maps", maps.asset = {"maps", 1};
        const auto file = packages / maps.archive();
        write_package(content, maps, file);
        return file;
    };
    feed.releases.push_back(offer(pack(Component::game, "1.2.0",
                                       {"gamepad", "assets-paint-2", "optional-assets-maps-1"}),
                                  server, base));
    feed.assets.push_back(offer(large("1.0.0"), server, base));
    feed.assets.back().url = "https://elsewhere.test/files/assets-maps-1.0.0.zip";
    server.files[feed.assets.back().url] = server.files[base + "packages/assets-maps-1.0.0.zip"];
    server.files.erase(base + "packages/assets-maps-1.0.0.zip");
    publish();
    check(look() && model.plan().game && model.plan().assets.empty(), "not part of an update");
    model.update_now();
    const OptionalPackage *maps = nullptr;
    check(idle() && (maps = model.optional_package("maps")) && maps->installed.empty() &&
              maps->offer && maps->offer->version == "1.0.0" && model.missing_assets().empty() &&
              model.update_state() == UpdateState::current,
          "offered beside the updates: " + said());
    model.get_packages({"maps", "unknown"});
    check(idle() && (maps = model.optional_package("maps")) && maps->installed == "1.0.0" &&
              maps->installed_size > 0 && !maps->offer && said() == "Many maps is ready.",
          "downloaded from another address: " + said());
    model.presented();
    check(wait(model, [&] { return model.update_state() != UpdateState::checking; }) &&
              installed(*model.installation(), {"maps", 1}) == "1.0.0 ",
          "kept, because an installed game reads it");
    feed.assets.push_back(offer(large("1.1.0"), server, base));
    publish();
    check(look() && !model.plan().game && model.plan().assets.size() == 1 &&
              model.plan().assets[0].version == "1.1.0",
          "once there, it is kept up to date");
    model.update_now();
    check(idle() && installed(*model.installation(), {"maps", 1}) == "1.1.0 ", "updated");
    {
        const auto playing = mcr::platform::FileLock::try_lock(
            model.installation()->paths().game_lock(), mcr::platform::FileLock::Mode::shared);
        model.remove_package("maps");
        check(playing && installed(*model.installation(), {"maps", 1}) == "1.1.0 ",
              "not removed under a running game");
    }
    model.remove_package("maps");
    maps = model.optional_package("maps");
    check(installed(*model.installation(), {"maps", 1}).empty() && maps && maps->offer &&
              model.update_state() == UpdateState::current &&
              !fs::exists(root / "packages" / "assets-maps-1.1.0.zip"),
          "removed, and not offered as an update again: " + said());
    check(model.can_play(), "the game does not need it");

    // A game that reads none leaves the feed's packages alone.
    UpdatePlan plan;
    Record record;
    plan_assets(plan, feed, record, root / "assets");
    check(plan.empty(), "nothing to do without a game");
    return failures;
}

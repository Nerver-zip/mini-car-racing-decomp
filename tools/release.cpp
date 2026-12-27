// mcr_release: makes and checks everything a launcher release consists of.
// docs/RELEASING.md walks through it. Private keys are read here only.
#include "../src/launcher/json.hpp"

#include "mcr/app/build_info.hpp"
#include "mcr/core/semver.hpp"
#include "mcr/core/sha256.hpp"
#include "mcr/launcher/bundle.hpp"
#include "mcr/launcher/http.hpp"
#include "mcr/launcher/trust.hpp"
#include "mcr/launcher/version.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <random>
#include <set>

namespace {
namespace fs = std::filesystem;
using namespace mcr;
using namespace mcr::launcher;

constexpr const char *usage = R"(Usage: mcr_release COMMAND ...

  keygen FILE
      New Ed25519 key. FILE gets the private half (mode 0600), FILE.pub the
      public half. Keep FILE offline and out of the repository.
  root --version N --purpose production|fixture --days D
       --root-key PUB... --feed-key PUB... [--root-threshold N]
       [--feed-threshold N] --sign PRIVATE... --out FILE
      The document that says which keys to trust. Version N+1 must also be
      signed with version N's root keys.
  package --component game|launcher --version V --target T --min-launcher V
       --out FILE FOLDER
      One component for one system. Revision and compatibility come from this
      tool's own build, so build it together with the programs. A version that
      differs from that build is refused.
  package --component assets --out FILE FOLDER
      One asset package, as its manifest.json describes it. Refused if a file
      differs from that list.
  refresh FOLDER
      Write the present files of an asset package into its manifest.json.
  setup --start PROGRAM --out FILE LAUNCHER.zip GAME.zip ASSETS.zip...
      The start program with both packages and the asset packages that the
      game reads.
  feed --releases FILE --channel stable|experimental --version N --days D
       --sign PRIVATE... --out SITE
      FILE lists the releases (see docs/RELEASING.md). Copies the packages to
      SITE/packages and writes SITE/CHANNEL.json.
  verify --root FILE SITE
      Check a site as a launcher would, every package included.
  inspect FILE
      Print what a package or setup program contains.
)";

struct Options {
    std::map<std::string, std::vector<std::string>> values;
    std::vector<std::string> rest;

    [[nodiscard]] std::string one(const std::string &name,
                                  std::optional<std::string> otherwise = std::nullopt) const {
        const auto found = values.find(name);
        if (found != values.end() && found->second.size() == 1)
            return found->second.front();
        if (found == values.end() && otherwise)
            return *otherwise;
        throw std::runtime_error(name + " is needed exactly once");
    }
    [[nodiscard]] std::uint64_t number(const std::string &name,
                                       std::optional<std::string> otherwise = std::nullopt) const {
        const auto text = one(name, std::move(otherwise));
        std::size_t used = 0;
        const auto value = std::stoull(text, &used);
        if (used != text.size() || text[0] == '-')
            throw std::runtime_error(name + " needs a number");
        return value;
    }
    [[nodiscard]] std::vector<std::string> many(const std::string &name) const {
        const auto found = values.find(name);
        if (found == values.end())
            throw std::runtime_error(name + " is needed");
        return found->second;
    }
};

std::string read(const fs::path &path) {
    auto text = platform::read_text(path, 16U << 20U);
    if (!text)
        throw std::runtime_error("cannot read " + platform::utf8(path));
    return *std::move(text);
}

std::array<std::uint8_t, 32> read_key(const fs::path &path) {
    auto text = read(path);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.pop_back();
    std::array<std::uint8_t, 32> key{};
    if (text.size() != 64 || text.find_first_not_of("0123456789abcdef") != std::string::npos)
        throw std::runtime_error("not a key: " + platform::utf8(path));
    for (std::size_t i = 0; i < key.size(); ++i)
        key[i] = static_cast<std::uint8_t>(std::stoi(text.substr(i * 2, 2), nullptr, 16));
    return key;
}

Seconds now() { return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()); }

void write(const fs::path &path, std::string_view text) {
    if (path.has_parent_path())
        fs::create_directories(path.parent_path());
    platform::write_durable(path, text);
}

int keygen(const Options &options) {
    if (options.rest.size() != 1)
        throw std::runtime_error("keygen needs one file");
    const fs::path file = platform::from_utf8(options.rest[0]);
    if (fs::exists(file))
        throw std::runtime_error("refusing to replace an existing key");
    std::random_device random;
    PrivateKey key;
    for (std::size_t i = 0; i < key.size(); i += 4) {
        const std::uint32_t word = random();
        for (std::size_t k = 0; k < 4; ++k)
            key[i + k] = static_cast<std::uint8_t>(word >> (8 * k));
    }
    write(file, "");
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write);
    write(file, to_hex(std::as_bytes(std::span(key))) + '\n');
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write);
    const auto published = public_key(key);
    auto name = file;
    name += ".pub";
    write(name, to_hex(std::as_bytes(std::span(published))) + '\n');
    std::cout << key_id(published) << '\n';
    return 0;
}

int make_root(const Options &options) {
    Root root;
    root.version = static_cast<std::uint32_t>(options.number("--version"));
    const auto purpose = options.one("--purpose");
    if (purpose != "production" && purpose != "fixture")
        throw std::runtime_error("--purpose is production or fixture");
    root.fixture = purpose == "fixture";
    root.expires = now() + std::chrono::days(options.number("--days"));
    const auto role = [&](Root::Role &into, const char *keys, const char *threshold) {
        for (const auto &file : options.many(keys)) {
            const auto key = read_key(platform::from_utf8(file));
            root.keys.emplace(key_id(key), key);
            into.keys.push_back(key_id(key));
        }
        into.threshold = static_cast<std::uint32_t>(options.number(threshold, "1"));
    };
    role(root.root, "--root-key", "--root-threshold");
    role(root.feed, "--feed-key", "--feed-threshold");
    Envelope envelope{"root", format_root(root), {}};
    for (const auto &file : options.many("--sign"))
        sign(envelope, read_key(platform::from_utf8(file)));
    (void)load_root(envelope, true);
    write(platform::from_utf8(options.one("--out")), format_envelope(envelope));
    return 0;
}

Manifest asset_manifest(const fs::path &folder) {
    auto manifest = parse_manifest(read(folder / "manifest.json"));
    if (manifest.component != Component::assets)
        throw std::runtime_error("not an asset package: " + platform::utf8(folder));
    return manifest;
}

int refresh(const Options &options) {
    if (options.rest.size() != 1)
        throw std::runtime_error("refresh needs one folder");
    const auto folder = platform::from_utf8(options.rest[0]);
    // The list may be empty before the first refresh, which no client accepts.
    auto json = parse_json(read(folder / "manifest.json"));
    json["files"] = Json::array();
    for (const auto &file : list_files(folder))
        json["files"].push_back({{"path", file.path}, {"size", file.size}, {"sha256", file.sha256}});
    const auto text = format_manifest(parse_manifest(json.dump()));
    write(folder / "manifest.json", text);
    std::cout << json["files"].size() << " files listed\n";
    return 0;
}

int make_package(const Options &options) {
    if (options.rest.size() != 1)
        throw std::runtime_error("package needs one folder");
    if (options.one("--component") == name(Component::assets)) {
        const auto folder = platform::from_utf8(options.rest[0]);
        const auto manifest = asset_manifest(folder);
        if (list_files(folder) != manifest.files)
            throw std::runtime_error("manifest.json does not list the present files. After a "
                                     "change, raise the version and run refresh.");
        const auto out = platform::from_utf8(options.one("--out"));
        write_package(folder, manifest, out);
        std::cout << *platform::hash_file(out) << "  " << platform::utf8(out.filename()) << '\n';
        return 0;
    }
    Manifest manifest;
    const auto component = parse_component(options.one("--component"));
    if (!component)
        throw std::runtime_error("--component is game, launcher or assets");
    const auto info =
        parse_json(*component == Component::game ? app::build_info() : launcher_build_info());
    manifest.component = *component;
    manifest.version = field<std::string>(info, "version");
    if (options.one("--version") != manifest.version)
        throw std::runtime_error("this tool was built for version " + manifest.version);
    manifest.revision = field<std::string>(info, "revision");
    manifest.target = options.one("--target", field<std::string>(info, "target"));
    manifest.min_launcher = options.one("--min-launcher", "0.0.0");
    if (manifest.component == Component::game) {
        manifest.profile_schema = static_cast<int>(field<std::uint32_t>(info, "profile_schema"));
        const auto lan = field<Json>(info, "lan");
        manifest.lan = {
            field<std::uint32_t>(lan, "rules"), field<std::uint32_t>(lan, "protocol"), {}};
        manifest.features_declared = info.contains("features");
        if (manifest.features_declared) {
            const auto features = field<Json>(info, "features");
            if (!features.is_array())
                throw std::runtime_error("game build-info features must be an array");
            for (const auto &feature : features) {
                if (!feature.is_string())
                    throw std::runtime_error("game build-info feature identifiers must be text");
                manifest.features.push_back(feature.get<std::string>());
            }
        }
    }
    const auto out = platform::from_utf8(options.one("--out"));
    write_package(platform::from_utf8(options.rest[0]), manifest, out);
    std::cout << *platform::hash_file(out) << "  " << platform::utf8(out.filename()) << '\n';
    return 0;
}

int make_setup(const Options &options) {
    std::vector<fs::path> packages;
    for (const auto &file : options.rest)
        packages.push_back(platform::from_utf8(file));
    if (packages.size() < 2 || read_package({packages[0]}).component != Component::launcher ||
        read_package({packages[1]}).component != Component::game)
        throw std::runtime_error("setup needs the launcher package, then the game package");
    const auto launcher = read_package({packages[0]}), game = read_package({packages[1]});
    if (launcher.target != game.target)
        throw std::runtime_error("the packages differ in target");
    if (older(launcher.version, game.min_launcher))
        throw std::runtime_error("the game needs a newer launcher");
    std::vector<app::AssetNeed> given;
    for (std::size_t i = 2; i < packages.size(); ++i)
        given.push_back(read_package({packages[i]}).asset);
    auto needs = app::asset_needs(game.features);
    const auto by_name = [](const auto &a, const auto &b) { return a.name < b.name; };
    std::ranges::sort(given, by_name);
    std::ranges::sort(needs, by_name);
    if (given != needs)
        throw std::runtime_error("setup needs exactly the asset packages that the game reads");
    const auto out = platform::from_utf8(options.one("--out"));
    write_bundle(platform::from_utf8(options.one("--start")), packages, out);
    std::cout << *platform::hash_file(out) << "  " << platform::utf8(out.filename()) << '\n';
    return 0;
}

int make_feed(const Options &options) {
    const auto list = platform::from_utf8(options.one("--releases"));
    const auto site = platform::from_utf8(options.one("--out"));
    const auto channel = parse_channel(options.one("--channel"));
    if (!channel)
        throw std::runtime_error("--channel is stable or experimental");
    Feed feed;
    feed.channel = *channel;
    feed.version = options.number("--version");
    feed.generated = now();
    feed.expires = feed.generated + std::chrono::days(options.number("--days"));
    for (const auto &entry : field<Json>(parse_json(read(list)), "releases")) {
        const auto first = parse_channel(field<std::string>(entry, "channel"));
        if (!first)
            throw std::runtime_error("unknown channel in the list");
        if (*channel == Channel::stable && *first != Channel::stable)
            continue;
        const auto package =
            list.parent_path() / platform::from_utf8(field<std::string>(entry, "package"));
        const auto manifest = read_package({package});
        Release release;
        release.component = manifest.component;
        release.version = manifest.version;
        release.target = manifest.target;
        release.channel = *first;
        release.size = fs::file_size(package);
        release.sha256 = platform::hash_file(package).value();
        release.installed_size = manifest.installed_size();
        release.min_launcher = manifest.min_launcher;
        release.profile_schema = manifest.profile_schema;
        release.lan_rules = manifest.lan.rules;
        release.lan_protocol = manifest.lan.protocol;
        release.date = field<std::string>(entry, "date");
        release.notes = field_or<std::string>(entry, "notes", "");
        release.notes_url = field_or<std::string>(entry, "notes_url", "");
        if (!valid_notes_url(release.notes_url))
            throw std::runtime_error("notes_url must be an https:// address: " +
                                     release.notes_url);
        release.revoked = field_or<std::string>(entry, "revoked", "");
        release.features = manifest.features;
        release.asset = manifest.asset;
        release.title = manifest.title;
        const auto file = manifest.archive();
        // A package may stay where it is, for example on its GitHub release.
        release.url = field_or<std::string>(entry, "url", "packages/" + file);
        const bool elsewhere = release.url != "packages/" + file;
        if (elsewhere && (!acceptable_url(release.url, false) || !release.url.ends_with('/' + file)))
            throw std::runtime_error("url must be the https:// address of " + file);
        const auto published = site / "packages" / file;
        std::error_code error;
        if (elsewhere) {
            // Only the signed hash says what it holds.
        } else if (fs::exists(published, error)) {
            // A published version never changes.
            if (platform::hash_file(published) != release.sha256)
                throw std::runtime_error(file + " was already published with other contents");
        } else {
            fs::create_directories(published.parent_path());
            (void)platform::store_copy(package, published);
        }
        (manifest.component == Component::assets ? feed.assets : feed.releases)
            .push_back(std::move(release));
    }
    Envelope envelope{"feed", format_feed(feed), {}};
    for (const auto &file : options.many("--sign"))
        sign(envelope, read_key(platform::from_utf8(file)));
    (void)parse_feed(envelope.payload);
    const auto out = site / (std::string(name(*channel)) + ".json");
    if (const auto before = platform::read_text(out, 16U << 20U);
        before && parse_feed(parse_envelope(*before).payload).version >= feed.version)
        throw std::runtime_error("--version must be higher than the published one");
    write(out, format_envelope(envelope));
    std::cout << name(*channel) << ' ' << feed.version << ": " << feed.releases.size()
              << " releases, " << feed.assets.size() << " asset packages\n";
    return 0;
}

int verify_site(const Options &options) {
    if (options.rest.size() != 1)
        throw std::runtime_error("verify needs the site folder");
    const auto site = platform::from_utf8(options.rest[0]);
    auto root = load_root(parse_envelope(read(platform::from_utf8(options.one("--root")))), true);
    while (true) {
        const auto next = site / "root" / (std::to_string(root.version + 1) + ".json");
        if (!fs::exists(next))
            break;
        root = next_root(root, parse_envelope(read(next)));
    }
    std::cout << "root " << root.version << (root.fixture ? " (FIXTURE)" : " (production)")
              << ", expires " << format_time(root.expires) << '\n';
    bool any = false;
    std::set<std::string> checked;
    for (const auto channel : {Channel::stable, Channel::experimental}) {
        const auto file = site / (std::string(name(channel)) + ".json");
        if (!fs::exists(file))
            continue;
        any = true;
        const auto found = check_feed(parse_envelope(read(file)), root, channel, {}, now());
        std::cout << name(channel) << ' ' << found.feed.version << ", expires "
                  << format_time(found.feed.expires) << (found.expired ? " EXPIRED" : "") << '\n';
        if (found.expired)
            throw std::runtime_error("the metadata expired");
        auto releases = found.feed.releases;
        releases.insert(releases.end(), found.feed.assets.begin(), found.feed.assets.end());
        for (const auto &release : releases) {
            if (release.url.find("://") == std::string::npos &&
                checked.insert(release.url).second) {
                const auto package = site / platform::from_utf8(release.url);
                const auto manifest = read_package({package});
                if (platform::hash_file(package) != release.sha256 ||
                    fs::file_size(package) != release.size || manifest.version != release.version ||
                    manifest.target != release.target || manifest.component != release.component ||
                    manifest.asset != release.asset)
                    throw std::runtime_error(release.url + " does not match the feed");
            }
            std::cout << "  " << name(release.component) << ' ' << release.asset.name
                      << (release.asset.name.empty() ? "" : " ") << release.version << ' '
                      << release.target << ' ' << release.size << ' ' << release.sha256
                      << (release.revoked.empty() ? "" : " REVOKED") << '\n';
        }
    }
    if (!any)
        throw std::runtime_error("no feed in this folder");
    return 0;
}

int inspect(const Options &options) {
    for (const auto &file : options.rest) {
        const auto path = platform::from_utf8(file);
        auto sources = read_bundle(path);
        if (sources.empty())
            sources.push_back({path});
        for (const auto &source : sources) {
            const auto manifest = read_package(source);
            std::cout << name(manifest.component) << ' ' << manifest.asset.name
                      << (manifest.asset.name.empty() ? "" : " ") << manifest.version << " ("
                      << manifest.revision << ") " << manifest.target << ", needs launcher "
                      << manifest.min_launcher << '\n';
            for (const auto &entry : manifest.files)
                std::cout << "  " << entry.sha256 << ' ' << entry.size << ' '
                          << (entry.executable ? "x " : "- ") << entry.path << '\n';
        }
    }
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    try {
        const std::vector<std::string> words(argv + 1, argv + argc);
        if (words.empty() || words[0] == "--help") {
            std::cout << usage;
            return words.empty() ? 2 : 0;
        }
        Options options;
        for (std::size_t i = 1; i < words.size(); ++i) {
            if (!words[i].starts_with("--")) {
                options.rest.push_back(words[i]);
            } else {
                if (i + 1 == words.size())
                    throw std::runtime_error(words[i] + " needs a value");
                options.values[words[i]].push_back(words[i + 1]);
                ++i;
            }
        }
        const std::map<std::string, int (*)(const Options &)> commands{
            {"keygen", keygen},    {"root", make_root}, {"package", make_package},
            {"setup", make_setup}, {"feed", make_feed}, {"verify", verify_site},
            {"inspect", inspect},  {"refresh", refresh}};
        const auto command = commands.find(words[0]);
        if (command == commands.end())
            throw std::runtime_error("unknown command " + words[0]);
        return command->second(options);
    } catch (const LauncherError &error) {
        std::cerr << "mcr_release: " << error.what() << ' ' << error.detail << '\n';
    } catch (const std::exception &error) {
        std::cerr << "mcr_release: " << error.what() << '\n';
    }
    return 1;
}

#pragma once

// Synthetic originals, packages and an HTTP server in memory for the
// launcher tests. Nothing here resembles the game's real files.

#include "mcr/app/game_data.hpp"
#include "mcr/core/sha256.hpp"
#include "mcr/core/version.hpp"
#include "mcr/launcher/http.hpp"
#include "mcr/launcher/originals.hpp"
#include "mcr/launcher/trust.hpp"
#include "mcr/launcher/updater.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <utility>

namespace fixture {
namespace fs = std::filesystem;
using namespace mcr::launcher;
namespace platform = mcr::platform;

inline int failures = 0;
inline void check(bool ok, const std::string &what) {
    if (ok)
        return;
    std::cerr << "FAIL: " << what << std::endl;
    ++failures;
}
template <typename F> void refuses(LauncherError::Kind kind, const std::string &what, F action) {
    try {
        action();
        check(false, what + ": accepted");
    } catch (const LauncherError &error) {
        check(error.kind == kind, what + ": refused as kind " +
                                      std::to_string(static_cast<int>(error.kind)) + ": " +
                                      error.what() + " / " + error.detail);
    } catch (const std::exception &error) {
        check(false, what + ": " + error.what());
    }
}

struct Folder {
    fs::path path;
    explicit Folder(const std::string &name)
        : path(fs::temp_directory_path() /
               platform::from_utf8(name + "-é " + std::to_string(platform::process_id()))) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code error;
        // Imported originals are read-only, which Windows refuses to delete.
        for (fs::recursive_directory_iterator it(path, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code ignored;
            fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ignored);
        }
        fs::remove_all(path, error);
    }
};

inline void put(const fs::path &path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
inline std::string get(const fs::path &path) {
    return platform::read_text(path, 64U << 20U).value_or("<missing>");
}
inline std::string hash(std::string_view text) {
    return mcr::sha256_hex(std::as_bytes(std::span(text.data(), text.size())));
}

inline const std::string dat_bytes = [] {
    std::string text(300'000, '\0');
    for (std::size_t i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(i * 31U >> 3U);
    return text;
}();
inline const std::string exe_bytes = "synthetic program data, never executed";
inline const std::string dat_hash = hash(dat_bytes), exe_hash = hash(exe_bytes);

inline DataRules rules() {
    return {{"datfile.dat", dat_bytes.size(), dat_hash},
            {"AsphaltDuell.exe", exe_bytes.size(), exe_hash},
            [](const mcr::app::InstallationPaths &paths, const fs::path &) {
                if (get(paths.original() / "datfile.dat") != dat_bytes ||
                    get(paths.original() / "AsphaltDuell.exe") != exe_bytes)
                    throw LauncherError(LauncherError::Kind::damaged, "stored data is wrong");
            }};
}

inline fs::path make_originals(const fs::path &folder) {
    put(folder / "DATFILE.DAT", dat_bytes);
    put(folder / "asphaltduell.EXE", exe_bytes);
    return folder;
}

struct PackageSpec {
    Component component{Component::game};
    std::string version{"1.0.0"};
    std::string mode{"good"};
    std::string min_launcher{"0.1.0"};
    int profile_schema{1};
    std::string target{mcr::build_target()};
    bool features_declared{};
    std::vector<std::string> features;

    PackageSpec(Component package_component = Component::game,
                std::string package_version = "1.0.0", std::string package_mode = "good",
                std::string package_min_launcher = "0.1.0", int package_schema = 1,
                std::string package_target = std::string(mcr::build_target()),
                bool declares_features = false, std::vector<std::string> supported_features = {})
        : component(package_component), version(std::move(package_version)),
          mode(std::move(package_mode)), min_launcher(std::move(package_min_launcher)),
          profile_schema(package_schema), target(std::move(package_target)),
          features_declared(declares_features), features(std::move(supported_features)) {}
};

// Beside the tests, so that the Windows test bundle works from any folder.
inline fs::path fake_game() {
#ifdef _WIN32
    return mcr::app::executable_directory() / "mcr_fake_game.exe";
#else
    return mcr::app::executable_directory() / "mcr_fake_game";
#endif
}

// `program` is the built fake_game.
inline fs::path make_package(const fs::path &folder, const fs::path &program,
                             const PackageSpec &spec) {
    const auto stem = std::string(name(spec.component)) + '-' + spec.version;
    const auto files = folder / (stem + ".files");
    Manifest manifest;
    manifest.component = spec.component;
    manifest.version = spec.version;
    manifest.revision = "test";
    manifest.target = spec.target;
    manifest.min_launcher = spec.min_launcher;
    manifest.profile_schema = spec.profile_schema;
    manifest.lan = {7, 3, ""};
    manifest.features_declared = spec.features_declared;
    manifest.features = spec.features;
    fs::remove_all(files);
    fs::create_directories(files / "lib");
    fs::copy_file(program, files / manifest.program());
    std::string features;
    if (spec.features_declared) {
        features = " features:";
        for (std::size_t i = 0; i < spec.features.size(); ++i)
            features += (i ? "," : "") + spec.features[i];
    }
    put(files / "behavior.txt", std::string(name(spec.component)) + ' ' + spec.version + ' ' +
                                    spec.mode + features + '\n');
    put(files / "lib" / "note.txt", "library of " + stem);
    const auto output = folder / (stem + ".zip");
    write_package(files, manifest, output);
    return output;
}

// Serves strings by URL, with the failures that matter for updates.
class MemoryServer final : public HttpClient {
  public:
    std::map<std::string, std::string> files;
    int requests{};
    int resumed{};
    std::size_t cut_after{}; // drop the next transfer after this many bytes
    bool ignore_ranges{};
    bool offline{};
    std::function<void()> during_body;

    HttpResponse get(const HttpRequest &request, const Head &head, const Body &body) override {
        ++requests;
        if (offline)
            throw LauncherError(LauncherError::Kind::network, "offline");
        const auto file = files.find(request.url);
        if (file == files.end()) {
            HttpResponse response{404, {}};
            (void)head(response);
            return response;
        }
        const auto etag = '"' + hash(file->second).substr(0, 12) + '"';
        const bool partial = request.range_from && !ignore_ranges && request.if_range == etag;
        HttpResponse response{partial ? 206 : 200, etag};
        if (partial)
            ++resumed;
        if (!head(response))
            return response;
        auto rest = std::string_view(file->second).substr(partial ? request.range_from : 0);
        std::size_t sent = 0;
        while (!rest.empty()) {
            if (cut_after && sent >= cut_after) {
                cut_after = 0;
                throw LauncherError(LauncherError::Kind::network, "connection lost");
            }
            const auto piece = rest.substr(0, 4096);
            if (during_body)
                during_body();
            if (!body(std::as_bytes(std::span(piece.data(), piece.size()))))
                return response;
            rest.remove_prefix(piece.size());
            sent += piece.size();
        }
        return response;
    }
};

inline PrivateKey make_key(std::uint8_t seed) {
    PrivateKey key;
    key.fill(seed);
    return key;
}
inline Seconds at(std::string_view time) { return parse_time(time).value(); }

struct Publisher {
    PrivateKey root_key{make_key(1)}, feed_key{make_key(2)};
    Root root;
    Publisher() {
        root.version = 1;
        root.fixture = true;
        root.expires = at("2030-01-01T00:00:00Z");
        set_keys();
    }
    void set_keys() {
        root.keys.clear();
        for (const auto &key : {public_key(root_key), public_key(feed_key)})
            root.keys.emplace(key_id(key), key);
        root.root = {{key_id(public_key(root_key))}, 1};
        root.feed = {{key_id(public_key(feed_key))}, 1};
    }
    Envelope sign_root() const {
        Envelope envelope{"root", format_root(root), {}};
        sign(envelope, root_key);
        return envelope;
    }
    Envelope sign_feed(const Feed &feed) const {
        Envelope envelope{"feed", format_feed(feed), {}};
        sign(envelope, feed_key);
        return envelope;
    }
};

inline Release make_release(const fs::path &package, MemoryServer &server,
                            const std::string &base) {
    const auto manifest = read_package({package});
    const auto bytes = get(package);
    Release release;
    release.component = manifest.component;
    release.version = manifest.version;
    release.target = manifest.target;
    release.url = "packages/" + package.filename().string();
    release.size = bytes.size();
    release.sha256 = hash(bytes);
    release.installed_size = manifest.installed_size();
    release.min_launcher = manifest.min_launcher;
    release.profile_schema = manifest.profile_schema;
    release.lan_rules = manifest.lan.rules;
    release.lan_protocol = manifest.lan.protocol;
    release.date = "2026-12-18";
    release.notes = "Notes for " + manifest.version;
    server.files[base + release.url] = bytes;
    return release;
}

} // namespace fixture

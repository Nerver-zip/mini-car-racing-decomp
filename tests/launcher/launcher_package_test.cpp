#include "fixtures.hpp"
#include "mcr/launcher/installation.hpp"

#include "miniz.h"

#include <cstring>

using namespace fixture;

namespace {

struct Entry {
    std::string name, data;
    std::uint32_t external{}; // Unix mode in the high half
};

// A zip exactly as hostile as the test asks for.
std::string zip(const std::vector<Entry> &entries) {
    mz_zip_archive archive{};
    mz_zip_writer_init_heap(&archive, 0, 0);
    for (const auto &entry : entries)
        mz_zip_writer_add_mem(&archive, entry.name.c_str(), entry.data.data(), entry.data.size(),
                              MZ_BEST_COMPRESSION);
    void *data = nullptr;
    std::size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&archive, &data, &size);
    std::string bytes(static_cast<const char *>(data), size);
    mz_free(data);
    mz_zip_writer_end(&archive);
    // Patch attributes in the central directory, which the writer keeps 0.
    std::size_t at = 0;
    for (const auto &entry : entries) {
        at = bytes.find("PK\x01\x02", at);
        if (at == std::string::npos)
            break;
        if (entry.external) {
            bytes[at + 5] = 3; // made by Unix
            std::memcpy(bytes.data() + at + 38, &entry.external, 4);
        }
        at += 4;
    }
    return bytes;
}

std::string manifest_for(const std::vector<Entry> &entries, const char *version = "1.0.0") {
    Manifest manifest;
    manifest.version = version;
    manifest.revision = "test";
    manifest.target = "linux-x86_64";
    manifest.min_launcher = "0.1.0";
    for (const auto &entry : entries)
        manifest.files.push_back(
            {entry.name, entry.data.size(), hash(entry.data), entry.name == "mini-car-racing"});
    return format_manifest(manifest);
}

} // namespace

int main() {
    using Kind = LauncherError::Kind;
    const Folder folder("mcr-package");
    ProgressSink progress;

    for (const char *good : {"a", "lib/libSDL3.so.0", "a b/c-d_e.txt", "x..y"})
        check(safe_path(good), std::string("safe ") + good);
    for (const char *bad : {"",        ".",        "..",   "/a",  "a/",   "a//b",          "../a",
                            "a/../b",  "a/.",      "c:/a", "C:a", "a\\b", "\\\\server\\a", "nul",
                            "NUL.txt", "lib/com1", "a.",   "a ",  "a\nb", "a:stream",      "a*",
                            "a?"})
        check(!safe_path(bad), std::string("unsafe ") + bad);
    check(!safe_path(std::string("a\0b", 3)), "embedded zero");

    // A real package, twice: identical bytes, modes restored.
    const auto package = make_package(folder.path / "one", fake_game(), {});
    const auto again = make_package(folder.path / "two", fake_game(), {});
    check(get(package) == get(again), "reproducible package");
    const auto manifest = read_package({package});
    check(manifest.version == "1.0.0" && manifest.files.size() == 3, "manifest round trip");
    check(!manifest.features_declared && manifest.features.empty(),
          "older packages describe Classic-only compatibility");
    Manifest enhanced = manifest;
    enhanced.features_declared = true;
    enhanced.features = {"gamepad", "steering", "pedals", "vibration", "future-feature"};
    const auto enhanced_text = format_manifest(enhanced);
    const auto enhanced_round_trip = parse_manifest(enhanced_text);
    check(enhanced_round_trip.features_declared &&
              enhanced_round_trip.features == enhanced.features,
          "declared and unknown feature identifiers survive package metadata");
    enhanced.features.clear();
    check(parse_manifest(format_manifest(enhanced)).features_declared,
          "an empty feature list still declares the Enhanced framework");
    refuses(Kind::untrusted, "duplicate feature identifier", [&] {
        auto broken = manifest;
        broken.features_declared = true;
        broken.features = {"gamepad", "gamepad"};
        (void)parse_manifest(format_manifest(broken));
    });

    PackageSpec capable_spec;
    capable_spec.version = "1.0.1";
    capable_spec.features_declared = true;
    capable_spec.features = {"gamepad", "steering", "future-feature"};
    const auto capable_package = make_package(folder.path / "capable", fake_game(), capable_spec);
    const auto install_root = folder.path / "feature-install";
    auto installation = Installation::create(install_root);
    const auto feature_probe = [](const fs::path &) {
        return std::string("{\"component\":\"game\",\"version\":\"1.0.1\",\"target\":\"") +
               std::string(mcr::build_target()) +
               "\",\"features\":[\"gamepad\",\"steering\",\"future-feature\"],"
               "\"lan\":{\"rules\":7,\"protocol\":3,\"arithmetic\":\"00ff\"}}";
    };
    installation.add({capable_package}, feature_probe, progress);
    const auto *installed_capable = installation.record().find(Component::game, "1.0.1");
    check(installed_capable && installed_capable->features_declared &&
              installed_capable->features == capable_spec.features,
          "installed feature metadata matches the probed game");
    const auto record_round_trip = parse_record(format_record(installation.record()));
    check(record_round_trip.find(Component::game, "1.0.1")->features == capable_spec.features,
          "feature metadata survives install record round trip");

    auto mismatch_spec = capable_spec;
    mismatch_spec.version = "1.0.2";
    const auto mismatch_package =
        make_package(folder.path / "mismatch", fake_game(), mismatch_spec);
    const auto mismatch_probe = [](const fs::path &) {
        return std::string("{\"component\":\"game\",\"version\":\"1.0.2\",\"target\":\"") +
               std::string(mcr::build_target()) +
               "\",\"features\":[\"gamepad\"],\"lan\":{\"rules\":7,\"protocol\":3,"
               "\"arithmetic\":\"00ff\"}}";
    };
    refuses(Kind::health, "manifest capabilities must match the executable",
            [&] { installation.add({mismatch_package}, mismatch_probe, progress); });
    extract_package({package}, manifest, folder.path / "out", progress);
    check(damaged_files(manifest, folder.path / "out", progress).empty(), "extracted files");
#ifndef _WIN32
    const auto mode = fs::status(folder.path / "out" / "mini-car-racing").permissions();
    check((mode & fs::perms::owner_exec) != fs::perms::none, "execute permission");
    check((fs::status(folder.path / "out" / "behavior.txt").permissions() &
           fs::perms::owner_exec) == fs::perms::none,
          "no needless execute permission");
#endif
    put(folder.path / "out" / "lib" / "note.txt", "library of game-1.0.1");
    fs::remove(folder.path / "out" / "behavior.txt");
    check(damaged_files(manifest, folder.path / "out", progress) ==
              std::vector<std::string>{"behavior.txt", "lib/note.txt"},
          "changed and missing files are named");

    // A range inside a larger file, as in a setup program.
    const auto bytes = get(package);
    put(folder.path / "setup.bin", "program" + bytes + "trailer");
    const PackageSource embedded{folder.path / "setup.bin", 7, bytes.size()};
    check(read_package(embedded) == manifest, "embedded package");
    extract_package(embedded, manifest, folder.path / "embedded", progress);
    check(damaged_files(manifest, folder.path / "embedded", progress).empty(), "embedded files");

    const std::vector<Entry> plain{{"mini-car-racing", "program", 0}, {"notes.txt", "hello", 0}};
    const auto read = [&](const std::string &data) {
        put(folder.path / "bad.zip", data);
        const auto found = read_package({folder.path / "bad.zip"});
        extract_package({folder.path / "bad.zip"}, found, folder.path / "bad", progress);
    };
    const auto with = [&](std::vector<Entry> entries, const std::string &text) {
        entries.push_back({"manifest.json", text, 0});
        return zip(entries);
    };
    read(with(plain, manifest_for(plain)));
    fs::remove_all(folder.path / "bad");

    const auto rejects = [&](const char *what, const std::string &data) {
        refuses(Kind::untrusted, what, [&] { read(data); });
        check(!fs::exists(folder.path / "bad"), std::string(what) + ": nothing left behind");
    };
    rejects("not a zip", "garbage");
    rejects("empty file", "");
    rejects("truncated zip", bytes.substr(0, bytes.size() / 2));
    rejects("no manifest", zip(plain));
    auto extra = plain;
    extra.push_back({"surprise.txt", "x", 0});
    rejects("unlisted file", with(extra, manifest_for(plain)));
    rejects("missing file", with({plain[0]}, manifest_for(plain)));
    auto altered = plain;
    altered[1].data = "jello";
    rejects("altered bytes", with(altered, manifest_for(plain)));
    altered[1].data = std::string(100'000, 'x');
    rejects("more bytes than listed", with(altered, manifest_for(plain)));
    for (const char *escape : {"../outside.txt", "/tmp/outside.txt", "a/../../outside.txt",
                               "C:/outside.txt", "..\\outside.txt"}) {
        auto entries = plain;
        entries.push_back({escape, "x", 0});
        rejects(escape, with(entries, manifest_for(entries)));
        check(!fs::exists(folder.path / "outside.txt"), "path escape wrote a file");
    }
    auto link = plain;
    link[1].external = 0120777U << 16U;
    rejects("symbolic link", with(link, manifest_for(plain)));
    auto twins = plain;
    twins.push_back({"Notes.TXT", "other", 0});
    rejects("names that differ only by case", with(twins, manifest_for(twins)));
    auto nested = plain;
    nested.push_back({"notes.txt/inner", "x", 0});
    rejects("file used as a folder", with(nested, manifest_for(nested)));
    auto twice = plain;
    twice.push_back(plain[1]);
    rejects("one name twice", with(twice, manifest_for(plain)));
    rejects("not a version", with(plain, manifest_for(plain, "latest")));
    auto text = manifest_for(plain);
    text.replace(text.find("\"size\": 7"), 9, "\"size\": 99999999999");
    rejects("oversized claim", with(plain, text));
    // A payload that expands a thousandfold is stopped by its listed size.
    auto bomb = plain;
    bomb[1].data = std::string(64U << 20U, '\0');
    auto small = plain;
    rejects("expanding payload", with(bomb, manifest_for(small)));

    // Cancelling removes the partial folder.
    ProgressSink cancelled;
    cancelled.phase("x", 1);
    cancelled.cancel();
    try {
        extract_package({package}, manifest, folder.path / "cancelled", cancelled);
        check(false, "cancelled extraction finished");
    } catch (const Cancelled &) {
    }
    check(!fs::exists(folder.path / "cancelled"), "cancelled extraction left files");
    return failures ? 1 : 0;
}

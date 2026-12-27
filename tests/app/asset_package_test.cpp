// Which asset packages a game accepts.
#include "mcr/app/asset_package.hpp"

#include "mcr/platform/files.hpp"
#include "mcr/platform/process.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace mcr::app;

namespace {

int failures = 0;
void check(bool ok, const char *what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

void write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

void package(const fs::path &folder, const std::string &version, int layout = 1,
             const std::string &name = "maps") {
    write(folder / "manifest.json",
          R"({"format": 1, "component": "assets", "name": ")" + name + R"(", "layout": )" +
              std::to_string(layout) + R"(, "title": "Maps", "version": ")" + version +
              R"(", "files": [{"path": "a/b.txt", "size": 5, "sha256": ""}]})");
    write(folder / "a" / "b.txt", "12345");
}

} // namespace

int main() {
    check(parse_asset_need("assets-new-maps-1") == AssetNeed{"new-maps", 1}, "a name with a hyphen");
    check(parse_asset_need("assets-a-12") == AssetNeed{"a", 12}, "two digits");
    for (const auto *wrong : {"", "assets", "assets-", "assets-1", "assets--1", "assets-maps",
                              "assets-maps-", "assets-maps-0", "assets-maps-x", "assets-Maps-1",
                              "assets-maps-99999999999", "classic-progress"})
        check(!parse_asset_need(wrong), wrong);
    check(asset_needs({"gamepad", "assets-maps-1", "classic-progress"}) ==
              std::vector<AssetNeed>{{"maps", 1}},
          "needs among features");
    const std::vector<std::string> mixed{"optional-assets-maps-hd-2", "assets-maps-1", "optional-",
                                         "optional-assets-maps", "optional-gamepad"};
    check(optional_asset_needs(mixed) == std::vector<AssetNeed>{{"maps-hd", 2}},
          "packages that only come when asked for");
    // Launchers that do not know the longer form must not download them.
    check(asset_needs(mixed) == std::vector<AssetNeed>{{"maps", 1}}, "and they are no needs");

    const auto root = fs::temp_directory_path() /
                      ("mcr-asset-package-" + std::to_string(mcr::platform::process_id()));
    fs::remove_all(root);
    const AssetNeed maps{"maps", 1};
    check(find_asset_packages(root, maps).empty(), "no folder");
    for (const auto *version : {"1.0.0", "1.9.0", "1.10.0", "1.11.0-beta.1"})
        package(root / "maps" / version, version);
    package(root / "maps" / "2.0.0", "2.0.0", 2);        // another layout
    package(root / "maps" / "3.0.0", "3.0.1");           // not what the folder says
    package(root / "maps" / "4.0.0", "4.0.0", 1, "cars"); // nor this
    package(root / "maps" / "newest", "newest");         // no version
    package(root / "maps" / "5.0.0", "5.0.0");
    write(root / "maps" / "5.0.0" / "a" / "b.txt", "123"); // cut short
    package(root / "maps" / "6.0.0", "6.0.0");
    write(root / "maps" / "6.0.0" / "manifest.json", "{");
    std::string found;
    for (const auto &one : find_asset_packages(root, maps)) found += one.version + ' ';
    check(found == "1.11.0-beta.1 1.10.0 1.9.0 1.0.0 ", found.c_str());

    // Beside a portable copy, or in the installation that owns the program.
    check(asset_directory(root / "game" / "1.0.0") == root / "game" / "1.0.0" / "assets", "portable");
    write(root / "installation.json", "{}");
    check(asset_directory(root / "game" / "1.0.0") == root / "assets", "installed");
    fs::remove_all(root);
    return failures;
}

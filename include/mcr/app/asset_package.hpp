#pragma once

// Asset packages: the project's own art and data, released apart from the
// programs. formats/ASSET-PACKAGES.md describes them.
//
//   <assets>/<name>/<version>/manifest.json   and the files that it lists

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// What a game reads: the package and its layout, a number that grows when an
// older game could no longer read the files. A game names its needs among the
// features of --build-info, as "assets-<name>-<layout>".
struct AssetNeed {
    std::string name;
    int layout{};
    bool operator==(const AssetNeed &) const = default;
};
[[nodiscard]] std::optional<AssetNeed> parse_asset_need(std::string_view feature);
[[nodiscard]] std::vector<AssetNeed> asset_needs(const std::vector<std::string> &features);
// The packages that a game reads but that nobody gets without asking, named
// "optional-assets-<name>-<layout>". Launchers before 0.4.0 ignore that form.
[[nodiscard]] std::vector<AssetNeed>
optional_asset_needs(const std::vector<std::string> &features);

struct AssetPackage {
    AssetNeed kind;
    std::string version; // SemVer
    std::filesystem::path directory;
};
// The packages in `assets` whose files are all there with the right size,
// newest first. Damage inside a file is for the launcher's Verify to find.
[[nodiscard]] std::vector<AssetPackage> find_asset_packages(const std::filesystem::path &assets,
                                                            const AssetNeed &need);

// Where a program finds its packages: in the installation that owns it, or
// beside a portable copy.
[[nodiscard]] std::filesystem::path asset_directory(const std::filesystem::path &executable_dir);

} // namespace mcr::app

#include "mcr/app/asset_package.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/app/installation.hpp"
#include "mcr/core/semver.hpp"
#include "mcr/platform/files.hpp"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <exception>
#include <system_error>

namespace mcr::app {
namespace fs = std::filesystem;
namespace {

constexpr std::size_t max_manifest_size = 1U << 20U;

bool complete(const fs::path &directory, const AssetNeed &need) {
    try {
        const auto text = platform::read_text(directory / "manifest.json", max_manifest_size);
        if (!text) return false;
        const auto json = nlohmann::json::parse(*text);
        if (json.at("format") != 1 || json.at("component") != "assets" ||
            json.at("name") != need.name || json.at("layout") != need.layout ||
            json.at("version") != platform::utf8(directory.filename()))
            return false;
        return std::ranges::all_of(json.at("files"), [&](const auto &file) {
            const auto path =
                directory / platform::from_utf8(file.at("path").template get<std::string>());
            std::error_code error;
            return fs::is_regular_file(path, error) &&
                   fs::file_size(path, error) == file.at("size").template get<std::uint64_t>();
        });
    } catch (const std::exception &) {
        return false;
    }
}

} // namespace

std::optional<AssetNeed> parse_asset_need(std::string_view feature) {
    constexpr std::string_view prefix = "assets-";
    const auto dash = feature.rfind('-');
    if (!valid_feature_key(feature) || !feature.starts_with(prefix) || dash <= prefix.size())
        return std::nullopt;
    AssetNeed need{std::string(feature.substr(prefix.size(), dash - prefix.size())), 0};
    const auto digits = feature.substr(dash + 1U);
    const auto *end = digits.data() + digits.size();
    const auto [stop, error] = std::from_chars(digits.data(), end, need.layout);
    if (error != std::errc{} || stop != end || need.layout < 1) return std::nullopt;
    return need;
}

std::vector<AssetNeed> asset_needs(const std::vector<std::string> &features) {
    std::vector<AssetNeed> needs;
    for (const auto &feature : features)
        if (auto need = parse_asset_need(feature)) needs.push_back(std::move(*need));
    return needs;
}

std::vector<AssetNeed> optional_asset_needs(const std::vector<std::string> &features) {
    std::vector<AssetNeed> needs;
    for (const std::string_view feature : features)
        if (feature.starts_with(optional_assets) && valid_feature_key(feature))
            if (auto need = parse_asset_need(feature.substr(optional_assets.size())))
                needs.push_back(std::move(*need));
    return needs;
}

std::vector<AssetPackage> find_asset_packages(const fs::path &assets, const AssetNeed &need) {
    std::vector<AssetPackage> found;
    std::error_code error;
    for (fs::directory_iterator it(assets / platform::from_utf8(need.name), error), end;
         !error && it != end; it.increment(error)) {
        const auto version = platform::utf8(it->path().filename());
        if (SemVer::parse(version) && complete(it->path(), need))
            found.push_back({need, version, it->path()});
    }
    std::ranges::sort(found, [](const auto &a, const auto &b) { return older(b.version, a.version); });
    return found;
}

fs::path asset_directory(const fs::path &executable_dir) {
    const auto installation = managed_installation(executable_dir);
    return installation ? installation->assets() : executable_dir / "assets";
}

} // namespace mcr::app

#pragma once

// Component packages: one zip per game or launcher version and target, or
// per version of an asset package, with a manifest.json that lists every
// file. formats/LAUNCHER-PACKAGES.md, formats/ASSET-PACKAGES.md

#include "mcr/app/asset_package.hpp"
#include "mcr/launcher/progress.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

// The installation record and its selections know the two programs only.
enum class Component : std::uint8_t { game, launcher, assets };
[[nodiscard]] std::string_view name(Component component) noexcept;
// One of the two programs.
[[nodiscard]] std::optional<Component> parse_component(std::string_view text) noexcept;

// LAN identity as the build itself reports it (--build-info).
struct LanIdentity {
    std::uint32_t rules{};
    std::uint32_t protocol{};
    std::string arithmetic; // depends on the processor, so never published
    bool operator==(const LanIdentity &) const = default;
};

struct PackageFile {
    std::string path; // relative, '/' separated
    std::uint64_t size{};
    std::string sha256;
    bool executable{};
    bool operator==(const PackageFile &) const = default;
};

struct Manifest {
    Component component{};
    std::string version;
    std::string revision;
    std::string target;
    std::string min_launcher; // oldest launcher that can manage it
    int profile_schema{1};    // newest save layout it can open
    LanIdentity lan;
    // Optional runtime capabilities. Missing in older packages, which means
    // the launcher can only promise the original Classic experience.
    std::vector<std::string> features;
    bool features_declared{};
    // Asset packages only. They hold no program and suit every target.
    app::AssetNeed asset;
    std::string title; // shown to the player
    std::vector<PackageFile> files;

    [[nodiscard]] std::uint64_t installed_size() const noexcept;
    [[nodiscard]] std::string program() const; // executable name for the target
    [[nodiscard]] std::string archive() const; // name of the zip
    bool operator==(const Manifest &) const = default;
};

inline constexpr std::uint64_t max_package_size = 512ULL << 20U;
inline constexpr std::uint64_t max_unpacked_size = 2048ULL << 20U;
inline constexpr std::size_t max_package_files = 4096;

// A relative name that stays inside its folder on both systems: no drive,
// root, "..", "." or empty part, backslash, control character, reserved
// Windows device name, or trailing dot or space.
[[nodiscard]] bool safe_path(std::string_view path);

[[nodiscard]] Manifest parse_manifest(std::string_view json);
[[nodiscard]] std::string format_manifest(const Manifest &manifest);

// Where a package lies: a file of its own, or a range of a setup program.
struct PackageSource {
    std::filesystem::path path;
    std::uint64_t offset{};
    std::uint64_t size{}; // 0: to the end of the file
};

// Read and check the manifest against the archive directory: exactly the
// listed files, no links, duplicates or names that differ only by case.
[[nodiscard]] Manifest read_package(const PackageSource &source);

// Extract into `directory`, which must not exist. Every file is checked
// against its size and SHA-256 and flushed. A failure removes only the
// directory created here.
void extract_package(const PackageSource &source, const Manifest &manifest,
                     const std::filesystem::path &directory, ProgressSink &progress);

// The stored files that are missing or differ, as relative paths.
[[nodiscard]] std::vector<std::string> damaged_files(const Manifest &manifest,
                                                     const std::filesystem::path &directory,
                                                     ProgressSink &progress);

// Producer side. Entries are sorted and carry no timestamps or owner, so the
// same inputs give the same bytes. Without a file list, everything in the
// folder is packed and only the program is executable.
void write_package(const std::filesystem::path &folder, Manifest manifest,
                   const std::filesystem::path &output);
// The files of a folder except for its manifest.json, with sizes and hashes.
[[nodiscard]] std::vector<PackageFile> list_files(const std::filesystem::path &folder);

} // namespace mcr::launcher

#pragma once

// First installation, verification and repair.

#include "mcr/launcher/installation.hpp"
#include "mcr/launcher/originals.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace mcr::launcher {

// A per-user, writable folder that needs no administrator rights.
[[nodiscard]] std::filesystem::path default_destination();

struct Destination {
    std::filesystem::path root; // where the installation will live
    bool existing{};            // it already holds one: resume or repair
    std::uint64_t free_space{};
};
// A folder with unrelated contents gets a "Mini Car Racing" folder inside.
// Throws LauncherError when the place cannot be used: inside the source,
// through a link, not writable, or too small for `needed` bytes.
[[nodiscard]] Destination plan_destination(const std::filesystem::path &chosen,
                                           const std::filesystem::path &source,
                                           std::uint64_t needed);
// Packages plus unpacked files plus both originals plus a reserve.
[[nodiscard]] std::uint64_t needed_space(const DataRules &rules,
                                         const std::vector<Manifest> &manifests,
                                         std::uint64_t package_bytes);

struct SetupRequest {
    Destination destination;
    // Empty when the installation already holds its own copy: a player who
    // gave the disc away can still run a newer setup program.
    std::optional<Originals> originals;
    std::vector<PackageSource> packages; // one game, one launcher, and asset packages
    std::filesystem::path user_dir;
};
// Safe to cancel and to repeat: finished steps are found and kept.
[[nodiscard]] Installation install(const DataRules &rules, const SetupRequest &request,
                                   const Probe &probe, ProgressSink &progress);

// MiniCarRacing[.exe] in the root: the stable program that shortcuts point
// to. Each launcher package carries one; this copies it out of the active
// launcher when it differs. Returns false when it is in use right now.
bool refresh_entry_point(const Installation &installation);
[[nodiscard]] bool entry_point_current(const Installation &installation);
[[nodiscard]] std::filesystem::path entry_point(const std::filesystem::path &root);

struct CheckReport {
    OriginalsState originals;
    bool entry_point{true};
    struct Damaged {
        Component component{};
        std::string version;
        std::vector<std::string> files;
        bool package_good{}; // can be repaired offline
        std::string asset;   // name of an asset package
        [[nodiscard]] std::string label() const;
    };
    std::vector<Damaged> versions;
    [[nodiscard]] bool good() const noexcept {
        return originals.good() && versions.empty() && entry_point;
    }
};
// Every byte of the active and previous versions, of the asset packages and
// of the originals.
[[nodiscard]] CheckReport verify(const DataRules &rules, const Installation &installation,
                                 ProgressSink &progress);

struct RepairResult {
    bool needs_originals{};              // ask for the disc again
    std::vector<std::string> unrepaired; // versions without a good package
    [[nodiscard]] bool complete() const noexcept { return !needs_originals && unrepaired.empty(); }
};
// Restore what verify() found from the retained packages. Saves, settings
// and unrelated files are never touched. `originals` supplies a new copy of
// the player's files when those are damaged.
RepairResult repair(const DataRules &rules, Installation &installation, const CheckReport &report,
                    const std::optional<Originals> &originals, const Probe &probe,
                    ProgressSink &progress);

// Folders that hold a portable package from before the launcher.
[[nodiscard]] bool portable_package(const std::filesystem::path &directory);

} // namespace mcr::launcher

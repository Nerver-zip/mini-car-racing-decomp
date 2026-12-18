#pragma once

// The player's two Asphalt Duell files: finding them on a disc or in a
// folder, and keeping a verified, independent copy.

#include "mcr/launcher/installation.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mcr::launcher {

// Which two files count as Asphalt Duell. Everything outside the tests uses
// canonical_rules(); the tests substitute small synthetic files.
struct DataRules {
    app::OriginalFile dat, executable;
    // Opens the stored files the way the game does and throws when a
    // resource is unusable.
    std::function<void(const app::InstallationPaths &, const std::filesystem::path &user_dir)>
        validate;
    [[nodiscard]] std::uint64_t size() const noexcept { return dat.size + executable.size; }
};
[[nodiscard]] const DataRules &canonical_rules();

struct Originals {
    std::filesystem::path dat;
    std::filesystem::path executable;
};

// Look in the chosen folder, in the folder of a chosen file, and in the
// `data` folder of an earlier portable package. Only names and sizes are
// checked here; the copy checks every byte. Throws LauncherError with
// missing_source or unsupported_data.
[[nodiscard]] Originals find_originals(const DataRules &rules, const std::filesystem::path &chosen);

// Mounted discs and the usual portable folders that hold both files.
[[nodiscard]] std::vector<std::filesystem::path> suggest_sources(const DataRules &rules);

// Copy both files into staging, verify the stored bytes against the
// canonical hashes, then move them into place. The source is only read.
void import_originals(const DataRules &rules, const Originals &source,
                      const Installation &installation, ProgressSink &progress);

enum class DataState : std::uint8_t { good, missing, damaged };
struct OriginalsState {
    DataState dat{}, executable{};
    [[nodiscard]] bool good() const noexcept {
        return dat == DataState::good && executable == DataState::good;
    }
};
// Names and sizes only, for every start.
[[nodiscard]] OriginalsState quick_check(const DataRules &rules,
                                         const app::InstallationPaths &paths);
// Every byte, for Verify.
[[nodiscard]] OriginalsState full_check(const DataRules &rules, const app::InstallationPaths &paths,
                                        ProgressSink &progress);

} // namespace mcr::launcher

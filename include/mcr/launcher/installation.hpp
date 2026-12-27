#pragma once

// One managed installation: its record, its versions and every change made
// to them. docs/LAUNCHER.md describes the layout and the recovery rules.

#include "mcr/app/installation.hpp"
#include "mcr/launcher/package.hpp"
#include "mcr/launcher/progress.hpp"
#include "mcr/platform/file_lock.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

// Empty if the launcher can manage this game. A downloaded game can
// outlive the trial of its required launcher.
[[nodiscard]] std::string launcher_requirement(std::string_view launcher, const std::string &game,
                                               const std::string &minimum);

enum class Health : std::uint8_t { untested, good, failed };

struct InstalledVersion {
    Component component{};
    std::string version;
    std::string revision;
    std::string target;
    std::uint64_t size{}; // of the retained package
    std::string sha256;
    std::uint64_t installed_size{};
    std::string min_launcher{"0.0.0"};
    int profile_schema{1};
    LanIdentity lan;
    std::vector<std::string> features;
    bool features_declared{};
    Health health{};
    std::string revoked; // reason from the feed, or empty
    bool operator==(const InstalledVersion &) const = default;
};

// Which version of a component runs, and what to return to.
struct Selection {
    std::string active;
    std::string previous;
    // Starts of a newly activated version that never reported ready. Empty
    // once it proved itself.
    std::optional<std::uint32_t> trial;
    bool operator==(const Selection &) const = default;
};

struct Record {
    std::string id;  // random, only names this installation locally
    bool complete{}; // false until the first install was validated
    Selection game, launcher;
    std::vector<InstalledVersion> versions;
    // A combined update continues with this game version after the launcher
    // restarted.
    std::string pending_game;

    [[nodiscard]] Selection &selection(Component component) noexcept {
        return component == Component::game ? game : launcher;
    }
    [[nodiscard]] const Selection &selection(Component component) const noexcept {
        return component == Component::game ? game : launcher;
    }
    [[nodiscard]] const InstalledVersion *find(Component component,
                                               std::string_view version) const noexcept;
    [[nodiscard]] InstalledVersion *find(Component component, std::string_view version) noexcept;
    bool operator==(const Record &) const = default;
};
[[nodiscard]] Record parse_record(std::string_view json);
[[nodiscard]] std::string format_record(const Record &record);

// Runs `program --build-info` and returns what it printed. Throws when it
// cannot start or fails. Tests replace it.
using Probe = std::function<std::string(const std::filesystem::path &program)>;
[[nodiscard]] std::string probe_program(const std::filesystem::path &program);

class Installation {
  public:
    // Read an existing record, falling back to its backup copy. Throws
    // LauncherError{damaged} when neither is readable.
    [[nodiscard]] static Installation open(const std::filesystem::path &root);
    // Start a record in a prepared root; nothing is written until save().
    [[nodiscard]] static Installation create(const std::filesystem::path &root);
    // Rebuild a lost record from the retained packages and version folders.
    [[nodiscard]] static Installation rebuild(const std::filesystem::path &root);
    [[nodiscard]] static bool present(const std::filesystem::path &root);

    [[nodiscard]] const app::InstallationPaths &paths() const noexcept { return paths_; }
    [[nodiscard]] const Record &record() const noexcept { return record_; }
    [[nodiscard]] Record &record() noexcept { return record_; }
    // Re-read after another process may have changed it.
    void reload();
    void save() const;

    [[nodiscard]] std::filesystem::path directory(Component component,
                                                  std::string_view version) const;
    [[nodiscard]] std::filesystem::path package_file(const InstalledVersion &version) const;
    [[nodiscard]] std::filesystem::path program(Component component) const; // of the active one

    // Only one launcher changes an installation at a time.
    // Throws LauncherError{busy}.
    [[nodiscard]] platform::FileLock lock_for_changes() const;
    // Held while the files or the selection of a running game could change.
    [[nodiscard]] std::optional<platform::FileLock> try_lock_game() const;
    [[nodiscard]] bool game_running() const;

    // A fresh folder in staging. Everything in staging may be deleted.
    [[nodiscard]] std::filesystem::path new_work_folder() const;
    void clear_staging() const noexcept;

    // Copy a verified package into the installation, unpack it beside its
    // destination, run it once and record it. The selection is unchanged.
    void add(const PackageSource &source, const Probe &probe, ProgressSink &progress);

    // Select an installed version. A newly selected one starts on trial.
    // Throws LauncherError{busy} while a game runs.
    void activate(Component component, std::string version);
    // The version started and reported ready.
    void confirm(Component component);
    // Count a start of a version on trial.
    void begin_trial(Component component);
    // The player cancelled that start, which says nothing about the version.
    void forget_trial_start(Component component);
    // Return to the previous version. False when there is none.
    bool revert(Component component, bool failed);
    // Remove versions that are neither active, previous nor `keep` newest,
    // and asset packages that no remaining game reads.
    void prune(std::size_t keep);
    void remove(Component component, std::string version);

    // Asset packages have no entry in the record: a package is installed
    // when its folder is there. A launcher that knows nothing of them can
    // then neither forget nor damage one.
    // The manifests found, also of packages with damaged files.
    [[nodiscard]] std::vector<Manifest> assets() const;
    [[nodiscard]] std::filesystem::path asset_folder(const Manifest &manifest) const;
    // Unpack a verified package. It takes the place of every other version
    // with the same layout. Throws LauncherError{busy} if that is in use.
    void add_assets(const PackageSource &source, ProgressSink &progress);
    // Removes every version of a package that the player no longer wants.
    // Throws LauncherError{busy} while a game runs.
    void remove_assets(const app::AssetNeed &unwanted);

  private:
    explicit Installation(app::InstallationPaths paths) : paths_(std::move(paths)) {}
    void remove_assets(const Manifest &manifest) const;
    app::InstallationPaths paths_;
    Record record_;
};

// Delete exactly the files named by the manifest, then emptied folders.
// Files the player put there stay.
void remove_version_folder(const std::filesystem::path &directory);

} // namespace mcr::launcher

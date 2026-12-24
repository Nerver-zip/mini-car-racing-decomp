#include "mcr/launcher/setup.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/core/semver.hpp"
#include "mcr/launcher/profiles.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <utility>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

using Kind = LauncherError::Kind;
constexpr const char *folder_name = "Mini Car Racing";

[[noreturn]] void bad_place(const std::string &message, const std::string &detail = {}) {
    throw LauncherError(Kind::destination, message, detail);
}

fs::path nearest_existing(fs::path path) {
    std::error_code error;
    while (!path.empty() && !fs::exists(path, error)) {
        const auto parent = path.parent_path();
        if (parent == path)
            break;
        path = parent;
    }
    return path;
}

bool inside(const fs::path &path, const fs::path &directory) {
    const auto relative = path.lexically_relative(directory);
    return !relative.empty() && *relative.begin() != "..";
}

bool empty_folder(const fs::path &path) {
    std::error_code error;
    return fs::is_empty(path, error) && !error;
}

// `directory` is the nearest place that exists on the way to `root`.
void check_writable(const fs::path &directory, const fs::path &root) {
    const auto probe = directory / (".mini-car-racing-" + std::to_string(platform::process_id()));
    try {
        platform::write_durable(probe, std::string_view("test"));
    } catch (const platform::FileError &error) {
        // Above a missing folder, such as the mount point of an absent drive.
        std::error_code ignored;
        if (!fs::exists(directory, ignored) ||
            (directory != root && directory != root.parent_path()))
            bad_place("That place does not exist. If it is on a removable drive, connect it, or "
                      "choose another folder.",
                      error.what());
        bad_place("This folder cannot be written to. Choose a folder in your own user area.",
                  error.what());
    }
    std::error_code error;
    fs::remove(probe, error);
}

} // namespace

fs::path default_destination() {
#ifdef _WIN32
    if (const wchar_t *local = _wgetenv(L"LOCALAPPDATA"); local && *local)
        return fs::path(local) / "Programs" / folder_name;
    if (const wchar_t *home = _wgetenv(L"USERPROFILE"); home && *home)
        return fs::path(home) / folder_name;
#else
    if (const char *home = std::getenv("HOME"); home && *home)
        return fs::path(home) / "Games" / folder_name;
#endif
    return fs::current_path() / folder_name;
}

std::uint64_t needed_space(const DataRules &rules, const std::vector<Manifest> &manifests,
                           std::uint64_t package_bytes) {
    std::uint64_t total = rules.size() + 2 * package_bytes + (128U << 20U);
    for (const auto &manifest : manifests)
        total += manifest.installed_size();
    return total;
}

Destination plan_destination(const fs::path &chosen, const fs::path &source, std::uint64_t needed) {
    std::error_code error;
    if (!chosen.is_absolute())
        bad_place("Choose a full path, such as a folder in your home.");
    auto root = chosen.lexically_normal();
    if (!root.has_filename())
        root = root.parent_path(); // a trailing separator
    if (root == root.root_path())
        root /= folder_name;

    if (fs::exists(fs::symlink_status(root, error)) && !fs::is_directory(root, error))
        bad_place("That is a file. Choose a folder.");
    // Our own record marks an installation; any other contents are the
    // player's and get a folder of ours beside them.
    if (fs::exists(root, error) && !Installation::present(root) && !empty_folder(root) &&
        !fs::exists(root / "staging" / "setup", error))
        root /= folder_name;
    if (fs::is_symlink(fs::symlink_status(root, error)))
        bad_place("That folder is a link to another place. Choose the real folder.");
    Destination result;
    result.existing = Installation::present(root);
    if (fs::exists(root, error) && !result.existing && !empty_folder(root) &&
        !fs::exists(root / "staging" / "setup", error))
        bad_place("\"" + std::string(folder_name) +
                  "\" already exists there with other files in it. Choose another folder.");

    // Compare real locations: a link or a different spelling must not put
    // the copy inside the source, or the source inside the installation.
    const auto existing = nearest_existing(root);
    const auto real = fs::weakly_canonical(root, error);
    if (!source.empty()) {
        std::error_code source_error;
        const auto real_source = fs::weakly_canonical(source, source_error);
        if (!source_error && !error &&
            (real == real_source || inside(real, real_source) || inside(real_source, real)))
            bad_place("Choose a folder outside the one that holds your original files, so that "
                      "you can remove those later.");
    }
    check_writable(existing, root);
    result.root = root;
    result.free_space = platform::free_space(existing);
    if (result.free_space < needed)
        throw LauncherError(Kind::no_space,
                            "There is not enough free space here. About " +
                                std::to_string((needed >> 20U) + 1) + " MB are needed.",
                            std::to_string(result.free_space));
    return result;
}

Installation install(const DataRules &rules, const SetupRequest &request, const Probe &probe,
                     ProgressSink &progress) {
    const auto &root = request.destination.root;
    const app::InstallationPaths paths{root};
    progress.phase("Preparing the folder");
    fs::create_directories(paths.staging());
    fs::create_directories(paths.install_lock().parent_path());
    // Until the record exists, this marks the folder as ours to resume.
    platform::write_durable(paths.staging() / "setup", std::string_view("1\n"));
    auto installation = [&] {
        if (!Installation::present(root))
            return Installation::create(root);
        try {
            return Installation::open(root);
        } catch (const LauncherError &) {
            return Installation::create(root);
        }
    }();
    const auto lock = installation.lock_for_changes();
    if (Installation::present(root)) {
        try {
            installation.reload();
        } catch (const LauncherError &) {
        }
    }
    installation.clear_staging();

    // The cheap check first: a wrong disc is reported before any unpacking.
    std::vector<Manifest> manifests;
    for (const auto &package : request.packages)
        manifests.push_back(read_package(package));
    // Check the intended pair before importing data or installing either
    // package. A bundle need not list the launcher first.
    const auto &current = installation.record();
    const auto working_launcher = current.launcher.trial && !current.launcher.previous.empty()
                                      ? current.launcher.previous
                                      : current.launcher.active;
    auto next_launcher = current.launcher.active;
    const Manifest *new_game = nullptr;
    for (const auto &manifest : manifests) {
        if (manifest.component == Component::launcher && older(next_launcher, manifest.version))
            next_launcher = manifest.version;
        if (manifest.component == Component::game && older(current.game.active, manifest.version))
            new_game = &manifest;
    }
    if (new_game) {
        if (auto problem =
                launcher_requirement(next_launcher, new_game->version, new_game->min_launcher);
            !problem.empty())
            throw LauncherError(Kind::other, problem);
    }
    if (!full_check(rules, paths, progress).good()) {
        if (!request.originals)
            throw LauncherError(Kind::missing_source,
                                "The installed copy of your Asphalt Duell files is damaged. Insert "
                                "the disc, or show where the files are.");
        import_originals(rules, *request.originals, installation, progress);
    }

    for (std::size_t i = 0; i < request.packages.size(); ++i) {
        const auto &manifest = manifests[i];
        if (manifest.component == Component::assets) {
            if (!damaged_files(manifest, installation.asset_folder(manifest), progress).empty() ||
                !fs::exists(paths.packages() / manifest.archive()))
                installation.add_assets(request.packages[i], progress);
            continue;
        }
        const auto *existing = installation.record().find(manifest.component, manifest.version);
        const auto directory = installation.directory(manifest.component, manifest.version);
        if (existing && existing->revision == manifest.revision &&
            damaged_files(manifest, directory, progress).empty() &&
            fs::exists(installation.package_file(*existing)))
            continue;
        installation.add(request.packages[i], probe, progress);
        installation.save();
    }
    progress.phase("Checking the finished installation", 0, false);
    rules.validate(paths, request.user_dir);

    auto &record = installation.record();
    if (new_game && record.complete && !record.game.active.empty()) {
        // Save the intended pair with the first activation, in either bundle
        // order. A direct upgrade also supersedes any earlier pending switch.
        record.pending_game =
            older(working_launcher, new_game->min_launcher) ? new_game->version : "";
    }
    for (const auto &manifest : manifests) {
        if (manifest.component == Component::assets)
            continue;
        auto &selection = record.selection(manifest.component);
        // Installing over a newer copy repairs it and never goes back.
        if (selection.active.empty() || older(selection.active, manifest.version)) {
            if (record.complete && !selection.active.empty()) {
                if (manifest.component == Component::game) {
                    // Leave the previous game usable if the launcher fails
                    // its trial. The confirmed launcher backs up both saves
                    // and finishes the switch as it would for an online update.
                    if (record.pending_game == manifest.version)
                        continue;
                    back_up_profiles(app::game_profile(request.user_dir, app::Experience::classic),
                                     app::game_profile(request.user_dir, app::Experience::enhanced),
                                     selection.active);
                }
                installation.activate(manifest.component, manifest.version);
            } else {
                selection = {manifest.version, {}, 0U};
            }
        }
    }
    if (!refresh_entry_point(installation) && !fs::exists(entry_point(root)))
        throw LauncherError(Kind::permission,
                            "The program could not be placed in the chosen folder.",
                            platform::utf8(entry_point(root)));
    record.complete = true;
    installation.save();
    std::error_code error;
    fs::remove(paths.staging() / "setup", error);
    return installation;
}

fs::path entry_point(const fs::path &root) {
#ifdef _WIN32
    return root / "MiniCarRacing.exe";
#else
    return root / "MiniCarRacing";
#endif
}

static std::optional<std::string> hash_if_present(const fs::path &path) {
    std::error_code error;
    if (!fs::is_regular_file(path, error))
        return std::nullopt;
    return platform::hash_file(path);
}

bool entry_point_current(const Installation &installation) {
    const auto &root = installation.paths().root;
    const auto ours = entry_point(
        installation.directory(Component::launcher, installation.record().launcher.active));
    const auto hash = hash_if_present(ours);
    if (!hash)
        return true; // this launcher has none to offer
    const auto installed = entry_point(root);
    bool good = hash_if_present(installed) == hash;
#ifndef _WIN32
    std::error_code error;
    good = good &&
           (fs::status(installed, error).permissions() & fs::perms::owner_exec) != fs::perms::none;
#endif
    return good;
}

bool refresh_entry_point(const Installation &installation) {
    if (entry_point_current(installation))
        return true;
    const auto &root = installation.paths().root;
    const auto source = entry_point(
        installation.directory(Component::launcher, installation.record().launcher.active));
    const auto target = entry_point(root);
    const auto work = installation.new_work_folder();
    bool done = false;
    std::error_code error;
    try {
        const auto copy = work / target.filename();
        (void)platform::store_copy(source, copy, nullptr);
#ifndef _WIN32
        fs::permissions(copy, static_cast<fs::perms>(0755));
#endif
        // One step: there is never a moment without an entry point.
        platform::rename_durable(copy, target);
        done = true;
    } catch (const platform::FileError &) {
        // Windows keeps a running program locked; the next start tries again.
    }
    fs::remove_all(work, error);
    return done;
}

std::string CheckReport::Damaged::label() const {
    return (component == Component::assets ? asset : std::string(name(component))) + ' ' + version;
}

CheckReport verify(const DataRules &rules, const Installation &installation,
                   ProgressSink &progress) {
    CheckReport report;
    const auto &record = installation.record();
    for (const auto component : {Component::launcher, Component::game}) {
        const auto &selection = record.selection(component);
        for (const auto &wanted : {selection.active, selection.previous}) {
            if (wanted.empty())
                continue;
            const auto *version = record.find(component, wanted);
            if (!version) {
                report.versions.push_back({component, wanted, {}, false, {}});
                continue;
            }
            progress.phase("Checking " + std::string(name(component)) + ' ' + wanted,
                           version->installed_size);
            const auto package = installation.package_file(*version);
            std::error_code error;
            const bool package_good = fs::is_regular_file(package, error) &&
                                      fs::file_size(package, error) == version->size &&
                                      platform::hash_file(package) == version->sha256;
            // The list of files comes from the verified package when there is
            // one; the unpacked copy of the list may itself be damaged.
            std::vector<std::string> damaged;
            try {
                const auto directory = installation.directory(component, wanted);
                const auto manifest =
                    package_good
                        ? read_package({package})
                        : parse_manifest(platform::read_text(directory / "manifest.json", 4U << 20U)
                                             .value_or(""));
                damaged = damaged_files(manifest, directory, progress);
            } catch (const Cancelled &) {
                throw;
            } catch (const std::exception &) {
                damaged.emplace_back("manifest.json");
            }
            if (!damaged.empty() || !package_good)
                report.versions.push_back(
                    {component, wanted, std::move(damaged), package_good, {}});
        }
    }
    // An asset package can be repaired from its retained zip even when the
    // folder is gone, and checked without the zip.
    std::map<std::string, std::pair<Manifest, bool>> assets;
    for (const auto &manifest : installation.assets())
        assets.insert_or_assign(manifest.archive(), std::pair(manifest, false));
    std::error_code error;
    for (fs::directory_iterator it(installation.paths().packages(), error), end;
         !error && it != end; it.increment(error)) {
        const auto file = platform::utf8(it->path().filename());
        if (!file.starts_with("assets-") || !file.ends_with(".zip"))
            continue;
        try {
            auto manifest = read_package({it->path()});
            if (manifest.component == Component::assets && manifest.archive() == file)
                assets.insert_or_assign(file, std::pair(std::move(manifest), true));
        } catch (const LauncherError &) {
            // A damaged zip cannot repair anything.
        }
    }
    for (const auto &[file, entry] : assets) {
        const auto &[manifest, package_good] = entry;
        progress.phase("Checking " + manifest.title, manifest.installed_size());
        auto damaged = damaged_files(manifest, installation.asset_folder(manifest), progress);
        if (!damaged.empty() || !package_good)
            report.versions.push_back({Component::assets, manifest.version, std::move(damaged),
                                       package_good, manifest.asset.name});
    }
    report.entry_point = entry_point_current(installation);
    report.originals = full_check(rules, installation.paths(), progress);
    return report;
}

RepairResult repair(const DataRules &rules, Installation &installation, const CheckReport &report,
                    const std::optional<Originals> &originals, const Probe &probe,
                    ProgressSink &progress) {
    RepairResult result;
    for (const auto &damaged : report.versions) {
        if (damaged.component == Component::assets) {
            try {
                if (damaged.package_good) {
                    Manifest manifest;
                    manifest.component = Component::assets;
                    manifest.asset.name = damaged.asset;
                    manifest.version = damaged.version;
                    installation.add_assets({installation.paths().packages() / manifest.archive()},
                                            progress);
                    continue;
                }
            } catch (const LauncherError &error) {
                if (error.kind != Kind::untrusted)
                    throw;
            }
            result.unrepaired.push_back(damaged.label());
            continue;
        }
        const auto *version = installation.record().find(damaged.component, damaged.version);
        if (!version || !damaged.package_good) {
            result.unrepaired.push_back(damaged.label());
            continue;
        }
        installation.add({installation.package_file(*version)}, probe, progress);
        installation.save();
    }
    if (!report.entry_point)
        (void)refresh_entry_point(installation);
    if (!report.originals.good()) {
        if (originals)
            import_originals(rules, *originals, installation, progress);
        else
            result.needs_originals = true;
    }
    return result;
}

bool portable_package(const fs::path &directory) {
    std::error_code error;
    return !Installation::present(directory) &&
           (fs::is_regular_file(directory / "mini-car-racing", error) ||
            fs::is_regular_file(directory / "mini-car-racing.exe", error)) &&
           fs::is_directory(directory / "data", error);
}

} // namespace mcr::launcher

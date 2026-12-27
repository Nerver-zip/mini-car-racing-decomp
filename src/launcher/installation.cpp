#include "mcr/launcher/installation.hpp"

#include "json.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/core/sha256.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/platform/process.hpp"

#include <algorithm>
#include <chrono>
#include <random>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

using Kind = LauncherError::Kind;
constexpr std::size_t max_record_size = 4U << 20U;

std::string_view name(Health health) noexcept {
    return health == Health::good ? "good" : health == Health::failed ? "failed" : "untested";
}

Json selection_json(const Selection &selection) {
    Json json{{"active", selection.active}, {"previous", selection.previous}};
    if (selection.trial)
        json["trial"] = *selection.trial;
    return json;
}

Selection parse_selection(const Json &json) {
    Selection result{field<std::string>(json, "active"), field<std::string>(json, "previous"), {}};
    if (json.contains("trial"))
        result.trial = field<std::uint32_t>(json, "trial");
    for (const auto &version : {result.active, result.previous})
        if (!version.empty() && !SemVer::parse(version))
            throw std::runtime_error("the record names an invalid version");
    return result;
}

std::string package_name(const InstalledVersion &version) {
    return std::string(name(version.component)) + '-' + version.version + '-' + version.target +
           ".zip";
}

std::string random_name() {
    std::random_device device;
    std::string text;
    for (int i = 0; i < 4; ++i) {
        const std::uint32_t value = device();
        text += to_hex(std::as_bytes(std::span(&value, 1)));
    }
    return text;
}

} // namespace

std::string launcher_requirement(std::string_view launcher, const std::string &game,
                                 const std::string &minimum) {
    if (!older(launcher, minimum))
        return {};
    return "Version " + game + " needs launcher " + minimum + " or later.";
}

const InstalledVersion *Record::find(Component component, std::string_view version) const noexcept {
    const auto at = std::ranges::find_if(versions, [&](const InstalledVersion &v) {
        return v.component == component && v.version == version;
    });
    return at == versions.end() ? nullptr : &*at;
}

InstalledVersion *Record::find(Component component, std::string_view version) noexcept {
    return const_cast<InstalledVersion *>(std::as_const(*this).find(component, version));
}

Record parse_record(std::string_view text) {
    const auto json = parse_json(text);
    if (field<std::uint32_t>(json, "schema") != 1)
        throw std::runtime_error("the record was written by a newer launcher");
    Record record;
    record.id = field<std::string>(json, "id");
    record.complete = field<bool>(json, "complete");
    record.game = parse_selection(field<Json>(json, "game"));
    record.launcher = parse_selection(field<Json>(json, "launcher"));
    record.pending_game = field_or<std::string>(json, "pending_game", "");
    if (!record.pending_game.empty() && !SemVer::parse(record.pending_game))
        throw std::runtime_error("invalid pending version");
    for (const auto &entry : field<Json>(json, "versions")) {
        InstalledVersion version;
        const auto component = parse_component(field<std::string>(entry, "component"));
        version.version = field<std::string>(entry, "version");
        version.target = field<std::string>(entry, "target");
        // Both become file names below.
        if (!component || !SemVer::parse(version.version) || !safe_path(version.target) ||
            version.target.find('/') != std::string::npos)
            throw std::runtime_error("invalid version entry");
        version.component = *component;
        version.revision = field_or<std::string>(entry, "revision", "");
        version.size = field<std::uint64_t>(entry, "size");
        version.sha256 = field<std::string>(entry, "sha256");
        version.installed_size = field<std::uint64_t>(entry, "installed_size");
        version.min_launcher = field_or<std::string>(entry, "min_launcher", "0.0.0");
        if (!SemVer::parse(version.min_launcher))
            throw std::runtime_error("invalid minimum launcher version");
        version.profile_schema =
            static_cast<int>(field_or<std::uint32_t>(entry, "profile_schema", 1));
        version.lan = {field_or<std::uint32_t>(entry, "lan_rules", 0),
                       field_or<std::uint32_t>(entry, "lan_protocol", 0),
                       field_or<std::string>(entry, "lan_arithmetic", "")};
        version.features_declared = entry.contains("features");
        version.features = feature_keys(entry);
        const auto health = field_or<std::string>(entry, "health", "untested");
        version.health = health == "good"     ? Health::good
                         : health == "failed" ? Health::failed
                                              : Health::untested;
        version.revoked = field_or<std::string>(entry, "revoked", "");
        record.versions.push_back(std::move(version));
    }
    return record;
}

std::string format_record(const Record &record) {
    Json versions = Json::array();
    for (const auto &v : record.versions) {
        Json entry{{"component", name(v.component)},
                   {"version", v.version},
                   {"revision", v.revision},
                   {"target", v.target},
                   {"size", v.size},
                   {"sha256", v.sha256},
                   {"installed_size", v.installed_size},
                   {"min_launcher", v.min_launcher},
                   {"health", name(v.health)}};
        if (v.component == Component::game) {
            entry["profile_schema"] = v.profile_schema;
            entry["lan_rules"] = v.lan.rules;
            entry["lan_protocol"] = v.lan.protocol;
            entry["lan_arithmetic"] = v.lan.arithmetic;
            if (v.features_declared || !v.features.empty())
                entry["features"] = v.features;
        }
        if (!v.revoked.empty())
            entry["revoked"] = v.revoked;
        versions.push_back(std::move(entry));
    }
    Json json{{"schema", 1},
              {"id", record.id},
              {"complete", record.complete},
              {"game", selection_json(record.game)},
              {"launcher", selection_json(record.launcher)},
              {"versions", std::move(versions)}};
    if (!record.pending_game.empty())
        json["pending_game"] = record.pending_game;
    return json.dump(2) + '\n';
}

std::string probe_program(const fs::path &program) {
    const auto output = program.parent_path().parent_path() /
                        ("probe-" + std::to_string(platform::process_id()) + ".txt");
    std::error_code ignored;
    struct Cleanup {
        const fs::path &path;
        ~Cleanup() {
            std::error_code error;
            fs::remove(path, error);
        }
    } cleanup{output};
    const auto unusable = [&](const std::string &why) {
        return LauncherError(Kind::health, "This version does not run on this computer.", why);
    };
    try {
        auto process =
            platform::Process::start({program, {"--build-info"}, program.parent_path(), output});
        const auto code = process.wait_for(std::chrono::seconds(20));
        if (!code)
            process.stop();
        const auto text = platform::read_text(output, 64U * 1024U).value_or("");
        if (!code)
            throw unusable("--build-info did not finish");
        if (*code != 0)
            throw unusable("--build-info ended with code " + std::to_string(*code) + ": " + text);
        return text;
    } catch (const platform::FileError &error) {
        throw unusable(error.what());
    }
}

bool Installation::present(const fs::path &root) {
    std::error_code error;
    const app::InstallationPaths paths{root};
    auto backup = paths.record();
    backup += ".bak";
    return fs::is_regular_file(paths.record(), error) || fs::is_regular_file(backup, error);
}

void Installation::reload() {
    auto backup = paths_.record();
    backup += ".bak";
    std::string problem = "no record";
    for (const auto &path : {paths_.record(), backup}) {
        const auto text = platform::read_text(path, max_record_size);
        if (!text)
            continue;
        try {
            record_ = parse_record(*text);
            return;
        } catch (const std::exception &error) {
            problem = platform::utf8(path) + ": " + error.what();
        }
    }
    throw LauncherError(Kind::damaged, "The installation record is damaged. Repair can rebuild it.",
                        problem);
}

Installation Installation::open(const fs::path &root) {
    Installation result(app::InstallationPaths{root});
    result.reload();
    return result;
}

Installation Installation::create(const fs::path &root) {
    Installation result(app::InstallationPaths{root});
    result.record_.id = random_name();
    return result;
}

Installation Installation::rebuild(const fs::path &root) {
    auto result = create(root);
    std::error_code error;
    for (fs::directory_iterator it(result.paths_.packages(), error), end; !error && it != end;
         it.increment(error)) {
        if (it->path().extension() != ".zip" || !it->is_regular_file())
            continue;
        try {
            const auto manifest = read_package({it->path()});
            if (manifest.component == Component::assets)
                continue; // not part of the record
            InstalledVersion version{
                manifest.component,        manifest.version,
                manifest.revision,         manifest.target,
                fs::file_size(it->path()), platform::hash_file(it->path()).value(),
                manifest.installed_size(), manifest.min_launcher,
                manifest.profile_schema,   manifest.lan,
                manifest.features,         manifest.features_declared,
                Health::untested,          {}};
            if (it->path().filename() != package_name(version))
                continue;
            result.record_.versions.push_back(std::move(version));
        } catch (const std::exception &) {
            // A damaged package cannot describe a version.
        }
    }
    for (const auto component : {Component::game, Component::launcher}) {
        std::vector<std::string> found;
        for (const auto &version : result.record_.versions)
            if (version.component == component)
                found.push_back(version.version);
        std::ranges::sort(found, [](const auto &a, const auto &b) { return older(b, a); });
        if (found.empty())
            throw LauncherError(Kind::damaged,
                                "The installation is too damaged to repair on its own. Start the "
                                "setup program again and choose this folder.",
                                "no usable package");
        auto &selection = result.record_.selection(component);
        selection.active = found[0];
        if (found.size() > 1)
            selection.previous = found[1];
    }
    result.record_.complete = true;
    return result;
}

void Installation::save() const {
    const auto text = format_record(record_);
    (void)parse_record(text);
    // The previous record survives a failure between the two writes, and a
    // later corruption of either file.
    platform::write_durable(paths_.record(), std::string_view(text));
    auto backup = paths_.record();
    backup += ".bak";
    platform::write_durable(backup, std::string_view(text));
}

fs::path Installation::directory(Component component, std::string_view version) const {
    return (component == Component::game ? paths_.games() : paths_.launchers()) /
           platform::from_utf8(version);
}

fs::path Installation::package_file(const InstalledVersion &version) const {
    return paths_.packages() / package_name(version);
}

fs::path Installation::program(Component component) const {
    const auto &active = record_.selection(component).active;
    const auto *version = record_.find(component, active);
    if (!version)
        throw LauncherError(Kind::damaged, "No playable version is installed. Choose Repair.",
                            "active version is not recorded");
    Manifest manifest;
    manifest.component = component;
    manifest.target = version->target;
    return directory(component, active) / manifest.program();
}

platform::FileLock Installation::lock_for_changes() const {
    auto lock =
        platform::FileLock::try_lock(paths_.install_lock(), platform::FileLock::Mode::exclusive);
    if (!lock)
        throw LauncherError(Kind::busy, "Another Mini Car Racing window is already changing this "
                                        "installation. Wait for it to finish.");
    return std::move(*lock);
}

std::optional<platform::FileLock> Installation::try_lock_game() const {
    return platform::FileLock::try_lock(paths_.game_lock(), platform::FileLock::Mode::exclusive);
}

bool Installation::game_running() const {
    try {
        return !try_lock_game();
    } catch (const platform::FileError &) {
        return false; // a read-only installation is never changed
    }
}

fs::path Installation::new_work_folder() const {
    const auto path = paths_.staging() / ("work-" + random_name().substr(0, 16));
    fs::create_directories(path);
    return path;
}

void Installation::clear_staging() const noexcept {
    // remove_all deletes links themselves and never follows them.
    std::error_code error;
    std::vector<fs::path> found;
    if (fs::is_symlink(fs::symlink_status(paths_.staging(), error)))
        return;
    for (fs::directory_iterator it(paths_.staging(), error), end; !error && it != end;
         it.increment(error))
        if (it->path().filename().string().starts_with("work-"))
            found.push_back(it->path());
    for (const auto &path : found)
        fs::remove_all(path, error);
}

namespace {

struct Cleanup {
    const fs::path &path;
    ~Cleanup() {
        std::error_code error;
        fs::remove_all(path, error);
    }
};

// The exact package is retained: repairs work offline from it.
void copy_package(const PackageSource &source, const fs::path &to) {
    std::error_code error;
    const auto size = fs::file_size(source.path, error);
    platform::write_durable(
        to, platform::read_range(source.path, source.offset,
                                 source.size ? source.size : size - source.offset));
}

// Put unpacked files in their place, which may hold damaged ones.
void place(const Manifest &manifest, const fs::path &unpacked, const fs::path &target) {
    std::error_code error;
    if (fs::exists(fs::symlink_status(target, error)))
        remove_version_folder(target);
    fs::create_directories(target.parent_path());
    if (fs::exists(target, error)) {
        // Something else is in there: move our files in one by one.
        for (const auto &file : manifest.files) {
            const auto to = target / platform::from_utf8(file.path);
            fs::create_directories(to.parent_path());
            platform::rename_durable(unpacked / platform::from_utf8(file.path), to);
        }
        platform::rename_durable(unpacked / "manifest.json", target / "manifest.json");
    } else {
        platform::rename_durable(unpacked, target);
    }
    platform::sync_directory(target.parent_path());
}

} // namespace

void Installation::add(const PackageSource &source, const Probe &probe, ProgressSink &progress) {
    progress.phase("Checking the package");
    const auto manifest = read_package(source);
    if (manifest.component == Component::assets)
        throw LauncherError(Kind::other, "This package holds no program.", manifest.archive());
    const auto work = new_work_folder();
    const Cleanup cleanup{work};
    const auto package = work / "package.zip";
    copy_package(source, package);
    InstalledVersion version{manifest.component,        manifest.version,
                             manifest.revision,         manifest.target,
                             fs::file_size(package),    platform::hash_file(package).value(),
                             manifest.installed_size(), manifest.min_launcher,
                             manifest.profile_schema,   manifest.lan,
                             manifest.features,         manifest.features_declared,
                             Health::untested,          {}};

    const std::string label = manifest.component == Component::game ? "game " : "launcher ";
    progress.phase("Unpacking " + label + manifest.version, manifest.installed_size());
    const auto unpacked = work / "files";
    extract_package({package}, manifest, unpacked, progress);

    progress.phase("Checking that " + label + manifest.version + " runs here", 0, false);
    try {
        const auto json = parse_json(probe(unpacked / manifest.program()));
        if (field<std::string>(json, "component") != name(manifest.component) ||
            field<std::string>(json, "version") != manifest.version ||
            field<std::string>(json, "target") != manifest.target)
            throw std::runtime_error("the program reports another version");
        const bool probe_declares_features = json.contains("features");
        if (manifest.features_declared != probe_declares_features ||
            (manifest.features_declared && manifest.features != feature_keys(json)))
            throw std::runtime_error("the package and program report different features");
        if (manifest.component == Component::game) {
            const auto lan = field<Json>(json, "lan");
            version.lan = {field<std::uint32_t>(lan, "rules"),
                           field<std::uint32_t>(lan, "protocol"),
                           field<std::string>(lan, "arithmetic")};
        }
    } catch (const LauncherError &) {
        throw;
    } catch (const std::exception &error) {
        throw LauncherError(Kind::health, "This version does not run on this computer.",
                            error.what());
    }

    progress.phase("Installing " + label + manifest.version, 0, false);
    const auto target = directory(version.component, version.version);
    std::optional<platform::FileLock> idle;
    std::error_code error;
    if (fs::exists(fs::symlink_status(target, error))) {
        // Replace damaged files of the same version, only between races.
        idle = try_lock_game();
        if (!idle)
            throw LauncherError(Kind::busy, "Close the game before repairing it.");
    }
    place(manifest, unpacked, target);
    fs::create_directories(paths_.packages());
    platform::rename_durable(package, package_file(version));

    if (auto *existing = record_.find(version.component, version.version)) {
        // A repaired version keeps its history.
        version.health = existing->sha256 == version.sha256 ? existing->health : Health::untested;
        version.revoked = existing->revoked;
        *existing = version;
    } else {
        record_.versions.push_back(version);
    }
}

void Installation::activate(Component component, std::string version) {
    if (!record_.find(component, version))
        throw LauncherError(Kind::other, "That version is not installed.", version);
    auto &selection = record_.selection(component);
    if (selection.active == version)
        return;
    std::optional<platform::FileLock> idle;
    if (component == Component::game) {
        idle = try_lock_game();
        if (!idle)
            throw LauncherError(Kind::busy, "The game is running. The change waits until it ends.");
    }
    // Only a version that worked is worth returning to.
    const auto *current = record_.find(component, selection.active);
    if (current && current->health != Health::failed)
        selection.previous = selection.active;
    selection.active = version;
    selection.trial = 0U;
    save();
}

void Installation::confirm(Component component) {
    auto &selection = record_.selection(component);
    auto *version = record_.find(component, selection.active);
    if (!version || (!selection.trial && version->health == Health::good))
        return;
    version->health = Health::good;
    selection.trial.reset();
    save();
}

void Installation::begin_trial(Component component) {
    auto &selection = record_.selection(component);
    if (!selection.trial)
        return;
    ++*selection.trial;
    save();
}

void Installation::forget_trial_start(Component component) {
    auto &selection = record_.selection(component);
    if (!selection.trial || *selection.trial == 0)
        return;
    --*selection.trial;
    save();
}

bool Installation::revert(Component component, bool failed) {
    auto &selection = record_.selection(component);
    const auto *previous = record_.find(component, selection.previous);
    if (!previous || selection.previous == selection.active)
        return false;
    if (auto *current = record_.find(component, selection.active); current && failed)
        current->health = Health::failed;
    std::swap(selection.active, selection.previous);
    selection.trial.reset();
    if (component == Component::launcher)
        record_.pending_game.clear();
    save();
    return true;
}

void Installation::remove(Component component, std::string version) {
    const auto &selection = record_.selection(component);
    const auto *entry = record_.find(component, version);
    if (!entry)
        return;
    if (version == selection.active)
        throw LauncherError(Kind::other, "The selected version cannot be removed.");
    const auto idle = component == Component::game ? try_lock_game() : std::nullopt;
    if (component == Component::game && !idle)
        throw LauncherError(Kind::busy, "Close the game before removing a version.");
    const auto package = package_file(*entry);
    const auto folder = directory(component, version);
    // Forget it first: a crash then leaves unused files, not a broken entry.
    if (selection.previous == version)
        record_.selection(component).previous.clear();
    std::erase_if(record_.versions, [&](const InstalledVersion &v) {
        return v.component == component && v.version == version;
    });
    save();
    remove_version_folder(folder);
    std::error_code ignored;
    fs::remove(package, ignored);
}

void Installation::prune(std::size_t keep) {
    for (const auto component : {Component::game, Component::launcher}) {
        std::vector<std::string> candidates;
        const auto selection = record_.selection(component);
        for (const auto &version : record_.versions)
            if (version.component == component && version.version != selection.active &&
                version.version != selection.previous && version.version != record_.pending_game)
                candidates.push_back(version.version);
        std::ranges::sort(candidates, [](const auto &a, const auto &b) { return older(b, a); });
        for (std::size_t i = keep; i < candidates.size(); ++i) {
            try {
                remove(component, candidates[i]);
            } catch (const LauncherError &) {
                return; // a running game keeps its files; try another day
            }
        }
    }
    std::vector<app::AssetNeed> needs;
    for (const auto &version : record_.versions)
        for (auto *read : {&app::asset_needs, &app::optional_asset_needs})
            for (auto &need : read(version.features))
                needs.push_back(std::move(need));
    std::optional<platform::FileLock> idle;
    for (const auto &manifest : assets()) {
        if (std::ranges::find(needs, manifest.asset) != needs.end())
            continue;
        if (!idle && !(idle = try_lock_game()))
            return;
        remove_assets(manifest);
    }
}

std::vector<Manifest> Installation::assets() const {
    std::vector<Manifest> found;
    std::error_code error;
    for (fs::directory_iterator name(paths_.assets(), error), end; !error && name != end;
         name.increment(error)) {
        std::error_code inner;
        for (fs::directory_iterator it(name->path(), inner); !inner && it != end;
             it.increment(inner)) {
            const auto text = platform::read_text(it->path() / "manifest.json", max_record_size);
            if (!text)
                continue;
            try {
                auto manifest = parse_manifest(*text);
                if (manifest.component == Component::assets && asset_folder(manifest) == it->path())
                    found.push_back(std::move(manifest));
            } catch (const LauncherError &) {
                // Not one of ours, or damaged: an update installs it again.
            }
        }
    }
    std::ranges::sort(found, [](const Manifest &a, const Manifest &b) {
        return a.asset.name != b.asset.name ? a.asset.name < b.asset.name
                                            : older(b.version, a.version);
    });
    return found;
}

fs::path Installation::asset_folder(const Manifest &manifest) const {
    return paths_.assets() / manifest.asset.name / manifest.version;
}

void Installation::add_assets(const PackageSource &source, ProgressSink &progress) {
    progress.phase("Checking the package");
    const auto manifest = read_package(source);
    if (manifest.component != Component::assets)
        throw LauncherError(Kind::other, "This package holds a program.", manifest.archive());
    const auto work = new_work_folder();
    const Cleanup cleanup{work};
    const auto package = work / "package.zip";
    copy_package(source, package);
    progress.phase("Unpacking " + manifest.title, manifest.installed_size());
    const auto unpacked = work / "files";
    extract_package({package}, manifest, unpacked, progress);

    progress.phase("Installing " + manifest.title, 0, false);
    auto others = assets();
    std::erase_if(others, [&](const Manifest &other) {
        return other.asset != manifest.asset || other.version == manifest.version;
    });
    std::optional<platform::FileLock> idle;
    std::error_code error;
    const auto target = asset_folder(manifest);
    if (!others.empty() || fs::exists(fs::symlink_status(target, error))) {
        idle = try_lock_game();
        if (!idle)
            throw LauncherError(Kind::busy, "Close the game before updating its files.");
    }
    place(manifest, unpacked, target);
    fs::create_directories(paths_.packages());
    platform::rename_durable(package, paths_.packages() / manifest.archive());
    for (const auto &other : others)
        remove_assets(other);
}

void Installation::remove_assets(const app::AssetNeed &unwanted) {
    const auto idle = try_lock_game();
    if (!idle)
        throw LauncherError(Kind::busy, "Close the game before removing its files.");
    for (const auto &manifest : assets())
        if (manifest.asset == unwanted)
            remove_assets(manifest);
}

void Installation::remove_assets(const Manifest &manifest) const {
    remove_version_folder(asset_folder(manifest));
    std::error_code ignored;
    fs::remove(paths_.packages() / manifest.archive(), ignored);
}

void remove_version_folder(const fs::path &directory) {
    std::error_code error;
    if (!fs::is_directory(fs::symlink_status(directory, error)))
        return;
    std::vector<fs::path> files{directory / "manifest.json"};
    if (const auto text = platform::read_text(files[0], max_record_size)) {
        try {
            for (const auto &file : parse_manifest(*text).files)
                files.push_back(directory / platform::from_utf8(file.path));
        } catch (const LauncherError &) {
            // Without a readable list nothing but the list itself is ours.
        }
    }
    for (auto it = files.rbegin(); it != files.rend(); ++it) {
        fs::remove(*it, error);
        for (auto parent = it->parent_path(); parent != directory.parent_path();
             parent = parent.parent_path())
            if (!fs::remove(parent, error) || error)
                break; // not empty
    }
}

} // namespace mcr::launcher

#include "mcr/launcher/profiles.hpp"

#include "json.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/launcher/trust.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {
constexpr std::uint64_t max_profile = 16U << 20U;
constexpr std::size_t kept = 10;
constexpr const char *note_name = "backup.json";

bool missing(const fs::path &path) {
    std::error_code error;
    return fs::symlink_status(path, error).type() == fs::file_type::not_found;
}

// Absence is normal for a new driver or a schema 1 save. An existing
// file we cannot copy must prevent a version change or restore.
auto read_if_present(const fs::path &path, std::uint64_t limit) {
    auto bytes = platform::read_file(path, limit);
    if (!bytes && !missing(path))
        throw LauncherError(LauncherError::Kind::profile,
                            "Cannot copy the save or its version marker. Check the file.",
                            platform::utf8(path));
    return bytes;
}

// Multiple changes within a second use the existing Z-1, Z-2, ... names.
// Keep their numeric order even past Z-9 or after the oldest is removed.
unsigned sequence(const ProfileBackup &backup) {
    const auto name = platform::utf8(backup.folder.filename());
    const auto separator = name.rfind("Z-");
    if (separator == std::string::npos)
        return 0;
    unsigned number{};
    const auto end = name.data() + name.size();
    const auto parsed = std::from_chars(name.data() + separator + 2, end, number);
    return parsed.ec == std::errc{} && parsed.ptr == end ? number : 0;
}
} // namespace

fs::path profile_backups(const fs::path &profile) { return profile.parent_path() / "backups"; }

std::vector<ProfileBackup> list_backups(const fs::path &profile) {
    std::vector<ProfileBackup> result;
    std::error_code error;
    for (fs::directory_iterator it(profile_backups(profile), error), end; !error && it != end;
         it.increment(error)) {
        // A linked directory may be a backup from the other experience.
        // Never offer it for restore or follow it during retention.
        std::error_code status;
        if (!fs::is_directory(it->symlink_status(status)) ||
            !fs::is_regular_file(fs::symlink_status(it->path() / profile.filename(), status)))
            continue;
        const auto text = platform::read_text(it->path() / note_name, 4096);
        if (!text)
            continue;
        try {
            const auto json = parse_json(*text);
            result.push_back({it->path(), field<std::string>(json, "taken"),
                              field<std::string>(json, "version")});
        } catch (const std::exception &) {
        }
    }
    std::ranges::sort(result, [](const ProfileBackup &a, const ProfileBackup &b) {
        return a.taken != b.taken ? a.taken > b.taken : sequence(a) > sequence(b);
    });
    return result;
}

bool back_up_profile(const fs::path &profile, const std::string &version) {
    if (profile.empty())
        return false;
    const auto bytes = read_if_present(profile, max_profile);
    if (!bytes)
        return false;
    const auto schema = read_if_present(app::profile_schema_file(profile), 4096);
    const auto tours = read_if_present(app::championship_tour_file(profile), max_profile);
    const auto world = read_if_present(app::world_tour_file(profile), max_profile);
    const auto stats = read_if_present(app::driver_stats_file(profile), max_profile);
    auto backups = list_backups(profile);
    if (!backups.empty()) {
        const auto last = backups.front().folder / profile.filename();
        const auto same = [](const fs::path &path, std::uint64_t limit, const auto &now) {
            return now ? platform::read_file(path, limit) == now : missing(path);
        };
        if (same(last, max_profile, bytes) && same(app::profile_schema_file(last), 4096, schema) &&
            same(app::championship_tour_file(last), max_profile, tours) &&
            same(app::world_tour_file(last), max_profile, world) &&
            same(app::driver_stats_file(last), max_profile, stats))
            return true;
    }
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto taken = format_time(now);
    auto stem = taken;
    std::erase(stem, ':');
    fs::path folder;
    fs::create_directories(profile_backups(profile));
    const auto next =
        !backups.empty() && backups.front().taken == taken ? sequence(backups.front()) + 1U : 0U;
    for (auto i = next;; ++i) {
        folder = profile_backups(profile) / (stem + (i ? "-" + std::to_string(i) : ""));
        if (fs::create_directory(folder))
            break;
    }
    platform::write_durable(folder / profile.filename(), *bytes);
    if (schema)
        platform::write_durable(app::profile_schema_file(folder / profile.filename()), *schema);
    if (tours)
        platform::write_durable(app::championship_tour_file(folder / profile.filename()), *tours);
    if (world)
        platform::write_durable(app::world_tour_file(folder / profile.filename()), *world);
    if (stats)
        platform::write_durable(app::driver_stats_file(folder / profile.filename()), *stats);
    // The note goes last: without it the folder is not a backup.
    platform::write_durable(folder / note_name,
                            Json{{"taken", taken}, {"version", version}}.dump());
    backups = list_backups(profile);
    for (std::size_t i = kept; i < backups.size(); ++i) {
        std::error_code error;
        const auto copy = backups[i].folder / profile.filename();
        for (const auto &file :
             {backups[i].folder / note_name, copy, app::profile_schema_file(copy),
              app::championship_tour_file(copy), app::world_tour_file(copy),
              app::driver_stats_file(copy)})
            fs::remove(file, error);
        fs::remove(backups[i].folder, error); // only when empty
    }
    return true;
}

void back_up_profiles(const fs::path &profile, const fs::path &other_profile,
                      const std::string &version) {
    if (!app::independent_profiles(profile, other_profile))
        throw LauncherError(LauncherError::Kind::profile,
                            "Classic and Enhanced need separate save folders.");
    (void)back_up_profile(profile, version);
    if (!other_profile.empty())
        (void)back_up_profile(other_profile, version);
}

void restore_backup(const fs::path &profile, const ProfileBackup &backup,
                    const std::string &current_version) {
    std::error_code error;
    const auto expected_backups = profile_backups(profile);
    if (backup.folder.parent_path().lexically_normal() != expected_backups.lexically_normal() ||
        fs::is_symlink(fs::symlink_status(backup.folder, error)) || error ||
        !fs::is_directory(backup.folder, error))
        throw LauncherError(LauncherError::Kind::other,
                            "That backup does not belong to the selected profile.");
    const auto source = backup.folder / profile.filename();
    error.clear();
    if (fs::is_symlink(fs::symlink_status(source, error)) || error ||
        !fs::is_regular_file(source, error))
        throw LauncherError(LauncherError::Kind::other,
                            "That backup does not belong to the selected profile.");
    const auto bytes = platform::read_file(source, max_profile);
    if (!bytes)
        throw LauncherError(LauncherError::Kind::other, "That backup can no longer be read.",
                            platform::utf8(source));
    const auto schema = read_if_present(app::profile_schema_file(source), 4096);
    const auto tours = read_if_present(app::championship_tour_file(source), max_profile);
    const auto world = read_if_present(app::world_tour_file(source), max_profile);
    const auto stats = read_if_present(app::driver_stats_file(source), max_profile);
    const auto marker = app::profile_schema_file(profile);
    const bool raise_guard =
        schema && app::read_profile_schema(source) > app::read_profile_schema(profile);
    (void)back_up_profile(profile, current_version);
    // Raise the guard before newer contents, lower it after older ones.
    if (raise_guard)
        platform::write_durable(marker, *schema);
    platform::write_durable(profile, *bytes);
    if (tours)
        platform::write_durable(app::championship_tour_file(profile), *tours);
    // A backup from before the World Tour or the statistics leaves the present
    // ones alone. The game matches them with the restored drivers.
    if (world)
        platform::write_durable(app::world_tour_file(profile), *world);
    if (stats)
        platform::write_durable(app::driver_stats_file(profile), *stats);
    if (schema && !raise_guard)
        platform::write_durable(marker, *schema);
    else if (!schema)
        fs::remove(marker);
}

bool profile_compatible(const fs::path &profile, int schema) {
    return app::read_profile_schema(profile) <= schema;
}

} // namespace mcr::launcher

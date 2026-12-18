#include "mcr/launcher/profiles.hpp"

#include "json.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/launcher/trust.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <chrono>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {
constexpr std::uint64_t max_profile = 16U << 20U;
constexpr std::size_t kept = 10;
constexpr const char *note_name = "backup.json";
} // namespace

fs::path profile_backups(const fs::path &profile) { return profile.parent_path() / "backups"; }

std::vector<ProfileBackup> list_backups(const fs::path &profile) {
    std::vector<ProfileBackup> result;
    std::error_code error;
    for (fs::directory_iterator it(profile_backups(profile), error), end; !error && it != end;
         it.increment(error)) {
        const auto text = platform::read_text(it->path() / note_name, 4096);
        if (!text || !fs::is_regular_file(it->path() / profile.filename()))
            continue;
        try {
            const auto json = parse_json(*text);
            result.push_back({it->path(), field<std::string>(json, "taken"),
                              field<std::string>(json, "version")});
        } catch (const std::exception &) {
        }
    }
    std::ranges::sort(result, [](const ProfileBackup &a, const ProfileBackup &b) {
        return std::pair(a.taken, a.folder) > std::pair(b.taken, b.folder);
    });
    return result;
}

bool back_up_profile(const fs::path &profile, const std::string &version) {
    const auto bytes = platform::read_file(profile, max_profile);
    if (!bytes)
        return false;
    const auto schema = platform::read_file(app::profile_schema_file(profile), 4096);
    auto backups = list_backups(profile);
    if (!backups.empty()) {
        const auto &last = backups.front().folder;
        if (platform::read_file(last / profile.filename(), max_profile) == bytes &&
            platform::read_file(app::profile_schema_file(last / profile.filename()), 4096) ==
                schema)
            return true;
    }
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto taken = format_time(now);
    auto stem = taken;
    std::erase(stem, ':');
    fs::path folder;
    fs::create_directories(profile_backups(profile));
    for (int i = 0;; ++i) {
        folder = profile_backups(profile) / (stem + (i ? "-" + std::to_string(i) : ""));
        if (fs::create_directory(folder))
            break;
    }
    platform::write_durable(folder / profile.filename(), *bytes);
    if (schema)
        platform::write_durable(app::profile_schema_file(folder / profile.filename()), *schema);
    // The note goes last: without it the folder is not a backup.
    platform::write_durable(folder / note_name,
                            Json{{"taken", taken}, {"version", version}}.dump());
    backups = list_backups(profile);
    for (std::size_t i = kept; i < backups.size(); ++i) {
        std::error_code error;
        const auto copy = backups[i].folder / profile.filename();
        for (const auto &file :
             {backups[i].folder / note_name, copy, app::profile_schema_file(copy)})
            fs::remove(file, error);
        fs::remove(backups[i].folder, error); // only when empty
    }
    return true;
}

void restore_backup(const fs::path &profile, const ProfileBackup &backup,
                    const std::string &current_version) {
    const auto source = backup.folder / profile.filename();
    const auto bytes = platform::read_file(source, max_profile);
    if (!bytes)
        throw LauncherError(LauncherError::Kind::other, "That backup can no longer be read.",
                            platform::utf8(source));
    const auto schema = platform::read_file(app::profile_schema_file(source), 4096);
    (void)back_up_profile(profile, current_version);
    // Raise the guard before newer contents, lower it after older ones.
    if (schema)
        platform::write_durable(app::profile_schema_file(profile), *schema);
    platform::write_durable(profile, *bytes);
    if (!schema) {
        std::error_code error;
        fs::remove(app::profile_schema_file(profile), error);
    }
}

bool profile_compatible(const fs::path &profile, int schema) {
    return app::read_profile_schema(profile) <= schema;
}

} // namespace mcr::launcher

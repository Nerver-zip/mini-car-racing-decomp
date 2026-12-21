#pragma once

// Copies of AsphaltDuell.ini taken before another game version first opens
// it. The launcher never edits the profile itself.

#include <filesystem>
#include <string>
#include <vector>

namespace mcr::launcher {

struct ProfileBackup {
    std::filesystem::path folder;
    std::string taken;   // 2026-12-18T10:20:30Z
    std::string version; // the game version that had used it
};

[[nodiscard]] std::filesystem::path profile_backups(const std::filesystem::path &profile);
// Keeps the newest ten. An unchanged profile is not copied again. Returns
// false when there is no profile yet.
bool back_up_profile(const std::filesystem::path &profile, const std::string &version);
void back_up_profiles(const std::filesystem::path &profile,
                      const std::filesystem::path &other_profile, const std::string &version);
[[nodiscard]] std::vector<ProfileBackup> list_backups(const std::filesystem::path &profile);
// The current files are backed up first, so this can be undone.
void restore_backup(const std::filesystem::path &profile, const ProfileBackup &backup,
                    const std::string &current_version);
// Whether a build with this schema may open the profile.
[[nodiscard]] bool profile_compatible(const std::filesystem::path &profile, int schema);

} // namespace mcr::launcher

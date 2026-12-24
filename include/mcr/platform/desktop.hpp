#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace mcr::platform {

// This user's applications menu: the folder of its .desktop files or Start
// menu shortcuts. Empty when it is not known.
[[nodiscard]] std::filesystem::path applications_menu();

// An entry in that folder. `key` names the file on Linux and must be a plain
// word; `name` names it on Windows.
struct MenuEntry {
    std::string key;
    std::string name;
    std::string comment;
    std::filesystem::path program;
    std::filesystem::path icon; // Linux only; Windows uses the program's own
};
// Throws FileError or runtime_error when it could not be written.
void add_menu_entry(const std::filesystem::path &menu, const MenuEntry &entry);
void remove_menu_entry(const std::filesystem::path &menu, const std::string &key,
                       const std::string &name);

// What an existing entry opens and shows. A path that cannot be read is empty.
struct MenuTarget {
    std::filesystem::path program;
    std::filesystem::path icon; // Linux only
};
[[nodiscard]] std::optional<MenuTarget>
read_menu_entry(const std::filesystem::path &menu, const std::string &key, const std::string &name);

// The text of the .desktop file, with the escaping its format requires, and
// the way back.
[[nodiscard]] std::string desktop_entry(const MenuEntry &entry);
[[nodiscard]] MenuTarget parse_desktop_entry(const std::string &text);

} // namespace mcr::platform

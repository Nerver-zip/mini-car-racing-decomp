#pragma once

#include <filesystem>
#include <string>

namespace mcr::platform {

// An entry in this user's applications menu (a .desktop file or a Start
// menu shortcut). `key` names the file and must be a plain word.
struct MenuEntry {
    std::string key;
    std::string name;
    std::string comment;
    std::filesystem::path program;
    std::filesystem::path icon; // Linux only; Windows uses the program's own
};
// Throws FileError or runtime_error when it could not be written.
void add_menu_entry(const MenuEntry &entry);
void remove_menu_entry(const std::string &key, const std::string &name);
[[nodiscard]] bool has_menu_entry(const std::string &key, const std::string &name);

// The text of the .desktop file, with the escaping its format requires.
[[nodiscard]] std::string desktop_entry(const MenuEntry &entry);

} // namespace mcr::platform

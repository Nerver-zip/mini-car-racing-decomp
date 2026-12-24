#include "mcr/platform/desktop.hpp"

#include "mcr/platform/files.hpp"

#include <array>
#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>

#include <objbase.h>
#include <shlobj.h>
#endif

namespace mcr::platform {
namespace fs = std::filesystem;

std::string desktop_entry(const MenuEntry &entry) {
    // First the quoting of Exec arguments, then that of string values.
    std::string argument = "\"";
    for (const char c : utf8(entry.program)) {
        if (std::string_view("\"`$\\").find(c) != std::string_view::npos)
            argument += '\\';
        argument += c;
        if (c == '%')
            argument += '%';
    }
    argument += '"';
    const auto value = [](std::string_view text) {
        std::string result;
        for (const char c : text) {
            if (c == '\\')
                result += "\\\\";
            else if (c == '\n')
                result += "\\n";
            else
                result += c;
        }
        return result;
    };
    return "[Desktop Entry]\nType=Application\nVersion=1.5\nName=" + value(entry.name) +
           "\nComment=" + value(entry.comment) + "\nExec=" + value(argument) +
           "\nIcon=" + value(utf8(entry.icon)) +
           "\nPath=" + value(utf8(entry.program.parent_path())) +
           "\nTerminal=false\nCategories=Game;ArcadeGame;\nStartupWMClass=" + value(entry.key) +
           "\n";
}

MenuTarget parse_desktop_entry(const std::string &text) {
    const auto value = [](std::string_view escaped) {
        std::string result;
        for (std::size_t i = 0; i < escaped.size(); ++i) {
            if (escaped[i] != '\\' || i + 1 == escaped.size()) {
                result += escaped[i];
                continue;
            }
            const char c = escaped[++i];
            result += c == 's' ? ' ' : c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
        }
        return result;
    };
    // The first word of a command line, without its quoting.
    const auto program = [](std::string_view command) {
        std::string result;
        const bool quoted = command.starts_with('"');
        for (std::size_t i = quoted; i < command.size(); ++i) {
            const char c = command[i];
            if (c == (quoted ? '"' : ' '))
                break;
            if (((quoted && c == '\\') || c == '%') && i + 1 < command.size())
                ++i;
            result += command[i];
        }
        return result;
    };
    MenuTarget target;
    std::istringstream lines(text);
    bool main_group = false;
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with('['))
            main_group = line.starts_with("[Desktop Entry]");
        else if (main_group && line.starts_with("Exec="))
            target.program = from_utf8(program(value(std::string_view(line).substr(5))));
        else if (main_group && line.starts_with("Icon="))
            target.icon = from_utf8(value(std::string_view(line).substr(5)));
    }
    return target;
}

#ifdef _WIN32
fs::path applications_menu() {
    PWSTR programs = nullptr;
    fs::path result;
    if (SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &programs) == S_OK)
        result = programs;
    CoTaskMemFree(programs);
    return result;
}

namespace {
fs::path menu_file(const fs::path &menu, const std::string &, const std::string &name) {
    return menu / from_utf8(name + ".lnk");
}

template <typename T> struct Com {
    T *object{};
    ~Com() {
        if (object)
            object->Release();
    }
    T *operator->() const { return object; }
};
void check(HRESULT result) {
    if (FAILED(result))
        throw std::runtime_error("the Start menu shortcut could not be used");
}
struct ComSession {
    HRESULT initialized{CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)};
    ComSession() = default;
    ComSession(const ComSession &) = delete;
    ComSession &operator=(const ComSession &) = delete;
    ~ComSession() {
        if (SUCCEEDED(initialized))
            CoUninitialize();
    }
};
} // namespace

void add_menu_entry(const fs::path &menu, const MenuEntry &entry) {
    const ComSession session;
    Com<IShellLinkW> link;
    check(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                           reinterpret_cast<void **>(&link.object)));
    check(link->SetPath(entry.program.c_str()));
    check(link->SetWorkingDirectory(entry.program.parent_path().c_str()));
    check(link->SetDescription(from_utf8(entry.comment).c_str()));
    Com<IPersistFile> file;
    check(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file.object)));
    fs::create_directories(menu);
    check(file->Save(menu_file(menu, entry.key, entry.name).c_str(), TRUE));
}

std::optional<MenuTarget> read_menu_entry(const fs::path &menu, const std::string &key,
                                          const std::string &name) {
    const auto path = menu_file(menu, key, name);
    std::error_code error;
    if (menu.empty() || !fs::exists(path, error))
        return std::nullopt;
    MenuTarget target;
    try {
        const ComSession session;
        Com<IShellLinkW> link;
        check(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                               reinterpret_cast<void **>(&link.object)));
        Com<IPersistFile> file;
        check(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file.object)));
        check(file->Load(path.c_str(), STGM_READ));
        std::array<wchar_t, 32768> program{};
        check(
            link->GetPath(program.data(), static_cast<int>(program.size()), nullptr, SLGP_RAWPATH));
        target.program = program.data();
    } catch (const std::runtime_error &) {
        // It exists, but what it opens is not known.
    }
    return target;
}
#else
fs::path applications_menu() {
    if (const char *data = std::getenv("XDG_DATA_HOME"); data && *data == '/')
        return fs::path(data) / "applications";
    if (const char *home = std::getenv("HOME"); home && *home == '/')
        return fs::path(home) / ".local" / "share" / "applications";
    return {};
}

namespace {
fs::path menu_file(const fs::path &menu, const std::string &key, const std::string &) {
    return menu / (key + ".desktop");
}
} // namespace

void add_menu_entry(const fs::path &menu, const MenuEntry &entry) {
    fs::create_directories(menu);
    write_durable(menu_file(menu, entry.key, entry.name), std::string_view(desktop_entry(entry)));
}

std::optional<MenuTarget> read_menu_entry(const fs::path &menu, const std::string &key,
                                          const std::string &name) {
    const auto path = menu_file(menu, key, name);
    std::error_code error;
    // A link that leads nowhere is an entry too.
    if (menu.empty() || !fs::exists(fs::symlink_status(path, error)))
        return std::nullopt;
    const auto text = read_text(path, 1U << 20U);
    return text ? parse_desktop_entry(*text) : MenuTarget{};
}
#endif

void remove_menu_entry(const fs::path &menu, const std::string &key, const std::string &name) {
    std::error_code error;
    if (!menu.empty())
        fs::remove(menu_file(menu, key, name), error);
}

} // namespace mcr::platform

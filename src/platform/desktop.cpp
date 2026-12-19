#include "mcr/platform/desktop.hpp"

#include "mcr/platform/files.hpp"

#include <cstdlib>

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

#ifdef _WIN32
namespace {
fs::path menu_file(const std::string &, const std::string &name) {
    PWSTR programs = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &programs) != S_OK) {
        CoTaskMemFree(programs);
        throw std::runtime_error("the Start menu folder is not available");
    }
    fs::path result(programs);
    CoTaskMemFree(programs);
    return result / from_utf8(name + ".lnk");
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
        throw std::runtime_error("the Start menu shortcut could not be written");
}
} // namespace

void add_menu_entry(const MenuEntry &entry) {
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    struct Uninitialize {
        bool wanted;
        ~Uninitialize() {
            if (wanted)
                CoUninitialize();
        }
    } guard{SUCCEEDED(initialized)};
    Com<IShellLinkW> link;
    check(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                           reinterpret_cast<void **>(&link.object)));
    check(link->SetPath(entry.program.c_str()));
    check(link->SetWorkingDirectory(entry.program.parent_path().c_str()));
    check(link->SetDescription(from_utf8(entry.comment).c_str()));
    Com<IPersistFile> file;
    check(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(&file.object)));
    check(file->Save(menu_file(entry.key, entry.name).c_str(), TRUE));
}
#else
namespace {
fs::path menu_file(const std::string &key, const std::string &) {
    fs::path base;
    if (const char *data = std::getenv("XDG_DATA_HOME"); data && *data == '/')
        base = data;
    else if (const char *home = std::getenv("HOME"); home && *home == '/')
        base = fs::path(home) / ".local" / "share";
    else
        throw std::runtime_error("the applications menu folder is not known");
    return base / "applications" / (key + ".desktop");
}
} // namespace

void add_menu_entry(const MenuEntry &entry) {
    const auto file = menu_file(entry.key, entry.name);
    fs::create_directories(file.parent_path());
    write_durable(file, std::string_view(desktop_entry(entry)));
}
#endif

void remove_menu_entry(const std::string &key, const std::string &name) {
    std::error_code error;
    fs::remove(menu_file(key, name), error);
}

bool has_menu_entry(const std::string &key, const std::string &name) {
    try {
        std::error_code error;
        return fs::exists(menu_file(key, name), error);
    } catch (const std::runtime_error &) {
        return false;
    }
}

} // namespace mcr::platform

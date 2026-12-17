#include "mcr/app/game_data.hpp"
#include "mcr/core/version.hpp"
#include "mcr/lan/protocol.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#if MCR_HAS_NATIVE_FRONTEND
#include "mcr/app/native_frontend.hpp"
#endif

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {
namespace fs = std::filesystem;

void print_usage(std::ostream &output) {
    output << "Usage: mini-car-racing [--data DIR] [--dat PATH] [--font8 PATH]\n"
           << "       [--profile PATH | --no-profile] [--version]\n"
           << "Plays the English Asphalt Duell intro, then opens the native frontend.\n"
           << "Game data: copy datfile.dat and AsphaltDuell.exe from your Asphalt Duell\n"
           << "CD into the data folder next to this program, or pass --data DIR.\n"
           << "Also searched: MCR_DATA_DIR, the per-user data folder and, in a\n"
           << "checkout, extracted/asphalt-duell.\n"
           << "Drivers, options and records are kept in an AsphaltDuell.ini-compatible\n"
#ifdef _WIN32
           << "file, by default under %APPDATA%\\mini-car-racing.\n";
#else
           << "file, by default under $XDG_DATA_HOME/mini-car-racing.\n";
#endif
}

struct Arguments {
    std::vector<fs::path> paths;  // native encoding, for file names
    std::vector<std::string> text;
};

#ifdef _WIN32
// The ANSI argv cannot carry every Unicode file name. Rebuild it from the
// UTF-16 command line and convert each option to UTF-8 for comparison.
Arguments arguments(int, char **) {
    Arguments result;
    int count = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 0; wide && i < count; ++i) {
        const fs::path value(wide[i]);
        const auto utf8 = value.u8string();
        result.paths.push_back(value);
        result.text.emplace_back(reinterpret_cast<const char *>(utf8.data()), utf8.size());
    }
    LocalFree(wide);
    return result;
}

// The player build uses the GUI subsystem. Reattach to a parent console so
// --help, --version and errors still reach a terminal that launched it.
void attach_console() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        (void)std::freopen("CONOUT$", "w", stdout);
        (void)std::freopen("CONOUT$", "w", stderr);
        std::ios::sync_with_stdio(true);
    }
}
#else
Arguments arguments(int argc, char **argv) {
    Arguments result;
    for (int i = 0; i < argc; ++i) {
        result.paths.emplace_back(argv[i]);
        result.text.emplace_back(argv[i]);
    }
    return result;
}
void attach_console() {}
#endif

std::optional<fs::path> environment_data_dir() {
#ifdef _WIN32
    if (const wchar_t *value = _wgetenv(L"MCR_DATA_DIR"); value && *value)
        return fs::path(value);
#else
    if (const char *value = std::getenv("MCR_DATA_DIR"); value && *value)
        return fs::path(value);
#endif
    return std::nullopt;
}

void report(const std::string &message) {
    std::cerr << "mini-car-racing: " << message << '\n';
#if MCR_HAS_NATIVE_FRONTEND
    mcr::app::show_startup_error(message);
#endif
}

} // namespace

int main(int argc, char **argv) {
    attach_console();
    const auto args = arguments(argc, argv);
    if (args.text.size() == 2 && args.text[1] == "--version") {
        std::cout << "Mini Car Racing reconstruction " << mcr::project_version() << '\n'
                  << "LAN rules " << mcr::lan::rules_version << ", protocol "
                  << mcr::lan::protocol_version << ", arithmetic " << std::hex
                  << mcr::simulation::dmath::arithmetic_fingerprint() << std::dec << '\n';
        return 0;
    }
    if (args.text.size() == 2 && (args.text[1] == "--help" || args.text[1] == "-h")) {
        print_usage(std::cout);
        return 0;
    }

    mcr::app::GameDataRequest request;
    request.executable_dir = mcr::app::executable_directory();
    request.user_dir = mcr::app::user_data_directory();
    request.environment_dir = environment_data_dir();
    std::error_code cwd_error;
    request.working_dir = fs::current_path(cwd_error);
    fs::path profile_path =
        request.user_dir.empty() ? fs::path{} : request.user_dir / "AsphaltDuell.ini";
    for (std::size_t i = 1; i < args.text.size(); ++i) {
        const std::string_view argument(args.text[i]);
        if (argument == "--frontend")
            continue;
        if (argument == "--no-profile") {
            profile_path.clear();
            continue;
        }
        if (argument == "--dat" || argument == "--font8" || argument == "--profile" ||
            argument == "--data") {
            if (i + 1 >= args.text.size()) {
                std::cerr << "missing value for " << argument << '\n';
                print_usage(std::cerr);
                return 2;
            }
            const auto &value = args.paths[++i];
            if (argument == "--dat")
                request.dat = value;
            else if (argument == "--font8")
                request.font8 = value;
            else if (argument == "--data")
                request.data_dir = value;
            else
                profile_path = value;
            continue;
        }
        std::cerr << "unknown option: " << argument << '\n';
        print_usage(std::cerr);
        return 2;
    }

#if MCR_HAS_NATIVE_FRONTEND
    mcr::app::GameData data;
    try {
        data = mcr::app::resolve_game_data(request);
    } catch (const mcr::app::GameDataMissing &missing) {
        report(missing.what());
        return 1;
    }
    try {
        return mcr::app::run_native_frontend(data.dat, data.font8, profile_path);
    } catch (const std::exception &error) {
        report(error.what());
        return 1;
    }
#else
    std::cerr << "mini-car-racing was built without the SDL native frontend. "
                 "Configure with MCR_BUILD_VIEWER=ON.\n";
    return 1;
#endif
}

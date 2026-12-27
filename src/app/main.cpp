#include "mcr/app/asset_package.hpp"
#include "mcr/app/build_info.hpp"
#include "mcr/app/display_settings.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/game_data.hpp"
#include "mcr/app/installation.hpp"
#include "mcr/app/original_resources.hpp"
#include "mcr/app/startup_signal.hpp"
#include "mcr/core/version.hpp"
#include "mcr/platform/file_lock.hpp"
#include "mcr/lan/protocol.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#if MCR_HAS_NATIVE_FRONTEND
#include "mcr/app/art_command.hpp"
#include "mcr/app/native_frontend.hpp"
#include "mcr/hd/art_maker.hpp"
#endif

#include <charconv>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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
    output << "Usage: mini-car-racing [display options] [--data DIR] [--dat PATH] [--font8 PATH]\n"
           << "       [--exe PATH] [--profile PATH | --no-profile] [--ready-signal PATH]\n"
           << "       [--experience classic|enhanced] [--progress separate|classic]\n"
           << "       [--review-dir DIR]\n"
           << "       mini-car-racing --version | --build-info | --check-data | --help\n"
           << "       mini-car-racing --art make|status|remove|device [--art-groups LIST]\n"
           << "       [--art-scale 2|4] [--art-backend auto|graphics|processor]\n"
           << "Plays the English Asphalt Duell intro, then opens the native frontend.\n\n"
           << "Classic (default) keeps existing saves. Enhanced uses enhanced/AsphaltDuell.ini\n"
           << "and the launcher's controller settings; with --progress classic it opens the\n"
           << "Classic save instead. --profile is for Classic only.\n\n"
           << "Display (this run only):\n"
           << "  --monitor N|NAME          monitor number, starting at 0, or its name\n"
           << "  --display-mode MODE       windowed (default) or borderless\n"
           << "  --resolution WxH          window size in pixels, for example 1280x960\n"
           << "  --scaling fit|integer     largest 4:3 picture, or whole multiples of 640x480\n"
           << "  --filter nearest|linear   sharp pixels (default) or smoothed\n"
           << "Without an option, display.cfg in the per-user folder applies, then a\n"
           << "640x480 window. The launcher writes that file.\n\n"
           << "Game data: an installed game uses its own verified copy. Otherwise copy\n"
           << "datfile.dat and AsphaltDuell.exe from your Asphalt Duell CD into the data\n"
           << "folder next to this program, or pass --data DIR. Also searched:\n"
           << "MCR_DATA_DIR, the per-user data folder and, in a checkout,\n"
           << "extracted/asphalt-duell. AsphaltDuell.exe is only read, never started.\n"
           << "--check-data opens every resource the game takes from those files and prints\n"
           << "where each one came from.\n"
           << "--art make prepares sharper pictures for Enhanced from those files, on this\n"
           << "computer. It can be stopped and continued. Groups: race, menus, cars, courses,\n"
           << "fun, moon; without a list all of them.\n"
           << "--ready-signal appends starting, ready, failed and exited lines to a file.\n"
           << "Drivers, options and records are kept in an AsphaltDuell.ini-compatible\n"
#ifdef _WIN32
           << "file, by default under %APPDATA%\\mini-car-racing.\n";
#else
           << "file, by default under $XDG_DATA_HOME/mini-car-racing.\n";
#endif
}

#if MCR_HAS_NATIVE_FRONTEND
// Returns false for a value that the option does not have.
bool apply_art_option(mcr::app::ArtCommand &art, std::string_view option, std::string_view value) {
    using mcr::app::ArtBackend;
    using Task = mcr::app::ArtCommand::Task;
    const auto choose = [&](auto &to, auto... choices) {
        return ((value == choices.first && (to = choices.second, true)) || ...);
    };
    if (option == "--art")
        return choose(art.task, std::pair{"make", Task::make}, std::pair{"status", Task::status},
                      std::pair{"remove", Task::remove}, std::pair{"device", Task::device},
                      std::pair{"samples", Task::samples});
    if (option == "--art-scale") return choose(art.scale, std::pair{"2", 2}, std::pair{"4", 4});
    if (option == "--art-backend")
        return choose(art.backend, std::pair{"auto", ArtBackend::automatic},
                      std::pair{"graphics", ArtBackend::graphics},
                      std::pair{"processor", ArtBackend::processor});
    if (option == "--art-parent") {
        const auto end = value.data() + value.size();
        return std::from_chars(value.data(), end, art.parent).ptr == end && art.parent != 0;
    }
    while (!value.empty()) { // --art-groups
        const auto end = std::min(value.find(','), value.size());
        art.groups.emplace_back(value.substr(0, end));
        value.remove_prefix(std::min(end + 1U, value.size()));
    }
    return !art.groups.empty();
}
#endif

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
// --help, --version and errors still reach a terminal that launched it. Keep
// an output the parent redirected to a file or pipe.
void attach_console() {
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output && output != INVALID_HANDLE_VALUE && GetFileType(output) != FILE_TYPE_UNKNOWN) return;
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

void report(const std::string &message, mcr::app::StartupSignal &signal, bool quiet) {
    std::cerr << "mini-car-racing: " << message << '\n';
    signal.report(mcr::app::StartupState::failed, message);
#if MCR_HAS_NATIVE_FRONTEND
    // The launcher shows the reason itself.
    if (!signal.active() && !quiet) mcr::app::show_startup_error(message);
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
                  << std::setw(16) << std::setfill('0')
                  << mcr::simulation::dmath::arithmetic_fingerprint() << std::dec << '\n';
        return 0;
    }
    if (args.text.size() == 2 && args.text[1] == "--build-info") {
        std::cout << mcr::app::build_info() << std::endl;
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
    mcr::app::Experience experience = mcr::app::Experience::classic;
    std::optional<mcr::app::EnhancedProgress> progress;
    std::optional<fs::path> custom_profile;
    std::optional<fs::path> review_dir;
    const auto installation = mcr::app::managed_installation(request.executable_dir);
    if (installation) request.installed_dir = installation->original();
    auto display = mcr::app::read_display_file(mcr::app::display_file(request.user_dir));
    if (display.problem)
        std::cerr << "mini-car-racing: " << *display.problem << "; using the default display.\n";
    mcr::app::StartupSignal signal;
    bool check_data = false;
#if MCR_HAS_NATIVE_FRONTEND
    mcr::app::ArtCommand art;
#endif
    for (std::size_t i = 1; i < args.text.size(); ++i) {
        const std::string_view argument(args.text[i]);
        if (argument == "--frontend")
            continue;
        if (argument == "--check-data") {
            check_data = true;
            continue;
        }
        if (argument == "--no-profile") {
            custom_profile = fs::path{};
            continue;
        }
#if MCR_HAS_NATIVE_FRONTEND
        if (argument == "--art" || argument.starts_with("--art-")) {
            if (i + 1 >= args.text.size() || !apply_art_option(art, argument, args.text[i + 1])) {
                std::cerr << "missing or unknown value for " << argument << '\n';
                return 2;
            }
            ++i;
            continue;
        }
#endif
        const bool display_option = mcr::app::is_display_option(argument);
        if (display_option || argument == "--exe" || argument == "--ready-signal" ||
            argument == "--dat" || argument == "--font8" || argument == "--profile" ||
            argument == "--data" || argument == "--experience" || argument == "--progress" ||
            argument == "--review-dir") {
            if (i + 1 >= args.text.size()) {
                std::cerr << "missing value for " << argument << '\n';
                print_usage(std::cerr);
                return 2;
            }
            const auto &value = args.paths[++i];
            if (display_option) {
                if (const auto problem = mcr::app::apply_display_option(display.settings, argument,
                                                                        args.text[i])) {
                    std::cerr << *problem << '\n';
                    return 2;
                }
            } else if (argument == "--experience") {
                if (args.text[i] == "enhanced")
                    experience = mcr::app::Experience::enhanced;
                else if (args.text[i] == "classic")
                    experience = mcr::app::Experience::classic;
                else {
                    std::cerr << "Choose --experience classic or enhanced.\n";
                    return 2;
                }
            } else if (argument == "--progress") {
                if (args.text[i] == "classic")
                    progress = mcr::app::EnhancedProgress::classic;
                else if (args.text[i] == "separate")
                    progress = mcr::app::EnhancedProgress::separate;
                else {
                    std::cerr << "Choose --progress separate or classic.\n";
                    return 2;
                }
            } else if (argument == "--exe")
                request.executable = value;
            else if (argument == "--ready-signal")
                signal = mcr::app::StartupSignal(value);
            else if (argument == "--dat")
                request.dat = value;
            else if (argument == "--font8")
                request.font8 = value;
            else if (argument == "--data")
                request.data_dir = value;
            else if (argument == "--review-dir")
                review_dir = value;
            else
                custom_profile = value;
            continue;
        }
        std::cerr << "unknown option: " << argument << '\n';
        print_usage(std::cerr);
        return 2;
    }

    // The command alone names the save. Classic always uses Classic
    // progress, so --progress only qualifies an Enhanced session.
    if (progress && experience != mcr::app::Experience::enhanced) {
        std::cerr << "--progress applies to --experience enhanced only. Classic always uses "
                     "Classic progress.\n";
        return 2;
    }
    const auto enhanced_progress = progress.value_or(mcr::app::EnhancedProgress::separate);
    if (custom_profile && !custom_profile->empty()) {
        const auto enhanced =
            mcr::app::game_profile(request.user_dir, mcr::app::Experience::enhanced);
        if (experience == mcr::app::Experience::enhanced ||
            !mcr::app::independent_profiles(request.working_dir / *custom_profile, enhanced)) {
            std::cerr << "Enhanced has separate saves, or shares the Classic save with "
                         "--progress classic. Use --no-profile for a disposable session.\n";
            return 2;
        }
    }

#if MCR_HAS_NATIVE_FRONTEND
    signal.report(mcr::app::StartupState::starting);
    try {
        // Tell the launcher that this installation is in use. A read-only
        // installation has no writable lock and nobody to change it either.
        std::optional<mcr::platform::FileLock> in_use;
        if (installation) {
            try {
                in_use = mcr::platform::FileLock::wait_lock(
                    installation->game_lock(), mcr::platform::FileLock::Mode::shared,
                    std::chrono::seconds(5));
                if (!in_use)
                    throw std::runtime_error("Mini Car Racing is being updated or repaired. Try "
                                             "again in a moment.");
            } catch (const fs::filesystem_error &error) {
                std::cerr << "mini-car-racing: " << error.what() << '\n';
            }
        }
        auto data = mcr::app::resolve_game_data(request);
        data.assets = mcr::app::asset_directory(request.executable_dir);
        if (check_data) {
            std::cout << mcr::app::check_original_resources(data) << std::endl;
            return 0;
        }
        if (art.task != mcr::app::ArtCommand::Task::none) {
            art.cache = mcr::app::art_cache(request.user_dir);
            return mcr::app::run_art_command(art, data);
        }
        const auto profile_path = custom_profile.value_or(
            mcr::app::session_profile(request.user_dir, experience, enhanced_progress));
        mcr::app::RuntimeEnhancements runtime;
        if (experience == mcr::app::Experience::enhanced) {
            const auto classic =
                mcr::app::game_profile(request.user_dir, mcr::app::Experience::classic);
            // Shared progress opens the Classic save itself, deliberately.
            // Separate progress must not alias it through links or spelling.
            if (enhanced_progress == mcr::app::EnhancedProgress::separate &&
                !mcr::app::independent_profiles(classic, profile_path))
                throw std::runtime_error("Classic and Enhanced need separate save folders. "
                                         "Check the enhanced folder before playing.");
            auto file = mcr::app::load_enhancements(request.user_dir);
            if (!file.problem.empty()) std::cerr << "mini-car-racing: " << file.problem << '\n';
            // The launch command always owns the save namespace. A missing,
            // changed or incompatible preference file cannot redirect a save.
            file.settings.experience = experience;
            if (file.read_only) file.settings.requested = {};
            runtime = mcr::app::resolve_enhancements(file.settings);
            if (runtime.graphics.art) {
                runtime.graphics.cache = mcr::app::art_cache(request.user_dir);
                runtime.graphics.recipe = mcr::hd::art_recipe;
            }
        }
        const int code = mcr::app::run_native_frontend(
            data, profile_path, display.settings, [&](const std::string &placement) {
                signal.report(mcr::app::StartupState::ready, placement);
            }, runtime, review_dir);
        signal.report(mcr::app::StartupState::exited, std::to_string(code));
        return code;
    } catch (const std::exception &error) {
        report(error.what(), signal,
               check_data || art.task != mcr::app::ArtCommand::Task::none);
        return 1;
    }
#else
    std::cerr << "mini-car-racing was built without the SDL native frontend. "
                 "Configure with MCR_BUILD_VIEWER=ON.\n";
    return 1;
#endif
}

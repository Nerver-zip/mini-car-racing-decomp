// MiniCarRacing: the small stable program in the installation's folder, and,
// with packages appended, the setup program. It starts the active launcher
// version and goes back to the previous one when a new launcher never shows
// its window. It needs no graphics library, so it can still say what is
// wrong when everything else is broken.
#include "mcr/app/game_data.hpp"
#include "mcr/app/startup_signal.hpp"
#include "mcr/launcher/bundle.hpp"
#include "mcr/launcher/installation.hpp"
#include "mcr/launcher/semver.hpp"
#include "mcr/launcher/session.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/platform/process.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN 1
#endif
#include <windows.h>

#include <shellapi.h>
#else
#include <cstdlib>
#endif

namespace {
namespace fs = std::filesystem;
using namespace mcr;
using namespace mcr::launcher;
using namespace std::chrono_literals;

void show_error(const std::string &text) {
    std::cerr << "Mini Car Racing: " << text << std::endl;
    if (
#ifdef _WIN32
        GetEnvironmentVariableW(L"MCR_NO_DIALOG", nullptr, 0)
#else
        std::getenv("MCR_NO_DIALOG")
#endif
    )
        return;
#ifdef _WIN32
    MessageBoxW(nullptr, platform::from_utf8(text).c_str(), L"Mini Car Racing",
                MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
    // Whichever simple dialog this desktop has; none of them is required.
    const std::string path = std::getenv("PATH") ? std::getenv("PATH") : "/usr/bin:/bin";
    const std::pair<const char *, std::vector<std::string>> dialogs[] = {
        {"zenity", {"--error", "--no-markup", "--title=Mini Car Racing", "--text=" + text}},
        {"kdialog", {"--title", "Mini Car Racing", "--error", text}},
        {"xmessage", {"-center", text}}};
    for (const auto &[name, arguments] : dialogs)
        for (std::size_t at = 0; at <= path.size();) {
            const auto end = std::min(path.find(':', at), path.size());
            const auto program = fs::path(path.substr(at, end - at)) / name;
            at = end + 1;
            std::error_code error;
            if (!program.is_absolute() || !fs::is_regular_file(program, error))
                continue;
            (void)platform::Process::start({program, arguments, {}, {}});
            return;
        }
#endif
}

fs::path self() {
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
#else
    return fs::read_symlink("/proc/self/exe");
#endif
}

enum class Outcome { ready, ended, refused };

// Starts one launcher and waits until its window is there.
Outcome start(const fs::path &program, std::vector<std::string> arguments, const fs::path &work,
              std::string &problem, bool stay) {
    const auto stem = "launcher-" + std::to_string(platform::process_id());
    const auto signal = work / (stem + ".signal");
    std::error_code error;
    fs::create_directories(work, error);
    fs::remove(signal, error);
    arguments.insert(arguments.end(), {"--ready-signal", platform::utf8(signal)});
    auto process = platform::Process::start(
        {program, arguments, program.parent_path(), work / "launcher-output.log"});
    const auto end = std::chrono::steady_clock::now() + 60s;
    while (true) {
        const auto code = process.poll();
        const auto text = platform::read_text(signal, 64U * 1024U);
        const auto report = app::parse_startup_signal(text.value_or(""));
        if (report.was_ready) {
            if (stay)
                while (!process.poll())
                    std::this_thread::sleep_for(100ms);
            fs::remove(signal, error);
            return Outcome::ready;
        }
        if (code || std::chrono::steady_clock::now() > end) {
            if (!code)
                process.stop();
            fs::remove(signal, error);
            problem = report.detail;
            // A reason came from a program that runs, for example on a
            // computer without a display: another version cannot help.
            return report.state == app::StartupState::failed ? Outcome::refused : Outcome::ended;
        }
        std::this_thread::sleep_for(20ms);
    }
}

int run_setup(const fs::path &program, const std::vector<PackageSource> &bundle,
              std::vector<std::string> arguments) {
    for (const auto &package : bundle) {
        const auto manifest = read_package(package);
        if (manifest.component != Component::launcher)
            continue;
        const auto folder =
            fs::temp_directory_path() /
            ("mini-car-racing-setup-" + std::to_string(platform::process_id()) + "-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(folder))
            throw std::runtime_error("the temporary folder already exists");
        struct Cleanup {
            const fs::path &path;
            ~Cleanup() {
                std::error_code error;
                fs::remove_all(path, error); // created above, never a link
            }
        } cleanup{folder};
        fs::permissions(folder, fs::perms::owner_all);
        ProgressSink progress;
        extract_package(package, manifest, folder / "launcher", progress);
        std::string problem;
        arguments.insert(arguments.end(), {"--setup", platform::utf8(program)});
        const auto outcome =
            start(folder / "launcher" / manifest.program(), arguments, folder, problem, true);
        if (outcome == Outcome::ready)
            return 0;
        throw std::runtime_error(problem.empty() ? "The setup window could not be opened."
                                                 : problem);
    }
    throw std::runtime_error("this setup program is incomplete");
}

// Without a readable record any complete launcher can offer the repair.
std::vector<fs::path> launchers_on_disk(const app::InstallationPaths &paths) {
    std::vector<std::pair<std::string, fs::path>> found;
    std::error_code error;
    for (fs::directory_iterator it(paths.launchers(), error), end; !error && it != end;
         it.increment(error)) {
        const auto text = platform::read_text(it->path() / "manifest.json", 4U << 20U);
        if (!text)
            continue;
        try {
            const auto manifest = parse_manifest(*text);
            ProgressSink progress;
            if (manifest.component == Component::launcher &&
                damaged_files(manifest, it->path(), progress).empty())
                found.emplace_back(manifest.version, it->path() / manifest.program());
        } catch (const LauncherError &) {
        }
    }
    std::ranges::sort(found, [](const auto &a, const auto &b) { return older(b.first, a.first); });
    std::vector<fs::path> result;
    for (auto &entry : found)
        result.push_back(std::move(entry.second));
    return result;
}

int run_installed(const fs::path &root, const std::vector<std::string> &arguments) {
    const app::InstallationPaths paths{root};
    const auto user_dir = app::user_data_directory();
    const auto work = user_dir.empty() ? fs::temp_directory_path() : user_dir / "logs";
    std::string problem;
    std::vector<std::string> tried;
    bool refused = false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::optional<Installation> installation;
        fs::path program;
        bool trial = false;
        try {
            installation = Installation::open(root);
            const auto &selection = installation->record().launcher;
            // Two starts without a window: the update did not work here.
            if (judge_trial(selection) == TrialVerdict::revert)
                (void)installation->revert(Component::launcher, true);
            program = installation->program(Component::launcher);
            trial = selection.trial.has_value();
            if (trial)
                installation->begin_trial(Component::launcher);
        } catch (const std::exception &error) {
            problem = error.what();
            installation.reset();
        }
        if (installation) {
            try {
                tried.push_back(platform::utf8(program));
                const auto outcome = start(program, arguments, work, problem, false);
                if (outcome == Outcome::ready)
                    return 0;
                refused = outcome == Outcome::refused;
                if (refused) {
                    // That says nothing about the version.
                    installation->reload();
                    installation->forget_trial_start(Component::launcher);
                    break;
                }
            } catch (const platform::FileError &error) {
                problem = error.what();
            }
            installation->reload();
            if (trial && installation->revert(Component::launcher, true))
                continue;
        }
        break;
    }
    for (const auto &program : launchers_on_disk(paths)) {
        if (refused)
            break;
        if (std::ranges::find(tried, platform::utf8(program)) != tried.end())
            continue;
        if (start(program, arguments, work, problem, false) == Outcome::ready)
            return 0;
    }
    throw std::runtime_error(
        (problem.empty() ? std::string("The launcher could not be started.") : problem) +
        "\n\nYou can still play: start mini-car-racing in the folder \"game\", inside the "
        "folder of the newest version. Running the setup program again and choosing this folder "
        "repairs the launcher and keeps your saves.");
}

int launch(const std::vector<std::string> &arguments) {
    try {
        const auto program = self();
        if (const auto bundle = read_bundle(program); !bundle.empty())
            return run_setup(program, bundle, arguments);
        const auto root = program.parent_path();
        if (!Installation::present(root) && !fs::is_directory(root / "launcher"))
            throw std::runtime_error("This program belongs in a Mini Car Racing installation. "
                                     "Download the setup program to install the game.");
        return run_installed(root, arguments);
    } catch (const std::exception &error) {
        show_error(error.what());
        return 1;
    }
}

} // namespace

int main([[maybe_unused]] int argc, [[maybe_unused]] char **argv) {
    std::vector<std::string> arguments;
#ifdef _WIN32
    int count = 0;
    const auto words = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; words && i < count; ++i)
        arguments.push_back(platform::utf8(fs::path(words[i])));
    LocalFree(words);
#else
    arguments.assign(argv + 1, argv + argc);
#endif
    return launch(arguments);
}

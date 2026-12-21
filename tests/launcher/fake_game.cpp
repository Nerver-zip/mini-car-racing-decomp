// Stands in for mini-car-racing and the launcher in lifecycle tests. Its
// behavior comes from behavior.txt beside the program, so one binary makes
// packages of any version:
//   component VERSION mode
// Modes: good, broken-probe, crash-early, no-signal, crash-late, hold.
#include "mcr/app/build_info.hpp"
#include "mcr/app/installation.hpp"
#include "mcr/app/startup_signal.hpp"
#include "mcr/core/version.hpp"
#include "mcr/platform/file_lock.hpp"
#include "mcr/platform/files.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

int main(int argc, char **argv) {
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    const auto directory = fs::absolute(mcr::platform::from_utf8(argv[0])).parent_path();
    std::string component, version, mode, features;
    std::ifstream(directory / "behavior.txt") >> component >> version >> mode >> features;
    std::string signal;
    std::string experience = "classic";
    std::string progress = "none";
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--build-info") {
            if (mode == "broken-probe")
                return 3;
            std::cout << "{\"component\":\"" << component << "\",\"version\":\"" << version
                      << "\",\"revision\":\"test\",\"target\":\"" << mcr::build_target() << '"';
            // "features:a,b" (or "features:" for an empty list) as packaged.
            if (features.starts_with("features:")) {
                std::cout << ",\"features\":[";
                std::istringstream list(features.substr(9));
                std::string key;
                for (bool first = true; std::getline(list, key, ','); first = false)
                    std::cout << (first ? "" : ",") << '"' << key << '"';
                std::cout << ']';
            }
            std::cout << ",\"lan\":{\"rules\":7,\"protocol\":3,\"arithmetic\":\"00ff\"}}\n";
            return 0;
        }
        if (argument == "--ready-signal" && i + 1 < argc)
            signal = argv[++i];
        else if (argument == "--experience" && i + 1 < argc)
            experience = argv[++i];
        else if (argument == "--progress" && i + 1 < argc)
            progress = argv[++i];
    }
    if (!signal.empty()) {
        std::ofstream record(fs::path(signal).parent_path() / "experience.txt",
                             std::ios::binary | std::ios::trunc);
        record << experience;
        std::ofstream(fs::path(signal).parent_path() / "progress.txt",
                      std::ios::binary | std::ios::trunc)
            << progress;
    }
    if (mode == "crash-early")
        std::_Exit(9);
    if (mode == "no-signal") {
        std::this_thread::sleep_for(30s);
        return 0;
    }
    const mcr::app::InstallationPaths paths{directory.parent_path().parent_path()};
    const auto lock =
        mcr::platform::FileLock::try_lock(paths.game_lock(), mcr::platform::FileLock::Mode::shared);
    mcr::app::StartupSignal report(mcr::platform::from_utf8(signal));
    report.report(mcr::app::StartupState::starting);
    if (mode == "refuse") {
        report.report(mcr::app::StartupState::failed, "no display");
        return 1;
    }
    report.report(mcr::app::StartupState::ready, "window 640x480");
    if (mode == "crash-late")
        std::_Exit(9);
    // Run until told to stop, or briefly.
    const auto end = std::chrono::steady_clock::now() + (mode == "hold" ? 20s : 0s);
    while (std::chrono::steady_clock::now() < end && !fs::exists(directory / "stop"))
        std::this_thread::sleep_for(10ms);
    report.report(mcr::app::StartupState::exited, "0");
    return 0;
}

// Stands in for mini-car-racing and the launcher in lifecycle tests. Its
// behavior comes from behavior.txt beside the program, so one binary makes
// packages of any version:
//   component VERSION mode
// Modes: good, broken-probe, crash-early, no-signal, crash-late, hold, and for
// the artwork commands art-full (disk full) and art-crash.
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

namespace {

// `--art TASK`: two groups of pictures, which are lines in made.txt.
int art(const std::filesystem::path &directory, const std::string &mode, const std::string &task,
        const std::string &groups) {
    const auto made = directory / "made.txt";
    const auto count = [&](const std::string &group) {
        std::ifstream file(made);
        int found = 0;
        for (std::string line; std::getline(file, line);) found += line == group;
        return found;
    };
    const auto wanted = [&](const std::string &group) {
        return groups.empty() || (',' + groups + ',').find(',' + group + ',') != std::string::npos;
    };
    const std::pair<std::string, int> all[]{{"race", 3}, {"cars", 40}};
    if (task == "status") {
        std::cout << "a driver says something\n{\"event\":\"status\",\"free\":5000,\"groups\":[";
        for (const auto &[key, entries] : all)
            std::cout << (key == "race" ? "" : ",") << "{\"key\":\"" << key << "\",\"title\":\"The "
                      << key << "\",\"entries\":" << entries << ",\"current\":" << count(key)
                      << ",\"outdated\":0,\"bytes\":" << count(key) * 10
                      << ",\"pixels_left\":" << (entries - count(key)) * 100
                      << ",\"bytes_left\":" << (entries - count(key)) * 10 << '}';
        std::cout << "]}" << std::endl;
        return 0;
    }
    if (task == "remove") {
        std::filesystem::remove(made);
        std::cout << "{\"event\":\"end\"}" << std::endl;
        return 0;
    }
    if (task == "samples") {
        std::cout << "{\"event\":\"sample\",\"title\":\"Cars\",\"before\":\"b.ppm\","
                     "\"after\":\"a.ppm\"}\n{\"event\":\"end\"}"
                  << std::endl;
        return 0;
    }
    int total = 0, done = 0;
    for (const auto &[key, entries] : all) total += wanted(key) ? entries - count(key) : 0;
    std::cout << "{\"event\":\"device\",\"name\":\"Test card\"}\n{\"event\":\"plan\",\"pixels\":"
              << total * 100 << ",\"free\":4000}" << std::endl;
    if (mode == "art-full") {
        std::cout << "{\"event\":\"problem\",\"code\":\"no-space\",\"reason\":\"full\"}\n"
                     "{\"event\":\"end\"}"
                  << std::endl;
        return 1;
    }
    for (const auto &[key, entries] : all) {
        for (int i = wanted(key) ? count(key) : entries; i < entries; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            if (mode == "art-crash" && done == 2) std::_Exit(9);
            std::ofstream(made, std::ios::app) << key << '\n';
            std::cout << "{\"event\":\"progress\",\"group\":\"" << key
                      << "\",\"pixels\":" << ++done * 100 << ",\"seconds\":6}\n"
                      << "{\"event\":\"done\",\"group\":\"" << key << "\",\"bytes\":10}"
                      << std::endl;
        }
    }
    std::cout << "{\"event\":\"end\"}" << std::endl;
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    const auto directory = fs::absolute(mcr::platform::from_utf8(argv[0])).parent_path();
    std::string component, version, mode, features;
    std::ifstream(directory / "behavior.txt") >> component >> version >> mode >> features;
    std::string signal;
    std::string experience = "classic";
    std::string progress = "none";
    std::string art_task, art_groups;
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
        if (argument == "--art" && i + 1 < argc)
            art_task = argv[++i];
        else if (argument == "--art-groups" && i + 1 < argc)
            art_groups = argv[++i];
        else if (argument == "--ready-signal" && i + 1 < argc)
            signal = argv[++i];
        else if (argument == "--experience" && i + 1 < argc)
            experience = argv[++i];
        else if (argument == "--progress" && i + 1 < argc)
            progress = argv[++i];
    }
    if (!art_task.empty()) return art(directory, mode, art_task, art_groups);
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

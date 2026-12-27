#include "mcr/app/build_info.hpp"
#include "mcr/app/startup_signal.hpp"
#include "mcr/platform/files.hpp"

#include <iostream>

int main() {
    using namespace mcr::app;
    int failures = 0;
    const auto check = [&](bool ok, const char *what) {
        if (!ok)
            std::cerr << "FAIL: " << what << '\n', ++failures;
    };
    check(parse_startup_signal("").state == StartupState::pending, "empty");
    check(parse_startup_signal("starting\nrea").state == StartupState::starting, "torn line");
    const auto crashed = parse_startup_signal("starting\r\nready mode=windowed\r\n");
    check(crashed.state == StartupState::ready && crashed.placement == "mode=windowed", "ready");
    const auto done = parse_startup_signal("starting\nready a b\nnoise\nexited 0\n");
    check(done.state == StartupState::exited && done.was_ready && done.detail == "0" &&
              done.placement == "a b",
          "exit after ready");
    const auto path = std::filesystem::temp_directory_path() /
                      ("mcr-signal-" + std::to_string(mcr::platform::process_id()));
    {
        StartupSignal signal(path);
        signal.report(StartupState::starting);
        signal.report(StartupState::failed, "two\nlines");
        check(signal.active(), "active");
        // The launcher reads while the game still has the file open.
        check(mcr::platform::read_text(path, 4096).has_value(), "read during the write");
    }
    const auto failed = parse_startup_signal(mcr::platform::read_text(path, 4096).value_or(""));
    check(failed.state == StartupState::failed && failed.detail == "two lines" && !failed.was_ready,
          "file round trip");
    std::filesystem::remove(path);
    StartupSignal none;
    none.report(StartupState::ready); // optional
    check(!none.active(), "inactive");
    const auto info = build_info();
    check(
        info.starts_with("{\"component\":\"game\"") && info.ends_with("\"}}") &&
            info.find("\"profile_schema\":1") != std::string::npos &&
            info.find(
                "\"features\":[\"gamepad\",\"steering\",\"pedals\",\"vibration\",\"graphics\",\"hd-rendering\","
                "\"widescreen\",\"enhanced-textures\",\"texture-filtering\","
                "\"custom-modes\",\"championship-tour\",\"driver-stats\",\"shortcut-warning\",\"experimental-"
                "league\",\"classic-progress\",\"assets-championship-tour-1\","
                "\"optional-assets-experimental-league-1\","
                "\"optional-assets-experimental-league-hd-1\"]") !=
                std::string::npos &&
            info.find("\"protocol\":4") != std::string::npos,
        "build info");
    return failures;
}

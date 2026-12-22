#include "mcr/app/display_settings.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {
using namespace mcr::app;
using mcr::render::Extent;
int failures = 0;
void check(bool ok, const char *what) {
    if (ok)
        return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

void options() {
    DisplaySettings s;
    check(s.mode == WindowMode::windowed && s.resolution.empty() &&
              s.output == mcr::render::OutputPolicy{} && !s.monitor_index && s.monitor.empty(),
          "defaults keep the original window");
    const auto set = [&](const char *option, const char *value) {
        return !apply_display_option(s, option, value);
    };
    check(set("--monitor", "1") && s.monitor_index == 1, "monitor number");
    check(set("--monitor", "DELL 2") && s.monitor == "DELL 2" && !s.monitor_index, "monitor name");
    check(set("--display-mode", "borderless") && s.mode == WindowMode::borderless, "mode");
    check(set("--resolution", "1280x960") && s.resolution == Extent{1280, 960}, "resolution");
    check(set("--scaling", "integer") && set("--filter", "linear"), "scale and filter");
    const auto kept = s;
    for (const auto &[option, value] : {std::pair{"--monitor", ""},
                                        {"--monitor", "-1"},
                                        {"--monitor", "64"},
                                        {"--monitor", "a\nb"},
                                        {"--display-mode", "exclusive"},
                                        {"--resolution", "1280"},
                                        {"--resolution", "0x0"},
                                        {"--resolution", "20000x15000"},
                                        {"--resolution", "640x480x"},
                                        {"--resolution", "640 x480"},
                                        {"--scaling", "Fit"},
                                        {"--filter", "crt"},
                                        {"--size", "1"}}) {
        const auto problem = apply_display_option(s, option, value);
        check(problem && !problem->empty(), "bad value explained");
    }
    check(s == kept, "a rejected option changes nothing");
    // The launcher's arguments reproduce the settings exactly.
    DisplaySettings copy;
    const auto args = display_arguments(s);
    for (std::size_t i = 0; i + 1 < args.size(); i += 2) {
        check(is_display_option(args[i]), "known option");
        check(!apply_display_option(copy, args[i], args[i + 1]), "argument accepted");
    }
    check(copy == s, "argument round trip");
    for (const auto size : window_sizes)
        check(size.width * 3 == size.height * 4 &&
                  parse_resolution(format_resolution(size)) == size,
              "offered sizes are 4:3");
}

void file() {
    DisplaySettings s;
    s.monitor = "Écran = 2";
    s.monitor_index = 1;
    s.mode = WindowMode::borderless;
    s.resolution = {1600, 1200};
    s.output = {mcr::render::ScalePolicy::integer, mcr::render::Sampling::linear};
    const auto text = format_display_file(s);
    const auto parsed = parse_display_file(text);
    check(parsed.settings == s && !parsed.problem && parsed.present, "file round trip");
    check(!parse_display_file(text + "future = 3\n# note\n").problem, "unknown keys are ignored");
    auto crlf = text;
    for (std::size_t at = 0; (at = crlf.find('\n', at)) != std::string::npos; at += 2)
        crlf.insert(at, "\r");
    check(parse_display_file(crlf).settings == s, "CRLF accepted");
    for (const std::string &bad :
         {std::string{}, std::string("mcr-display 2\n"), std::string("\0\1\2", 3),
          std::string("mcr-display 1\nresolution = 0x0\n"), std::string("mcr-display 1\nmode\n"),
          std::string("mcr-display 1\nmonitor_index = x\n"),
          "mcr-display 1\n" + std::string(20000, '#')}) {
        const auto result = parse_display_file(bad);
        check(result.problem && result.settings == DisplaySettings{}, "damage resets to defaults");
    }
    const auto dir = std::filesystem::temp_directory_path() / "mcr-display-settings-test";
    std::filesystem::remove_all(dir);
    check(!read_display_file(display_file(dir)).present, "absent file is not damage");
    std::filesystem::create_directories(dir);
    std::ofstream(display_file(dir), std::ios::binary) << text;
    check(read_display_file(display_file(dir)).settings == s, "read from disk");
    std::filesystem::remove_all(dir);
}

void monitors() {
    const std::vector<MonitorInfo> two{{"Laptop", {1920, 1040}, {1920, 1080}, true},
                                       {"TV", {3840, 2160}, {3840, 2160}, false}};
    DisplaySettings s;
    check(choose_monitor(s, two).index == 0 && !choose_monitor(s, two).substituted, "primary");
    s.monitor = "TV";
    s.monitor_index = 1;
    check(choose_monitor(s, two).index == 1, "by name");
    const std::vector<MonitorInfo> reordered{two[1], two[0]};
    check(choose_monitor(s, reordered).index == 0 && !choose_monitor(s, reordered).substituted,
          "the name follows a reordered monitor");
    const std::vector<MonitorInfo> one{two[0]};
    const auto gone = choose_monitor(s, one);
    check(gone.index == 0 && gone.substituted, "a removed monitor falls back to the primary");
    const std::vector<MonitorInfo> twins{{"TV", {}, {}, true}, {"TV", {}, {}, false}};
    check(choose_monitor(s, twins).index == 1, "identical names use the position");
    s.monitor.clear();
    s.monitor_index = 5;
    check(choose_monitor(s, two).index == 0 && choose_monitor(s, two).substituted, "out of range");
    check(window_fits({1280, 960}, two[0], {2, 40}) && !window_fits({1440, 1080}, two[0], {2, 40}),
          "usable bounds and decorations");
    check(largest_fitting_window(two[0], {2, 40}) == Extent{1280, 960}, "largest window");
    check(largest_fitting_window({"hd", {1920, 1040}, {1920, 1080}, true}, {}, {2560, 1440}) ==
              Extent{1600, 900},
          "largest wide window");
    check(largest_fitting_window({"tiny", {300, 200}, {300, 200}, true}, {}) == Extent{640, 480},
          "at least the smallest size");
}
} // namespace

int main() {
    options();
    file();
    monitors();
    return failures ? 1 : 0;
}

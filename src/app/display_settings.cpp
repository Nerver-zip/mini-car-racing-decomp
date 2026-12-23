#include "mcr/app/display_settings.hpp"

#include <charconv>
#include <fstream>
#include <iterator>
#include <sstream>

namespace mcr::app {
namespace {

constexpr std::string_view header = "mcr-display 1";
constexpr std::size_t max_file_size = 16U * 1024U;
constexpr std::size_t max_monitor_name = 256U;

std::optional<int> parse_int(std::string_view text) {
    int value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || text.empty())
        return std::nullopt;
    return value;
}

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
        return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

bool printable(std::string_view text) {
    for (const char c : text)
        if (static_cast<unsigned char>(c) < 0x20U || c == 0x7f)
            return false;
    return true;
}

} // namespace

std::string_view name(WindowMode mode) noexcept {
    return mode == WindowMode::borderless ? "borderless" : "windowed";
}
std::string_view name(render::ScalePolicy scale) noexcept {
    return scale == render::ScalePolicy::integer ? "integer" : "fit";
}
std::string_view name(render::Sampling sampling) noexcept {
    return sampling == render::Sampling::linear ? "linear" : "nearest";
}

std::string format_resolution(render::Extent size) {
    return std::to_string(size.width) + "x" + std::to_string(size.height);
}

std::optional<render::Extent> parse_resolution(std::string_view text) {
    const auto x = text.find_first_of("xX");
    if (x == std::string_view::npos)
        return std::nullopt;
    const auto width = parse_int(text.substr(0, x));
    const auto height = parse_int(text.substr(x + 1));
    if (!width || !height || *width < 160 || *height < 120 || *width > max_window_side ||
        *height > max_window_side)
        return std::nullopt;
    return render::Extent{*width, *height};
}

bool is_display_option(std::string_view option) noexcept {
    return option == "--monitor" || option == "--display-mode" || option == "--resolution" ||
           option == "--scaling" || option == "--filter";
}

std::optional<std::string> apply_display_option(DisplaySettings &settings, std::string_view option,
                                                std::string_view value) {
    const auto bad = [&](std::string_view expected) {
        return std::string(option) + " does not accept \"" + std::string(value) + "\". Use " +
               std::string(expected) + ".";
    };
    if (option == "--monitor") {
        if (value.empty() || value.size() > max_monitor_name || !printable(value))
            return bad("a monitor number (0 is the first) or name");
        if (const auto index = parse_int(value)) {
            if (*index < 0 || *index > 63)
                return bad("a monitor number from 0 to 63");
            settings.monitor.clear();
            settings.monitor_index = index;
        } else {
            settings.monitor = value;
            settings.monitor_index.reset();
        }
    } else if (option == "--display-mode") {
        if (value == "windowed")
            settings.mode = WindowMode::windowed;
        else if (value == "borderless")
            settings.mode = WindowMode::borderless;
        else
            return bad("windowed or borderless");
    } else if (option == "--resolution") {
        const auto size = parse_resolution(value);
        if (!size)
            return bad("WIDTHxHEIGHT, for example 1280x960");
        settings.resolution = *size;
    } else if (option == "--scaling") {
        if (value == "fit")
            settings.output.scale = render::ScalePolicy::fit;
        else if (value == "integer")
            settings.output.scale = render::ScalePolicy::integer;
        else
            return bad("fit or integer");
    } else if (option == "--filter") {
        if (value == "nearest")
            settings.output.sampling = render::Sampling::nearest;
        else if (value == "linear")
            settings.output.sampling = render::Sampling::linear;
        else
            return bad("nearest or linear");
    } else {
        return "unknown display option " + std::string(option);
    }
    return std::nullopt;
}

std::vector<std::string> display_arguments(const DisplaySettings &settings) {
    std::vector<std::string> result;
    if (settings.monitor_index)
        result.insert(result.end(), {"--monitor", std::to_string(*settings.monitor_index)});
    else if (!settings.monitor.empty())
        result.insert(result.end(), {"--monitor", settings.monitor});
    if (!settings.resolution.empty())
        result.insert(result.end(), {"--resolution", format_resolution(settings.resolution)});
    result.insert(result.end(), {"--display-mode", std::string(name(settings.mode)), "--scaling",
                                 std::string(name(settings.output.scale)), "--filter",
                                 std::string(name(settings.output.sampling))});
    return result;
}

DisplayFile parse_display_file(std::string_view text) {
    DisplayFile result;
    result.present = true;
    const auto damaged = [&](std::string why) {
        return DisplayFile{DisplaySettings{}, true, std::move(why)};
    };
    if (text.size() > max_file_size)
        return damaged("the display settings file is too large");
    bool first = true;
    DisplaySettings settings;
    std::optional<int> index;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const auto line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (first) {
            if (line != header)
                return damaged("the display settings file has an unknown format");
            first = false;
            continue;
        }
        if (line.empty() || line.front() == '#')
            continue;
        const auto equals = line.find('=');
        if (equals == std::string_view::npos)
            return damaged("the display settings file has an unreadable line");
        const auto key = trim(line.substr(0, equals));
        const auto value = trim(line.substr(equals + 1));
        if (key == "monitor") {
            if (value.size() > max_monitor_name || !printable(value))
                return damaged("the stored monitor name is not readable");
            settings.monitor = value;
            continue;
        }
        if (key == "monitor_index") {
            index = parse_int(value);
            if (!index || *index < 0 || *index > 63)
                return damaged("the stored monitor number is not valid");
            continue;
        }
        const auto option = key == "mode"         ? std::string_view("--display-mode")
                            : key == "resolution" ? std::string_view("--resolution")
                            : key == "scaling"    ? std::string_view("--scaling")
                            : key == "filter"     ? std::string_view("--filter")
                                                  : std::string_view{};
        if (option.empty())
            continue;
        if (apply_display_option(settings, option, value))
            return damaged("the stored " + std::string(key) + " \"" +
                           (printable(value) ? std::string(value.substr(0, 40)) : "?") +
                           "\" is not valid");
    }
    if (first)
        return damaged("the display settings file is empty");
    settings.monitor_index = index;
    result.settings = std::move(settings);
    return result;
}

std::string format_display_file(const DisplaySettings &settings) {
    std::ostringstream out;
    out << header << '\n';
    if (!settings.monitor.empty())
        out << "monitor = " << settings.monitor << '\n';
    if (settings.monitor_index)
        out << "monitor_index = " << *settings.monitor_index << '\n';
    if (!settings.resolution.empty())
        out << "resolution = " << format_resolution(settings.resolution) << '\n';
    out << "mode = " << name(settings.mode) << '\n'
        << "scaling = " << name(settings.output.scale) << '\n'
        << "filter = " << name(settings.output.sampling) << '\n';
    return out.str();
}

std::filesystem::path display_file(const std::filesystem::path &user_dir) {
    return user_dir.empty() ? user_dir : user_dir / "display.cfg";
}

DisplayFile read_display_file(const std::filesystem::path &path) {
    std::error_code error;
    if (path.empty() || !std::filesystem::exists(path, error))
        return {};
    std::ifstream file(path, std::ios::binary);
    std::string text(max_file_size + 1U, '\0');
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.is_open() || file.bad())
        return {DisplaySettings{}, true, "the display settings file could not be read"};
    text.resize(static_cast<std::size_t>(file.gcount()));
    return parse_display_file(text);
}

MonitorChoice choose_monitor(const DisplaySettings &settings,
                             std::span<const MonitorInfo> monitors) {
    std::size_t primary = 0;
    for (std::size_t i = 0; i < monitors.size(); ++i)
        if (monitors[i].primary)
            primary = i;
    const auto index = settings.monitor_index;
    const bool in_range =
        index && *index >= 0 && static_cast<std::size_t>(*index) < monitors.size();
    if (!settings.monitor.empty()) {
        std::size_t matches = 0, match = 0;
        for (std::size_t i = 0; i < monitors.size(); ++i) {
            if (monitors[i].name != settings.monitor)
                continue;
            // Two identical monitors: the stored position tells them apart.
            if (in_range && static_cast<std::size_t>(*index) == i)
                return {i, false};
            if (matches++ == 0)
                match = i;
        }
        if (matches)
            return {match, matches > 1};
        return {primary, true};
    }
    if (in_range)
        return {static_cast<std::size_t>(*index), false};
    return {primary, index.has_value()};
}

bool window_fits(render::Extent size, const MonitorInfo &monitor,
                 render::Extent decorations) noexcept {
    return size.width + decorations.width <= monitor.usable.width &&
           size.height + decorations.height <= monitor.usable.height;
}

render::Extent largest_fitting_window(const MonitorInfo &monitor, render::Extent decorations,
                                      render::Extent wanted) noexcept {
    auto result = window_sizes.front();
    if (std::ranges::find(wide_window_sizes, wanted) != wide_window_sizes.end()) {
        for (const auto size : wide_window_sizes)
            if (window_fits(size, monitor, decorations) &&
                size.width * size.height > result.width * result.height)
                result = size;
        return result;
    }
    for (const auto size : window_sizes)
        if (window_fits(size, monitor, decorations))
            result = size;
    return result;
}

} // namespace mcr::app

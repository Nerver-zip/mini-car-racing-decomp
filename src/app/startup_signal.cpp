#include "mcr/app/startup_signal.hpp"

#include <array>

namespace mcr::app {
namespace {
constexpr std::array<std::string_view, 5> names{"pending", "starting", "ready", "failed", "exited"};
}

StartupReport parse_startup_signal(std::string_view text) {
    StartupReport report;
    for (std::size_t end; (end = text.find('\n')) != std::string_view::npos;
         text.remove_prefix(end + 1)) {
        auto line = text.substr(0, end);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        const auto space = line.find(' ');
        const auto word = line.substr(0, space);
        for (std::size_t i = 1; i < names.size(); ++i) {
            if (word != names[i])
                continue;
            report.state = static_cast<StartupState>(i);
            report.detail = space == std::string_view::npos ? "" : line.substr(space + 1);
            if (report.state == StartupState::ready) {
                report.was_ready = true;
                report.placement = report.detail;
            }
        }
    }
    return report;
}

StartupSignal::StartupSignal(const std::filesystem::path &path)
    : file_(path, std::ios::binary | std::ios::app) {}

void StartupSignal::report(StartupState state, std::string_view detail) {
    if (!file_.is_open())
        return;
    std::string line(names[static_cast<std::size_t>(state)]);
    if (!detail.empty()) {
        line += ' ';
        for (const char c : detail.substr(0, 2000))
            line += c == '\n' || c == '\r' ? ' ' : c;
    }
    line += '\n';
    file_ << line << std::flush;
}

} // namespace mcr::app

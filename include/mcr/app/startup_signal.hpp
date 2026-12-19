#pragma once

// Optional progress report from the game to whoever started it
// (--ready-signal FILE). The game appends one line per step; a reader uses
// only lines that end in a newline, so a torn write is never misread.
//
//   starting
//   ready <where the window is>
//   failed <reason>
//   exited <code>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace mcr::app {

enum class StartupState { pending, starting, ready, failed, exited };

struct StartupReport {
    StartupState state{StartupState::pending};
    bool was_ready{};      // a ready line was seen at any point
    std::string detail;    // the rest of the last line
    std::string placement; // the rest of the ready line
};

[[nodiscard]] StartupReport parse_startup_signal(std::string_view text);

class StartupSignal {
  public:
    StartupSignal() = default;
    explicit StartupSignal(const std::filesystem::path &path);
    void report(StartupState state, std::string_view detail = {});
    [[nodiscard]] bool active() const noexcept { return file_.is_open(); }

  private:
    std::ofstream file_;
};

} // namespace mcr::app

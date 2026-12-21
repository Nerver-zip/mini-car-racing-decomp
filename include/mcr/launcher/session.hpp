#pragma once

// One launch of the game from Play to exit.

#include "mcr/app/display_settings.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/startup_signal.hpp"
#include "mcr/launcher/installation.hpp"
#include "mcr/platform/process.hpp"

#include <chrono>
#include <optional>
#include <string>

namespace mcr::launcher {

enum class GameState : std::uint8_t {
    starting,  // the process runs; no picture yet
    ready,     // the first picture is on screen
    finished,  // ended normally after it was ready
    failed,    // never became ready, or crashed
    cancelled, // the player stopped a start
};

class GameSession {
  public:
    using Clock = std::chrono::steady_clock;

    // Starts the active game version of a verified installation. Counts an
    // attempt when the version is on trial. Throws LauncherError{busy} when
    // a game already runs.
    [[nodiscard]] static GameSession start(Installation &installation,
                                           const app::DisplaySettings &display,
                                           const std::filesystem::path &user_dir,
                                           app::Experience experience = app::Experience::classic,
                                           app::EnhancedProgress progress =
                                               app::EnhancedProgress::separate);

    // Cheap; call it every frame. Confirms a version on trial when its first
    // picture appears.
    GameState poll(Installation &installation, Clock::time_point now = Clock::now());
    // Stop a game that has not reported ready. A running race is never
    // stopped from here. The start does not count against a new version.
    void cancel(Installation &installation);

    [[nodiscard]] GameState state() const noexcept { return state_; }
    // The start takes unusually long; the interface offers to stop it.
    [[nodiscard]] bool slow(Clock::time_point now = Clock::now()) const noexcept;
    [[nodiscard]] const std::string &problem() const noexcept { return problem_; }
    [[nodiscard]] const std::string &placement() const noexcept { return report_.placement; }
    [[nodiscard]] std::optional<int> exit_code() const noexcept { return exit_code_; }
    [[nodiscard]] const std::string &version() const noexcept { return version_; }

    static constexpr std::chrono::seconds slow_after{20};
    static constexpr std::chrono::seconds give_up_after{90};

  private:
    explicit GameSession(platform::Process process) : process_(std::move(process)) {}
    platform::Process process_;
    std::filesystem::path signal_, log_;
    Clock::time_point started_;
    GameState state_{GameState::starting};
    app::StartupReport report_;
    std::string version_, problem_;
    std::optional<int> exit_code_;
};

// What to do with a version that is on trial, given how its starts ended.
enum class TrialVerdict : std::uint8_t {
    keep,
    revert, // two starts in a row never reached a picture
};
[[nodiscard]] TrialVerdict judge_trial(const Selection &selection) noexcept;
inline constexpr std::uint32_t max_trial_starts = 2;

// After a failed start of a version on trial, or when a trial ran out
// because the computer stopped: go back to the version before it. Returns
// the version that was rejected.
std::optional<std::string> recover_game(Installation &installation, bool start_failed);

} // namespace mcr::launcher

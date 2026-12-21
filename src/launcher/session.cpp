#include "mcr/launcher/session.hpp"

#include "mcr/platform/files.hpp"

namespace mcr::launcher {
namespace fs = std::filesystem;

GameSession GameSession::start(Installation &installation, const app::DisplaySettings &display,
                               const fs::path &user_dir, app::Experience experience,
                               app::EnhancedProgress progress) {
    using Kind = LauncherError::Kind;
    const auto program = installation.program(Component::game);
    if (installation.game_running())
        throw LauncherError(Kind::busy, "The game is already running.");
    std::error_code error;
    if (!fs::is_regular_file(program, error))
        throw LauncherError(Kind::damaged, "The game's program file is missing. Choose Repair.",
                            platform::utf8(program));
    // A name per start: a leftover file cannot look like this start.
    const auto logs = user_dir / "logs";
    fs::create_directories(logs);
    for (fs::directory_iterator it(logs, error), end; !error && it != end; it.increment(error))
        if (it->path().extension() == ".signal") {
            std::error_code ignored;
            fs::remove(it->path(), ignored);
        }
    static std::uint32_t serial = 0;
    const auto signal = logs / ("start-" + std::to_string(platform::process_id()) + '-' +
                                std::to_string(++serial) + ".signal");
    const auto log = logs / "game.log";
    auto arguments = app::display_arguments(display);
    if (experience == app::Experience::enhanced)
        arguments.insert(arguments.end(), {"--experience", "enhanced"});
    // Separate progress is the game's default and stays implicit, so an
    // Enhanced game without the classic-progress capability still starts.
    if (app::shares_classic_progress(experience, progress))
        arguments.insert(arguments.end(), {"--progress", "classic"});
    arguments.insert(arguments.end(), {"--ready-signal", platform::utf8(signal)});
    installation.begin_trial(Component::game);
    GameSession session([&] {
        try {
            return platform::Process::start({program, arguments, program.parent_path(), log});
        } catch (const platform::FileError &failure) {
            throw LauncherError(Kind::health, "The game could not be started.", failure.what());
        }
    }());
    session.signal_ = signal;
    session.log_ = log;
    session.started_ = Clock::now();
    session.version_ = installation.record().game.active;
    return session;
}

GameState GameSession::poll(Installation &installation, Clock::time_point now) {
    if (state_ != GameState::starting && state_ != GameState::ready)
        return state_;
    // Ended first, then read: a last report is never missed.
    const auto code = process_.poll();
    const bool was_ready = report_.was_ready;
    if (const auto text = platform::read_text(signal_, 64U * 1024U))
        report_ = app::parse_startup_signal(*text);
    if (report_.was_ready && !was_ready) {
        state_ = GameState::ready;
        try {
            installation.confirm(Component::game);
        } catch (const std::exception &) {
            // The race goes on; the next start confirms it.
        }
    }
    if (code) {
        exit_code_ = code;
        std::error_code ignored;
        fs::remove(signal_, ignored);
        if (report_.was_ready && *code == 0) {
            state_ = GameState::finished;
        } else {
            state_ = GameState::failed;
            problem_ = report_.state == app::StartupState::failed && !report_.detail.empty()
                           ? report_.detail
                       : report_.was_ready ? "The game closed unexpectedly."
                                           : "The game closed before it could show a picture.";
        }
    } else if (!report_.was_ready && now - started_ > give_up_after) {
        process_.stop();
        state_ = GameState::failed;
        problem_ = "The game did not show a picture in time and was stopped.";
    }
    return state_;
}

void GameSession::cancel(Installation &installation) {
    if (state_ != GameState::starting)
        return;
    process_.stop();
    exit_code_ = process_.poll();
    std::error_code ignored;
    fs::remove(signal_, ignored);
    state_ = GameState::cancelled;
    installation.forget_trial_start(Component::game);
}

bool GameSession::slow(Clock::time_point now) const noexcept {
    return state_ == GameState::starting && now - started_ > slow_after;
}

TrialVerdict judge_trial(const Selection &selection) noexcept {
    return selection.trial && *selection.trial >= max_trial_starts ? TrialVerdict::revert
                                                                   : TrialVerdict::keep;
}

std::optional<std::string> recover_game(Installation &installation, bool start_failed) {
    const auto selection = installation.record().game;
    if (!selection.trial)
        return std::nullopt;
    if (!start_failed && judge_trial(selection) == TrialVerdict::keep)
        return std::nullopt;
    if (!installation.revert(Component::game, true))
        return std::nullopt;
    return selection.active;
}

} // namespace mcr::launcher

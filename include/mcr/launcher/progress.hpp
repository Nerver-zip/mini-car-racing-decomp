#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>

namespace mcr::launcher {

// A failure the player can act on. `what()` is the sentence shown to them;
// `detail` is for the local diagnostics file.
class LauncherError : public std::runtime_error {
  public:
    enum class Kind {
        other,
        missing_source,   // the media or folder is not there (any more)
        unsupported_data, // not the supported Asphalt Duell files
        destination,      // the chosen folder cannot be used
        no_space,
        permission,
        network,
        untrusted, // a signature, hash, target or version check failed
        damaged,   // files of this installation are missing or changed
        busy,      // the game or another launcher is using it
        health,    // an installed version does not run here
        profile,   // saves belong to a newer version
    };
    LauncherError(Kind kind, const std::string &message, std::string detail = {})
        : std::runtime_error(message), kind(kind), detail(std::move(detail)) {}
    Kind kind;
    std::string detail;
};

// Thrown at a safe point after the player pressed Cancel.
struct Cancelled {};

// Written by one worker, read by the interface every frame.
class ProgressSink {
  public:
    struct Snapshot {
        std::string label;     // "Copying game data"
        std::uint64_t done{};  // bytes
        std::uint64_t total{}; // 0 while the amount is unknown
        bool can_cancel{};
    };

    void phase(std::string label, std::uint64_t total = 0, bool can_cancel = true) {
        {
            const std::lock_guard lock(mutex_);
            state_ = {std::move(label), 0, total, can_cancel};
        }
        check();
    }
    void advance(std::uint64_t done) {
        {
            const std::lock_guard lock(mutex_);
            state_.done = done;
        }
        check();
    }
    // Throws Cancelled, unless the current phase must run to its end.
    void check() const {
        const std::lock_guard lock(mutex_);
        if (cancel_ && state_.can_cancel)
            throw Cancelled{};
    }
    void cancel() noexcept { cancel_ = true; }
    [[nodiscard]] bool cancelling() const noexcept { return cancel_; }
    [[nodiscard]] Snapshot snapshot() const {
        const std::lock_guard lock(mutex_);
        return state_;
    }

  private:
    mutable std::mutex mutex_;
    Snapshot state_{};
    std::atomic<bool> cancel_{};
};

} // namespace mcr::launcher

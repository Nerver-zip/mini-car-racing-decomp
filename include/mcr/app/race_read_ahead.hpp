#pragma once

#include "mcr/app/enhancements.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace mcr::app {

struct FrontendNavigationState;
class RaceSession;

// The archive entries whose enhanced pictures the next race shows first, the
// largest ones first. Nothing on a screen that does not lead to a race of the
// Championship or the World Tour.
[[nodiscard]] std::optional<std::vector<std::size_t>>
next_race_pictures(const FrontendNavigationState &state, const RaceSession &races);

// A race reads the enhanced pictures of its course after Start, 30 MB and more.
// From a hard disk that takes up to a second. This reads the same files while
// the player is still in the menu, so that the system has them in memory. The
// game itself keeps nothing, and a race does not depend on it.
class RaceReadAhead {
  public:
    explicit RaceReadAhead(EnhancedGraphics graphics);
    ~RaceReadAhead();
    RaceReadAhead(const RaceReadAhead &) = delete;
    RaceReadAhead &operator=(const RaceReadAhead &) = delete;

    // Takes the place of what was asked for before. The same entries again
    // change nothing.
    void want(std::vector<std::size_t> resources);
    // Leaves the disk to the race. Does not wait.
    void stop() { want({}); }

    struct Progress {
        std::size_t files{};
        std::uint64_t bytes{};
        bool idle{true};
    };
    [[nodiscard]] Progress progress() const;

  private:
    void work();
    [[nodiscard]] bool current(std::uint64_t request) const;
    void read(std::size_t resource, std::uint64_t request);

    const EnhancedGraphics graphics_;
    mutable std::mutex lock_;
    std::condition_variable changed_;
    std::vector<std::size_t> wanted_;
    std::uint64_t request_{};
    Progress progress_;
    bool end_{};
    std::thread worker_; // only with enhanced pictures
};

} // namespace mcr::app

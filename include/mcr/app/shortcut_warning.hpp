#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mcr::simulation {
class RaceDrivers;
class TimeTrialSession;
struct OriginalVehicleState;
struct TimeTrialConfig;
} // namespace mcr::simulation

namespace mcr::app {

// The lines of a course, by their way along the lap. A gate is a line that has
// to be crossed: every checkpoint in turn, and last the finish.
struct ShortcutRoute {
    ShortcutRoute() = default;
    explicit ShortcutRoute(const simulation::TimeTrialConfig &course);

    std::int32_t lap{};              // the length of a lap, 0 for a course without a route
    struct Line {
        std::int32_t place{};       // way from the finish
        std::int32_t checkpoints{}; // before it, or up to it if it is one
    };
    std::vector<Line> lines;
    std::vector<std::int32_t> gates; // the place of each gate, in order
};

// Tells whether one driver has cut past a gate and should go back. This is not
// a rule of the original: it reads what the original's rules have decided, and
// nothing in a race may depend on it. See docs/SHORTCUT-WARNING.md.
class ShortcutWatch {
  public:
    // A driver after a finished tick.
    struct Frame {
        std::int32_t line{-1};       // crossed last, -1 before the first
        std::int32_t checkpoints{};  // counted in this lap
        std::int32_t laps{-1};       // counted crossings of the finish
        bool grounded{true};
        bool driving{true};          // neither destroyed nor finished
    };

    void step(const ShortcutRoute &route, const Frame &frame) noexcept;
    [[nodiscard]] bool visible() const noexcept { return visible_; }

  private:
    // Lines crossed one after the other beyond the missed gate before the
    // driver is told. Single ones may belong to a neighbouring road. The car
    // must have touched the ground there: it may be flying over another road.
    static constexpr int certain = 3;

    void cross(const ShortcutRoute &route, const Frame &frame) noexcept;

    std::int32_t place_{};  // of the last line
    std::int32_t beyond_{}; // way from the next gate to that line, negative before the gate
    // The cut past that gate: how far before the gate the car left its road, or a
    // lap if it cannot drive back there, and `beyond_` where it arrived.
    std::int32_t left_{}, joined_{};
    std::int32_t line_{-1}, checkpoints_{}, laps_{-1};
    int evidence_{};
    bool touched_{}, flown_{};
    bool visible_{}, started_{};
};

// The warnings of a whole race. Looks at every confirmed tick once.
class ShortcutWarnings {
  public:
    void step(const simulation::RaceDrivers &race);
    void step(const simulation::TimeTrialSession &trial, const simulation::OriginalVehicleState &car);
    void restart() noexcept { watches_.clear(); }
    [[nodiscard]] bool visible(std::size_t row) const noexcept {
        return row < watches_.size() && watches_[row].visible();
    }

  private:
    void prepare(const simulation::TimeTrialConfig &course, std::size_t drivers);

    ShortcutRoute route_;
    std::vector<ShortcutWatch> watches_;
};

} // namespace mcr::app

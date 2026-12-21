#pragma once

#include "mcr/app/gamepad.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace mcr::app {

struct FrontendNavigationState;
enum class FrontendAction : std::uint8_t;

// Controller conveniences on the existing menu templates. Keyboard Escape
// and Tab keep their original per-screen behavior.
[[nodiscard]] std::optional<FrontendAction>
gamepad_back_button(const FrontendNavigationState &state) noexcept;
[[nodiscard]] std::optional<FrontendAction> gamepad_garage_row(const FrontendNavigationState &state,
                                                               FrontendAction current,
                                                               GamepadAction direction) noexcept;

// Each seat navigates the shared menu with its own bindings. A screen gets at
// most one action from a poll, even if two players press Confirm together.
class GamepadNavigation {
  public:
    using Time = std::chrono::steady_clock::time_point;
    struct Press {
        GamepadAction action;
        bool repeat;
    };

    [[nodiscard]] std::optional<Press>
    sample(const std::array<GamepadSettings, 4> &players,
           const std::array<const GamepadDeviceSnapshot *, 4> &assigned, Time now) noexcept;

    // Releasing a held racing trigger must never be necessary to navigate.
    // Only a control held across the transition waits for its own release.
    void reset() noexcept { seats_ = {}; }
    [[nodiscard]] Time next_repeat() const noexcept;

  private:
    struct Seat {
        std::int32_t instance{-1};
        std::uint32_t held{};
        std::optional<GamepadAction> direction;
        Time repeat_at{};
    };
    std::array<Seat, 4> seats_{};
};

} // namespace mcr::app

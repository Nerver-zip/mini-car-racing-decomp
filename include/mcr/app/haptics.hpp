#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace mcr::simulation {
struct OriginalVehicleState;
struct FunRefillState;
} // namespace mcr::simulation

namespace mcr::app {

struct Rumble {
    std::uint16_t low{}, high{};
    bool operator==(const Rumble &) const = default;
};

// One observer per locally controlled car. Sample only after a completed
// 120 Hz update. An empty optional means keep playing the previous command.
// Zeroes mean stop. Dropping this object drops all history and pending pulses.
class RaceHaptics {
  public:
    [[nodiscard]] std::optional<Rumble> step(const simulation::OriginalVehicleState &car,
                                             const simulation::FunRefillState *equipment,
                                             int strength) noexcept;

  private:
    struct Sample {
        bool active{}, airborne{}, boost{}, sliding{}, dirt{};
        int health{};
        double vertical{};
        std::array<std::uint32_t, 4> ammunition{};
    };
    std::optional<Sample> last_;
    struct Pulse {
        int age{}, ticks{}, cooldown{};
        float low{}, high{};
    };
    Pulse impact_, boost_, recoil_, tires_;
    bool playing_{};
    int refresh_{};
};

} // namespace mcr::app

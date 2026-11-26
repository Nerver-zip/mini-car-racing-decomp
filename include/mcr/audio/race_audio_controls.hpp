#pragma once
#include <cstdint>

namespace mcr::audio {
struct RaceLoopInputs {
    double velocity_x{}, velocity_y{};
    float throttle_target{}, nominal_speed{}, slip{};
    std::int32_t engine_base_hz{30870};
    bool active{true}, grounded{true}, boosted{};
};
struct RaceLoopOutputs {
    bool engine_active{}, skid_active{};
    std::int32_t engine_frequency{};
    std::uint8_t engine_volume{}, skid_volume{};
};
// FUN_0040c280 audio control reconstruction; x87 operation ordering and
// original state integration still require runtime comparison.
class RaceAudioControls {
public:
    [[nodiscard]] RaceLoopOutputs step(const RaceLoopInputs& input) noexcept;
    void reset() noexcept { rpm_ = 1000.0F; gear_ = 0; skid_active_ = false; skid_volume_ = 0; }
private:
    float rpm_{1000.0F};
    std::int32_t gear_{};
    bool skid_active_{};
    std::uint8_t skid_volume_{};
};
} // namespace mcr::audio

#pragma once
#include <cstdint>

namespace mcr::audio {
// FUN_00421320 / FUN_004201b0 (pinned executable RVA 0x21320 / 0x201b0).
// Caller supplies the original shared RNG draw only when due() is true.
// This models the event schedule; it does not own or reconstruct the RNG.
class RecordSoundSchedule {
public:
    // Returns true when the non-record finish sound should be queued now.
    bool finish(std::int32_t best_ticks, std::int32_t total_ticks,
                std::int32_t coordinator_tick) noexcept {
        remaining_ = 0;
        if (best_ticks < 0) best_ticks = 0x40000000;
        if (best_ticks <= total_ticks) return true;
        remaining_ = 10;
        deadline_ = coordinator_tick;
        return false;
    }
    [[nodiscard]] bool due(std::int32_t tick) const noexcept {
        return remaining_ > 0 && deadline_ < tick;
    }
    // A draw from FUN_0044fcb0 is always in [0,32767].
    bool consume(std::int32_t tick, std::uint16_t draw) noexcept {
        if (!due(tick) || draw > 32767U) return false;
        --remaining_;
        deadline_ = static_cast<std::int64_t>(tick) + 40 +
                    (static_cast<std::int32_t>(draw) * 120 / 32767) / 3;
        return true;
    }
private:
    std::int64_t deadline_{-1};
    int remaining_{};
};
struct RaceLoopInputs {
    double velocity_x{}, velocity_y{};
    float throttle_target{}, nominal_speed{}, slip{};
    std::int32_t engine_base_hz{30870};
    bool active{true}, grounded{true}, boosted{}, emp_jammed{};
};
struct RaceLoopOutputs {
    bool engine_active{}, skid_active{}, nitro_active{}, emp_active{};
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

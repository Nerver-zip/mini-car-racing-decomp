#include "mcr/audio/race_audio_controls.hpp"
#include <algorithm>
#include <cmath>

namespace mcr::audio {
RaceLoopOutputs RaceAudioControls::step(const RaceLoopInputs& in) noexcept {
    RaceLoopOutputs out;
    if (!in.active) skid_active_ = false;
    if (!in.active || !std::isfinite(in.nominal_speed) || in.nominal_speed <= 0 ||
        !std::isfinite(in.throttle_target) || !std::isfinite(in.slip) ||
        !std::isfinite(in.velocity_x) || !std::isfinite(in.velocity_y) ||
        in.engine_base_hz < 10000) return out;
    out.nitro_active = in.boosted;
    out.emp_active = in.emp_jammed;
    if (in.grounded && in.slip > 5.0F) {
        const float level = in.slip / 30.0F - 0.4F;
        // 0x40c489..0x40c498 skips both start and stop when negative;
        // retain the prior record state and gain in that band.
        if (level >= 0.0F) {
            skid_active_ = true;
            skid_volume_ = static_cast<std::uint8_t>(std::min(level, 1.0F) * 178.5F);
        }
    } else {
        skid_active_ = false;
    }
    out.skid_active = skid_active_;
    out.skid_volume = skid_volume_;
    const float speed = std::min(static_cast<float>(std::hypot(in.velocity_x, in.velocity_y)), in.nominal_speed);
    const float throttle = std::abs(in.throttle_target);
    if (throttle > 0.0F && speed > in.nominal_speed * 0.7) {
        rpm_ += throttle * 25.0F;
        if (gear_ < 5 && rpm_ >= 8000.0F) {
            ++gear_;
            rpm_ = static_cast<float>(gear_) * 1000.0F;
        }
        rpm_ = std::min(rpm_, 8000.0F);
    } else {
        gear_ = static_cast<std::int32_t>(speed * 5.0F / in.nominal_speed + 0.5);
        rpm_ = std::max(1500.0F, speed / in.nominal_speed * 8000.0F);
    }
    if (!in.grounded && throttle > 0.0F) { rpm_ = 9000.0F; gear_ = 5; }
    if (in.throttle_target < 0.0F) { rpm_ = std::min(rpm_, 4000.0F); gear_ = 0; }
    if (in.boosted) { rpm_ = 8000.0F; gear_ = 5; }
    out.engine_active = true;
    out.engine_frequency = 10000 + static_cast<std::int32_t>((rpm_ / 8000.0) * (in.engine_base_hz - 10000));
    const auto volume = (static_cast<std::int64_t>(out.engine_frequency + 10000) * 1785 / 10) /
                        (in.engine_base_hz + 10000);
    out.engine_volume = static_cast<std::uint8_t>(std::clamp<std::int64_t>(volume, 0, 255));
    return out;
}
} // namespace mcr::audio

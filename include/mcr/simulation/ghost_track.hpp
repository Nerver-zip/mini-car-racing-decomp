#pragma once

// Time Trial ghost: recording, promotion and playback of the best run of one
// stay on a course. Evidence: analysis/evidence/FRONTEND-GHOST.md
// (FUN_0040e960, FUN_0040e6c0, FUN_00422290).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "mcr/simulation/original_physics.hpp"

namespace mcr::simulation {

// 0x30d40 bytes of 16-byte records.
inline constexpr std::size_t kGhostCapacity = 12'500U;
inline constexpr std::uint64_t kGhostTicksPerRecord = 4U;

// The original record. Bytes 13 and 14 are not reproduced: the second render
// pass that reads them is skipped for the ghost.
struct GhostRecord {
    std::array<std::int16_t, 3U> position{};  // thousandths
    std::int16_t height{};
    std::uint8_t yaw{};  // relative to pi/2
    std::uint8_t pitch{};
    std::uint8_t roll{};
    std::uint8_t steer{};
    std::uint8_t spin{};
    std::uint8_t layer{0xffU};  // bit 7: nothing is drawn
};

struct GhostPose {
    std::array<float, 3U> position{};
    float yaw{};  // radians relative to pi/2
    float pitch{};
    float roll{};
    float steer{};
    float spin{};
    std::uint8_t layer{};
};

// `camera_center` is the model's `+0x7dc` scalar. A destroyed car yields the
// not-drawn marker.
[[nodiscard]] GhostRecord encode_ghost_record(const OriginalVehicleState& car,
                                              float camera_center) noexcept;

class GhostTrack {
public:
    // Start or restart of a race: recording starts over; the best run stays.
    void begin_race();
    // Called once per race tick; the last tick of each group of four wins.
    void record(std::uint64_t race_tick, const GhostRecord& record) noexcept;
    // "Race again" on the finish box: the finished run replaces the ghost when
    // it is the first one or strictly faster than the best so far.
    bool promote_on_race_again(std::int32_t total_ticks);
    [[nodiscard]] bool has_ghost() const noexcept { return best_total_ > 0; }
    // Pose of the ghost at a race tick; empty without a ghost or while the
    // recorded car was destroyed.
    [[nodiscard]] std::optional<GhostPose> sample(std::uint64_t race_tick) const noexcept;

private:
    std::vector<GhostRecord> recording_;
    std::vector<GhostRecord> best_;
    std::size_t recording_index_{};  // `+0xa58`, index of the last tick
    std::size_t best_end_{};         // `[+0x413fc]`
    std::int32_t best_total_{};
};

}  // namespace mcr::simulation

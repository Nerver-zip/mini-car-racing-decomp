#include "mcr/simulation/ghost_track.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace mcr::simulation {
namespace {

// FUN_00451f30 truncates toward zero; the stores keep the low bits.
[[nodiscard]] std::int64_t truncate(double value) noexcept {
    return std::isfinite(value) && std::abs(value) < 1.0e15
        ? static_cast<std::int64_t>(value) : 0;
}

[[nodiscard]] std::uint8_t low_byte(double value) noexcept {
    return static_cast<std::uint8_t>(static_cast<std::uint64_t>(truncate(value)));
}

constexpr double half_pi = 1.5707963705062866;  // 0x45c508
constexpr double angle_pi = 3.141592502593994;   // 0x45c468

[[nodiscard]] std::uint8_t double_angle_byte(double radians) noexcept {
    return low_byte(radians / 2.0 / angle_pi * 255.89999389648438);
}

[[nodiscard]] std::uint8_t float_angle_byte(float radians) noexcept {
    return low_byte(static_cast<double>(radians) / 2.0 / angle_pi * 255.99989318847656);
}

// Playback angle of a byte: `(b << 8) * 0x45cfac` and `b * 0x45cfa8`.
[[nodiscard]] float word_angle(std::uint8_t value) noexcept {
    return static_cast<float>(value << 8U) * 9.587379463482648e-05F;
}

[[nodiscard]] float byte_angle(std::uint8_t value) noexcept {
    return static_cast<float>(value) * 0.02454369142651558F;
}

}  // namespace

GhostRecord encode_ghost_record(const OriginalVehicleState& car,
                                float camera_center) noexcept {
    GhostRecord record;
    if (!car.car_active) return record;
    const std::array<double, 3U> position{car.pos_x, car.pos_y, car.pos_z};
    const std::array<double, 3U> forward{car.forward_x, car.forward_y, car.forward_z};
    std::array<float, 3U> anchor{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        anchor[axis] = static_cast<float>(
            static_cast<float>(position[axis]) -
            static_cast<float>(forward[axis]) * camera_center);
        record.position[axis] = static_cast<std::int16_t>(
            static_cast<std::uint16_t>(truncate(static_cast<double>(anchor[axis]) * 1000.0)));
    }
    record.height = static_cast<std::int16_t>(static_cast<std::uint16_t>(
        truncate((static_cast<double>(anchor[2]) - car.ground_z) * 1000.0)));
    record.yaw = double_angle_byte(car.yaw - half_pi);
    record.pitch = double_angle_byte(car.pitch);
    record.roll = double_angle_byte(car.roll);
    record.steer = float_angle_byte(car.visual_steer_angle);
    record.spin = float_angle_byte(car.wheel_spin);
    record.layer = static_cast<std::uint8_t>(car.surface_material) & 0x7fU;
    return record;
}

void GhostTrack::begin_race() {
    recording_.assign(kGhostCapacity, GhostRecord{});
    recording_index_ = 0U;
}

void GhostTrack::record(std::uint64_t race_tick, const GhostRecord& record) noexcept {
    recording_index_ = static_cast<std::size_t>(race_tick / kGhostTicksPerRecord);
    if (recording_index_ < recording_.size()) recording_[recording_index_] = record;
}

bool GhostTrack::promote_on_race_again(std::int32_t total_ticks) {
    if (total_ticks <= 0 || (has_ghost() && best_total_ <= total_ticks)) return false;
    best_ = recording_;
    // The original keeps the unclamped index; runs beyond the buffer are bounded.
    best_end_ = std::min(recording_index_, best_.size());
    best_total_ = total_ticks;
    return true;
}

std::optional<GhostPose> GhostTrack::sample(std::uint64_t race_tick) const noexcept {
    if (!has_ghost() || best_end_ == 0U) return std::nullopt;
    const auto index = static_cast<std::size_t>(std::min<std::uint64_t>(
        race_tick / kGhostTicksPerRecord, best_end_ - 1U));
    const auto& here = best_[index];
    if ((here.layer & 0x80U) != 0U) return std::nullopt;
    GhostPose pose;
    for (std::size_t axis = 0; axis < 3U; ++axis)
        pose.position[axis] = static_cast<float>(here.position[axis]) / 1000.0F;
    // Only the position is interpolated, toward a valid next record.
    const auto phase = static_cast<unsigned>(race_tick % kGhostTicksPerRecord);
    if (phase != 0U && index + 1U < best_end_ && (best_[index + 1U].layer & 0x80U) == 0U) {
        const float weight = static_cast<float>(phase) / 4.0F;
        for (std::size_t axis = 0; axis < 3U; ++axis) {
            pose.position[axis] = (1.0F - weight) * pose.position[axis] +
                static_cast<float>(best_[index + 1U].position[axis]) * weight / 1000.0F;
        }
    }
    pose.yaw = word_angle(here.yaw);
    pose.pitch = word_angle(here.pitch);
    pose.roll = word_angle(here.roll);
    pose.steer = byte_angle(here.steer);
    pose.spin = byte_angle(here.spin);
    pose.layer = here.layer;
    return pose;
}

}  // namespace mcr::simulation

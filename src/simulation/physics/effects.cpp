#include "numeric.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

using physics::kOriginalRandomMaximum;
using physics::store_x87_float;

namespace {

constexpr std::uint32_t kOriginalSkidReplacementRange = 4000U;

} // namespace

void SkidMarkPool::add_segment(const SkidMarkSegment& segment) {
    auto stored = segment;
    stored.render_sequence = next_render_sequence_++;
    pending_segments_.push_back(stored);
    if (segments_.size() < kOriginalSkidMarkPoolCapacity) {
        segments_.push_back(stored);
        return;
    }
    // The draw transform follows FUN_00439850 at VA 0x439919–0x43993f:
    // floor(4000 * draw / 32767), matching its signed x86 magic division.
    // The native pool keeps a private deterministic stream; the original uses
    // the shared DAT_00470c4c stream, so its draw sequence is not reproduced.
    rng_state_ = rng_state_ * 214013U + 2531011U;
    const std::uint32_t draw = (rng_state_ >> 16U) & kOriginalRandomMaximum;
    const std::size_t slot = static_cast<std::size_t>(
        kOriginalSkidReplacementRange * draw / kOriginalRandomMaximum);
    segments_[slot] = stored;
}

void SkidMarkPool::step_lifetimes(std::int16_t elapsed_ticks) {
    std::size_t i = 0;
    while (i < segments_.size()) {
        segments_[i].lifetime =
            static_cast<std::int16_t>(segments_[i].lifetime - elapsed_ticks);
        if (segments_[i].lifetime < 0) {
            segments_[i] = segments_.back();
            segments_.pop_back();
        } else {
            ++i;
        }
    }
}

void SkidMarkPool::clear() noexcept {
    segments_.clear();
    pending_segments_.clear();
    next_render_sequence_ = 0U;
    ++render_generation_;
}

std::vector<SkidMarkSegment> SkidMarkPool::take_emitted_segments() noexcept {
    std::vector<SkidMarkSegment> emitted;
    emitted.swap(pending_segments_);
    return emitted;
}

void OriginalSmokePool::start_versus(std::size_t participants) noexcept {
    clear();
    reserve_participant_emitters(participants);
    // 0x412fb4 sets 2. One setup update precedes tick 0, whose recorded
    // post-update gate is 0 (V14). The first wheel pass sees 0, 2, 1 ...
    cursor_gate_ = 1;
    age_after_projectiles_ = true;
}

void OriginalSmokePool::reserve_participant_emitters(std::size_t participant_count) noexcept {
    reserved_emitters_ = std::min(participant_count, kEmitterCount / kWheelCount) * kWheelCount;
}

std::optional<std::size_t> OriginalSmokePool::allocate_dynamic() {
    // FUN_00412fd0 scans from the driver-reserved emitters to slot 79.
    for (std::size_t i = reserved_emitters_; i < kEmitterCount; ++i) {
        if (active_[i]) continue;
        slots_[i] = {};
        cursors_[i] = 0U;
        sequences_[i] = 0U;
        active_[i] = true;
        ++generation_;
        return i;
    }
    return std::nullopt;
}

void OriginalSmokePool::emit(std::size_t wheel, const OriginalSmokePuff& puff) {
    if (wheel >= kEmitterCount) return;
    // FUN_00413060 0x4130a0..0x4130ca: mark trail active, advance the per-wheel
    // ring cursor only when the shared gate (owner +0x62d4) is zero, wrapping at
    // 12 slots, then assign monotonic sequence (+0x138) on every call.
    active_[wheel] = true;
    if (cursor_gate_ == 0U) {
        cursors_[wheel] = (cursors_[wheel] + 1U) % kSlotsPerWheel;
    }
    auto stored = puff;
    stored.sequence = sequences_[wheel]++;
    slots_[wheel][cursors_[wheel]] = stored;
    ++generation_;
}

void OriginalSmokePool::emit_projectile(std::size_t emitter, const OriginalSmokePuff& puff) {
    if (age_after_projectiles_) return emit(emitter, puff);
    if (emitter >= kEmitterCount) return;
    active_[emitter] = true;
    // At this point the native coordinator already advanced gate 0 -> 2.
    // Reconstruct the Original's gate at the earlier projectile emission.
    if (cursor_gate_ == 2U)
        cursors_[emitter] = (cursors_[emitter] + 1U) % kSlotsPerWheel;
    auto stored = puff;
    stored.sequence = sequences_[emitter]++;
    if (stored.lifetime >= 0) --stored.lifetime;
    slots_[emitter][cursors_[emitter]] = stored;
    ++generation_;
}

void OriginalSmokePool::step_lifetimes(std::int16_t elapsed_ticks) {
    // FUN_00413220 0x413223..0x413245: the shared cursor gate cycles 2,1,0.
    for (std::int16_t t = 0; t < elapsed_ticks; ++t) {
        if (cursor_gate_ == 0U) {
            cursor_gate_ = 2U;
        } else {
            --cursor_gate_;
        }
    }
    for (std::size_t w = 0; w < kEmitterCount; ++w) {
        if (!active_[w]) continue;
        bool any_alive = false;
        for (auto& slot : slots_[w]) {
            if (slot.lifetime >= 0) {
                slot.lifetime =
                    static_cast<std::int16_t>(slot.lifetime - elapsed_ticks);
                if (slot.lifetime >= 0) any_alive = true;
            }
        }
        active_[w] = any_alive;
    }
}

void OriginalSmokePool::clear() noexcept {
    slots_ = {};
    cursors_ = {};
    sequences_ = {};
    active_ = {};
    cursor_gate_ = 0U;
    age_after_projectiles_ = false;
    ++generation_;
}

const OriginalSmokePuff* OriginalSmokePool::puff(std::size_t wheel,
                                                 std::size_t slot) const noexcept {
    if (wheel >= kEmitterCount || slot >= kSlotsPerWheel) return nullptr;
    return &slots_[wheel][slot];
}

std::vector<OriginalSmokePuff> OriginalSmokePool::alive_puffs() const {
    std::vector<OriginalSmokePuff> alive;
    for (const auto& wheel_slots : slots_) {
        for (const auto& slot : wheel_slots) {
            if (slot.lifetime >= 0) alive.push_back(slot);
        }
    }
    return alive;
}

std::vector<OriginalSmokePuff> OriginalSmokePool::wheel_trail_puffs(
    std::size_t wheel) const {
    std::vector<OriginalSmokePuff> trail;
    if (wheel >= kEmitterCount || !active_[wheel]) return trail;
    trail.reserve(kSlotsPerWheel);
    for (std::size_t offset = 0U; offset < kSlotsPerWheel; ++offset) {
        const auto slot_index =
            (cursors_[wheel] + kSlotsPerWheel - offset) % kSlotsPerWheel;
        const auto& slot = slots_[wheel][slot_index];
        if (slot.lifetime < 0) break;
        trail.push_back(slot);
    }
    return trail;
}

std::array<std::optional<std::array<float, 3U>>, OriginalSmokePool::kEmitterCount>
OriginalSmokePool::scene_sort_positions() const noexcept {
    std::array<std::optional<std::array<float, 3U>>, kEmitterCount> positions{};
    std::uint32_t total = 0U;
    for (std::size_t emitter = 0; emitter < kEmitterCount; ++emitter) {
        if (!active_[emitter]) continue;
        std::array<float, 3U> sum{};
        std::uint32_t local = 0U;
        for (const auto& puff : slots_[emitter]) {
            if (puff.lifetime < 0) continue;
            sum[0] += static_cast<float>(puff.x);
            sum[1] += static_cast<float>(puff.y);
            sum[2] += static_cast<float>(puff.z);
            ++total;
            ++local;
        }
        if (local != 0U) {
            positions[emitter] = std::array<float, 3U>{
                static_cast<float>(static_cast<double>(sum[0]) / total),
                static_cast<float>(static_cast<double>(sum[1]) / total),
                static_cast<float>(static_cast<double>(sum[2]) / total)};
        }
    }
    return positions;
}

std::array<float, 3U> original_low_health_emitter_source(
    const OriginalVehicleState& state, const std::array<float, 3U>& local) noexcept {
    const auto matrix = original_vehicle_rotation_matrix(state);
    const std::array<float, 3U> origin{static_cast<float>(state.pos_x),
        static_cast<float>(state.pos_y), static_cast<float>(state.pos_z)};
    std::array<float, 3U> source{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        long double value = static_cast<long double>(matrix[axis][2U]) * local[2U] +
                            static_cast<long double>(matrix[axis][1U]) * local[1U];
        value += static_cast<long double>(matrix[axis][0U]) * local[0U];
        value += static_cast<long double>(matrix[axis][3U]);
        source[axis] = store_x87_float(value + origin[axis]);
    }
    return source;
}

std::array<float, 3U> original_attached_effect_position(
    const OriginalVehicleState& state, float center_offset,
    const std::array<float, 3U>& local,
    const std::array<double, 3>* previous_render_anchor) noexcept {
    const auto matrix = state.movement_rotation ? *state.movement_rotation
                                                : original_vehicle_rotation_matrix(state);
    const std::array<double, 3U> pos{state.pos_x, state.pos_y, state.pos_z};
    const std::array<double, 3U> forward{state.forward_x, state.forward_y, state.forward_z};
    std::array<float, 3U> out{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        // 0x420ec3 updates only active origins before 0x420f5f. The camera
        // overwrites the local origin later, after the effect records exist.
        const float origin = !state.car_active && previous_render_anchor
            ? static_cast<float>((*previous_render_anchor)[axis])
            : store_x87_float(static_cast<long double>(static_cast<float>(pos[axis])) -
                  static_cast<long double>(static_cast<float>(forward[axis])) * center_offset);
        const float rotated = store_x87_float(static_cast<long double>(matrix[axis][2]) * local[2] +
            static_cast<long double>(matrix[axis][1]) * local[1] +
            static_cast<long double>(matrix[axis][0]) * local[0] + matrix[axis][3]);
        out[axis] = store_x87_float(static_cast<long double>(origin) + rotated);
    }
    return out;
}

void record_original_low_health_emitter(OriginalVehicleState& state,
                                        const OriginalVehicleParameters& params) noexcept {
    state.nitro_nozzle_base = params.nitro_nozzle_base;
    state.nitro_nozzle_lateral = params.nitro_nozzle_lateral;
    state.low_health_emitter_source = params.low_health_emitter_local
        ? std::optional{original_low_health_emitter_source(state, *params.low_health_emitter_local)}
        : std::nullopt;
    if (!state.low_health_emitter_source) return;
    for (std::size_t i = state.low_health_emitter_history.size() - 1U; i > 0U; --i)
        state.low_health_emitter_history[i] = state.low_health_emitter_history[i - 1U];
    state.low_health_emitter_history[0] = *state.low_health_emitter_source;
    if (state.low_health_emitter_history_size < state.low_health_emitter_history.size())
        ++state.low_health_emitter_history_size;
}

std::uint8_t original_offroad_dust_kind_for_theme(
    std::uint32_t course_theme) noexcept {
    // FUN_0040b460 (0x40b474..0x40b4c7): stack LUT for +0xa10 (course theme).
    constexpr std::array<std::uint8_t, 10U> kOffroadDustKindByTheme{
        2U, 4U, 2U, 2U, 2U, 2U, 2U, 2U, 2U, 5U,
    };
    return course_theme < kOffroadDustKindByTheme.size()
        ? kOffroadDustKindByTheme[course_theme]
        : 2U;
}

std::int16_t original_smoke_initial_lifetime(
    std::uint8_t kind, std::int32_t life_pct) noexcept {
    // FUN_00413060 (0x413068..0x413158): defaults `{100, 50, 70, 50, 70, 70}`.
    constexpr std::array<std::int32_t, 6U> kDefaultLifePct{
        100, 50, 70, 50, 70, 70,
    };
    const std::int32_t effective_pct = (life_pct == 0)
        ? (kind < kDefaultLifePct.size() ? kDefaultLifePct[kind] : 70)
        : life_pct;
    return static_cast<std::int16_t>((effective_pct * 24) / 100);
}

void emit_original_wheel_effects(
    OriginalVehicleState& state, const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks, OriginalSmokePool* smoke_pool,
    std::size_t emitter_base, std::uint64_t tick) noexcept {
    // 5. FUN_0040b460 (0x40b4ce..0x40b6a5): off-road dust / drift smoke / 4-wheel
    // skid-mark emission, gated by groundedness (+0x7a5 != 0).
    if (state.airborne_flag != 0U) {
        state.skidmark_active = 0U;
    } else {
        if ((state.face_flags & 1U) != 0U) {
            state.smoke_suppress_ticks = kOriginalOffroadSmokeSuppressTicks;
            state.skidmark_active = 0U;
        }
        // FUN_0040b870: unit planar velocity direction (defaults to (1, 0) at rest).
        const auto planar_dir = [&]() -> std::array<float, 2U> {
            const float planar_speed = static_cast<float>(
                std::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y));
            if (planar_speed == 0.0F) return {1.0F, 0.0F};
            return {static_cast<float>(state.vel_x) / planar_speed,
                    static_cast<float>(state.vel_y) / planar_speed};
        };

        if (state.smoke_suppress_ticks > 0) {
            --state.smoke_suppress_ticks;
            if (smoke_pool != nullptr) {
                const auto [dir_x, dir_y] = planar_dir();
                const auto life_pct = (state.smoke_suppress_ticks * 100) /
                                      kOriginalOffroadSmokeSuppressTicks;
                const auto dust_kind =
                    original_offroad_dust_kind_for_theme(world.course_theme());
                const auto lifetime =
                    original_smoke_initial_lifetime(dust_kind, life_pct);
                for (std::size_t w = 0; w < 4U; ++w) {
                    smoke_pool->emit(emitter_base + w, OriginalSmokePuff{
                        state.wheel_positions[w][0],
                        state.wheel_positions[w][1],
                        state.wheel_positions[w][2],
                        lifetime,
                        static_cast<std::uint8_t>(state.surface_material),
                        dir_x,
                        dir_y,
                        dust_kind,
                        0U,
                        tick,
                    });
                }
            }
            // 0x40b56e: jmp 0x40b6a5 — skip kind-1 drift smoke and skid marks.
        } else if (state.grip_state == 0U) {
            if (smoke_pool != nullptr &&
                state.slip_ratio > kOriginalDriftSmokeSlipThreshold) {
                const auto [dir_x, dir_y] = planar_dir();
                const auto lifetime = original_smoke_initial_lifetime(1U, 0);
                for (std::size_t w = 0; w < 4U; ++w) {
                    smoke_pool->emit(emitter_base + w, OriginalSmokePuff{
                        state.wheel_positions[w][0],
                        state.wheel_positions[w][1],
                        state.wheel_positions[w][2],
                        lifetime,
                        static_cast<std::uint8_t>(state.surface_material),
                        dir_x,
                        dir_y,
                        1U,
                        0U,
                        tick,
                    });
                }
            }
            if (state.slip_ratio > kOriginalSkidMarkSlipThreshold &&
                !state.spin_active) {
                if (state.skidmark_active == 0U) {
                    state.skidmark_active = 1U;
                } else if (skid_marks != nullptr) {
                    for (std::size_t w = 0; w < 4U; ++w) {
                        state.wheel_skid_active[w] ^= 1U;
                        skid_marks->add_segment(SkidMarkSegment{
                            state.prev_wheel_positions[w][0],
                            state.prev_wheel_positions[w][1],
                            state.prev_wheel_positions[w][2],
                            state.wheel_positions[w][0],
                            state.wheel_positions[w][1],
                            state.wheel_positions[w][2],
                            2400,
                            static_cast<std::uint8_t>(w),
                            state.wheel_skid_active[w] != 0U,
                            0U,
                            tick,
                            state.surface_material,
                            static_cast<std::uint8_t>(emitter_base / OriginalSmokePool::kWheelCount),
                        });
                    }
                }
            } else {
                state.skidmark_active = 0U;
            }
        } else {
            state.skidmark_active = 0U;
        }
    }
}

} // namespace mcr::simulation

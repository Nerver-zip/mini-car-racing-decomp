#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/cpu_driver.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace mcr::simulation {
namespace {

// x87 temporaries survive until the indicated DWORD stores. In particular
// the side projection is still on the stack when divided by the forward one.
using Wide = double;
struct Delta { float x, y; };

std::int32_t wrapped_subtract(std::int32_t left, std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(left) -
                                       static_cast<std::uint32_t>(right));
}

std::int32_t wrapped_multiply(std::int32_t left, std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(left) *
                                       static_cast<std::uint32_t>(right));
}

std::int32_t wrapped_increment(std::int32_t value) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(value) + 1U);
}

std::int32_t wrapped_decrement(std::int32_t value) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(value) - 1U);
}

// FUN_00404af0(1), instructions 0x404b6d..0x404ba3: the floating
// forward-vector expression is truncated by __ftol, then only its low word is
// retained. This path is deterministic and does not touch the game RNG.
double deterministic_fraction(double forward_x, double forward_y) noexcept {
    const double scaled = (forward_x * 687.0 + forward_y) * 65536.0;
    if (!std::isfinite(scaled) ||
        scaled <= static_cast<double>(std::numeric_limits<std::int64_t>::min()) ||
        scaled >= static_cast<double>(std::numeric_limits<std::int64_t>::max()))
        return 0.0;
    const auto truncated = static_cast<std::int64_t>(std::trunc(scaled));
    const auto low_word = static_cast<std::uint16_t>(static_cast<std::uint64_t>(truncated));
    return static_cast<double>(low_word) * static_cast<double>(1.0F / 65536.0F);
}

float deterministic_setup_fraction(std::int32_t route_count,
                                   std::span<const std::byte> route_records,
                                   std::uint32_t vehicle_pointer_low14) {
    constexpr std::size_t kRouteRecordBytes = 60U;
    if (route_count > 0 && route_records.size() <
            static_cast<std::size_t>(route_count) * kRouteRecordBytes)
        throw std::invalid_argument("truncated CPU setup route records");

    // FUN_00404af0(0), 0x404af8..0x404b6a. The initial x87 accumulator is the
    // binary32 pi constant. It samples one float from alternating positions of
    // each pair of 60-byte course records, using the signed route count / 2.
    double accumulator = static_cast<double>(std::bit_cast<float>(0x40490fdbU));
    const auto terms = route_count / 2; // x86 sequence truncates signed division by two
    for (std::int32_t i = 0; i < terms; ++i) {
        const auto record = static_cast<std::size_t>(i);
        const auto word = record * kRouteRecordBytes +
                          static_cast<std::size_t>(i & 1) * sizeof(std::uint32_t);
        std::uint32_t bits{};
        for (std::size_t b = 0; b < sizeof(bits); ++b) {
            bits |= static_cast<std::uint32_t>(
                        std::to_integer<std::uint8_t>(route_records[word + b]))
                    << (b * 8U);
        }
        accumulator += static_cast<double>(std::bit_cast<float>(bits));
    }

    // The third setup term is the low 14 bits of the selected car pointer. The
    // scale (0x45c3d4) is exactly 1/2048; the subsequent product uses 65536.
    const auto pointer_word = vehicle_pointer_low14 & 0x3fffU;
    accumulator += static_cast<double>(pointer_word) *
                   static_cast<double>(1.0F / 2048.0F);
    const double scaled = accumulator * static_cast<double>(65536.0F);
    if (!std::isfinite(scaled) ||
        scaled <= static_cast<double>(std::numeric_limits<std::int64_t>::min()) ||
        scaled >= static_cast<double>(std::numeric_limits<std::int64_t>::max()))
        throw std::invalid_argument("invalid CPU setup fraction");
    // __ftol at 0x404b4f truncates toward zero; the controller keeps 16 bits.
    const auto truncated = static_cast<std::int64_t>(std::trunc(scaled));
    const auto low_word = static_cast<std::uint16_t>(static_cast<std::uint64_t>(truncated));
    return static_cast<float>(static_cast<double>(low_word) *
                              static_cast<double>(1.0F / 65536.0F));
}

std::int32_t signed_byte(std::uint32_t value) noexcept {
    return static_cast<std::int32_t>(std::bit_cast<std::int8_t>(
        static_cast<std::uint8_t>(value)));
}

// 0x4048b2..0x4048c1 implements signed division by four with truncation
// toward zero using cdq, and-mask, add, then arithmetic shift.
std::int32_t trunc_divide_by_four(std::int32_t value) noexcept {
    return value / 4;
}

Delta offset(const OpponentNavigationVector& line, Wide distance, const CpuVehicle& car) {
    return {float(distance * line.direction_x + line.target_x - car.x),
            float(distance * line.direction_y + line.target_y - car.y)};
}

Wide side(Delta point, Delta direction) {
    return Wide(point.x) * direction.y - Wide(point.y) * direction.x;
}

Wide along(Delta point, Delta direction) {
    return Wide(point.x) * direction.x + Wide(point.y) * direction.y;
}

// 0x40393f..0x4039ef. Count through the whole requested checkpoint
// on the forward walk, but only to its first occurrence going backward.
bool prefer_backward(const OpponentCourseNavigation& course, int start, int checkpoint) {
    auto steps = [&](bool backward) {
        int index = start;
        bool reached = false;
        for (std::size_t n = 0; n <= course.links.size(); ++n) {
            const auto& line = course.links.at(index);
            if (line.checkpoint == checkpoint) {
                if (backward) return n;
                reached = true;
            } else if (reached) {
                return n;
            }
            index = backward ? line.backward[0] : line.forward[0];
        }
        throw std::invalid_argument("unreachable CPU checkpoint");
    };
    return steps(false) > steps(true);
}

} // namespace

CpuVehicle cpu_vehicle(const OriginalVehicleState& car, const OriginalVehicleParameters& parameters) {
    float response_field_7cc = 0.0F;
    if (parameters.model_contact_anchors) {
        const auto& anchors = *parameters.model_contact_anchors;
        response_field_7cc = anchors.field_7cc;
    }
    return {car.pos_x, car.pos_y, car.pos_z, parameters.bounding_radius, car.car_active,
            car.contact_state, car.forward_x, car.forward_y, response_field_7cc,
            car.fun_last_damage_source};
}

CpuObservation cpu_observation(const OriginalVehicleState& car, const OriginalVehicleParameters& parameters,
                               int segment, int checkpoint, bool started) {
    CpuObservation o{};
    o.car = cpu_vehicle(car, parameters);
    o.forward_x = car.forward_x;
    o.forward_y = car.forward_y;
    o.vx = car.vel_x;
    o.vy = car.vel_y;
    o.speed = car.speed_negative ? -car.speed : car.speed;
    o.segment = segment;
    o.checkpoint = checkpoint;
    o.layer = car.current_layer;
    o.started = started;
    o.barrier_seconds = car.barrier_seconds;
    o.barrier_longitudinal = car.barrier_longitudinal;
    o.lateral_threshold = car.lateral_threshold;
    o.lateral_acceleration = car.lat_accel;
    o.tactics.positive_contact_latched = car.original_contact_latched;
    o.tactics.contact_side = car.original_contact_side;
    o.tactics.contact_along = car.original_contact_along;
    o.tactics.contact_mode = car.original_contact_mode;
    if (car.original_contact_up_valid) {
        o.up = car.original_contact_up;
        return o;
    }
    const auto cr = dmath::cos(car.roll), sr = dmath::sin(car.roll);
    const auto cp = dmath::cos(car.pitch), sp = dmath::sin(car.pitch);
    o.up = {float(-cr * sp * dmath::cos(car.yaw) + sr * dmath::sin(car.yaw)),
            float(-cr * sp * dmath::sin(car.yaw) - sr * dmath::cos(car.yaw)), float(cr * cp)};
    return o;
}

CpuDriver::CpuDriver(OriginalCpuParameters profile, const OriginalVehicleParameters& vehicle,
                     CpuRouteMemory previous)
    : profile_(profile), steering_scale_(vehicle.steer_sensitivity * 0.125F),
      nominal_speed_(vehicle.nominal_speed) {
    if (!vehicle.model_contact_anchors || profile.value_114 < 1 ||
        profile.value_114 > state_.path.size() || profile.interval_1ac <= 0 ||
        profile.interval_1ac > 0x1fffffff)
        throw std::invalid_argument("invalid CPU geometry or controller profile");
    const auto& anchors = *vehicle.model_contact_anchors;
    inset_ = 2.0F * anchors.lateral_field_7d8; // 0x4036b2
    front_ = anchors.longitudinal_field_7d0; // 0x404c3d
    // 0x40358d resets +160. The no-segment path at 0x4038da bypasses
    // the writes to +18c..+1a0 on the first refresh of a rematch.
    state_.path = previous.path;
    state_.nearby_count = previous.nearby_count;
    state_.nearest = previous.nearest;
    state_.extra_timer = profile.interval_1ac * 4;
}

void CpuDriver::follow(const CpuObservation& o, const OpponentCourseNavigation& course) {
    auto& s = state_;
    s.segment = o.segment;
    if (s.segment == -1) return;
    int index = s.segment;
    const auto& line = course.links.at(index);
    if (o.checkpoint >= line.checkpoint) s.backward = false;
    else if (!s.backward) s.backward = prefer_backward(course, index, o.checkpoint);

    bool fork = false;
    for (std::size_t n = 0; n < profile_.value_114; ++n) {
        const auto& link = course.links.at(index);
        const auto& next = s.backward ? link.backward : link.forward;
        if ((s.backward ? link.backward_count : link.forward_count) > 1) {
            fork = true;
            if (s.fork == -1) {
                // 0x403b45..82: truncate toward zero, then use the low word.
                if (!(std::abs(o.forward_x) <= 2))
                    throw std::invalid_argument("invalid CPU heading");
                const auto bits = static_cast<int>(o.forward_x * 45023232.0) & 0xffff;
                s.fork = bits * (1.0F / 65536.0F) < profile_.value_120 ? 1 : 0;
            }
            index = next[s.fork];
        } else {
            index = next[0];
        }
        if (static_cast<std::size_t>(index) >= course.links.size())
            throw std::invalid_argument("invalid CPU route link");
        s.path[n] = index;
    }
    if (!fork) s.fork = -1;
}

void CpuDriver::steer(const CpuObservation& o, std::span<const CpuVehicle> cars,
                      std::size_t self, const OpponentCourseNavigation& course) {
    auto& s = state_;
    const auto& p = profile_;
    const auto last = p.value_114 - 1;
    const int target = s.path[last];
    const auto& line = course.navigation_vectors.at(target);
    const int short_timer = p.interval_1ac / 4;
    if (o.car.contact == GroundContactState::airborne || course.links.at(target).flag ||
        std::abs(course.links.at(target).field_34) > 0.05F)
        s.extra_timer = short_timer;
    Delta aim = offset(line, Wide(line.length) * p.value_118, o.car);
    const Delta heading{float(o.forward_x), float(o.forward_y)};
    if (!s.backward) {
        // 0x4043c0..0x40464b. Even without ammunition, build the list.
        Delta nearest{};
        const bool armed = std::any_of(o.front.begin(), o.front.end(),
                                       [](auto slot) { return slot.available; });
        s.nearby_count = 0;
        s.nearest = -1;
        float best = 0;
        const float limit = p.value_12c * p.value_12c;
        for (std::size_t i = 0; i < cars.size(); ++i) {
            const auto& other = cars[i];
            if (i == self || !other.active || other.contact == GroundContactState::airborne) continue;
            const float dx = float(Wide(other.x) - o.car.x);
            const Wide dy = Wide(other.y) - o.car.y;
            const Wide distance = Wide(dx)*dx + dy*float(dy);
            if (distance >= limit || along({dx, float(dy)}, heading) <= front_) continue;
            ++s.nearby_count;
            const Delta relative{dx, float(dy)};
            if (armed) {
                if (!(other.radius > 0)) throw std::invalid_argument("invalid CPU target radius");
                float height = float((other.x - o.car.x) * o.up[0]);
                height = float(height + (other.y - o.car.y) * o.up[1]);
                height = float(height + (other.z - o.car.z) * o.up[2]);
                const auto deviation = std::abs(float(side(relative, heading))) / Wide(other.radius);
                for (std::size_t j = 0; j < o.front.size(); ++j) {
                    const auto& slot = o.front[j];
                    if (!slot.available || (!slot.flag_3 && std::abs(height) >= 0.01F) ||
                        ((!slot.flag_2 || !slot.flag_1) && deviation > 1) ||
                        (slot.flag_2 && float(deviation) > 10) ||
                        (slot.flag_1 && Wide(p.value_12c) * 0.5F > float(along(relative, heading))))
                        continue;
                    s.eligible[j] = true;
                }
            }
            if (s.nearest == -1 || float(distance) < best) {
                nearest = relative;
                best = float(distance);
                s.nearest = static_cast<int>(i);
            }
        }

        // 0x40477b returns true when any ammunition and any candidate
        // exist, even when the firing predicate rejected every slot.
        if (armed && s.nearest >= 0) {
            const Wide weight = p.value_138;
            aim = {float((1-weight)*aim.x + weight*nearest.x),
                   float((1-weight)*aim.y + weight*nearest.y)};
        }

        // 0x404bb0: last qualifying type-3 record on this layer wins.
        for (const auto& object : course.controller_objects) {
            const auto& r = object.record;
            if (r.record_type != 3 || r.layer != o.layer) continue;
            const Wide dx = Wide(r.position.x) - o.car.x;
            const float dy = float(Wide(r.position.y) - o.car.y);
            if (dx*dx + Wide(dy)*dy < Wide(p.value_12c)*p.value_12c*0.5F &&
                dx*heading.x + Wide(dy)*heading.y > front_)
                aim = {float(dx), dy};
        }
    }
    // 0x403f93..0x4040d7. Both comparisons use the incoming aim.
    for (auto n = last; n > 0; --n) {
        const auto index = s.path[n-1];
        const auto& gate = course.navigation_vectors.at(index);
        if (course.links.at(index).flag) s.extra_timer = short_timer;
        const auto a = offset(gate, inset_, o.car);
        const auto b = offset(gate, Wide(gate.length) - inset_, o.car);
        const bool first = side(a, aim) > 0;
        const bool second = side(b, aim) < 0;
        if (first || second) {
            aim = second ? b : a;
            s.extra_timer = short_timer;
            s.clipped_near = n == 1;
        }
    }
    const float forward = float(along(aim, heading));
    const Wide lateral = side(aim, heading);
    const Wide ratio = forward < 0 ? (lateral < 0 ? -1 : 1)
                                   : forward == 0 ? 0 : lateral / forward;
    s.command.steering = std::clamp(float(ratio * (Wide(steering_scale_) * p.value_110)), -1.F, 1.F);
    // 0x404193 and 0x4041c7 write -1 transiently. Both fall through to
    // unconditional throttle replacement before the common latch.
    const bool slow = s.clipped_near && p.value_128 >= 0 && o.speed > Wide(nominal_speed_) * 0.5F;
    s.command.throttle = slow ? p.value_128 * p.multiplier_1b8 : p.multiplier_1b8;
}

namespace {

// FUN_00404790. RaceDrivers::observe_cpu publishes `course_field_3f68` from
// route length, `vehicle_field_acc` from route remaining, and
// `vehicle_field_964` from rear charge; the names retain the traced offsets.
void rear_pulse_4790(CpuDrivingState& state, const CpuObservation& o,
                         const OriginalCpuParameters& profile,
                         const OpponentCourseNavigation& course) {
    // 0x40479e branches directly to the epilogue. Only the common tail
    // advances +200. The +230 steering override belongs to +22c in 48d0.
    if (state.rear_pulse_200 != 0 || state.reversing || state.rear_pulse_wait_204 >= 0 ||
        o.tactics.vehicle_rear_id < 0)
        return;

    // 0x4047d4..0x4047f5: x86 sub and imul store only the low signed dword.
    const auto product = wrapped_multiply(
        wrapped_subtract(o.tactics.course_field_3f68, o.tactics.vehicle_field_acc),
        o.tactics.vehicle_field_964);
    double score = static_cast<double>(product) /
                   static_cast<double>(o.tactics.course_field_3f68);
    score += static_cast<double>(state.tactic_score_memory_208) *
             static_cast<double>(0.3F);
    const double jitter = deterministic_fraction(o.forward_x, o.forward_y);
    score += jitter * static_cast<double>(0.1F);
    state.tactic_score_234 = static_cast<float>(score); // 0x404847 fst DWORD

    if (state.segment >= 0) {
        const auto route_index = state.path[0]; // controller +0x18c
        const auto route_length = course.navigation_vectors.at(
            static_cast<std::size_t>(route_index)).length;
        const double route_factor =
            (static_cast<double>(route_length) + 2.0) * static_cast<double>(1.0F / 3.0F);
        // The original divides the score by the route factor, then adds one
        // third of absolute steering (0x40484f..0x404880).
        score = score / route_factor +
                std::abs(static_cast<double>(state.command.steering)) *
                    static_cast<double>(1.0F / 3.0F);
    }

    if (!(score > static_cast<double>(profile.value_13c) + 1.0)) return;
    state.rear_pulse_200 = 1;
    state.tactic_score_memory_208 = static_cast<float>(
        deterministic_fraction(o.forward_x, o.forward_y)); // call 0x404af0(1)
    state.rear_pulse_wait_204 = trunc_divide_by_four(profile.interval_1ac);
}

void recent_hit_steering_48d0(CpuDrivingState& state, const CpuObservation& o,
                              std::span<const CpuVehicle> cars, std::size_t self,
                              const OriginalCpuParameters& profile, float steering_inset) {
    const auto response_enabled = profile.value_140 & 0xffU;
    const auto contact_enabled = (profile.value_140 >> 8U) & 0xffU;
    if (state.hit_steer_timer_22c > 0) {
        state.command.steering = state.steering_override_230;
        state.hit_steer_timer_22c = wrapped_decrement(state.hit_steer_timer_22c);
    } else {
        const auto source = o.car.last_damage_source;
        if (response_enabled != 0U && source >= 0 &&
            static_cast<std::size_t>(source) < cars.size() &&
            static_cast<std::size_t>(source) != self) {
            const auto& target = cars[static_cast<std::size_t>(source)];
            const float dx = static_cast<float>(target.x - o.car.x);
            const float dy = static_cast<float>(target.y - o.car.y);
            const double distance_squared = static_cast<double>(dx) * dx +
                                            static_cast<double>(dy) * dy;
            const double range = static_cast<double>(profile.value_12c);
            const double distance_limit = range * range * 0.25;
            if (distance_squared < distance_limit) {
                const double forward_dot =
                    target.forward_x * static_cast<double>(dx) +
                    target.forward_y * static_cast<double>(dy);
                if (forward_dot < static_cast<double>(o.car.response_field_7cc)) {
                    const double cross =
                        target.forward_x * static_cast<double>(dy) -
                        target.forward_y * static_cast<double>(dx);
                    const double cross_limit = static_cast<double>(steering_inset) *
                                               static_cast<double>(0.35F);
                    if (std::abs(cross) < cross_limit) {
                        // 0x4049c5..0x4049e5 treats zero as the -1 case.
                        state.steering_override_230 = cross > 0.0 ? 1.0F : -1.0F;
                        const auto signed_response = signed_byte(profile.value_140);
                        state.hit_steer_timer_22c = (3 * signed_response) / 2;
                    }
                }
            }
        }
    }

    if (!o.tactics.positive_contact_latched || contact_enabled == 0U) return;

    if (!(o.tactics.contact_along >= 1.0F) &&
        o.tactics.vehicle_extra_id == 0 &&
        o.tactics.vehicle_extra_charges > 0 &&
        !(std::abs(o.tactics.contact_along) >= 0.7F) &&
        o.tactics.contact_mode > 0 &&
        deterministic_fraction(o.forward_x, o.forward_y) > 0.5) {
        state.command.buttons |= 1U << 3U;
    }
    // The contact is consumed after the positive-contact tests even when its
    // window, item, charge, mode or deterministic selection rejects Jumpjets.
    state.contact_latch_consumed = true;
    if ((state.command.buttons & (1U << 3U)) == 0U)
        state.command.steering = o.tactics.contact_side < 0.0F ? 1.0F : -1.0F;
}

} // namespace

OriginalVehicleInput CpuDriver::decide(bool refresh, const CpuObservation& o,
    std::span<const CpuVehicle> cars, std::size_t self, const OpponentCourseNavigation& course) {
    auto& s = state_;
    if (!refresh) return s.command;
    if (cars.size() > 8 || self >= cars.size()) throw std::invalid_argument("invalid CPU roster");
    s.stuck_damage = false;
    s.contact_latch_consumed = false;
    s.vehicle_field_a38_consumed = false;
    if (!s.tactic_memory_initialized) {
        s.tactic_score_memory_208 = o.tactics.course_route_records_3e98.empty()
            ? o.tactics.controller_field_208_initial
            : deterministic_setup_fraction(o.tactics.course_route_count_3f50,
                                           o.tactics.course_route_records_3e98,
                                           o.tactics.vehicle_pointer_low14);
        s.tactic_memory_initialized = true;
    }
    s.clipped_near = false;
    s.eligible.fill(false);
    s.command.buttons = 0;
    if (!o.car.active) {
        s.command = {};
        s.reversing = false;
    } else {
        follow(o, course);
        if (!o.started) {
            const float v = float(Wide(o.vy) * o.forward_y + Wide(o.vx) * o.forward_x);
            s.command = {0, v > 0.01F ? -profile_.multiplier_1b8 :
                            v < -0.01F ? profile_.multiplier_1b8 : 0.F, 0};
        } else {
            if (s.segment >= 0) steer(o, cars, self, course);
            else s.command.throttle = profile_.multiplier_1b8;
            if (o.barrier_seconds > 0.5F && o.speed < double(0.3F) && o.barrier_longitudinal < 0) {
                // 0x404273..28a: before steering can cancel reverse, request
                // one point of damage with no credited driver.
                s.stuck_damage = o.barrier_seconds > 5.0F;
                s.reversing = true;
                s.reverse_count = 0;
            }
            if (s.reversing) {
                if (std::abs(s.command.steering) < 0.4F || o.barrier_longitudinal > 0) {
                    s.reversing = false;
                } else {
                    s.command.steering = o.barrier_seconds > 0 ? 0 : -s.command.steering;
                    s.command.throttle = o.lateral_threshold * (2.0/3.0) < std::abs(o.lateral_acceleration)
                        ? 0 : -profile_.multiplier_1b8;
                    ++s.reverse_count;
                }
            }

            if (!o.tactics.vehicle_field_ad3 && !s.backward) {
                rear_pulse_4790(s, o, profile_, course);
                recent_hit_steering_48d0(s, o, cars, self, profile_, inset_);
            }
        }
    }
    // 0x403c4d..0x403cc5. Higher slots win. Even a suppressed
    // edge-triggered slot starts its cooldown on this refresh.
    bool weapon_button_selected = false;
    for (int j = 2; j >= 0; --j) {
        auto& count = s.consecutive[j];
        auto& cooldown = s.cooldown[j];
        count = s.eligible[j] ? std::bit_cast<std::int32_t>(std::uint32_t(count) + 1U) : 0;
        const bool automatic = o.front[j].automatic;
        if (s.eligible[j] && count > profile_.value_134 && (automatic || cooldown < 0)) {
            if (!weapon_button_selected) s.command.buttons |= 1U << j;
            weapon_button_selected = true;
            if (!automatic) cooldown = profile_.value_130;
        }
        cooldown = std::bit_cast<std::int32_t>(std::uint32_t(cooldown) - 1U);
    }
    if (profile_.value_124 >= 0 && std::abs(s.command.steering) > profile_.value_124)
        s.command.steering = std::copysign(1.F, s.command.steering);
    // FUN_00403870 common tail, 0x403d61..0x403dc1. The reset byte is
    // consumed after the post-route tactics; active pulses also publish bit 4.
    if (o.tactics.vehicle_field_a38) {
        s.rear_pulse_200 = 0;
        s.vehicle_field_a38_consumed = true;
    }
    if (s.rear_pulse_200 != 0)
        s.rear_pulse_200 = wrapped_increment(s.rear_pulse_200);
    if (s.rear_pulse_200 > profile_.interval_1ac) s.rear_pulse_200 = 0;
    if (s.rear_pulse_200 != 0) s.command.buttons |= 1U << 4U;
    if (s.extra_timer < 0) {
        s.extra_timer = profile_.interval_1ac * 4;
        if (o.tactics.vehicle_extra_id == 1)
            s.command.buttons |= 1U << 3U;
    }
    --s.extra_timer;
    s.rear_pulse_wait_204 = wrapped_decrement(s.rear_pulse_wait_204);
    ++s.refresh_count;
    return s.command;
}

} // namespace mcr::simulation

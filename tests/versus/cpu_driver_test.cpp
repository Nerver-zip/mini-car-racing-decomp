#include "mcr/simulation/cpu_driver.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mcr::simulation;
void require(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

OriginalVehicleParameters test_vehicle_parameters() {
    OriginalVehicleParameters params{};
    params.model_contact_anchors.emplace();
    params.model_contact_anchors->local_points[0][0] = 0.1F;
    params.model_contact_anchors->local_points[1][1] = -0.05F;
    params.model_contact_anchors->local_points[2][0] = 0.05F;
    params.model_contact_anchors->field_7cc = std::nextafter(0.05F, 1.0F);
    params.model_contact_anchors->longitudinal_field_7d0 = 0.2F;
    params.model_contact_anchors->lateral_field_7d8 = 0.05F;
    return params;
}

OpponentCourseNavigation test_course() {
    OpponentCourseNavigation course;
    course.links.resize(3);
    course.navigation_vectors = {{0, 0, 0, 1, 1}, {1, 1, 0, -1, 2}, {2, -0.5F, 0, 1, 1}};
    course.links[0].forward[0] = 1;
    course.links[1].forward[0] = 2;
    return course;
}

void test_driver() {
    auto profile = original_cpu_parameters(24, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    CpuDriver cpu(profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.car.last_damage_source = 0;
    o.forward_x = 1;
    o.up[2] = 1;
    std::array cars{o.car, o.car};
    cars[0].x = 0.5;
    auto course = test_course();
    auto step = [&](bool refresh = true) { return cpu.decide(refresh, o, cars, 1, course); };
    require(step().throttle == 0 && cpu.state().extra_timer == 119, "initialization");
    require((cpu.state().command.buttons & 0x18U) == 0U, "Easy course-0 tactics are inert");
    o.started = true;
    require(step(false).throttle == 0 && cpu.state().extra_timer == 119, "hold");
    require(step().throttle == 0.89F, "green before first segment");
    require((cpu.state().command.buttons & 0x18U) == 0U, "Easy course-0 pulse absent");
    o.segment = 0;
    require(step().steering == 0 && cpu.state().path[1] == 2, "two links");
    require(cpu.state().nearest == 0 && !cpu.state().eligible[0], "empty slot");
    // Seed 42, CPU 1. Segment and commands reset, +0x1bc and the
    // nearest participant remain visible until the first fresh scan.
    CpuDriver rematch(profile, params, {cpu.state().path, 3, 6});
    auto start = o;
    start.started = false;
    start.segment = -1;
    std::array<CpuVehicle, 8> grid{};
    grid[1] = o.car;
    (void)rematch.decide(true, start, grid, 1, course);
    require(rematch.state().segment == -1 && rematch.state().path == cpu.state().path &&
            rematch.state().nearby_count == 3 && rematch.state().nearest == 6 &&
            rematch.state().command.throttle == 0.F, "rematch before a segment");
    (void)rematch.decide(true, o, grid, 1, course);
    require(rematch.state().nearby_count == 0 && rematch.state().nearest == -1,
            "first new forward scan replaces the previous shortlist");
    require(cpu.state().hit_steer_timer_22c == 0 && cpu.state().rear_pulse_200 == 0,
            "Easy course-0 disabled hit byte and empty rear slot remain inert");
    o.front[0] = {true, false, true, false, false};
    cars[0].y = .2;
    require(step().steering < 0 && !cpu.state().eligible[0], "aim even outside firing line");
    cars[0].y = 0;
    for (int i = 0; i < 49; ++i) require(step().buttons == 0, "strict delay");
    require(step().buttons == 1 && cpu.state().cooldown[0] == 56, "edge request");
    require(step(false).buttons == 1 && step().buttons == 0, "held button and cooldown");
    o.car.active = false;
    require(step().throttle == 0, "inactive");
    o.car.active = true;
    course.links[0].forward[0] = -1;
    try {
        (void)step();
        throw std::runtime_error("negative link accepted");
    } catch (const std::invalid_argument&) {}
    course.links[0].forward[0] = 0;
    course.links[0].checkpoint = 2;
    try {
        (void)step();
        throw std::runtime_error("unreachable checkpoint accepted");
    } catch (const std::invalid_argument&) {}
}

void test_stuck_damage() {
    CpuDriver cpu(original_cpu_parameters(24, CpuDifficulty::easy).value(), test_vehicle_parameters());
    CpuObservation o{};
    o.car.active = true;
    o.started = true;
    const auto step = [&](float duration, double speed, float longitudinal) {
        o.barrier_seconds = duration;
        o.speed = speed;
        o.barrier_longitudinal = longitudinal;
        (void)cpu.decide(true, o, std::span(&o.car, 1), 0, {});
        return cpu.state().stuck_damage;
    };
    require(!step(5.F, .1, -1.F) && step(std::nextafter(5.F, 6.F), .1, -1.F),
            "stuck penalty requires strictly more than five seconds");
    require(!cpu.state().reversing, "zero steering cancels reverse after the damage check");
    require(!step(6.F, double(.3F), -1.F) && !step(6.F, .1, 0.F),
            "speed and longitudinal guards are strict");
    require(step(6.F, -1., -1.F), "recovery checks signed speed");
    o.started = false;
    require(!step(6.F, .1, -1.F), "no recovery penalty before green");
}

void test_booster_aim() {
    const auto profile = original_cpu_parameters(24, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    params.steer_sensitivity = 1.0F;
    CpuDriver cpu(profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.forward_x = 1;
    o.started = true;
    o.segment = 0;
    o.layer = 1;
    auto course = test_course();
    const auto aim = [&] { return cpu.decide(true, o, std::span(&o.car, 1), 0, course).steering; };
    const auto add = [&](int type, int layer, float x, float y) {
        auto& record = course.controller_objects.emplace_back().record;
        record.position = {x, y, 0.0F};
        record.record_type = type;
        record.layer = layer;
    };
    add(3, 0, .5F, .1F); // wrong deck
    add(4, 1, .5F, .1F); // wrong type
    add(3, 1, .2F, .1F); // exactly +7d0
    add(3, 1, 1.2F, .1F); // outside squared range
    require(aim() == 0, "reject ineligible controller objects");
    add(3, 1, .5F, .1F);
    require(aim() < 0, "steer toward a qualifying type 3 on this deck");
    add(3, 1, 1.F, -.1F);
    require(aim() > 0, "last qualifying object wins even when farther");
}

void test_recent_hit_steering() {
    auto profile = original_cpu_parameters(1, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    OriginalVehicleState source_state{};
    source_state.forward_x = 0.6;
    source_state.forward_y = 0.8;
    source_state.fun_last_damage_source = 2;
    source_state.original_contact_latched = true;
    source_state.original_contact_side = -0.25F;
    source_state.original_contact_along = 0.5F;
    source_state.original_contact_mode = 1;
    source_state.original_contact_up = {0.0F, 0.6F, 0.8F};
    source_state.original_contact_up_valid = true;
    const auto mapped = cpu_vehicle(source_state, params);
    require(mapped.forward_x == 0.6 && mapped.forward_y == 0.8 &&
                mapped.last_damage_source == 2 &&
                mapped.response_field_7cc == params.model_contact_anchors->field_7cc &&
                mapped.response_field_7cc !=
                    params.model_contact_anchors->local_points[2][0] +
                        params.model_contact_anchors->center_offset,
            "vehicle adapter uses the exact +0x7cc model field for 48d0");
    const auto observation = cpu_observation(source_state, params, 1, 2, true);
    require(observation.up == source_state.original_contact_up,
            "controller reads the previous movement transform even after a slope change");
    require(observation.tactics.positive_contact_latched &&
                observation.tactics.contact_side == -0.25F &&
                observation.tactics.contact_along == 0.5F &&
                observation.tactics.contact_mode == 1,
            "CPU observation carries the object-contact latch into 48d0");
    CpuDriver cpu(profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.car.forward_x = 1;
    o.car.response_field_7cc = .05F;
    o.car.last_damage_source = 0;
    o.forward_x = 1;
    o.up[2] = 1;
    o.started = true;
    o.segment = 0;
    std::array cars{o.car, o.car};
    cars[0].x = -0.5;
    cars[0].y = 0.02;
    cars[0].forward_x = 1;
    cars[0].response_field_7cc = .05F;
    cars[1] = o.car;
    auto course = test_course();

    (void)cpu.decide(true, o, cars, 1, course);
    require(cpu.state().hit_steer_timer_22c == 1 &&
                cpu.state().steering_override_230 == 1.0F,
            "48d0 arms the signed close-hit steering pulse");
    require(cpu.state().rear_pulse_wait_204 == -1,
            "common tail ages the independent 4790 wait field");

    // The next refresh consumes +22c and copies +230 into the live command.
    o.car.last_damage_source = -1;
    cars[1] = o.car;
    const auto command = cpu.decide(true, o, cars, 1, course);
    require(command.steering == 1.0F && cpu.state().hit_steer_timer_22c == 0,
            "48d0 applies its steering override for one refresh");

    auto outside_profile = original_cpu_parameters(1, CpuDifficulty::easy).value();
    CpuDriver outside(outside_profile, params);
    o.car.last_damage_source = 0;
    cars[1] = o.car;
    cars[0].y = 0.05; // abs cross 0.05 exceeds +174 * 0.35 (0.035)
    (void)outside.decide(true, o, cars, 1, course);
    require(outside.state().hit_steer_timer_22c == 0,
            "48d0 rejects a target outside the strict lateral predicate");
}

void test_rear_pulse_and_contact() {
    auto pulse_profile = original_cpu_parameters(1, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    CpuDriver pulse(pulse_profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.car.forward_x = 1;
    o.up[2] = 1;
    o.forward_x = 1;
    o.started = true;
    o.segment = 0;
    o.tactics.vehicle_rear_id = 0;
    o.tactics.course_field_3f68 = 100;
    o.tactics.vehicle_field_acc = 0;
    o.tactics.vehicle_field_964 = 100;
    o.tactics.controller_field_208_initial = 0.0F;
    o.car.last_damage_source = 0;
    o.car.response_field_7cc = .05F;
    std::array cars{o.car, o.car};
    cars[0].x = -0.5;
    cars[0].y = 0.02;
    cars[0].forward_x = 1;
    cars[0].response_field_7cc = .05F;
    cars[1] = o.car;
    auto course = test_course();

    (void)pulse.decide(true, o, cars, 1, course); // +204 starts at 0, then becomes -1
    require(pulse.state().rear_pulse_wait_204 == -1 &&
                pulse.state().rear_pulse_200 == 0,
            "4790 waits until the signed controller counter is negative");
    const auto armed = pulse.decide(true, o, cars, 1, course);
    require(pulse.state().rear_pulse_200 == 2 &&
                pulse.state().rear_pulse_wait_204 == 6 &&
                pulse.state().tactic_score_234 > 2.0F &&
                (armed.buttons & (1U << 4U)) != 0U,
            "4790 arms from the signed score and common tail publishes bit 4");

    o.car.last_damage_source = -1;
    cars[1] = o.car;
    o.forward_x = -1;
    const auto pulsing = pulse.decide(true, o, cars, 1, course);
    require(pulsing.steering != pulse.state().steering_override_230 &&
                pulse.state().rear_pulse_200 == 3 && (pulsing.buttons & 0x10U),
            "4790 leaves steering alone and the common tail advances the rear timer");
    o.tactics.vehicle_field_a38 = true;
    const auto reset = pulse.decide(true, o, cars, 1, course);
    require(pulse.state().vehicle_field_a38_consumed &&
                pulse.state().rear_pulse_200 == 0 && (reset.buttons & 0x10U) == 0U,
            "common tail consumes car +a38 and clears the pulse button");

    auto contact_profile = original_cpu_parameters(24, CpuDifficulty::easy).value();
    CpuDriver contact(contact_profile, params);
    CpuObservation c{};
    c.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    c.forward_x = 0.0;
    c.forward_y = 0.75; // deterministic helper fraction is 0.75
    c.up[2] = 1;
    c.started = true;
    c.segment = 0;
    c.front[0].available = true;
    c.tactics.vehicle_extra_id = 0;
    c.tactics.vehicle_extra_charges = 1;
    c.tactics.positive_contact_latched = true;
    c.tactics.contact_side = -0.2F;
    c.tactics.contact_along = 0.2F;
    c.tactics.contact_mode = 1;
    std::array contact_cars{c.car, c.car};
    contact_cars[0].y = 0.5;
    contact_cars[0].radius = 0.1F;
    contact_cars[1] = c.car;
    auto contact_course = test_course();
    OriginalVehicleInput contact_command{};
    for (int i = 0; i < 50; ++i) {
        c.tactics.positive_contact_latched = (i == 49);
        contact_command = contact.decide(true, c, contact_cars, 1, contact_course);
    }
    require(contact.state().contact_latch_consumed &&
                (contact_command.buttons & 0x09U) == 0x09U,
            "48d0 consumes positive type-4 contact, selects Jumpjets, and coexists with front fire");

    CpuDriver rejected(contact_profile, params);
    c.forward_x = 1.0;
    c.forward_y = 0.0; // deterministic helper fraction is zero
    c.tactics.positive_contact_latched = true;
    c.tactics.contact_side = -0.2F;
    const auto rejected_command = rejected.decide(true, c, contact_cars, 1, contact_course);
    require(rejected.state().contact_latch_consumed &&
                rejected_command.steering == 1.0F && (rejected_command.buttons & 0x08U) == 0U,
            "48d0 consumes a non-selected contact and applies the side steering fallback");

    auto disabled_profile = original_cpu_parameters(7, CpuDifficulty::easy).value();
    CpuDriver disabled(disabled_profile, params);
    const auto disabled_command = disabled.decide(true, c, contact_cars, 1, contact_course);
    require(!disabled.state().contact_latch_consumed &&
                (disabled_command.buttons & 0x08U) == 0U,
            "48d0 leaves the positive contact untouched when controller +141 is clear");
}

void test_nitro_refresh_pulse_without_front_weapon() {
    const auto profile = original_cpu_parameters(24, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    CpuDriver cpu(profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.forward_x = o.car.forward_x = 1.0;
    o.up[2] = 1.0F;
    o.started = true;
    o.segment = 0;
    o.tactics.vehicle_extra_id = 1;
    o.tactics.vehicle_extra_charges = 3;
    std::array cars{o.car};
    auto course = test_course();
    for (int i = 0; i < 121; ++i) {
        const auto command = cpu.decide(true, o, cars, 0, course);
        require((command.buttons & (1U << 3U)) == 0U,
                "Nitro timer does not pulse before it expires");
    }
    const auto pulse = cpu.decide(true, o, cars, 0, course);
    require((pulse.buttons & (1U << 3U)) != 0U &&
                cpu.state().extra_timer == profile.interval_1ac * 4 - 1,
            "expired +1b4 timer emits a one-refresh Nitro request without front weapons");
    const auto hold = cpu.decide(false, o, cars, 0, course);
    require((hold.buttons & (1U << 3U)) != 0U,
            "Nitro request remains latched through the three held controller ticks");
    const auto next = cpu.decide(true, o, cars, 0, course);
    require((next.buttons & (1U << 3U)) == 0U,
            "Nitro timer pulse clears on the next refreshed command");
}

void test_initial_score_memory() {
    auto profile = original_cpu_parameters(24, CpuDifficulty::easy).value();
    auto params = test_vehicle_parameters();
    CpuDriver cpu(profile, params);
    CpuObservation o{};
    o.car = {0, 0, 0, .1F, true, GroundContactState::on_ground};
    o.started = false;
    o.tactics.course_route_count_3f50 = 73;
    o.tactics.vehicle_pointer_low14 = 0x31ccU;

    // Synthetic 60-byte route records. Only record 0's first float is sampled;
    // this yields the same final fraction as the private course-0 trace without
    // embedding the proprietary route table in the regression.
    std::array<std::byte, 73U * 60U> route_records{};
    constexpr float sampled_term = 0.06075406074523926F;
    const auto term_bits = std::bit_cast<std::uint32_t>(sampled_term);
    for (std::size_t b = 0; b < sizeof(term_bits); ++b)
        route_records[b] = static_cast<std::byte>((term_bits >> (b * 8U)) & 0xffU);
    o.tactics.course_route_records_3e98 = route_records;
    std::array cars{o.car};
    auto course = test_course();
    (void)cpu.decide(true, o, cars, 0, course);
    require(std::bit_cast<std::uint32_t>(cpu.state().tactic_score_memory_208) == 0x3eda9a00U,
            "FUN_00404af0(0) preserves the course-0 Easy +208 fraction bits");
}
} // namespace

int main() try {
    test_driver();
    test_booster_aim();
    test_stuck_damage();
    test_recent_hit_steering();
    test_rear_pulse_and_contact();
    test_initial_score_memory();
    test_nitro_refresh_pulse_without_front_weapon();
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

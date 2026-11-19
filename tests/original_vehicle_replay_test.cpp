#include "mcr/simulation/original_vehicle_replay.hpp"

#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (unsigned i = 0; i < 4U; ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xffU);
    }
}

void write_i16(std::vector<std::byte>& bytes, std::size_t offset,
               std::int16_t value) {
    const auto bits = std::bit_cast<std::uint16_t>(value);
    bytes[offset] = static_cast<std::byte>(bits & 0xffU);
    bytes[offset + 1U] = static_cast<std::byte>(bits >> 8U);
}

[[nodiscard]] CourseCollisionWorld make_barrier_world() {
    // One triangle with an exposed vertical edge at x=0. The third edge has a
    // negative neighbor, so the physics path treats it as a physical barrier.
    std::vector<std::byte> encoded(64U, std::byte{0});
    const std::array<float, 9U> vertices{
        0.0F, -2.0F, 0.0F,
        2.0F,  2.0F, 0.0F,
        0.0F,  2.0F, 0.0F,
    };
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        write_u32(encoded, i * sizeof(float), std::bit_cast<std::uint32_t>(vertices[i]));
    }
    constexpr std::size_t face_offset = 36U;
    write_i16(encoded, face_offset + 0U, 0);
    write_i16(encoded, face_offset + 2U, 1);
    write_i16(encoded, face_offset + 4U, 2);
    write_i16(encoded, face_offset + 6U, 0);
    write_i16(encoded, face_offset + 8U, 0);
    write_i16(encoded, face_offset + 10U, -1);
    encoded[face_offset + 12U] = std::byte{0};

    mcr::formats::AsphaltDuellCoursePayloadView payload;
    payload.encoded = encoded;
    payload.vertex_count = 3U;
    payload.vertices_offset = 0U;
    payload.face_count = 1U;
    payload.faces_offset = face_offset;
    payload.geometry_words[1] = 4U;
    payload.geometry_words[2] = std::bit_cast<std::uint32_t>(1.0F);
    payload.geometry_words[3] = std::bit_cast<std::uint32_t>(2.0F);
    return CourseCollisionWorld::from_course_payload(payload);
}

[[nodiscard]] OriginalVehicleState collision_start() {
    OriginalVehicleState state;
    state.pos_x = 0.1;
    state.pos_y = 0.0;
    state.pos_z = 0.02;
    state.ground_z = 0.0;
    state.vel_x = -1.0;
    state.vel_z = -1.0;
    state.speed = 1.0;
    state.forward_x = -1.0;
    state.yaw = std::numbers::pi;
    state.contact_state = GroundContactState::airborne;
    state.airborne_flag = 1U;
    state.grip_state = 1U;
    return state;
}

[[nodiscard]] bool same_state(const OriginalVehicleState& a,
                              const OriginalVehicleState& b) {
    return original_vehicle_state_digest(a) == original_vehicle_state_digest(b);
}

[[nodiscard]] bool same_skids(const SkidMarkPool& a, const SkidMarkPool& b) {
    return original_vehicle_skidmark_digest(a) == original_vehicle_skidmark_digest(b);
}

void test_skid_render_metadata_is_not_replay_state() {
    const SkidMarkSegment segment{
        0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 100, 2U, true};
    SkidMarkPool first;
    first.add_segment(segment);

    SkidMarkPool second;
    auto expired = segment;
    expired.lifetime = 1;
    second.add_segment(expired);
    second.step_lifetimes(2);
    second.add_segment(segment);

    assert(first.segments().front().render_sequence == 0U);
    assert(second.segments().front().render_sequence == 1U);
    assert(same_skids(first, second));
}

void test_collision_and_reset_replay() {
    const auto world = make_barrier_world();
    assert(world.face_count() == 1U);
    auto initial = collision_start();
    initial.pos_z = 0.0;
    initial.ground_z = 0.0;
    initial.vel_z = 0.0;
    initial.contact_state = GroundContactState::on_ground;
    initial.airborne_flag = 0U;
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const OriginalVehicleReplayIdentity identity{11U, 261U, 2U, 8U};
    const OriginalVehicleReplayEnvironment environment{
        identity, initial, params, &world};

    OriginalVehicleReplay replay;
    replay.identity = identity;
    replay.parameters = params;
    replay.initial_state_digest = original_vehicle_state_digest(initial);
    replay.step_count = 4U;
    replay.input_transitions = {{0U, {0.0F, 0.0F, 0U}}};
    replay.reset_events = {{2U}};

    OriginalVehicleState expected = initial;
    SkidMarkPool expected_skids;
    bool saw_collision = false;
    for (std::uint64_t tick = 0; tick < replay.step_count; ++tick) {
        if (tick == 2U) {
            expected = initial;
            expected.tick = tick;
            expected_skids.clear();
            replay.checkpoints.push_back({
                tick, original_vehicle_state_digest(expected),
                original_vehicle_skidmark_digest(expected_skids)});
        }
        assert(step_original_vehicle(expected, {}, params, world,
                                     &expected_skids, nullptr, true));
        expected_skids.step_lifetimes(1);
        saw_collision |= expected.barrier_collided_this_tick;
        if (expected.tick == 1U || expected.tick == 4U) {
            replay.checkpoints.push_back({
                expected.tick, original_vehicle_state_digest(expected),
                original_vehicle_skidmark_digest(expected_skids)});
        }
    }
    assert(saw_collision);

    const auto encoded = serialize_original_vehicle_replay(replay);
    const auto parsed = parse_original_vehicle_replay(encoded);
    assert(std::holds_alternative<OriginalVehicleReplay>(parsed));
    const auto& decoded = std::get<OriginalVehicleReplay>(parsed);
    const auto result = run_original_vehicle_replay(decoded, environment);
    assert(result);
    assert(same_state(result.final_state, expected));
    assert(same_skids(result.final_skidmarks, expected_skids));

    auto wrong_context = environment;
    wrong_context.identity.course_resource_id = 12U;
    assert(run_original_vehicle_replay(decoded, wrong_context).error ==
           OriginalVehicleReplayError::context_mismatch);
    auto wrong_start = environment;
    wrong_start.initial_state.pos_x += 0.01;
    assert(run_original_vehicle_replay(decoded, wrong_start).error ==
           OriginalVehicleReplayError::initial_state_mismatch);

    auto corrupted = decoded;
    corrupted.checkpoints.back().state_digest ^= 1U;
    const auto mismatch = run_original_vehicle_replay(corrupted, environment);
    assert(mismatch.error == OriginalVehicleReplayError::checkpoint_mismatch);
    assert(mismatch.failure_tick == corrupted.checkpoints.back().tick);
}

void test_finish_lock_event() {
    const auto world = make_barrier_world();
    auto initial = collision_start();
    initial.pos_z = 0.0;
    initial.ground_z = 0.0;
    initial.vel_z = 0.0;
    initial.vel_x = 0.0;
    initial.vel_y = 1.0;
    initial.speed = 1.0;
    initial.contact_state = GroundContactState::on_ground;
    initial.airborne_flag = 0U;
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const OriginalVehicleReplayIdentity identity{11U, 261U, 2U, 8U};
    const OriginalVehicleReplayEnvironment environment{identity, initial, params, &world};

    OriginalVehicleReplay replay;
    replay.identity = identity;
    replay.parameters = params;
    replay.initial_state_digest = original_vehicle_state_digest(initial);
    replay.step_count = 30U;
    replay.input_transitions = {{0U, {0.0F, 1.0F, 0U}}};
    const auto free_run = run_original_vehicle_replay(replay, environment);
    assert(free_run);

    replay.finish_lock_tick = 5U;
    const auto parsed = parse_original_vehicle_replay(serialize_original_vehicle_replay(replay));
    assert(std::holds_alternative<OriginalVehicleReplay>(parsed));
    const auto& decoded = std::get<OriginalVehicleReplay>(parsed);
    assert(decoded.finish_lock_tick && *decoded.finish_lock_tick == 5U);
    const auto locked_run = run_original_vehicle_replay(decoded, environment);
    assert(locked_run);
    // Throttle is zeroed and the post-finish brake applies, so the locked run is slower.
    assert(locked_run.final_state.speed < free_run.final_state.speed);
}

[[nodiscard]] CourseCollisionWorld make_ground_world(float half_extent) {
    // Faced flat ground at z = 0 (two CW triangles sharing the diagonal, the
    // winding/neighbor convention of original_physics_test.cpp's
    // append_cw_quad). Unlike CourseCollisionWorld::flat_plane() (a face-less,
    // heightfield-only world) driving here touches the mesh, so the
    // face-found contact path of FUN_0040a0a0 runs every tick; the heightfield
    // fallback (0x40a217 -> 0x40a5c3..0x40a637) never runs the landing block.
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},  // 0: SW
        {half_extent, -half_extent, 0.0F},    // 1: SE
        {half_extent, half_extent, 0.0F},    // 2: NE
        {-half_extent, half_extent, 0.0F},   // 3: NW
    };
    std::vector<CourseTriangleFace> faces;
    CourseTriangleFace tri0{};
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {0, 0, 1};  // diagonal links to tri1; outer edges closed
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};  // diagonal links back to tri0
    tri1.face_id = 1;
    faces.push_back(tri0);
    faces.push_back(tri1);
    return CourseCollisionWorld::from_triangles(std::move(verts),
                                                std::move(faces), half_extent);
}

void test_grip_skid_and_contact_replay() {
    // Grip loss, skid marks and the airborne->contact landing are
    // grounded-contact behaviors: drive on a faced ground world so the
    // face-found path of FUN_0040a0a0 supplies real ground.
    const auto world = make_ground_world(32.0F);
    auto params = OriginalVehicleParameters::from_model_index(2U);
    OriginalVehicleContactAnchors model_anchors;
    model_anchors.local_points = {{
        {{0.18F, 0.07F, 0.0F}}, {{0.18F, -0.07F, 0.0F}},
        {{-0.18F, -0.07F, 0.0F}}, {{-0.18F, 0.07F, 0.0F}},
    }};
    params.model_contact_anchors = model_anchors;
    const auto initial = canonical_a1_initial_state();
    const OriginalVehicleReplayIdentity identity{0U, 261U, 2U, 8U};
    const OriginalVehicleReplayEnvironment environment{
        identity, initial, params, &world};
    OriginalVehicleReplay replay;
    replay.identity = identity;
    replay.parameters = params;
    replay.initial_state_digest = original_vehicle_state_digest(initial);
    replay.step_count = 720U;
    replay.input_transitions = {
        {0U, {0.0F, 1.0F, 0U}},
        {360U, {-1.0F, 1.0F, 0U}},
        {540U, {0.0F, 0.0F, 0U}},
    };

    auto expected = initial;
    SkidMarkPool expected_skids;
    OriginalVehicleInput input{};
    std::size_t transition{};
    bool saw_grip_loss = false;
    for (std::uint64_t tick = 0; tick < replay.step_count; ++tick) {
        while (transition < replay.input_transitions.size() &&
               replay.input_transitions[transition].tick == tick) {
            input = replay.input_transitions[transition].input;
            ++transition;
        }
        assert(step_original_vehicle(expected, input, params, world,
                                     &expected_skids, nullptr, true));
        expected_skids.step_lifetimes(1);
        saw_grip_loss |= expected.grip_state == 0U;
        if (expected.tick == 360U || expected.tick == 540U ||
            expected.tick == 720U) {
            replay.checkpoints.push_back({
                expected.tick, original_vehicle_state_digest(expected),
                original_vehicle_skidmark_digest(expected_skids)});
        }
    }
    assert(saw_grip_loss);
    assert(!expected_skids.segments().empty());
    const auto encoded = serialize_original_vehicle_replay(replay);
    const auto parsed = parse_original_vehicle_replay(encoded);
    assert(std::holds_alternative<OriginalVehicleReplay>(parsed));
    const auto result = run_original_vehicle_replay(
        std::get<OriginalVehicleReplay>(parsed), environment);
    if (!result) {
        std::cerr << "anchor replay failed error="
                  << static_cast<unsigned>(result.error)
                  << " tick=" << result.failure_tick << '\n';
    }
    assert(result);
    assert(same_state(result.final_state, expected));
    assert(same_skids(result.final_skidmarks, expected_skids));

    auto airborne = canonical_a1_initial_state();
    airborne.pos_z = 0.5;
    airborne.vel_y = 1.5;
    airborne.vel_z = 0.5;
    airborne.contact_state = GroundContactState::airborne;
    airborne.airborne_flag = 1U;
    auto contact_env = environment;
    contact_env.initial_state = airborne;
    OriginalVehicleReplay contact_replay;
    contact_replay.identity = identity;
    contact_replay.parameters = params;
    contact_replay.initial_state_digest = original_vehicle_state_digest(airborne);
    contact_replay.step_count = 240U;
    auto contact_state = airborne;
    SkidMarkPool contact_skids;
    bool saw_airborne = false;
    bool saw_landed = false;
    for (std::uint64_t tick = 0; tick < contact_replay.step_count; ++tick) {
        assert(step_original_vehicle(contact_state, {}, params, world,
                                     &contact_skids, nullptr, true));
        contact_skids.step_lifetimes(1);
        saw_airborne |= contact_state.airborne_flag == 1U;
        saw_landed |= contact_state.contact_state != GroundContactState::airborne &&
                      contact_state.pos_z == 0.0;
        if (contact_state.tick == 240U) {
            contact_replay.checkpoints.push_back({
                contact_state.tick,
                original_vehicle_state_digest(contact_state),
                original_vehicle_skidmark_digest(contact_skids)});
        }
    }
    assert(saw_airborne && saw_landed);
    const auto contact_result = run_original_vehicle_replay(
        contact_replay, contact_env);
    assert(contact_result);
    assert(same_state(contact_result.final_state, contact_state));
}

} // namespace

int main() {
    test_skid_render_metadata_is_not_replay_state();
    test_collision_and_reset_replay();
    test_finish_lock_event();
    test_grip_skid_and_contact_replay();
    std::cout << "original_vehicle_replay_test passed\n";
    return 0;
}

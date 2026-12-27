#include "mcr/app/review_telemetry.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

void test_uv_and_surfaces() {
    const auto uv0 = review_world_to_uv(1.0, 1.0);
    require(std::abs(uv0[0] - std::sqrt(2.0)) < 1e-9, "uv u mismatch");
    require(std::abs(uv0[1] - 0.0) < 1e-9, "uv v mismatch");
    const auto uv1 = review_world_to_uv(-1.0, 1.0);
    require(std::abs(uv1[0] - 0.0) < 1e-9, "uv1 u mismatch");
    require(std::abs(uv1[1] - std::sqrt(2.0)) < 1e-9, "uv1 v mismatch");

    require(review_surface_name(0x00) == "road", "road surface");
    require(review_surface_name(0x01) == "rough", "rough surface");
    require(review_surface_name(0x02) == "barrier", "barrier surface");
    require(review_surface_name(1U << 2U) == "ice", "ice surface");
    require(review_surface_name(2U << 2U) == "mud", "mud surface");
    require(review_surface_name(3U << 2U) == "grip", "grip surface");
}

void test_input_roundtrip_bit_exact() {
    const std::vector<ReviewInputTransition> samples{
        {0U, 0.0F, 0.0F, 0U},
        {6U, -0.37123456F, 0.81234567F, 0U},
        {18U, 0.99999994F, -0.00000012F, 5U},
    };
    std::string jsonl;
    for (const auto &tr : samples) {
        jsonl += serialize_review_input_transition(tr);
        jsonl += '\n';
    }
    const auto parsed = parse_review_inputs_jsonl(jsonl);
    require(parsed.size() == samples.size(), "input count mismatch");
    for (std::size_t i = 0U; i < samples.size(); ++i) {
        require(parsed[i].attempt_tick == samples[i].attempt_tick, "input tick mismatch");
        require(std::bit_cast<std::uint32_t>(parsed[i].steering) ==
                    std::bit_cast<std::uint32_t>(samples[i].steering),
                "steering float bits changed");
        require(std::bit_cast<std::uint32_t>(parsed[i].throttle) ==
                    std::bit_cast<std::uint32_t>(samples[i].throttle),
                "throttle float bits changed");
        require(parsed[i].buttons == samples[i].buttons, "input buttons mismatch");
    }
}

void test_anomaly_detector() {
    ReviewAnomalyDetector det;
    ReviewTickSample s;
    s.phase = "countdown";
    s.countdown_stage = 2;
    s.car_active = true;
    s.contact_state = GroundContactState::on_ground;
    s.speed_2d = 2.5;
    s.input_throttle = 1.0F;
    s.max_health = 80;
    s.health = 80;

    auto e = det.observe(s);
    require(e.empty(), "first sample emits no events");

    // Green light.
    s.attempt_tick = 1;
    s.phase = "racing";
    s.countdown_stage = 3;
    e = det.observe(s);
    require(e.size() == 1 && e[0].type == "countdown_green", "countdown_green");

    // Big air + landing jerk.
    for (std::uint64_t t = 2; t <= 42; ++t) {
        s.attempt_tick = t;
        s.contact_state = GroundContactState::airborne;
        s.pos_z = 0.0;
        s.ground_z = 0.25;
        (void)det.observe(s);
    }
    s.attempt_tick = 43;
    s.contact_state = GroundContactState::landing;
    s.pos_z = 0.25;
    s.ground_z = 0.25;
    e = det.observe(s);
    bool saw_air = false;
    bool saw_jerk = false;
    for (const auto &ev : e) {
        if (ev.type == "big_air") saw_air = true;
        if (ev.type == "landing_jerk") saw_jerk = true;
    }
    require(saw_air && saw_jerk, "big_air and landing_jerk");

    // Hard wall hit with debounce.
    s.attempt_tick = 50;
    s.barrier_collided = true;
    s.speed_2d = 1.0; // dropped from 2.5 over 6 ticks
    e = det.observe(s);
    require(det.summary().hard_wall_hits == 1U, "hard wall hit recorded");
    s.attempt_tick = 60;
    (void)det.observe(s);
    require(det.summary().hard_wall_hits == 1U, "hard wall hit debounced");
    s.barrier_collided = false;

    // Surface transition to ice.
    s.attempt_tick = 100;
    s.face_flags = static_cast<std::uint8_t>(1U << 2U);
    e = det.observe(s);
    bool saw_ice = false;
    for (const auto &ev : e) {
        if (ev.type == "surface_change") saw_ice = true;
    }
    require(saw_ice, "surface_change to ice");

    // Crash & respawn.
    s.attempt_tick = 120;
    s.car_active = false;
    e = det.observe(s);
    require(det.summary().crashes == 1U, "crash recorded");
    s.attempt_tick = 125;
    s.car_active = true;
    e = det.observe(s);
    require(det.summary().respawns == 1U, "respawn recorded");

    // Prolonged occlusion.
    for (std::uint64_t t = 130; t < 180; ++t) {
        s.attempt_tick = t;
        s.hidden_occluded = true;
        (void)det.observe(s);
    }
    require(det.summary().prolonged_occlusion_count == 1U, "prolonged occlusion");

    // Seam crossing.
    s.attempt_tick = 200;
    s.hidden_occluded = false;
    s.seam_crossings = 1U;
    e = det.observe(s);
    bool saw_seam = false;
    for (const auto &ev : e) {
        if (ev.type == "seam_crossed") saw_seam = true;
    }
    require(saw_seam && det.summary().seam_crossings == 1U, "seam_crossed");

    // Stall.
    s.speed_2d = 0.05;
    s.input_throttle = 1.0F;
    for (std::uint64_t t = 210; t < 400; ++t) {
        s.attempt_tick = t;
        (void)det.observe(s);
    }
    require(det.summary().stall_count == 1U, "stall_or_stuck");
}

void test_session_files_and_ipc() {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("mcr-review-test-" + std::to_string(mcr::platform::process_id()));
    std::filesystem::remove_all(dir);
    {
        ReviewConfig cfg;
        cfg.dir = dir;
        cfg.telemetry_stride = 2U;
        ReviewSession session(cfg);

        ReviewTrackMeta meta;
        meta.track_id = "saltwind";
        meta.track_name = "Saltwind Causeway";
        meta.experimental = true;
        meta.start_sim_tick = 18U;
        meta.initial_state_digest = 12345U;
        session.begin_attempt(meta);

        ReviewTickSample s;
        s.attempt_tick = 0U;
        s.sim_tick = 18U;
        s.countdown_stage = 3;
        s.input_throttle = 1.0F;
        session.observe_tick(s);

        // Write a ping IPC request.
        {
            std::ofstream req(dir / "commands" / "req_test1.json");
            req << R"({"id":"test1","cmd":"ping","label":"","ts_ms":1})";
        }
        auto menu_req = session.poll_command(false);
        require(!menu_req.has_value(), "ping produces no frame request");
        const auto ack = mcr::platform::read_text(dir / "commands" / "ack_test1.json", 4096U);
        require(ack.has_value() && ack->find("\"ok\":true") != std::string::npos, "ping ack ok");

        session.on_bookmark("test_bm", true, "bm1");
        auto frame_req = session.take_frame_request(review_now_monotonic_ms(), false);
        require(frame_req.has_value() && frame_req->reason == "bookmark", "bookmark frame queued");
        session.record_captured_frame(*frame_req, 640, 480, true);
        const auto bm_ack = mcr::platform::read_text(dir / "commands" / "ack_bm1.json", 4096U);
        require(bm_ack.has_value() && bm_ack->find("\"ok\":true") != std::string::npos, "bookmark ack");

        session.end_attempt("cancelled", 67890U, 0);
    }
    require(std::filesystem::is_regular_file(dir / "session.json"), "session.json exists");
    require(std::filesystem::is_regular_file(dir / "live_state.json"), "live_state.json exists");
    const auto att = dir / "attempts" / "attempt_0001_saltwind";
    require(std::filesystem::is_regular_file(att / "meta.json"), "meta.json exists");
    require(std::filesystem::is_regular_file(att / "telemetry.jsonl"), "telemetry.jsonl exists");
    require(std::filesystem::is_regular_file(att / "events.jsonl"), "events.jsonl exists");
    require(std::filesystem::is_regular_file(att / "inputs.jsonl"), "inputs.jsonl exists");
    require(std::filesystem::is_regular_file(att / "frames.jsonl"), "frames.jsonl exists");
    const auto meta_text = mcr::platform::read_text(att / "meta.json", 8192U);
    require(meta_text && meta_text->find("\"start_sim_tick\": 18") != std::string::npos,
            "start_sim_tick saved");
    std::filesystem::remove_all(dir);
}

void test_simulation_determinism() {
    const auto world = CourseCollisionWorld::flat_plane(40.0F);
    const auto params = OriginalVehicleParameters::from_model_index(2U);

    auto run_once = [&](ReviewSession *review) -> std::uint64_t {
        OriginalVehicleState car;
        car.max_health = params.max_health;
        car.current_health = params.max_health;
        SkidMarkPool skids;
        OriginalSmokePool smoke;
        if (review) {
            ReviewTrackMeta meta;
            meta.track_id = "det";
            review->begin_attempt(meta);
        }
        for (std::uint64_t t = 0U; t < 240U; ++t) {
            const OriginalVehicleInput input{t < 120U ? -0.35F : 0.45F, 1.0F, 0U};
            require(step_time_trial_vehicle(true, car, input, params, world, &skids, &smoke),
                    "physics step ok");
            if (review) {
                const auto sample =
                    make_review_tick_sample(car, input, nullptr, false, false, 0U, true, t, "racing");
                review->observe_tick(sample);
            }
            skids.step_lifetimes(1);
        }
        if (review) {
            review->end_attempt("finished", original_vehicle_state_digest(car), 240);
        }
        return original_vehicle_state_digest(car);
    };

    const auto dir = std::filesystem::temp_directory_path() /
                     ("mcr-review-det-" + std::to_string(mcr::platform::process_id()));
    std::filesystem::remove_all(dir);
    ReviewConfig cfg;
    cfg.dir = dir;
    ReviewSession session(cfg);
    const std::uint64_t without = run_once(nullptr);
    const std::uint64_t with = run_once(&session);
    std::filesystem::remove_all(dir);
    require(without == with, "review telemetry altered simulation state digest!");
}

} // namespace

int main() {
    try {
        test_uv_and_surfaces();
        test_input_roundtrip_bit_exact();
        test_anomaly_detector();
        test_session_files_and_ipc();
        test_simulation_determinism();
        std::cout << "review_telemetry_test: OK\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}

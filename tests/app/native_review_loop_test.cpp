// Runs the real SDL drive loop (dummy video driver) with ReviewSession
// recording, pause/restart/bookmark events, and replays inputs.jsonl with
// start_sim_tick to prove bit-exact final_state_digest reproduction across
// restarted attempts.
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/review_telemetry.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;

void require(bool cond, const char *msg) {
    if (!cond) throw std::runtime_error(msg);
}

void run(SDL_Window *window) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("mcr-native-review-" + std::to_string(mcr::platform::process_id()));
    std::filesystem::remove_all(dir);

    OriginalVehicleDriveContext context;
    context.parameters = OriginalVehicleParameters::from_model_index(2U);
    context.collision_world = CourseCollisionWorld::flat_plane(40.0F);
    context.initial_state.max_health = context.parameters.max_health;
    context.initial_state.current_health = context.parameters.max_health;

    ReviewConfig cfg;
    cfg.dir = dir;
    cfg.telemetry_stride = 1U;
    ReviewSession session(cfg);

    NativeOriginalDriveLoopOptions options;
    options.frontend_session = true;
    options.review = &session;
    options.review_track.track_id = "synth";
    options.review_track.track_name = "Synthetic Flat";
    options.review_playback_inputs = {
        {0U, 0.0F, 1.0F, 0U},
        {7U, -0.4F, 1.0F, 0U},
        {19U, 0.5F, 0.8F, 0U},
    };
    options.review_playback_stop_ticks = 45U;

    int pauses = 0;
    std::uint64_t final_live_digest = 0U;
    std::uint64_t steps = 0U;
    bool restarted = false;

    NativeOriginalDriveLoopCallbacks callbacks;
    callbacks.on_step = [&](const auto &state, auto &) {
        ++steps;
        final_live_digest = original_vehicle_state_digest(state);
        if (!restarted && steps == 11U) {
            SDL_Event bm{};
            bm.type = SDL_EVENT_KEY_DOWN;
            bm.key.key = SDLK_F9;
            bm.key.scancode = SDL_SCANCODE_F9;
            require(SDL_PushEvent(&bm), SDL_GetError());

            SDL_Event esc{};
            esc.type = SDL_EVENT_KEY_DOWN;
            esc.key.key = SDLK_ESCAPE;
            esc.key.scancode = SDL_SCANCODE_ESCAPE;
            require(SDL_PushEvent(&esc), SDL_GetError());
            restarted = true;
        }
    };
    callbacks.update_scene = [](const auto &, const auto &, const auto &) {};
    callbacks.render = [](const auto &, const auto &) {};
    callbacks.on_pause = [&] {
        return ++pauses == 1 ? NativeDrivePauseChoice::restart : NativeDrivePauseChoice::resume;
    };

    const auto exit =
        run_native_original_drive_loop(window, context, std::move(callbacks), std::move(options));
    require(exit == NativeOriginalDriveLoopExit::race_finished, "loop finished");
    require(session.current_attempt_index() == 2U, "two attempts recorded (initial + restart)");

    const auto att2 = dir / "attempts" / "attempt_0002_synth";
    const auto inputs = load_review_inputs_file(att2 / "inputs.jsonl");
    const auto meta = mcr::platform::read_text(att2 / "meta.json", 16384U);
    require(meta.has_value(), "meta.json present");
    const auto pos = meta->find("\"start_sim_tick\": ");
    require(pos != std::string::npos, "start_sim_tick present");
    const std::uint64_t start_sim_tick =
        std::strtoull(meta->c_str() + pos + 18, nullptr, 10);
    require(start_sim_tick > 0U, "restarted attempt kept non-zero start_sim_tick");

    // Replay attempt 2 using recorded inputs and start_sim_tick.
    OriginalVehicleState replay_car = context.initial_state;
    replay_car.tick = start_sim_tick;
    SkidMarkPool skids;
    OriginalSmokePool smoke;
    std::size_t cursor = 0U;
    OriginalVehicleInput cur{};
    for (std::uint64_t t = 0U; t < 45U; ++t) {
        while (cursor < inputs.size() && inputs[cursor].attempt_tick <= t) {
            cur = {inputs[cursor].steering, inputs[cursor].throttle, inputs[cursor].buttons};
            ++cursor;
        }
        require(step_time_trial_vehicle(true, replay_car, cur, context.parameters,
                                        context.collision_world, &skids, &smoke),
                "replay step ok");
        skids.step_lifetimes(1);
    }
    const std::uint64_t replay_digest = original_vehicle_state_digest(replay_car);
    require(replay_digest == final_live_digest,
            "replayed attempt 2 digest must match live restarted attempt bit-for-bit!");

    // Check F9 bookmark landed in attempt 1 events.jsonl.
    const auto ev1 = mcr::platform::read_text(
        dir / "attempts" / "attempt_0001_synth" / "events.jsonl", 16384U);
    require(ev1.has_value() && ev1->find("manual_bookmark") != std::string::npos,
            "F9 bookmark logged in attempt 1");

    std::filesystem::remove_all(dir);
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    auto *window = SDL_CreateWindow("Native Review Loop Test", 1, 1, SDL_WINDOW_HIDDEN);
    int rc = 0;
    try {
        require(window != nullptr, SDL_GetError());
        run(window);
        std::cout << "native_review_loop_test: OK\n";
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        rc = 1;
    }
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}

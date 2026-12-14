// A real SDL event queue and the public drive loop, with no display, GL or game files.
#include "mcr/app/native_original_drive_loop.hpp"

#include "mcr/audio/combat_cues.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;

void require(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

// Stop after steps 1 and 8 on the first attempt. Restart from the pause menu,
// then stop and cancel after two more steps. Session ticks reset, the live
// vehicle tick and the shared RNG continue, and held controls are cleared.
void run(SDL_Window *window) {
    OriginalVehicleDriveContext context;
    context.parameters = OriginalVehicleParameters::from_model_index(2U);
    context.collision_world = CourseCollisionWorld::flat_plane(40.0F);

    FunGameplayRng gameplay;
    NativeOriginalDriveLoopOptions options;
    options.frontend_session = true;
    options.fun_rng = &gameplay;
    options.fun_session.emplace();
    options.fun_equipment.emplace();
    FunExtraFrontSpec second;
    second.id = 1;
    second.params = context.parameters;
    second.car.pos_y = 5;
    second.live_fire = true;
    second.muzzle_half_extent = 0.09F;
    // A rising edge has an immediate cue when the next six-tick input poll accepts it.
    second.front_weapon_ids = {2, -1, -1};
    second.equipment.front[0] = {1U, 1U, 20U};
    options.extra_front_participants.push_back(second);
    options.local_fire_participant =
        NativeOriginalDriveLoopOptions::LocalFireParticipant{second.id, {SDL_SCANCODE_F, 0, 0}};

    std::vector<std::uint64_t> sessions, scenes, frames, fires, resets;
    std::vector<std::uint32_t> start_states;
    using Capture = std::pair<std::uint64_t, std::uint64_t>;
    std::vector<Capture> captures;
    unsigned pauses{};
    std::uint64_t steps{};
    NativeOriginalDriveLoopCallbacks callbacks;
    callbacks.on_fun_session = [&](const FunModeSession &session) {
        sessions.push_back(session.ticks());
        if (session.ticks() == 0) start_states.push_back(gameplay.state_value());
    };
    callbacks.on_step = [&](const auto &state, auto &) {
        require(++steps == state.tick && steps <= 10,
                "drive loop overran a step or lost vehicle time");
    };
    callbacks.update_scene = [&](const auto &state, const auto &, const auto &) {
        require(state.tick == steps, "scene published before the last step");
        scenes.push_back(state.tick);
    };
    callbacks.render = [&](const auto &state, const auto &) {
        require(!scenes.empty() && scenes.back() == state.tick, "render used a stale scene");
        frames.push_back(state.tick);
    };
    callbacks.on_qa_capture = [&](const auto &state, auto race, auto tick) {
        require(!frames.empty() && state.tick == frames.back(), "capture preceded the draw");
        captures.emplace_back(race, tick);
        if (captures.size() == 1) {
            // This flat world has no pickup candidates. Consume one draw through the
            // caller to distinguish continuing the stream from seeding it again.
            (void)next_fun_objective_random(gameplay.state());
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.key = SDLK_F;
            event.key.scancode = SDL_SCANCODE_F;
            require(SDL_PushEvent(&event), SDL_GetError());
            // These may be bound by another local player. They must never
            // reset the race or change the selected model behind the menu.
            event.key.key = SDLK_R;
            event.key.scancode = SDL_SCANCODE_R;
            require(SDL_PushEvent(&event), SDL_GetError());
            event.key.key = SDLK_1;
            event.key.scancode = SDL_SCANCODE_1;
            require(SDL_PushEvent(&event), SDL_GetError());
        }
    };
    callbacks.on_fun_combat_cues = [&](const auto &cues) {
        for (const auto &cue : cues) {
            if (cue.cue == mcr::audio::CombatCue::front_fire && cue.source_participant == second.id)
                fires.push_back(cue.tick);
        }
    };
    callbacks.on_pause = [&] {
        return ++pauses == 1 ? NativeDrivePauseChoice::restart
                             : NativeDrivePauseChoice::cancel_race;
    };
    callbacks.on_reset = [&] { resets.push_back(steps); };
    callbacks.on_key_down = [](SDL_Keycode, bool) -> std::optional<OriginalVehicleDriveContext> {
        throw std::runtime_error("frontend input escaped to the diagnostic viewer");
    };

    const auto result = run_native_original_drive_loop(window, std::move(context),
                                                       std::move(callbacks), std::move(options));
    require(result == NativeOriginalDriveLoopExit::race_cancelled && pauses == 2,
            "pause or cancel changed");
    require(sessions == decltype(sessions){0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 1, 2},
            "Fun session restart changed");
    // With MCR_QA_FUN_RNG_SEED=42 the initial advance and the caller's draw
    // give these two states in the pre-refactor drive loop.
    require(gameplay.seeded() && start_states == decltype(start_states){11519557U, 26255348U},
            "the gameplay random stream was not shared across restart");
    require(scenes == decltype(scenes){0, 1, 8, 10}, "scene updates changed");
    require(frames == decltype(frames){1, 8, 10}, "render cadence changed");
    require(captures == decltype(captures){{1, 0}, {1, 7}, {2, 1}},
            "capture attempt or tick changed");
    require(resets == decltype(resets){8, 10}, "restart or exit cleanup changed");
    require(fires == decltype(fires){6}, "second binding was lost or carried across restart");
}
} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << SDL_GetError() << '\n';
        return 1;
    }
    auto *window = SDL_CreateWindow("Headless loop", 1, 1, SDL_WINDOW_HIDDEN);
    int result = 0;
    try {
        require(window != nullptr, SDL_GetError());
        run(window);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

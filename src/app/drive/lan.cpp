#include "lan_trace.hpp"
#include "loop.hpp"

#include "mcr/app/lan_drive.hpp"
#include "mcr/app/gamepad_drive_input.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace mcr::app::drive {
namespace {
using namespace std::chrono_literals;
using Exit = NativeOriginalDriveLoopExit;
using Phase = lan::Phase;
using Clock = std::chrono::steady_clock;

lan::Commands sample(DriveLoop &loop, const FrontendRaceRecord &record, std::uint32_t tick,
                     const LanTrace &trace) {
    int count = 0;
    const auto *keys = SDL_GetKeyboardState(&count);
    lan::Commands commands{};
    // Native key order from the profile's up, left, right, down, extra,
    // rear and three front channels. Read every seat from the same snapshot.
    constexpr std::array mapping{0, 3, 1, 2, 6, 7, 8, 4, 5};
    for (const auto &owner : record.local_inputs) {
        if (owner.race_row == championship_no_driver)
            continue;
        const auto &driver = record.network->setup.drivers.at(owner.race_row);
        if (const auto scripted = trace.scripted(tick, driver.seat)) {
            commands[owner.race_row] = lan::command_from_mask(*scripted);
            continue;
        }
        const auto &bindings = record.bindings.at(owner.profile_slot);
        std::uint16_t mask = 0;
        for (std::size_t bit = 0; bit < mapping.size(); ++bit) {
            const auto key = bindings[mapping[bit]];
            if (key && key < count && keys[key])
                mask |= static_cast<std::uint16_t>(1U << bit);
        }
        // Keyboard keys keep their digital semantics (exact endpoints).
        // A controller adds partial steering and pedals when enabled.
        commands[owner.race_row] = lan_player_command(
            loop.player_input_for_row(owner.race_row, lan_keyboard_input(mask)));
    }
    return commands;
}
} // namespace

NativeOriginalDriveLoopExit DriveLoop::run_network() {
    auto &record = *race.options.network_race;
    auto &link = *record.network->drive;
    auto &session = link.session;
    LanTrace trace(record);
    if (!fleet())
        throw std::logic_error("LAN grid is missing");
    const auto checkpoint = [&] {
        lan::Checkpoint check;
        if (arena)
            check.arena(*arena);
        else
            check.circuit(*versus);
        check.contacts(contacts);
        return check;
    };
    // Compare the initialized course, objects, CPU and vehicle state as
    // well as menu selections before anyone can start their countdown.
    lan::Hash initial;
    initial.add(network_setup_digest(record));
    initial.add(checkpoint().digest());
    trace.starts(race.options.versus_grid);
    const auto trace_grid = [&](std::int32_t at) {
        if (arena)
            trace.arena(at, *arena, contacts);
        else
            trace.grid(at, *versus, contacts);
    };
    trace_grid(-1);
    if (!session.loaded(initial.value()))
        return Exit::race_cancelled;
    link.pump();
    render();
    ++rendered_frames;

    std::array<lan::Digest, lan::ticks_per_input> hashes{};
    std::uint32_t tick{};
    auto deadline = Clock::now(), next_frame = deadline, last_draw = deadline;
    std::optional<FrameTime> blocked;
    auto blocked_us = [&]() -> std::int64_t {
        return blocked
                   ? std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - *blocked)
                         .count()
                   : 0;
    };
    const auto offer = [&] {
        while (session.needs_input()) {
            const auto at = session.stats().offered;
            // Paired replay: request the regular pause panel on the same
            // command boundary as a recorded surrender. Do not submit
            // past it. Both drivers still have to use the actual panel.
            if (trace.pause_at == at) {
                if (tick == at) {
                    if (!session.act({lan::Op::pause}))
                        throw std::logic_error("scheduled LAN pause rejected");
                    trace.pause_at.reset();
                }
                return;
            }
            auto input = sample(*this, record, at, trace);
            if (!session.submit(input)) {
                if (session.phase() == Phase::closed)
                    return;
                throw std::logic_error("local LAN input rejected");
            }
            trace.offered(at, input);
        }
    };

    for (;;) {
        SDL_Event event{};
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return Exit::window_closed;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                gamepad_focused = false;
                reset_gamepads();
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                gamepad_focused = true;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE &&
                !event.key.repeat && session.phase() == Phase::racing) {
                reset_gamepads();
                (void)session.act({lan::Op::pause});
            }
        }
        poll_gamepads();
        link.pump();
        if (session.phase() == Phase::loading) {
            deadline = Clock::now();
            SDL_Delay(2);
            continue;
        }
        const bool pausing = session.phase() == Phase::paused;
        if (pausing && !session.window()) {
            reset_gamepads();
            if (race.scene_changed) {
                publish_scene();
                render();
                ++rendered_frames;
            }
            trace.panel(tick);
            const auto result = race.callbacks.on_pause();
            if (result == NativeDrivePauseChoice::window_closed)
                return Exit::window_closed;
            if (result != NativeDrivePauseChoice::resume)
                return Exit::race_cancelled;
            deadline = next_frame = Clock::now();
            blocked.reset();
            continue;
        }
        if (!pausing && session.phase() != Phase::racing)
            return Exit::race_cancelled;
        offer();
        // Limit work per pump without dropping ticks. On a long interruption
        // rebase the wall clock, preserving the pending authoritative window.
        const auto now = Clock::now();
        // A 100 ms draw may leave several complete bundles due. Replacing
        // the deadline with now here would reduce play to one tick per draw.
        deadline = std::max(deadline, now - 100ms);
        bool finished = false;
        for (unsigned n = 0; n < 8 && (pausing || trace.fast || deadline <= now); ++n) {
            const auto *bundle = session.window();
            if (!bundle) {
                if (!blocked)
                    blocked = Clock::now();
                break;
            }
            const auto sub = tick % lan::ticks_per_input;
            if (!sub) {
                if (bundle->input.tick != tick)
                    throw std::logic_error("nonconsecutive LAN tick");
                trace.consumed(*bundle, blocked_us());
                blocked.reset();
                for (std::size_t i = 0; i < record.network->setup.drivers.size(); ++i) {
                    if (!record.network->setup.drivers[i].active)
                        continue; // replacement CPU
                    const auto &command = bundle->input.commands[i];
                    race_inputs[i] = {lan::controls(command),
                                      nullptr,
                                      false,
                                      true,
                                      (bundle->surrendered & (1U << i)) != 0,
                                      command.retain};
                }
            }
            finished = step_once({});
            // The explosion origin is also carried to the next grid. Update
            // it at a shared tick boundary, independent of local redraws.
            fleet()->publish_render_anchors();
            const auto check = checkpoint();
            hashes[sub] = check.digest();
            trace_grid(static_cast<std::int32_t>(tick));
            trace.tick(tick, check);
            ++tick;
            deadline += std::chrono::nanoseconds(8333333 + (tick % 3 == 0 ? 1 : 0));
            if (finished || sub + 1 == lan::ticks_per_input) {
                // A finish inside a four-tick command closes that command
                // without advancing past the last coordinator tick.
                std::fill(hashes.begin() + sub + 1, hashes.end(), hashes[sub]);
                if (!session.commit(hashes))
                    return Exit::race_cancelled;
                if (finished)
                    break;
                offer();
            }
        }
        // Flush the next commands *before* a potentially blocking buffer
        // swap. Both peers can make progress while their partner draws.
        if (!finished) {
            link.pump();
            if (session.phase() != Phase::racing)
                continue;
        }
        const bool behind = !trace.fast && deadline < now - 8ms;
        const bool due = now >= next_frame && (!behind || now - last_draw >= 83ms);
        if (finished || (race.scene_changed && due)) {
            publish_scene();
            render();
            ++rendered_frames;
            last_draw = Clock::now();
            next_frame = now + trace.frame_interval;
        }
        if (finished) {
            if (!finish_race())
                throw std::logic_error("network tick ended before finish");
            trace.finish(tick, rendered_frames);
            if (race.callbacks.on_reset)
                race.callbacks.on_reset();
            return drive_exit;
        }
        if ((blocked && !session.window()) || (!trace.fast && deadline > Clock::now() + 1ms))
            SDL_Delay(1);
    }
}
} // namespace mcr::app::drive

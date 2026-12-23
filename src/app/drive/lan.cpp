#include "lan_forecast.hpp"
#include "lan_probe.hpp"
#include "lan_trace.hpp"
#include "loop.hpp"

#include "mcr/app/lan_drive.hpp"
#include "mcr/app/gamepad_drive_input.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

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

// Keeps the race going without the window thread: carries messages, answers
// pings and, on the host, publishes each window when it is due.
class LanService {
  public:
    LanService(LanDrive &link, LanProbe &probe, bool clocked)
        : link_(link), probe_(probe), clocked_(clocked),
          thread_([this](std::stop_token stop) { run(stop); }) {}

  private:
    void run(std::stop_token stop) {
        (void)SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
        auto last = Clock::now();
        while (!stop.stop_requested()) {
            probe_.serviced();
            {
                // The pause panel holds the lock for as long as it is open:
                // read the clock once the wait is over.
                const std::scoped_lock lock(link_.access);
                const auto now = Clock::now();
                // After an interruption take in everything the others sent
                // before deciding which commands are missing.
                if (!probe_.offline())
                    for (int pass = now - last > 50ms ? 16 : 1; pass > 0; --pass)
                        link_.exchange();
                last = now;
                if (clocked_)
                    link_.session.advance(static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            now.time_since_epoch())
                            .count()));
            }
            SDL_Delay(1);
        }
    }
    LanDrive &link_;
    LanProbe &probe_;
    bool clocked_;
    std::jthread thread_;
};

// How far the cars jump when a guess is replaced: this computer's cars, and
// the farthest of the others.
std::pair<double, double> moved(const simulation::VehicleFleet &from,
                                const LanForecast::Poses &to,
                                const ChampionshipLocalInputMap &owners) {
    double own = 0, others = 0;
    for (std::size_t i = 0; i < from.size(); ++i) {
        const auto &car = from.car(i);
        const double distance =
            std::hypot(car.pos_x - to[i].x, car.pos_y - to[i].y, car.pos_z - to[i].z);
        const bool local = std::ranges::any_of(
            owners, [&](const auto &owner) { return owner.race_row == i; });
        (local ? own : others) = std::max(local ? own : others, distance);
    }
    return {own, others};
}
} // namespace

NativeOriginalDriveLoopExit DriveLoop::run_network() {
    auto &record = *race.options.network_race;
    auto &link = *record.network->drive;
    auto &session = link.session;
    const auto &setup = record.network->setup;
    LanTrace trace(record);
    LanProbe probe;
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
    // Guests alone can be cut off from the race clock. A replay waits for
    // every recorded command and never guesses.
    const bool guessing = !session.hosting() && !trace.strict;
    if (guessing)
        forecast.emplace(race, versus ? &*versus : nullptr, arena ? &*arena : nullptr);
    render();
    ++rendered_frames;

    // From here to the end of the function two threads share the session.
    const LanService service(link, probe, session.hosting() && !trace.strict);
    struct View {
        Phase phase;
        std::uint32_t published;
    };
    const auto view = [&] { return View{session.phase(), session.stats().published}; };

    constexpr std::uint32_t window_ticks = lan::ticks_per_input;
    // Later windows queue up behind the current one when this computer lags.
    // Half a frame is made up unnoticed; more is played at once.
    constexpr std::uint32_t healthy = lan::Session::lead;
    constexpr std::uint32_t far_behind = 3 * lan::Session::lead;
    // Wait this long for a window before showing a guess.
    constexpr auto patience = 16ms;

    std::array<lan::Digest, window_ticks> hashes{};
    std::uint32_t tick{};  // confirmed ticks played
    std::uint32_t shown{}; // ticks seen on the screen, guesses included
    std::optional<lan::Bundle> window;
    std::map<std::uint32_t, lan::Bundle> guesses;
    lan::Bundle latest; // the newest confirmed commands
    bool wrong_guess{};
    bool late{};    // far behind the host, until it is made up
    bool rolling{}; // the race has started, or gone on after a pause
    LanRequests guess_inputs = race_inputs;
    // `deadline` belongs to tick `shown`.
    auto deadline = Clock::now(), next_frame = deadline, last_draw = deadline;
    std::optional<FrameTime> blocked;
    auto blocked_us = [&]() -> std::int64_t {
        return blocked
                   ? std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - *blocked)
                         .count()
                   : 0;
    };
    const auto period = [](std::uint32_t at) {
        return std::chrono::nanoseconds(8333333 + (at % 3 == 0 ? 1 : 0));
    };
    const auto offer = [&] {
        if (probe.holds_input())
            return;
        for (;;) {
            const std::scoped_lock lock(link.access);
            if (!session.needs_input(shown))
                return;
            const auto at = session.input_tick();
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
            probe.sampled(at);
        }
    };
    const auto pump = [&] {
        const std::scoped_lock lock(link.access);
        if (!probe.offline())
            link.pump();
        return view();
    };
    // This computer's commands are known; the others keep their wheel and
    // pedals where they were. Nobody is assumed to shoot.
    const auto guess = [&](std::uint32_t at) {
        lan::Bundle bundle = latest;
        bundle.input.tick = at;
        const std::scoped_lock lock(link.access);
        const auto *sent = session.offered(at);
        for (std::size_t i = 0; i < setup.drivers.size(); ++i) {
            auto &command = bundle.input.commands[i];
            command.actions = 0;
            if (sent && setup.drivers[i].peer == session.id() &&
                !(bundle.surrendered & (1U << i)))
                command = (*sent)[i];
        }
        return bundle;
    };
    const auto same = [](const lan::Bundle &a, const lan::Bundle &b) {
        return a.input.commands == b.input.commands && a.surrendered == b.surrendered;
    };
    const auto step_guess = [&] {
        const auto at = forecast->tick();
        const auto start = at - at % window_ticks;
        if (window && window->input.tick == start) {
            // The confirmed race stands in the middle of this window.
            apply_window(guess_inputs, setup, window->input.commands, window->surrendered);
        } else {
            auto known = guesses.find(start);
            if (known == guesses.end())
                known = guesses.emplace(start, guess(start)).first;
            apply_window(guess_inputs, setup, known->second.input.commands,
                         known->second.surrendered);
        }
        return forecast->step(guess_inputs);
    };
    const auto raw = [](const simulation::VehicleFleet &cars) {
        LanForecast::Poses result;
        for (std::size_t i = 0; i < cars.size(); ++i)
            result.push_back(cars.pose(i));
        return result;
    };
    // The screen goes over from the guess to the confirmed race.
    const auto correct = [&](const simulation::VehicleFleet &from,
                             const simulation::VehicleFleet &to, std::uint32_t at) {
        const auto [own, others] = moved(to, raw(from), race.options.championship_inputs);
        probe.corrected(at, tick, own, others);
        const auto now = Clock::now();
        forecast->glide(forecast->poses(from, now), to, now);
    };
    const auto end_guess = [&] {
        if (forecast)
            forecast->stop();
        guesses.clear();
        wrong_guess = false;
        shown = tick;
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
                !event.key.repeat) {
                const std::scoped_lock lock(link.access);
                if (session.phase() == Phase::racing) {
                    reset_gamepads();
                    (void)session.act({lan::Op::pause});
                }
            }
        }
        poll_gamepads();
        auto state = pump();
        if (state.phase == Phase::loading) {
            deadline = Clock::now();
            SDL_Delay(2);
            continue;
        }
        const bool pausing = state.phase == Phase::paused;
        if (pausing && !window && tick >= state.published) {
            // Everyone stops on the same confirmed tick.
            end_guess();
            reset_gamepads();
            if (race.scene_changed) {
                publish_scene();
                render();
                ++rendered_frames;
            }
            trace.panel(tick);
            NativeDrivePauseChoice result;
            {
                // The panel services the session itself.
                const std::scoped_lock lock(link.access);
                result = race.callbacks.on_pause();
            }
            if (result == NativeDrivePauseChoice::window_closed)
                return Exit::window_closed;
            if (result != NativeDrivePauseChoice::resume)
                return Exit::race_cancelled;
            deadline = next_frame = Clock::now();
            blocked.reset();
            rolling = false;
            continue;
        }
        if (!pausing && state.phase != Phase::racing)
            return Exit::race_cancelled;
        probe.reached(shown);
        offer();
        const auto now = Clock::now();
        // A 100 ms draw may leave several complete bundles due. Replacing
        // the deadline with now here would reduce play to one tick per draw.
        deadline = std::max(deadline, now - 100ms);
        bool finished = false;
        bool confirmed_any = false;
        // Limit work per pass without dropping ticks. Ticks that were already
        // shown, or are long overdue, do not wait for the clock.
        for (unsigned n = 0;; ++n) {
            late = state.published > tick + (late ? healthy : far_behind);
            if (!(pausing || trace.fast || tick < shown || late || deadline <= now))
                break;
            if (n >= 8 && (trace.fast || Clock::now() - now > 12ms))
                break;
            const auto sub = tick % window_ticks;
            if (!sub && !window) {
                {
                    const std::scoped_lock lock(link.access);
                    state = view();
                    if (const auto *next = session.window())
                        window = *next;
                }
                if (!window) {
                    if (!blocked)
                        blocked = Clock::now();
                    break;
                }
                if (window->input.tick != tick)
                    throw std::logic_error("nonconsecutive LAN tick");
                trace.consumed(*window, blocked_us());
                // A computer whose windows arrive a little late moves its
                // clock back, one that has them early catches up.
                if (tick < shown) {
                    if (state.published <= tick + window_ticks)
                        deadline += 1ms;
                } else if (blocked) {
                    deadline += std::clamp<Clock::duration>(Clock::now() - deadline, 0ms, 1ms);
                } else if (state.published >= tick + window_ticks + healthy) {
                    deadline -= 2ms;
                }
                blocked.reset();
                rolling = true;
                latest = *window;
                if (const auto known = guesses.find(tick); known != guesses.end()) {
                    wrong_guess |= !same(known->second, *window);
                    guesses.erase(known);
                }
                apply_window(race_inputs, setup, window->input.commands, window->surrendered);
            }
            catching_up = late || shown > tick + far_behind;
            finished = step_once({});
            confirmed_any = true;
            // The explosion origin is also carried to the next grid. Update
            // it at a shared tick boundary, independent of local redraws.
            fleet()->publish_render_anchors();
            const auto check = checkpoint();
            hashes[sub] = check.digest();
            trace_grid(static_cast<std::int32_t>(tick));
            trace.tick(tick, check);
            ++tick;
            if (forecast && forecast->active() && tick == forecast->tick()) {
                // The confirmed race has caught up with the screen.
                correct(*forecast->fleet(), *fleet(), tick);
                end_guess();
            }
            if (tick > shown) {
                shown = tick;
                // A tick made up out of turn leaves the clock alone.
                if (deadline <= now || !late)
                    deadline += period(tick - 1);
            }
            if (finished || sub + 1 == window_ticks) {
                // A finish inside a four-tick command closes that command
                // without advancing past the last coordinator tick.
                std::fill(hashes.begin() + sub + 1, hashes.end(), hashes[sub]);
                window.reset();
                {
                    const std::scoped_lock lock(link.access);
                    if (!session.commit(hashes))
                        return Exit::race_cancelled;
                }
                if (finished)
                    break;
                offer();
            }
        }
        catching_up = false;

        if (finished)
            end_guess();
        if (guessing && !pausing && !finished) {
            const auto limit = tick + lan::Session::horizon;
            if (forecast->active() && wrong_guess && blocked) {
                // Everything that arrived is played. Work the screen out
                // again from there.
                const auto at = Clock::now();
                const auto before = forecast->poses(*forecast->fleet(), at);
                const auto place = raw(*forecast->fleet());
                const auto target = forecast->tick();
                forecast->follow(tick);
                std::erase_if(guesses, [&](const auto &g) { return g.first < target; });
                while (forecast->tick() < target && step_guess()) {
                }
                const auto [own, others] =
                    moved(*forecast->fleet(), place, race.options.championship_inputs);
                probe.corrected(target, tick, own, others);
                forecast->glide(before, *forecast->fleet(), at);
                wrong_guess = false;
            } else if (!forecast->active() && rolling && blocked && now >= deadline + patience) {
                forecast->follow(tick);
            }
            for (unsigned n = 0; forecast->active() && n < 12 && deadline <= now && shown < limit;
                 ++n) {
                offer();
                if (!step_guess())
                    break;
                shown = forecast->tick();
                deadline += period(shown - 1);
                race.scene_changed = true;
            }
        }
        // Flush the next commands *before* a potentially blocking buffer
        // swap. Both peers can make progress while their partner draws.
        if (!finished) {
            state = pump();
            if (state.phase != Phase::racing)
                continue;
        }
        const bool behind = !trace.fast && deadline < now - 8ms;
        const bool due = now >= next_frame && (!behind || now - last_draw >= 83ms);
        if (finished || (race.scene_changed && due)) {
            const auto draw = [&] {
                publish_scene();
                render();
            };
            const auto at = Clock::now();
            if (forecast && !finished && (forecast->active() || forecast->gliding(at))) {
                forecast->present(tick, at, [&] {
                    if (forecast->arena())
                        show(*forecast->arena());
                    else
                        show(*forecast->circuit());
                    if (forecast->active() && race.callbacks.on_guess)
                        race.callbacks.on_guess(presentation_state());
                    draw();
                });
            } else {
                draw();
            }
            ++rendered_frames;
            probe.drawn();
            probe.picture(shown, tick, state.published);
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
        if ((blocked && !confirmed_any) || (!trace.fast && deadline > Clock::now() + 1ms))
            SDL_Delay(1);
    }
}
} // namespace mcr::app::drive

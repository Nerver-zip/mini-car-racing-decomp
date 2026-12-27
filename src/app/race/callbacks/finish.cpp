#include "mcr/app/lan_drive.hpp"
#include "original.hpp"

#include "race/hd/picture.hpp"

#include "mcr/render/frontend_canvas.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace mcr::app::race {

void OriginalDrive::wire_dialogs() {
    // The system pointer is never shown by the original.
    (void)SDL_HideCursor();
    callbacks.on_pause = [this] { return on_pause(); };
    callbacks.on_fun_finish = []() {
        // Original Fun modes continue through frontend results.
        return app::NativeDriveFinishChoice::leave;
    };
    callbacks.on_finish = [this](std::int32_t ticks) { return on_finish(ticks); };
}

// The race picture that render_frame() just made, below a box.
RaceBoxView OriginalDrive::box_view() {
    if (!drive.picture) return classic_box_view(viewer.renderer);
    drive.picture->freeze();
    return {viewer.renderer.window(), drive.picture->box_canvas(),
            [this](const render::FrontendCanvas &canvas) { drive.picture->show_box(canvas); },
            [this](float x, float y) { return drive.picture->box_point(x, y); }};
}

NativeDrivePauseChoice OriginalDrive::on_pause() {
    drive.render_frame(rendered_tick, false);
    drive.maybe_capture_review_frame(false, true, false);
    // Template 0x8F: initial focus on the default "Ok". Race
    // audio is silent while the box is open; the finish box,
    // unlike this one, leaves it playing.
    viewer.sound.suspend();
    if (viewer.frontend_record && viewer.frontend_record->network) {
        render::FrontendBackdrop backdrop;
        std::vector<std::uint8_t> rgba;
        render::FrontendCanvas frozen;
        if (drive.picture) {
            rgba = drive.picture->read(backdrop.width, backdrop.height);
            backdrop.window = rgba;
        } else {
            frozen = capture_race_canvas(viewer.renderer);
        }
        backdrop.pixels = std::as_const(frozen).pixels();
        const auto choice = viewer.frontend_record->network->drive->panel(backdrop);
        viewer.sound.resume();
        return choice;
    }
    // The World Tour can start a race again, like Time Trial. The other grids
    // have the original's box, which only leaves the race.
    const bool restart = viewer.frontend_record && viewer.frontend_record->circuit;
    if ((viewer.grid_session && !restart) ||
        (viewer.options.sandbox_course && viewer.frontend_record &&
         viewer.frontend_record->fun_session)) {
        const auto choice = run_race_dialog(
            box_view(), render::fun_pause_box_buttons, 1,
            [&](render::FrontendCanvas &canvas, int focused, int pressed) {
                render::draw_fun_pause_box(canvas, viewer.dialogs->widgets.art(),
                                           viewer.dialogs->font, focused, pressed);
            },
            viewer.dialogs->widgets.pointer, &viewer.options.runtime, viewer.options.gamepads);
        viewer.sound.resume();
        if (!choice) return app::NativeDrivePauseChoice::window_closed;
        return *choice == 0 ? app::NativeDrivePauseChoice::cancel_race
                            : app::NativeDrivePauseChoice::resume;
    }
    const auto choice = run_race_dialog(
        box_view(), render::pause_box_buttons, 2,
        [&](render::FrontendCanvas &canvas, int focused, int pressed) {
            render::draw_pause_box(canvas, viewer.dialogs->widgets.art(), viewer.dialogs->font,
                                   focused, pressed);
        },
        viewer.dialogs->widgets.pointer, &viewer.options.runtime, viewer.options.gamepads);
    viewer.sound.resume();
    if (!choice) return app::NativeDrivePauseChoice::window_closed;
    if (*choice == 0) return app::NativeDrivePauseChoice::restart;
    if (*choice == 1) return app::NativeDrivePauseChoice::cancel_race;
    return app::NativeDrivePauseChoice::resume;
}

NativeDriveFinishResult OriginalDrive::on_finish(std::int32_t total_ticks) {
    // Compose under the dialog first: the original's HUD still
    // shows the previous record there.
    drive.render_frame(rendered_tick, false);
    drive.maybe_capture_review_frame(false, false, true);
    const auto frozen = box_view();
    const auto previous = viewer.record_ticks.value_or(0);
    const bool beaten = simulation::time_trial_record_beaten(previous, total_ticks);
    if (beaten) {
        viewer.record_ticks = total_ticks;
        viewer.record_centis = static_cast<int>(static_cast<std::int64_t>(total_ticks) * 100 / 120);
        if (viewer.frontend_record != nullptr) {
            viewer.frontend_record->best_ticks = total_ticks;
            viewer.frontend_record->improved = true;
        }
    }
    const std::array buttons{render::yes_no_box_yes, render::yes_no_box_no};
    // The original opens this box with "No" focused.
    const auto choice = run_race_dialog(
        frozen, buttons, 1,
        [&](render::FrontendCanvas &canvas, int focused, int pressed) {
            render::draw_yes_no_box(canvas, viewer.dialogs->widgets.art(), viewer.dialogs->font,
                                    beaten ? "Best time! Race again?" : "Too slow! Race again?",
                                    focused, pressed);
        },
        viewer.dialogs->widgets.pointer, &viewer.options.runtime, viewer.options.gamepads);
    // Independent of the stored record: only the runs of this
    // stay compete, and only on "Race again".
    if (drive.ghost_track && choice && *choice == 0)
        (void)drive.ghost_track->promote_on_race_again(total_ticks);
    app::NativeDriveFinishResult result;
    result.best_record_ticks = viewer.record_ticks;
    result.choice = !choice ? app::NativeDriveFinishChoice::window_closed
                            : (*choice == 0 ? app::NativeDriveFinishChoice::race_again
                                            : app::NativeDriveFinishChoice::leave);
    return result;
}

} // namespace mcr::app::race

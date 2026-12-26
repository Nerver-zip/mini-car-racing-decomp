#include "mcr/app/native_race_viewer.hpp"
#include "mcr/app/lan_drive.hpp"

#include "race/options.hpp"
#include "race/scene/drive.hpp"
#include "race/viewer.hpp"

#include <exception>
#include <iostream>

namespace mcr::app {
namespace {

int run(const race::Options &options, FrontendRaceRecord *record, SDL_Window *window,
        ReviewSession *review = nullptr, race::ReviewFrameWriter *review_writer = nullptr) {
    pump_lan_loading(record);
    race::Viewer viewer(options, record, window, review, review_writer);
    pump_lan_loading(record);
    if (options.drive_mode || options.legacy_drive_mode) return race::run_drive(viewer);
    return viewer.inspect();
}

} // namespace

int run_native_race_viewer(int argc, char **argv, FrontendRaceRecord *record, SDL_Window *window) {
    try {
        return run(race::parse_options(argc, argv), record, window);
    } catch (const std::exception &error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return 1;
    }
}

RaceExit run_frontend_race(const GameFiles &files, RaceLaunch &launch, SDL_Window *window,
                           render::OutputPolicy output, platform::SdlGamepads *gamepads,
                           ReviewSession *review, race::ReviewFrameWriter *review_writer) {
    try {
        auto options = race::frontend_options(launch, files);
        options.output = output;
        options.gamepads = gamepads;
        switch (run(options, &launch.record, window, review, review_writer)) {
        case native_race_frontend_cancelled: return RaceExit::cancelled;
        case native_race_frontend_finished: return RaceExit::finished;
        case native_race_frontend_window_closed: return RaceExit::window_closed;
        default: return RaceExit::failed;
        }
    } catch (const std::exception &error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return RaceExit::failed;
    }
}

} // namespace mcr::app

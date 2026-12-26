#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/render/presentation.hpp"

#include <filesystem>

struct SDL_Window;

namespace mcr::platform {
class SdlGamepads;
}

namespace mcr::app {

class ReviewSession;
namespace race {
class ReviewFrameWriter;
}

inline constexpr int native_race_frontend_cancelled = 10;
inline constexpr int native_race_frontend_window_closed = 11;
inline constexpr int native_race_frontend_finished = 12;

[[nodiscard]] RaceExit run_frontend_race(const GameFiles &files, RaceLaunch &race, SDL_Window *window,
                                         render::OutputPolicy output = {},
                                         platform::SdlGamepads *gamepads = nullptr,
                                         ReviewSession *review = nullptr,
                                         race::ReviewFrameWriter *review_writer = nullptr);

// Run the reconstructed race viewer in-process. Options use the same spelling
// as the standalone mcr_race_viewer command line.
[[nodiscard]] int run_native_race_viewer(int argc, char **argv,
                                         FrontendRaceRecord *record = nullptr,
                                         SDL_Window *window = nullptr);

} // namespace mcr::app

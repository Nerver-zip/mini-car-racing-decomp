#include "mcr/app/native_frontend.hpp"
#include "frontend/diagnostics.hpp"
#include "frontend/menu.hpp"
#include "frontend/race.hpp"
#include "frontend/screen.hpp"
#include "mcr/app/lan_drive.hpp"

#include "mcr/app/build_info.hpp"
#include "mcr/app/championship_tour_store.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/stats_keeper.hpp"
#include "mcr/app/tour_art.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/platform/sdl_hints.hpp"
#include "mcr/platform/sdl_gamepads.hpp"

#include <SDL3/SDL.h>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

namespace mcr::app {

void show_startup_error(const std::string &message) {
    (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mini Car Racing", message.c_str(),
                                   nullptr);
}

int run_native_frontend(const GameFiles &files, const std::filesystem::path &profile_path,
                        const DisplaySettings &display, const FrontendReady &ready,
                        const RuntimeEnhancements &enhancements) {
    std::optional<TourArt> tour;
    if (enhancements.effective[Feature::championship_tour]) {
        std::string problem;
        tour = find_tour_art(files.assets, problem);
        if (!tour)
            std::cerr << "mini-car-racing: the Championship Tour needs its asset package in "
                      << platform::utf8(files.assets) << (problem.empty() ? "" : "; " + problem)
                      << '\n';
    }
    const frontend::MenuAssets media(files, std::move(tour));
    FrontendNavigationState state;
    if (media.tour) state.tour_places = media.tour->places;
    RaceSession races;
    frontend::NetworkGame network(files.dat);
    formats::AsphaltDuellSaveFile save = formats::AsphaltDuellSaveFile::defaults(0U);
    std::optional<formats::AsphaltDuellSaveFile::Bytes> saved_bytes;
    if (!profile_path.empty()) {
        if (read_profile_schema(profile_path) > profile_schema)
            throw std::runtime_error(
                "Your drivers and saves were written by a newer version of the game, which this "
                "version cannot open safely. Choose the newer version, or restore a backup. "
                "Nothing was changed.");
        if (const auto loaded = read_frontend_profile(profile_path)) {
            save = *loaded;
            saved_bytes = save.bytes();
        } else if (std::filesystem::exists(profile_path)) {
            // The original silently replaces an unreadable profile; keep a
            // copy of ours instead of destroying it.
            auto backup = profile_path;
            backup += ".unreadable";
            std::filesystem::copy_file(profile_path, backup,
                                       std::filesystem::copy_options::overwrite_existing);
        }
        load_frontend_profile(save, state);
        if (save.driver_count() == 0U) begin_first_run(state);
    }
    // The Tour file is only opened while the feature is on.
    std::optional<TourStore> tours;
    if (enhancements.effective[Feature::championship_tour]) {
        state.tour_enabled = true;
        if (!profile_path.empty()) {
            tours.emplace(championship_tour_file(profile_path));
            if (!tours->load(state)) {
                std::cerr << "mini-car-racing: the Championship Tour was saved by a newer version "
                             "and stays closed; nothing was changed\n";
                state.tour_enabled = false;
                tours.reset();
            } else if (tours->damaged()) {
                std::cerr << "mini-car-racing: the Championship Tour could not be read and was kept "
                             "as " << platform::utf8(*tours->damaged()) << '\n';
            }
        }
    }
    // So are the statistics.
    std::optional<StatsKeeper> stats;
    if (enhancements.effective[Feature::driver_stats] && !profile_path.empty()) {
        stats.emplace(profile_path, stats_collected());
        state.stats.enabled = stats->open(state, saved_bytes.value_or(save.bytes()));
        const auto &store = stats->store();
        if (!state.stats.enabled) {
            std::cerr << "mini-car-racing: the driver statistics stay closed: " << store.problem()
                      << "; nothing was changed\n";
            stats.reset();
        } else if (store.damaged()) {
            std::cerr << "mini-car-racing: the driver statistics could not be read and were kept as "
                      << platform::utf8(*store.damaged()) << '\n';
        }
    }
    frontend::configure_diagnostics(state);
    // The original writes the profile on driver changes and at exit.
    const auto persist = [&] {
        if (profile_path.empty()) return;
        if (tours) {
            try {
                tours->save(state);
            } catch (const std::exception &error) {
                std::cerr << "could not write the Championship Tour: " << error.what() << '\n';
            }
        }
        store_frontend_profile(state, save);
        if (saved_bytes != save.bytes()) {
            if (!write_frontend_profile(profile_path, save)) {
                std::cerr << "could not write profile " << profile_path << '\n';
                return;
            }
            saved_bytes = save.bytes();
        }
        // After the profile, which says who the drivers are.
        if (stats) stats->save(state, save.bytes());
    };
    bool intro_pending = true;
    std::size_t capture_sequence_index = 0U;
    platform::set_video_hints();
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error("SDL video initialization failed: " + std::string(SDL_GetError()));
    }
    struct VideoGuard {
        ~VideoGuard() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } video_guard;
    std::optional<platform::SdlGamepads> gamepads;
    if (enhancements.effective[Feature::gamepad]) gamepads.emplace();
    auto *gamepad_service = gamepads ? &*gamepads : nullptr;
    if (gamepad_service) gamepad_service->poll();
    frontend::WindowTrace trace;
    frontend::Screen screen(display);
    SDL_Window *window = screen.window();
    if (!screen.note().empty()) std::cerr << "mini-car-racing: " << screen.note() << '\n';
    screen.enhance(enhancements.graphics, media);
    screen.show();
    if (ready) screen.on_first_picture([&] { ready(screen.placement()); });
    trace.log(window, "renderer-created");
    const auto show_menu = [&](bool intro, const render::FrontendBackdrop &scene = {}) {
        return frontend::Menu(screen, media, state, races, network, stats ? &*stats : nullptr,
                              capture_sequence_index, persist, enhancements, gamepad_service)
            .run(intro, scene);
    };
    const auto panel = [&](const render::FrontendBackdrop &scene) {
        // Reuse the real panel, text editing and keyboard/mouse navigation.
        // Restore the existing GL race context after the menu renderer yields.
        const auto context = SDL_GL_GetCurrentContext();
        const auto result = show_menu(false, scene);
        if (context && !SDL_GL_MakeCurrent(window, context))
            throw std::runtime_error("could not resume network race renderer");
        if (result == frontend::Menu::Result::quit)
            return NativeDrivePauseChoice::window_closed;
        return state.lan.live ? NativeDrivePauseChoice::resume
                              : NativeDrivePauseChoice::cancel_race;
    };
    for (;;) {
        // Keep the renderer alive with the window so SDL never replaces the
        // native window when a menu visit begins or ends.
        const auto result = show_menu(intro_pending);
        intro_pending = false;
        persist();
        if (result == frontend::Menu::Result::quit) break;
        trace.log(window, "enter-race");
        const auto outcome =
            state.lan.live
                ? frontend::play_network(state, races, network, stats ? &*stats : nullptr, files, screen, panel,
                                         enhancements, gamepad_service)
                : frontend::play_race(state, races, stats ? &*stats : nullptr, files, screen, enhancements, gamepad_service);
        trace.log(window, "return-from-race");
        if (outcome.save_profile) persist();
        if (!outcome.keep_running) break;
    }
    if (stats && saved_bytes) stats->close(state, *saved_bytes);
    return 0;
}

} // namespace mcr::app

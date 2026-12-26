#include "mcr/app/native_frontend.hpp"
#include "frontend/diagnostics.hpp"
#include "frontend/menu.hpp"
#include "frontend/race.hpp"
#include "frontend/screen.hpp"
#include "race/review_capture.hpp"
#include "mcr/app/lan_drive.hpp"
#include "mcr/app/review_telemetry.hpp"

#include "mcr/app/build_info.hpp"
#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/race_read_ahead.hpp"
#include "mcr/app/stats_keeper.hpp"
#include "mcr/app/tour_art.hpp"
#include "mcr/app/world_tour/save.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/platform/sdl_gamepads.hpp"
#include "mcr/platform/sdl_hints.hpp"

#ifdef MCR_WORLD_TOUR_TEST_LEAGUE
#include "extra_league.hpp"
#endif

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
                        const RuntimeEnhancements &enhancements,
                        const std::optional<std::filesystem::path> &review_dir) {
    std::optional<ReviewSession> review_session;
    std::optional<race::ReviewFrameWriter> review_writer;
    if (auto cfg = ReviewConfig::from_env_or_path(review_dir)) {
        review_session.emplace(std::move(*cfg));
        review_writer.emplace(*review_session);
        std::cout << "review_harness=on dir=" << platform::utf8(review_session->root_dir())
                  << '\n';
    }
    std::optional<TourArt> tour;
    if (enhancements.effective[Feature::championship_tour]) {
        std::string problem;
        tour = find_tour_art(files.assets, problem);
        if (!tour)
            std::cerr << "mini-car-racing: the World Tour needs its asset package in "
                      << platform::utf8(files.assets) << (problem.empty() ? "" : "; " + problem)
                      << '\n';
    }
    const frontend::MenuAssets media(files, std::move(tour));
    FrontendNavigationState state;
    if (media.tour) state.tour.places = media.tour->places;
    RaceSession races{stat_now};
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
    // The World Tour's file is only opened while the feature is on.
    std::optional<world_tour::Store> tours;
    if (enhancements.effective[Feature::championship_tour]) {
        state.tour.enabled = true;
#ifdef MCR_WORLD_TOUR_TEST_LEAGUE
        static const auto extended = world_tour::with_extra_league();
        state.tour.content = &extended;
#endif
        if (!profile_path.empty()) {
            tours.emplace(world_tour_file(profile_path), championship_tour_file(profile_path));
            if (!tours->load(*state.tour.content, state.driver_names, state.tour.campaigns)) {
                std::cerr << "mini-car-racing: the World Tour stays closed: " << tours->problem()
                          << "; nothing was changed\n";
                state.tour.enabled = false;
                tours.reset();
            } else if (tours->damaged()) {
                std::cerr << "mini-car-racing: the World Tour could not be read and was kept "
                             "as " << platform::utf8(*tours->damaged()) << '\n';
            }
        }
    }
    // And the Experimental League with its records.
    std::optional<ExperimentalRecords> experimental_records;
    if (enhancements.effective[Feature::experimental_league]) {
        std::string problem;
        auto &view = state.experimental;
        view.league = find_experimental_league(files.assets, problem);
        if (!view.league)
            std::cerr << "mini-car-racing: the Experimental League needs its asset package in "
                      << platform::utf8(files.assets) << (problem.empty() ? "" : "; " + problem)
                      << '\n';
        else if (!profile_path.empty()) {
            experimental_records.emplace(experimental_records_file(profile_path));
            if (!experimental_records->load(*view.league, view.records))
                std::cerr << "mini-car-racing: the records of the Experimental League cannot be "
                             "read; nothing was changed\n";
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
    // The Championship Tour kept no times. The statistics did.
    if (tours && tours->imported() && stats)
        for (std::size_t i = 0; i < state.tour.campaigns.size(); ++i)
            if (auto &campaign = state.tour.campaigns[i]; campaign && state.stats.drivers[i])
                campaign = world_tour::with_times(*state.tour.content, *campaign,
                                                  state.stats.drivers[i]->stats);
    frontend::configure_diagnostics(state);
    // The original writes the profile on driver changes and at exit.
    const auto persist = [&] {
        if (profile_path.empty()) return;
        if (tours) {
            try {
                tours->save(state.driver_names, state.tour.campaigns);
            } catch (const std::exception &error) {
                std::cerr << "could not write the World Tour: " << error.what() << '\n';
            }
        }
        if (experimental_records) {
            try {
                experimental_records->save(*state.experimental.league, state.experimental.records);
            } catch (const std::exception &error) {
                std::cerr << "could not write the Experimental League: " << error.what() << '\n';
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
    RaceReadAhead read_ahead(enhancements.graphics);
    const auto show_menu = [&](bool intro, const render::FrontendBackdrop &scene = {}) {
        return frontend::Menu(screen, media, state, races, network, stats ? &*stats : nullptr,
                              capture_sequence_index, persist, enhancements, read_ahead,
                              gamepad_service, review_session ? &*review_session : nullptr)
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
                : frontend::play_race(state, races, stats ? &*stats : nullptr, files, screen, enhancements, gamepad_service,
                                      review_session ? &*review_session : nullptr,
                                      review_writer ? &*review_writer : nullptr);
        trace.log(window, "return-from-race");
        if (outcome.save_profile) persist();
        if (!outcome.keep_running) break;
    }
    if (stats && saved_bytes) stats->close(state, *saved_bytes);
    return 0;
}

} // namespace mcr::app

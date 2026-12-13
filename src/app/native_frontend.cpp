#include "mcr/app/native_frontend.hpp"
#include "frontend/diagnostics.hpp"
#include "frontend/menu.hpp"
#include "frontend/race.hpp"

#include "mcr/app/frontend_profile.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace mcr::app {

int run_native_frontend(const std::filesystem::path &dat_path,
                        const std::filesystem::path &system_font8_path,
                        const std::filesystem::path &profile_path) {
    const frontend::MenuAssets media(dat_path, system_font8_path);
    FrontendNavigationState state;
    RaceSession races;
    formats::AsphaltDuellSaveFile save = formats::AsphaltDuellSaveFile::defaults(0U);
    std::optional<formats::AsphaltDuellSaveFile::Bytes> saved_bytes;
    if (!profile_path.empty()) {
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
    frontend::configure_diagnostics(state);
    // The original writes the profile on driver changes and at exit.
    const auto persist = [&] {
        if (profile_path.empty()) return;
        store_frontend_profile(state, save);
        if (saved_bytes == save.bytes()) return;
        if (write_frontend_profile(profile_path, save))
            saved_bytes = save.bytes();
        else
            std::cerr << "could not write profile " << profile_path << '\n';
    };
    bool intro_pending = true;
    std::size_t capture_sequence_index = 0U;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error("SDL video initialization failed: " + std::string(SDL_GetError()));
    }
    struct VideoGuard {
        ~VideoGuard() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } video_guard;
    // The race shares this window, so choose its GL/EGL configuration now.
    if (!render::configure_native_gl()) {
        throw std::runtime_error("SDL OpenGL attribute setup failed: " +
                                 std::string(SDL_GetError()));
    }
    // Keep the same window for the frontend and race. The renderer is released
    // before handing the window to the race OpenGL context and recreated on return.
    auto owned_window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Asphalt Duell", render::frontend_width, render::frontend_height,
                         SDL_WINDOW_OPENGL),
        &SDL_DestroyWindow);
    if (!owned_window) {
        throw std::runtime_error("could not create frontend window: " +
                                 std::string(SDL_GetError()));
    }
    SDL_Window *window = owned_window.get();
    for (;;) {
        // The temporary releases the menu renderer before we enter play_race.
        const auto result =
            frontend::Menu(window, media, state, races, capture_sequence_index, persist)
                .run(intro_pending);
        intro_pending = false;
        persist();
        if (result == frontend::Menu::Result::quit) break;
        const auto outcome = frontend::play_race(state, races, dat_path, system_font8_path, window);
        if (outcome.save_profile) persist();
        if (!outcome.keep_running) break;
    }
    return 0;
}

} // namespace mcr::app

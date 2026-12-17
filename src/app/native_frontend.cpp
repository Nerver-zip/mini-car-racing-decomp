#include "mcr/app/native_frontend.hpp"
#include "frontend/diagnostics.hpp"
#include "frontend/menu.hpp"
#include "frontend/race.hpp"
#include "mcr/app/lan_drive.hpp"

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

void show_startup_error(const std::string &message) {
    (void)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mini Car Racing", message.c_str(),
                                   nullptr);
}

int run_native_frontend(const std::filesystem::path &dat_path,
                        const std::filesystem::path &system_font8_path,
                        const std::filesystem::path &profile_path) {
    const frontend::MenuAssets media(dat_path, system_font8_path);
    FrontendNavigationState state;
    RaceSession races;
    frontend::NetworkGame network(dat_path);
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
    // SDL may replace a window during renderer creation when it needs a
    // graphics-API-compatible surface. Create it while hidden, then retain the
    // renderer across race context handoffs to keep the visible native window.
    frontend::WindowTrace trace;
    auto owned_window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Asphalt Duell", render::frontend_width, render::frontend_height,
                         SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN),
        &SDL_DestroyWindow);
    if (!owned_window) {
        throw std::runtime_error("could not create frontend window: " +
                                 std::string(SDL_GetError()));
    }
    SDL_Window *window = owned_window.get();
    auto menu_renderer = frontend::Menu::create_renderer(window);
    if (!SDL_ShowWindow(window)) {
        throw std::runtime_error("could not show frontend window: " +
                                 std::string(SDL_GetError()));
    }
    trace.log(window, "renderer-created");
    const auto show_menu = [&](bool intro, FrontendPixels scene = {}) {
        return frontend::Menu(window, menu_renderer.get(), media, state, races, network,
                              capture_sequence_index, persist)
            .run(intro, scene);
    };
    const auto panel = [&](FrontendPixels scene) {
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
                ? frontend::play_network(state, races, network, system_font8_path, window, panel)
                : frontend::play_race(state, races, dat_path, system_font8_path, window);
        trace.log(window, "return-from-race");
        if (outcome.save_profile) persist();
        if (!outcome.keep_running) break;
    }
    return 0;
}

} // namespace mcr::app

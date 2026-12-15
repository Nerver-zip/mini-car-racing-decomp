#include "menu.hpp"
#include "intro.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/render/frontend_canvas.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <string>

namespace mcr::app::frontend {

Menu::Renderer Menu::create_renderer(SDL_Window *window) {
    Renderer renderer(SDL_CreateRenderer(window, nullptr), SDL_DestroyRenderer);
    if (renderer == nullptr) {
        throw std::runtime_error("could not create frontend renderer: " +
                                 std::string(SDL_GetError()));
    }
    if (!SDL_SetRenderDrawBlendMode(renderer.get(), SDL_BLENDMODE_BLEND)) {
        throw std::runtime_error("could not enable frontend alpha drawing: " +
                                 std::string(SDL_GetError()));
    }
    if (!SDL_SetRenderLogicalPresentation(renderer.get(), render::frontend_width,
                                          render::frontend_height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        throw std::runtime_error("could not set 640x480 frontend canvas: " +
                                 std::string(SDL_GetError()));
    }
    return renderer;
}

Menu::Texture Menu::create_canvas(SDL_Renderer *renderer) {
    Texture canvas_texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, render::frontend_width,
                                             render::frontend_height),
                           SDL_DestroyTexture);
    if (!canvas_texture || !SDL_SetTextureScaleMode(canvas_texture.get(), SDL_SCALEMODE_NEAREST)) {
        throw std::runtime_error("could not create frontend canvas texture");
    }
    return canvas_texture;
}

Menu::Menu(SDL_Window *window, SDL_Renderer *renderer, const MenuAssets &media,
           FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
           std::size_t &capture_sequence_index, std::function<void()> persist)
    : window(window), media(media), state(state), races(races), network(network),
      capture_sequence_index(capture_sequence_index), persist(std::move(persist)),
      renderer(renderer), canvas_texture(create_canvas(renderer)) {
    // The game hides the system pointer and draws its own on top of every
    // screen. Captures leave it out unless a QA frame is fixed.
    (void)SDL_HideCursor();
    if (pointer_qa && std::string_view(pointer_qa) != "live")
        fixed_pointer_frame = static_cast<unsigned>(std::strtoul(pointer_qa, nullptr, 10));
}

Menu::~Menu() {
    vehicle_preview.reset();
    canvas_texture.reset();
    if (text_input_active) (void)SDL_StopTextInput(window);
}

int Menu::play_sound(const audio::AudioClip &clip) {
    // QA: one resource ID per request.
    if (const char *log = std::getenv("MCR_FRONTEND_SOUND_LOG")) {
        const int id = &clip == &media.focus_sound           ? 192
                       : &clip == &media.slide_sound         ? 193
                       : &clip == &media.sale_sound          ? 195
                       : &clip == &media.not_qualified_sound ? 196
                       : &clip == &media.new_league_sound    ? 197
                                                             : 194;
        std::ofstream(log, std::ios::app) << id << '\n';
    }
    if (audio_backend.available()) {
        return audio_backend.play(
            clip, audio::AudioMixer::Parameters{audio::original_effect_gain(frontend_volume_master(
                                                    frontend_audible_volume(state))),
                                                0.0F, 1.0F, 8, false});
    }
    return -1;
}

void Menu::update_stinger() {
    const auto wanted = frontend_screen_stinger(state.screen);
    if (wanted == stinger) return;
    if (stinger_voice >= 0) audio_backend.stop(stinger_voice);
    stinger = wanted;
    stinger_voice = wanted == 196U   ? play_sound(media.not_qualified_sound)
                    : wanted == 197U ? play_sound(media.new_league_sound)
                                     : -1;
}

Menu::Result Menu::run(bool play_intro, FrontendPixels scene) {
    race_background = scene;
    const bool network_pause = state.lan.live && network.session.phase() == lan::Phase::paused;
    if (play_intro) {
        std::optional<std::filesystem::path> intro_capture;
        if (capture_env != nullptr && *capture_env != '\0') {
            intro_capture = capture_env;
        }
        std::optional<std::filesystem::path> intro_capture_sequence;
        if (capture_sequence) intro_capture_sequence = capture_sequence_env;
        const auto result = play_native_intro(
            renderer, audio_backend, media.intro_media, media.intro_container,
            state.sound_volume, intro_capture, intro_capture_sequence, capture_sequence_index);
        if (result != IntroEnd::quit) {
            play_sound(media.slide_sound);
            slide_pending = true;
        }
        if (result == IntroEnd::quit || (!capture_sequence && intro_capture)) {
            // Single-frame capture must not overwrite the intro with the menu.
            return Result::quit;
        }
    }
    draw();
    if (!capture_sequence && !capture_requested && capture_env != nullptr && *capture_env != '\0') {
        return Result::quit;
    }
    // A pointer reports far more often than the display refreshes, so
    // input-driven frames are limited to one per refresh and animations
    // run on their own clock, independent of the event stream.
    const SDL_DisplayMode *display_mode =
        SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    const std::chrono::nanoseconds frame_interval{static_cast<std::int64_t>(
        1e9 / (display_mode != nullptr && display_mode->refresh_rate > 0.0F
                   ? display_mode->refresh_rate
                   : 60.0F))};
    auto last_frame = std::chrono::steady_clock::now();
    auto next_tick = last_frame;
    bool draw_pending = false;
    bool pointer_pending = false;
    while (true) {
        SDL_Event event{};
        const auto shown = visible_screen();
        const bool showing_preview =
            shown == FrontendScreen::vehicle_selector ||
            shown == FrontendScreen::championship_car_selector ||
            shown == FrontendScreen::course_selector ||
            shown == FrontendScreen::championship_menu ||
            (shown == FrontendScreen::single_player_setup && state.emblem_hint);
        const std::chrono::milliseconds period{
            showing_preview || mouse || shown == FrontendScreen::championship_garage ? 50 : 250};
        const auto before = std::chrono::steady_clock::now();
        next_tick = std::min(next_tick, before + period);
        auto deadline = next_tick;
        if (state.lan.live)
            deadline = std::min(deadline, before + std::chrono::milliseconds{12});
        if (draw_pending || pointer_pending)
            deadline = std::min(deadline, last_frame + frame_interval);
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(
            std::max(deadline - before, std::chrono::steady_clock::duration::zero()));
        const bool received = SDL_WaitEventTimeout(&event, static_cast<Sint32>(wait.count()));
        if (!received) event = {};
        const auto now = std::chrono::steady_clock::now();
        const bool tick = now >= next_tick;
        if (tick) {
            // Just after the next animation step, which is counted from
            // the preview's start.
            const std::chrono::steady_clock::duration step = period;
            next_tick = preview_epoch + ((now - preview_epoch) / step + 1) * step +
                        std::chrono::milliseconds{1};
        }
        const bool garage_moved = advance_garage();
        bool pointer_moved = tick && mouse.has_value();
        if (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            SDL_Event logical = event;
            (void)SDL_ConvertEventToRenderCoordinates(renderer, &logical);
            mouse = logical.type == SDL_EVENT_MOUSE_MOTION
                        ? std::pair{static_cast<int>(logical.motion.x),
                                    static_cast<int>(logical.motion.y)}
                        : std::pair{static_cast<int>(logical.button.x),
                                    static_cast<int>(logical.button.y)};
            pointer_moved = true;
        } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
            mouse.reset();
            pointer_moved = true;
        }
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return Result::quit;
        const bool input = handle_event(event);
        const bool updated = network.pump(state);
        if (state.lan.live && network.session.phase() == lan::Phase::garage)
            races.begin_network(network.session);
        if (updated) {
            // A player leaving can move a different row under a held button.
            cancel_presses();
            hovered = -1;
        }
        if (state.lan.live && network.session.phase() == lan::Phase::loading)
            launch_race = true;
        const bool redraw = input || updated || garage_moved || (tick && showing_preview);
        // Pointer motion never changes the screen, so its frames may wait
        // for the next refresh; every other change is drawn at once.
        const bool motion = event.type == SDL_EVENT_MOUSE_MOTION;
        draw_pending = draw_pending || redraw;
        pointer_pending = pointer_pending || pointer_moved;
        const bool due = std::chrono::steady_clock::now() - last_frame >= frame_interval;
        // The race state has no frontend canvas of its own. Keep the
        // selection screen visible until the race presents its first frame,
        // rather than briefly drawing the generic menu background.
        if (quit_process) return Result::quit;
        if (network_pause && (!state.lan.live || network.session.phase() != lan::Phase::paused))
            return Result::resume;
        if (launch_race) return Result::race;
        if (draw_pending && (due || (received && !motion))) {
            draw();
            draw_pending = pointer_pending = false;
            last_frame = std::chrono::steady_clock::now();
        } else if (!draw_pending && pointer_pending && due) {
            present_with_pointer(std::nullopt);
            pointer_pending = false;
            last_frame = std::chrono::steady_clock::now();
        }
    }
}

} // namespace mcr::app::frontend

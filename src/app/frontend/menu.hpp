#pragma once

#include "assets.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/gamepad_navigation.hpp"
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/app/race_read_ahead.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/app/review_telemetry.hpp"
#include "mcr/app/stats_keeper.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "network.hpp"
#include "screen.hpp"

#include <SDL3/SDL.h>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::frontend {

// The application owns one Screen for the window's lifetime. Each Menu owns
// only the screen-specific state for one visit.
class Menu {
  public:
    Menu(Screen &screen, const MenuAssets &media,
         FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
         StatsKeeper *stats, std::size_t &capture_sequence_index, std::function<void()> persist,
         const RuntimeEnhancements &runtime, RaceReadAhead &read_ahead,
         mcr::platform::SdlGamepads *gamepads, ReviewSession *review = nullptr);
    ~Menu();

    enum class Result { quit, race, resume };
    [[nodiscard]] Result run(bool play_intro, const render::FrontendBackdrop &scene = {});

  private:
    Screen &screen;
    SDL_Window *window;
    const MenuAssets &media;
    FrontendNavigationState &state;
    RaceSession &races;
    NetworkGame &network;
    StatsKeeper *stats; // absent while the feature is off
    std::size_t &capture_sequence_index;
    std::function<void()> persist;
    const RuntimeEnhancements &runtime;
    RaceReadAhead &read_ahead;
    mcr::platform::SdlGamepads *gamepads{};
    ReviewSession *review{};
    platform::SdlAudioBackend audio_backend;
    void report_review_menu();
    std::string last_review_menu_key_;

    int play_sound(const audio::AudioClip &clip);
    void update_stinger();
    // The Not qualified and New league screens sound while they are open
    // and their button stops the sound.
    std::uint16_t stinger{};
    int stinger_voice{-1};

    void activate_control(const FrontendControl &control, std::optional<float> pointer_x);
    // Reads the pictures of the race that this screen leads to.
    void prepare_next_race();
    bool handle_event(SDL_Event &event);
    bool poll_gamepad_navigation();
    bool controller_move(GamepadAction action, bool repeat);
    bool controller_activate(bool cancel);
    void cancel_presses() noexcept;
    void key_down(const SDL_KeyboardEvent &event);
    bool release_enter();
    bool mouse_motion(SDL_Event &event);
    bool mouse_down(SDL_Event &event);
    bool mouse_up(SDL_Event &event);
    void edit_name(unsigned char character);

    bool launch_race = false;
    bool quit_process = false;
    int focused = -1;
    int underlying_focus = -1;
    // Focus a parent panel had when it opened a child (main, Drivers).
    std::map<FrontendScreen, int> parent_focus;
    // Button the Controls screen was last left with.
    int configuration_focus = -1;
    int first_run_configuration_focus = -1;
    // Control Enter went down on; it is activated on release.
    int enter_pressed = -1;
    // Push control holding the left button; it activates on release.
    int mouse_pressed = -1;
    bool mouse_over_pressed = false;
    // Game-menu button that opened the current child screen; the original
    // keeps it focused on return.
    std::optional<FrontendAction> menu_focus;
    // Control under the last pointer movement; it keeps the focus when the
    // pointer leaves, so returning to it is silent.
    int hovered = -1;
    int garage_hover = -1; // Control under the pointer in the garage.
    // Set with the slide sound; the next draw animates the panel in.
    bool slide_pending = false;
    std::optional<std::pair<FrontendScreen, bool>> last_view;
    bool text_input_active = false;
    bool volume_dragging = false;
    // Versus/Fun slider held by the pointer.
    std::optional<FrontendControl> dragged_slider;

    [[nodiscard]] FrontendScreen visible_screen() const;
    void update_focus();
    bool advance_garage();
    void update_vehicle(std::uint8_t model, std::uint8_t paint);
    void update_course(const FrontendNavigationState &visible);
    void update_experimental_course(const ExperimentalLeague &league, std::size_t index);
    // The Tour screens: the sign under the pointer or the focus, which the text
    // and the course map describe, and their picture.
    [[nodiscard]] std::optional<std::uint8_t> described_sign() const;
    void update_tour_course(std::uint8_t picture, std::size_t preview, unsigned phase, bool reverse);
    void update_tour(const FrontendNavigationState &visible, FrontendComposeAssets &assets,
                     bool still);
    void update_modes(const FrontendNavigationState &visible, FrontendComposeAssets &assets) const;
    void draw();
    void draw_slide(const FrontendComposeAssets &assets,
                    const std::vector<FrontendControl> &controls);
    unsigned pointer_frame() const;
    void present_with_pointer(const std::optional<std::filesystem::path> &capture);

    std::unique_ptr<NativeVehiclePreview> vehicle_preview;
    std::vector<std::uint8_t> vehicle_pixels;
    // What is behind the course map of a league, blurred.
    std::optional<std::uint8_t> glass_league;
    std::vector<std::uint16_t> glass;
    std::optional<std::size_t> experimental_shown;
    std::vector<std::uint16_t> experimental_picture;
    // Screens are composed in software from template widgets.
    FrontendPixels race_background;
    render::FrontendCanvas canvas;
    std::vector<std::uint16_t> course_preview_pixels;
    std::chrono::steady_clock::time_point preview_epoch = std::chrono::steady_clock::now();
    std::size_t preview_course = state.selected_course;
    std::uint32_t preview_restarts = state.course_preview_restarts;
    // Kept for the whole session: reopening the garage does not restart
    // the original's counters.
    GarageAnimation garage_animation;
    std::optional<std::pair<int, int>> mouse;
    bool controller_pointer{};
    GamepadNavigation navigation;
    bool gamepad_focused{true};

    const char *capture_env = std::getenv("MCR_FRONTEND_CAPTURE");
    bool capture_requested = capture_env != nullptr && *capture_env != '\0';
    const char *capture_sequence_env = std::getenv("MCR_FRONTEND_CAPTURE_SEQUENCE");
    const bool capture_sequence = capture_sequence_env != nullptr && *capture_sequence_env != '\0';
    // QA: captures take the pointer only with a frame number or "live".
    const char *const pointer_qa = std::getenv("MCR_FRONTEND_POINTER_FRAME");
    std::optional<unsigned> fixed_pointer_frame;
    // QA: captured garage items stay at frame 0 unless "control:counter"
    // pairs (or "@file") fix them or "live" lets them run.
    const char *const garage_qa = std::getenv("MCR_FRONTEND_GARAGE_FRAMES");
    const bool garage_live =
        garage_qa ? std::string_view(garage_qa) == "live" : !capture_sequence && !capture_requested;
};

} // namespace mcr::app::frontend

#include "dialogs.hpp"

#include "mcr/app/gamepad_navigation.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/platform/sdl_gamepads.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace mcr::app::race {

namespace {

constexpr std::size_t frontend_canvas_width = render::frontend_width;
constexpr std::size_t frontend_canvas_height = render::frontend_height;

void present_race_canvas(render::NativeRenderer &renderer, const render::FrontendCanvas &canvas) {
    std::vector<std::uint8_t> rgba;
    rgba.reserve(canvas.pixels().size() * 4U);
    for (const auto pixel : canvas.pixels()) {
        const unsigned red = (pixel >> 11U) & 31U;
        const unsigned green = (pixel >> 5U) & 63U;
        const unsigned blue = pixel & 31U;
        rgba.push_back(static_cast<std::uint8_t>((red << 3U) | (red >> 2U)));
        rgba.push_back(static_cast<std::uint8_t>((green << 2U) | (green >> 4U)));
        rgba.push_back(static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U)));
        rgba.push_back(255U);
    }
    renderer.begin_letterboxed_frame(frontend_canvas_width, frontend_canvas_height);
    renderer.draw_screen_overlay_rgba(frontend_canvas_width, frontend_canvas_height, rgba);
    renderer.present();
}

[[nodiscard]] app::FrontendKey race_box_key(SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_UP: return app::FrontendKey::up;
    case SDLK_DOWN: return app::FrontendKey::down;
    case SDLK_LEFT: return app::FrontendKey::left;
    case SDLK_RIGHT: return app::FrontendKey::right;
    case SDLK_TAB: return app::FrontendKey::tab;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return app::FrontendKey::enter;
    default: return app::FrontendKey::other;
    }
}

} // namespace

[[nodiscard]] FrontendWidgetPixels load_frontend_widgets(DatFile &dat) {
    const auto load = [&](std::size_t id, std::size_t pixels) {
        const auto bytes = dat.read(id, 64U * 1024U, "frontend widget");
        if (bytes.size() != pixels * 3U) {
            throw std::runtime_error("frontend widget art has unexpected size");
        }
        return render::frontend_rgb24_to_rgb565(bytes);
    };
    auto pointer = render::decode_frontend_pointer(
        dat.read(render::frontend_pointer_resource_id, 64U * 1024U, "frontend pointer"));
    if (!pointer) throw std::runtime_error("DAT pointer sprite is invalid");
    return {std::move(*pointer), load(111U, render::frontend_button_art_pixels),
            load(113U, render::frontend_button_art_pixels),
            load(114U, render::frontend_list_frame_pixels),
            load(112U, render::frontend_button_art_pixels)};
}

// Copy the composed race picture into a 640x480 RGB565 canvas.
[[nodiscard]] render::FrontendCanvas capture_race_canvas(render::NativeRenderer &renderer) {
    int width = 0;
    int height = 0;
    const auto rgba = renderer.read_picture_rgba(width, height);
    render::FrontendCanvas canvas;
    for (int y = 0; y < render::frontend_height; ++y) {
        const int source_y = (2 * y + 1) * height / (2 * render::frontend_height);
        for (int x = 0; x < render::frontend_width; ++x) {
            const int source_x = (2 * x + 1) * width / (2 * render::frontend_width);
            const auto at = (static_cast<std::size_t>(source_y) * static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(source_x)) *
                            4U;
            canvas.put(x, y,
                       static_cast<std::uint16_t>(((rgba[at] >> 3U) << 11U) |
                                                  ((rgba[at + 1U] >> 2U) << 5U) |
                                                  (rgba[at + 2U] >> 3U)));
        }
    }
    return canvas;
}

RaceBoxView classic_box_view(render::NativeRenderer &renderer) {
    return {renderer.window(), capture_race_canvas(renderer),
            // Opaque upload: the RGB565 overlay path treats black as transparent.
            [&renderer](const render::FrontendCanvas &canvas) {
                present_race_canvas(renderer, canvas);
            },
            [&renderer](float x, float y) {
                const auto shown = renderer.presentation();
                return render::to_logical(shown.output, shown.logical, x, y);
            }};
}

[[nodiscard]] std::optional<int>
run_race_dialog(const RaceBoxView &view, std::span<const render::FrontendRect> buttons, int focused,
                const std::function<void(render::FrontendCanvas &, int, int)> &draw,
                const render::FrontendPointer &pointer, const RuntimeEnhancements *runtime,
                platform::SdlGamepads *gamepads) {
    (void)SDL_HideCursor();
    std::optional<std::pair<int, int>> mouse;
    app::FrontendRaceBox box{static_cast<int>(buttons.size()), focused};
    bool gamepad_focused = true;
    GamepadNavigation navigation;
    // QA only: one line per state change, for the scripted scenario.
    const bool log = std::getenv("MCR_QA_RACE_BOX_LOG") != nullptr;
    std::pair<int, int> logged{-2, -2};
    const auto log_state = [&] {
        const std::pair state{box.focused, box.pressed_look()};
        if (log && state != logged) {
            std::cout << "race_box focused=" << state.first << " pressed=" << state.second
                      << std::endl;
        }
        logged = state;
    };
    const auto present = [&] {
        render::FrontendCanvas canvas = view.background;
        log_state();
        draw(canvas, box.focused, box.pressed_look());
        if (mouse)
            render::draw_frontend_pointer(
                canvas, pointer, mouse->first, mouse->second,
                static_cast<unsigned>(SDL_GetTicks() / render::frontend_pointer_frame_ms));
        view.present(canvas);
    };
    // Window coordinates count points; the picture is placed in pixels.
    const auto hit_test = [&](float x, float y) -> int {
        const float density = SDL_GetWindowPixelDensity(view.window);
        const auto point = view.locate(x * density, y * density);
        // The game's own pointer lives in the picture; the bars show the system's.
        (void)(point.inside ? SDL_HideCursor() : SDL_ShowCursor());
        if (!point.inside) {
            mouse.reset();
            return -1;
        }
        mouse = std::pair{static_cast<int>(point.x), static_cast<int>(point.y)};
        for (std::size_t i = 0U; i < buttons.size(); ++i) {
            if (buttons[i].contains(mouse->first, mouse->second)) return static_cast<int>(i);
        }
        return -1;
    };
    const auto poll_gamepad = [&](bool &redraw) -> std::optional<int> {
        if (!gamepad_focused || !gamepads || !runtime || !runtime->effective[Feature::gamepad])
            return std::nullopt;
        const auto press = navigation.sample(runtime->players, gamepads->poll(runtime->players),
                                             std::chrono::steady_clock::now());
        if (!press) return std::nullopt;
        using A = GamepadAction;
        redraw = true;
        switch (press->action) {
        case A::menu_up: box.key_down(FrontendKey::up); break;
        case A::menu_down: box.key_down(FrontendKey::down); break;
        case A::menu_left: box.key_down(FrontendKey::left); break;
        case A::menu_right: box.key_down(FrontendKey::right); break;
        case A::pause:
        case A::cancel:
            // Last button is Resume (pause) or No (race again).
            box.focused = box.count - 1;
            [[fallthrough]];
        case A::confirm:
            box.key_down(FrontendKey::enter);
            return box.enter_released();
        default: break;
        }
        return std::nullopt;
    };
    // Input pressed before the dialog opened must not activate a button.
    SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_WHEEL);
    bool initial = false;
    (void)poll_gamepad(initial);
    present();
    // Input sent from here on reaches the box.
    if (log) std::cout << "race_box_open" << std::endl;
    while (true) {
        SDL_Event event{};
        const bool received =
            SDL_WaitEventTimeout(&event, static_cast<Sint32>(render::frontend_pointer_frame_ms));
        // Drain the queue and redraw once: a present waits for the display,
        // so one per motion event falls ever further behind the mouse.
        bool redraw = !received && mouse.has_value();
        std::optional<int> activated;
        while (received) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return std::nullopt;
            const bool enter_up = event.type == SDL_EVENT_KEY_UP &&
                                  race_box_key(event.key.key) == app::FrontendKey::enter;
            const bool left_up = event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                                 event.button.button == SDL_BUTTON_LEFT;
            // SDL can send a release when focus moves to another window.
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                ((enter_up || left_up) && SDL_GetKeyboardFocus() != view.window)) {
                gamepad_focused = false;
                navigation.reset();
                box.cancel_presses();
                redraw = true;
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                gamepad_focused = true;
                navigation.reset();
                redraw = true;
            } else if (event.type == SDL_EVENT_WINDOW_EXPOSED ||
                       event.type == SDL_EVENT_WINDOW_RESIZED) {
                redraw = true;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                box.key_down(race_box_key(event.key.key));
                redraw = true;
            } else if (enter_up) {
                activated = box.enter_released();
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                box.pointer_moved(hit_test(event.motion.x, event.motion.y));
                redraw = true;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                box.button_down(hit_test(event.button.x, event.button.y));
                redraw = true;
            } else if (left_up) {
                activated = box.button_up(hit_test(event.button.x, event.button.y));
                redraw = true;
            }
            // Later events of the batch belong to the closed box.
            if (activated || !SDL_PollEvent(&event)) break;
        }
        if (!activated) activated = poll_gamepad(redraw);
        if (activated) {
            if (log) std::cout << "race_box activated=" << *activated << std::endl;
            return activated;
        }
        if (redraw) present();
    }
}

DialogAssets load_dialog_assets(DatFile &dat, const std::filesystem::path &font_path) {
    std::ifstream font_file(font_path, std::ios::binary | std::ios::ate);
    if (!font_file) {
        throw std::runtime_error("could not open frontend font: " + font_path.string());
    }
    const auto font_size = font_file.tellg();
    if (font_size < 0 || font_size > 64 * 1024) {
        throw std::runtime_error("frontend font exceeds the bounded read size");
    }
    std::vector<std::byte> font_bytes(static_cast<std::size_t>(font_size));
    font_file.seekg(0);
    font_file.read(reinterpret_cast<char *>(font_bytes.data()),
                   static_cast<std::streamsize>(font_bytes.size()));
    if (!font_file) throw std::runtime_error("could not read frontend font");
    auto frontend_pause_font = formats::decode_system_font(font_bytes);
    if (!frontend_pause_font) {
        throw std::runtime_error("frontend font failed native format validation");
    }
    return {std::move(*frontend_pause_font), load_frontend_widgets(dat)};
}

} // namespace mcr::app::race

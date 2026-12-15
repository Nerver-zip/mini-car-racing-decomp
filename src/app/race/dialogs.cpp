#include "dialogs.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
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

// Copy the current race back buffer into a 640x480 RGB565 canvas, sampling the
// letterboxed viewport when the window was resized.
[[nodiscard]] render::FrontendCanvas capture_race_canvas(render::NativeRenderer &renderer) {
    int width = 0;
    int height = 0;
    const auto rgba = renderer.read_rgba(width, height);
    const float scale = std::min(static_cast<float>(width) / render::frontend_width,
                                 static_cast<float>(height) / render::frontend_height);
    const float left = (static_cast<float>(width) - scale * render::frontend_width) * 0.5F;
    const float top = (static_cast<float>(height) - scale * render::frontend_height) * 0.5F;
    render::FrontendCanvas canvas;
    for (int y = 0; y < render::frontend_height; ++y) {
        const int source_y = std::clamp(
            static_cast<int>(top + (static_cast<float>(y) + 0.5F) * scale), 0, height - 1);
        for (int x = 0; x < render::frontend_width; ++x) {
            const int source_x = std::clamp(
                static_cast<int>(left + (static_cast<float>(x) + 0.5F) * scale), 0, width - 1);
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

// Opaque upload: the RGB565 overlay path treats black as transparent.
[[nodiscard]] std::optional<int>
run_race_dialog(render::NativeRenderer &renderer, std::span<const render::FrontendRect> buttons,
                int focused, const render::FrontendCanvas &background,
                const std::function<void(render::FrontendCanvas &, int, int)> &draw,
                const render::FrontendPointer &pointer) {
    (void)SDL_HideCursor();
    std::optional<std::pair<int, int>> mouse;
    app::FrontendRaceBox box{static_cast<int>(buttons.size()), focused};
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
        render::FrontendCanvas canvas = background;
        log_state();
        draw(canvas, box.focused, box.pressed_look());
        if (mouse)
            render::draw_frontend_pointer(
                canvas, pointer, mouse->first, mouse->second,
                static_cast<unsigned>(SDL_GetTicks() / render::frontend_pointer_frame_ms));
        present_race_canvas(renderer, canvas);
    };
    const auto hit_test = [&](float x, float y) -> int {
        int window_width = 0;
        int window_height = 0;
        SDL_GetWindowSize(renderer.window(), &window_width, &window_height);
        if (window_width <= 0 || window_height <= 0) return -1;
        const float scale = std::min(static_cast<float>(window_width) / render::frontend_width,
                                     static_cast<float>(window_height) / render::frontend_height);
        const float left =
            (static_cast<float>(window_width) - scale * render::frontend_width) * 0.5F;
        const float top =
            (static_cast<float>(window_height) - scale * render::frontend_height) * 0.5F;
        const int logical_x = static_cast<int>((x - left) / scale);
        const int logical_y = static_cast<int>((y - top) / scale);
        mouse = std::pair{logical_x, logical_y};
        for (std::size_t i = 0U; i < buttons.size(); ++i) {
            if (buttons[i].contains(logical_x, logical_y)) return static_cast<int>(i);
        }
        return -1;
    };
    // Input pressed before the dialog opened must not activate a button.
    SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_WHEEL);
    present();
    // Input sent from here on reaches the box.
    if (log) std::cout << "race_box_open" << std::endl;
    while (true) {
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event, static_cast<Sint32>(render::frontend_pointer_frame_ms))) {
            if (mouse) present();
            continue;
        }
        // Drain the queue and redraw once: a present waits for the display,
        // so one per motion event falls ever further behind the mouse.
        bool redraw = false;
        std::optional<int> activated;
        do {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return std::nullopt;
            const bool enter_up = event.type == SDL_EVENT_KEY_UP &&
                                  race_box_key(event.key.key) == app::FrontendKey::enter;
            const bool left_up = event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                                 event.button.button == SDL_BUTTON_LEFT;
            // SDL can send a release when focus moves to another window.
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                ((enter_up || left_up) && SDL_GetKeyboardFocus() != renderer.window())) {
                box.cancel_presses();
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
        } while (!activated && SDL_PollEvent(&event));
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

#pragma once

#include "mcr/app/display_settings.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/presentation.hpp"

#include <SDL3/SDL.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace mcr::app::frontend {

class MenuPicture;
struct MenuAssets;

// The game's one window and the SDL renderer that shows menus and movies.
// The race draws into the same window with its own GL context. Both place the
// finished 640x480 picture with render::place_picture.
class Screen {
  public:
    // Falls back to a plain 640x480 window when the requested mode cannot be
    // opened; note() then says why.
    explicit Screen(const DisplaySettings &settings);
    ~Screen();

    // Draw menus with Enhanced graphics. Keeps the Classic drawing, and says
    // why in the log, when this computer cannot.
    void enhance(const EnhancedGraphics &look, const MenuAssets &media);
    // Null in Classic. Canvases must then record their steps.
    [[nodiscard]] MenuPicture *enhanced() const noexcept { return picture_.get(); }
    [[nodiscard]] bool records() const noexcept { return picture_ != nullptr; }

    [[nodiscard]] SDL_Window *window() const noexcept { return window_.get(); }
    [[nodiscard]] SDL_Renderer *renderer() const noexcept { return renderer_.get(); }
    [[nodiscard]] render::OutputPolicy output() const noexcept { return output_; }

    void show();
    // Runs once, after the first picture was handed to the window system.
    void on_first_picture(std::function<void()> callback) { first_picture_ = std::move(callback); }
    // Scale a composed picture into the window, once, and present it.
    void present(const render::FrontendCanvas &canvas,
                 const std::optional<std::filesystem::path> &capture = std::nullopt);
    // Rewrite a pointer event from window to logical coordinates. Returns
    // whether it lies on the picture rather than in the bars around it.
    bool locate(SDL_Event &event) const noexcept;

    // What the compositor actually granted, for diagnostics and the launcher.
    [[nodiscard]] std::string placement() const;
    [[nodiscard]] const std::string &note() const noexcept { return note_; }

  private:
    void open(const DisplaySettings &settings);
    [[nodiscard]] render::Viewport viewport() const noexcept;

    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_{nullptr, SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_{nullptr,
                                                                            SDL_DestroyRenderer};
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> canvas_{nullptr,
                                                                        SDL_DestroyTexture};
    render::OutputPolicy output_{};
    render::Extent wanted_{}; // chosen window size in pixels, or empty
    SDL_DisplayID display_{};
    bool borderless_{};
    std::string note_;
    std::unique_ptr<MenuPicture> picture_;
    std::function<void()> first_picture_;
};

} // namespace mcr::app::frontend

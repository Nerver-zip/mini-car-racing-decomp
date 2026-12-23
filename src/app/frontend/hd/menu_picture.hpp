#pragma once

#include "../assets.hpp"

#include "mcr/app/car_picture.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/hd/stage.hpp"
#include "mcr/hd/tape_player.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/presentation.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>

namespace mcr::app::frontend {

// Draws the recorded steps of menu canvases with Enhanced graphics, in an
// OpenGL context of its own on the game's window.
class MenuPicture {
  public:
    MenuPicture(SDL_Window *window, const EnhancedGraphics &look, render::OutputPolicy output,
                const MenuAssets &media);
    ~MenuPicture();
    MenuPicture(const MenuPicture &) = delete;
    MenuPicture &operator=(const MenuPicture &) = delete;

    void present(const render::FrontendCanvas &canvas,
                 const std::optional<std::filesystem::path> &capture);
    // Where the menu's 640x480 are in a window of this size.
    [[nodiscard]] render::Viewport place(render::Extent output) const noexcept;
    // The race that the next screens are opened over, or nothing.
    void backdrop(const render::FrontendBackdrop &scene);

    hd::MenuArt art;
    struct Car {
        std::size_t model{};
        std::int32_t paint{};
        double degrees{};
    } car;
    // The last pointer position with its fraction of a game pixel.
    std::array<float, 2> pointer{};

  private:
    struct Context {
        SDL_GLContext handle{};
        ~Context() { (void)SDL_GL_DestroyContext(handle); }
    };
    struct Drawing; // everything that lives in the context
    void draw(const hd::Tape::Step &step);
    void save(const std::filesystem::path &path, render::Extent size) const;

    SDL_Window *window_;
    std::unique_ptr<Context> context_;
    std::unique_ptr<Drawing> drawing_;
};

} // namespace mcr::app::frontend

#pragma once

#include "mcr/hd/art_store.hpp"
#include "mcr/hd/painter.hpp"
#include "mcr/hd/screen.hpp"

#include <functional>

namespace mcr::hd {

// What Enhanced graphics changes about a whole window.
struct Look {
    bool native{};   // draw at the size of the output
    bool wide{};     // use the sides of a wide window
    bool filtered{};
    render::OutputPolicy output{}; // for pictures of whole game pixels
};

// Puts one picture into the window: straight at the output size, or, without
// native rendering, in whole game pixels that are then enlarged.
class Stage {
  public:
    Stage(Painter &painter, const Look &look) : painter_(painter), look_(look) {}
    ~Stage();
    Stage(const Stage &) = delete;
    Stage &operator=(const Stage &) = delete;

    using Draw = std::function<void(const Painter::View &)>;
    // `behind` covers the window around the picture.
    void show(render::Extent output, const Screen &screen, const Draw &draw,
              const Draw &behind = {});
    [[nodiscard]] Screen place(render::Extent output, bool wide) const noexcept {
        return place_screen(output, wide, !look_.native, look_.output.scale);
    }
    // Keeps what show() drew last, to draw it again below a dialog.
    void freeze();
    void draw_frozen();
    // A soft and dark copy of a menu picture for the sides of a wide window.
    void draw_surroundings(const Image &picture);

    [[nodiscard]] const Look &look() const noexcept { return look_; }

  private:
    Painter &painter_;
    const Look look_;
    Painter::Surface small_, frozen_, half_, tiny_;
    render::Extent output_;
    Screen shown_;
};

} // namespace mcr::hd

#include "mcr/hd/stage.hpp"

#include <algorithm>
#include <utility>

namespace mcr::hd {
namespace {

Box all(int width, int height) {
    return {0, 0, static_cast<double>(width), static_cast<double>(height)};
}

// Leaves the graphics state as it was found, also when drawing fails.
struct Drawing {
    explicit Drawing(Painter &painter) : painter(painter) { painter.begin(); }
    Drawing(const Drawing &) = delete;
    Drawing &operator=(const Drawing &) = delete;
    ~Drawing() { painter.end(); }
    Painter &painter;
};

} // namespace

Stage::~Stage() {
    for (auto *surface : {&small_, &frozen_, &half_, &tiny_}) Painter::release(*surface);
}

void Stage::show(render::Extent output, const Screen &screen, const Draw &draw,
                 const Draw &behind) {
    output_ = output, shown_ = screen;
    const Painter::View window{{0U, output.width, output.height}, 0, 0, output.width, output.height,
                               all(output.width, output.height), false, look_.filtered};
    const auto prepare = [&] {
        painter_.view(window);
        painter_.clear({0, 0, 0, 1});
        if (behind) behind(window);
    };
    const auto &at = screen.at;
    const Box game{0, 0, screen.width, screen.height};
    const Drawing drawing(painter_);
    if (look_.native) {
        prepare();
        const Painter::View view{window.target, at.x, at.y, at.width, at.height, game, false,
                                 look_.filtered};
        painter_.view(view);
        draw(view);
    } else {
        const int width = static_cast<int>(screen.width), height = static_cast<int>(screen.height);
        painter_.resize(small_, width, height, 1);
        const Painter::View view{painter_.target(small_), 0, 0, width, height, game, true,
                                 look_.filtered};
        painter_.view(view);
        painter_.clear({0, 0, 0, 1});
        draw(view);
        painter_.finish(small_);
        prepare();
        // Square pixels, unless the display settings ask for smooth ones.
        small_.image.smooth = look_.output.sampling == render::Sampling::linear;
        auto last = window;
        last.hard = true, last.filtered = false;
        painter_.view(last);
        painter_.rectangle(Paint::sprite, &small_.image,
                           {static_cast<double>(at.x), static_cast<double>(at.y),
                            static_cast<double>(at.width), static_cast<double>(at.height)},
                           {1, 1, 1, 1}, Layer::open, {0, 1, 1, -1});
    }
}

void Stage::freeze() {
    const auto &at = shown_.at;
    if (output_.empty() || at.empty()) return;
    const int width = look_.native ? at.width : small_.image.width;
    const int height = look_.native ? at.height : small_.image.height;
    const Drawing drawing(painter_);
    painter_.resize(frozen_, width, height, 1);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, look_.native ? 0U : small_.framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frozen_.framebuffer);
    const int x = look_.native ? at.x : 0;
    const int y = look_.native ? output_.height - at.y - at.height : 0;
    glBlitFramebuffer(x, y, x + width, y + height, 0, 0, width, height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
}

void Stage::draw_frozen() {
    if (!frozen_.image.id) return;
    painter_.rectangle(Paint::sprite, &frozen_.image, painter_.view().shown, {1, 1, 1, 1},
                       Layer::open, {0, 1, 1, -1});
}

void Stage::draw_surroundings(const Image &picture) {
    const auto window = painter_.view();
    // Shrinking in two steps averages every pixel of the picture.
    const auto shrink = [&](Painter::Surface &to, const Image &from, Box source) {
        painter_.view({painter_.target(to), 0, 0, to.image.width, to.image.height,
                       all(to.image.width, to.image.height), false, false});
        auto soft = from;
        soft.smooth = !from.enhanced;
        painter_.rectangle(Paint::sprite, &soft, painter_.view().shown, {1, 1, 1, 1}, Layer::open,
                           source);
        painter_.finish(to);
    };
    painter_.resize(half_, 160, 120, 1);
    painter_.resize(tiny_, 40, 30, 1);
    shrink(half_, picture, {0, 0, 1, 1});
    shrink(tiny_, half_.image, {0, 1, 1, -1});
    painter_.view(window);
    // Covers the window without changing the picture's shape.
    const double wide = window.shown.width / window.shown.height * 3.0 / 4.0;
    const double part = std::min(1.0, 1.0 / wide);
    painter_.rectangle(Paint::blur, &tiny_.image, window.shown, {0.42F, 0.42F, 0.42F, 1},
                       Layer::open, {0, 0.5 + part / 2, 1, -part});
}

} // namespace mcr::hd

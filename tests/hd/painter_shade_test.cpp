#include "mcr/hd/painter.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// A car darkens pixel by pixel where the course is shaded, at every output
// size. The shade comes from the course mask, never from the car's own art.
namespace {

namespace hd = mcr::hd;

// The mask covers a piece of the course that starts away from zero and is not
// a power of two wide, as every course is. Its right half is shaded.
constexpr int left = 1000, top = 700, width = 148, height = 84;
constexpr float level = 20;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

struct Picture {
    int width{}, height{};
    std::vector<unsigned char> rgba;
    [[nodiscard]] int green(double x, double y) const { // from the left top corner, 0 to 1
        const auto column = static_cast<int>(x * width), row = height - 1 - static_cast<int>(y * height);
        return rgba[static_cast<std::size_t>((row * width + column) * 4 + 1)];
    }
};

Picture draw_car(hd::Painter &painter, const hd::Image &mask, const hd::Image *art, hd::Layer layer,
                 int scale, bool hard, bool filtered) {
    hd::Painter::Surface surface;
    painter.resize(surface, width * scale, height * scale, 1);
    painter.begin();
    painter.view({painter.target(surface), 0, 0, width * scale, height * scale,
                  {left, top, width, height}, hard, filtered});
    painter.clear({0, 0, 0, 1});
    painter.mask(&mask);
    const auto at = [&](double x, double y, float u, float v) {
        return painter.corner({x, y}, u, v, {1, 1, 1, 1}, level, art ? 1.0F : 0.0F);
    };
    painter.quad(hd::Paint::face, art,
                 {at(left, top, 0, 0), at(left + width, top, 3, 0),
                  at(left + width, top + height, 3, 2), at(left, top + height, 0, 2)}, layer);
    painter.mask(nullptr);
    painter.flush();
    Picture result{width * scale, height * scale, {}};
    result.rgba.resize(static_cast<std::size_t>(result.width * result.height * 4));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, result.width, result.height, GL_RGBA, GL_UNSIGNED_BYTE, result.rgba.data());
    painter.end();
    hd::Painter::release(surface);
    return result;
}

void run() {
    hd::Painter painter;
    std::vector<std::uint16_t> cells(static_cast<std::size_t>(width * height));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            cells[static_cast<std::size_t>(y * width + x)] = x < width / 2 ? 0x000F : 0x00FF;
    auto mask = painter.upload({hd::PixelFormat::rgba4, width, height, 1, std::as_bytes(std::span(cells)), false});
    mask.x = left, mask.y = top, mask.w = width, mask.h = height;
    const std::vector<std::uint32_t> white(16 * 16, 0xffffffffU);
    auto art = painter.upload({hd::PixelFormat::rgba8, 16, 16, 1, std::as_bytes(std::span(white)), true});

    struct Kind { const char *name; const hd::Image *art; double lit, shaded; };
    // Table rows of the original: textured faces use (level + 5) / 36 and row 5,
    // plain ones level / 32 and 5 / 32.
    for (const auto &kind : {Kind{"textured", &art, (level + 5) / 36.0, 10 / 36.0},
                             Kind{"plain", nullptr, level / 32.0, 5 / 32.0}}) {
        for (const auto &[scale, hard, filtered] : {std::tuple{1, true, false}, {1, true, true}, {2, false, false},
                                                    {2, false, true}, {3, false, true}}) {
            const auto name = std::string(kind.name) + " x" + std::to_string(scale) + (hard ? " whole pixels" : "") +
                              (filtered ? " filtered" : "");
            const auto near = [&](int value, double wanted) { return std::abs(value - wanted * 255.0) <= 2.0; };
            const auto car = draw_car(painter, mask, kind.art, hd::Layer::ground, scale, hard, filtered);
            for (const double y : {0.03, 0.31, 0.5, 0.77, 0.97}) {
                for (const double x : {0.02, 0.17, 0.33, 0.48})
                    check(near(car.green(x, y), kind.lit), name + ": darker in the light");
                for (const double x : {0.52, 0.68, 0.83, 0.98})
                    check(near(car.green(x, y), kind.shaded), name + ": lit in the shade");
                // One border, without a brighter or darker line along it.
                for (int column = 1; column < car.width; ++column)
                    check(car.green((column + 0.5) / car.width, y) <= car.green((column - 0.5) / car.width, y),
                          name + ": not one clean border");
            }
            const auto open = draw_car(painter, mask, kind.art, hd::Layer::open, scale, hard, filtered);
            check(near(open.green(0.8, 0.5), kind.lit), name + ": shaded without a course");
        }
    }
    hd::Painter::release(mask);
    hd::Painter::release(art);
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO) || !mcr::render::configure_native_gl()) {
        std::cerr << "SDL: " << SDL_GetError() << '\n';
        return 1;
    }
    auto *window = SDL_CreateWindow("painter shade test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    const auto context = window ? SDL_GL_CreateContext(window) : nullptr;
    int result = 1;
    std::string missing;
    if (!context) {
        std::cerr << "OpenGL: " << SDL_GetError() << '\n';
    } else if (!mcr::render::gl::load(&missing)) {
        std::cerr << "the driver has no " << missing << '\n';
    } else {
        try {
            run();
            result = 0;
        } catch (const std::exception &error) {
            std::cerr << "painter shade test failed: " << error.what() << '\n';
        }
    }
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

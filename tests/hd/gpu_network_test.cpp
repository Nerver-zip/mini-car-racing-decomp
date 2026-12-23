#include "mcr/hd/gpu_network.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

// The graphics card must make the picture that the processor makes.
namespace {

namespace hd = mcr::hd;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

hd::Raster sample(int width, int height) {
    hd::Raster result(width, height, 3);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (int c = 0; c < 3; ++c)
                result.at(x, y)[c] = static_cast<float>((x * 37 + y * 91 + c * 53 + x * y) % 256) / 255.0F;
    return result;
}

void compare(hd::GpuNetwork &graphics, hd::NetworkUse use, int width, int height) {
    const auto &network = hd::network_for(use);
    const auto picture = sample(width, height);
    const auto expected = hd::run_network(network, picture, hd::Workers(2));
    const auto made = graphics.run(network, picture);
    const auto name = std::to_string(width) + "x" + std::to_string(height);
    check(made.width == expected.width && made.height == expected.height, name + ": size");
    float most = 0;
    for (std::size_t i = 0; i < made.data.size(); ++i)
        most = std::max(most, std::abs(made.data[i] - std::clamp(expected.data[i], 0.0F, 1.0F)));
    std::cout << name << ": at most " << most * 255.0F << " of 255 apart\n";
    // Half a step is rounding, the rest comes from the 16-bit numbers between
    // layers. This noise makes the most of them: up to 3 steps.
    check(most * 255.0F < 4.0F, name + ": another picture");
}

void run() {
    for (const int at_once : {1, 2, 0}) {
        hd::GpuNetwork graphics(at_once);
        // A smaller picture after a larger one finds old numbers around it.
        for (const auto [width, height] : {std::pair{24, 18}, {17, 11}, {1, 1}})
            compare(graphics, hd::NetworkUse::surfaces, width, height);
        compare(graphics, hd::NetworkUse::nature, 9, 14);
        std::stop_source stop;
        stop.request_stop();
        check(graphics.run(hd::network_for(hd::NetworkUse::nature), sample(8, 8), stop.get_token())
                  .data.empty(),
              "went on after a stop");
    }
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO) || !mcr::render::configure_native_gl()) {
        std::cerr << "SDL: " << SDL_GetError() << '\n';
        return 1;
    }
    auto *window = SDL_CreateWindow("gpu network test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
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
            std::cerr << "gpu network test failed: " << error.what() << '\n';
        }
    }
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

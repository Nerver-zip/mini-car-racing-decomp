#pragma once

#include "mcr/hd/network.hpp"
#include "mcr/render/gl_api.hpp"

#include <array>
#include <stop_token>
#include <vector>

namespace mcr::hd {

// Runs networks on the graphics card with the OpenGL 3.3 that the game itself
// needs. The context it was created in must be current.
class GpuNetwork {
  public:
    // Each pass makes `at_once` times four channels, 1 or 2. Zero takes what
    // suits this graphics card. The result is the same. Throws
    // std::runtime_error if the driver cannot do it.
    explicit GpuNetwork(int at_once = 0);
    ~GpuNetwork();
    GpuNetwork(const GpuNetwork &) = delete;
    GpuNetwork &operator=(const GpuNetwork &) = delete;

    // As run_network(), in steps of 1/255.
    [[nodiscard]] Raster run(const Network &network, const Raster &rgb, std::stop_token stop = {});

  private:
    struct Prepared {
        const Network *network{};
        std::vector<GLuint> weights; // a buffer per pass
    };
    const Prepared &prepare(const Network &network);
    void resize(int width, int height, int scale);

    int at_once_;
    std::array<GLuint, 2> convolve_{}; // reading 1 and 16 slices
    GLuint finish_{}, arrays_{}, framebuffer_{}, input_{}, output_{};
    std::array<GLuint, 2> features_{};
    int width_{}, height_{}, scale_{};
    std::vector<Prepared> prepared_;
};

} // namespace mcr::hd

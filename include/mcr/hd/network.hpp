#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <stop_token>
#include <vector>

namespace mcr::hd {

// Interleaved floats, rows from the top. Colours are 0 to 1.
struct Raster {
    int width{}, height{}, channels{};
    std::vector<float> data;

    Raster() = default;
    Raster(int w, int h, int c, float value = 0)
        : width(w), height(h), channels(c),
          data(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) *
                   static_cast<std::size_t>(c),
               value) {}
    [[nodiscard]] float *at(int x, int y) noexcept {
        return data.data() + (static_cast<std::ptrdiff_t>(y) * width + x) * channels;
    }
    [[nodiscard]] const float *at(int x, int y) const noexcept {
        return data.data() + (static_cast<std::ptrdiff_t>(y) * width + x) * channels;
    }
};

// The "compact" network of Real-ESRGAN: a row of 3x3 convolutions whose
// result, four times as wide and high, is added to the repeated input pixels.
struct Network {
    struct Convolution {
        int in{}, out{};
        std::vector<float> weights; // [out][in][3][3]
        std::vector<float> bias;    // [out]
        std::vector<float> slope;   // [out] below zero; empty after the last one
    };
    int channels{}, scale{};
    std::vector<Convolution> layers;

    // Reads what third_party/real-esrgan/convert.py wrote. Throws
    // std::runtime_error for anything else.
    explicit Network(std::span<const std::byte> file);
};

enum class NetworkUse { surfaces, nature };
// The networks inside this program.
[[nodiscard]] const Network &network_for(NetworkUse use);

// Splits [0, count) between threads. Used by everything that prepares art.
class Workers {
  public:
    explicit Workers(unsigned threads) : threads_(threads ? threads : 1U) {}
    void rows(int count, const std::function<void(int first, int last)> &work) const;
    [[nodiscard]] unsigned threads() const noexcept { return threads_; }

  private:
    unsigned threads_;
};

// Runs a network on the processor. `rgb` has three channels. Stops early, with
// an empty result, when asked to.
[[nodiscard]] Raster run_network(const Network &network, const Raster &rgb, const Workers &workers,
                                 std::stop_token stop = {});

} // namespace mcr::hd

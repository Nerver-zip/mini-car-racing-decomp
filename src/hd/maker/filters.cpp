#include "mcr/hd/art_maker.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mcr::hd {
namespace {

// The source samples of every target sample and their weights. When a picture
// shrinks, the kernel grows with it, so that no source pixel is left out.
struct Taps {
    int count{};
    std::vector<int> at;
    std::vector<float> weight;
};

double kernel(Resample method, double x) {
    x = std::abs(x);
    switch (method) {
    case Resample::box: return x <= 0.5 ? 1 : 0;
    case Resample::bilinear: return std::max(0.0, 1 - x);
    case Resample::bicubic: // a = -0.5
        return x < 1 ? (1.5 * x - 2.5) * x * x + 1
                     : x < 2 ? ((-0.5 * x + 2.5) * x - 4) * x + 2 : 0;
    case Resample::lanczos: {
        if (x < 1e-9) return 1;
        if (x >= 3) return 0;
        const double p = std::numbers::pi * x;
        return 3 * std::sin(p) * std::sin(p / 3) / (p * p);
    }
    }
    return 0;
}

Taps taps(int from, int to, Resample method) {
    const double step = static_cast<double>(from) / to, wide = std::max(step, 1.0);
    const double reach = wide * (method == Resample::box        ? 0.5
                                 : method == Resample::bilinear ? 1
                                 : method == Resample::bicubic  ? 2
                                                                : 3);
    Taps result{static_cast<int>(std::ceil(reach)) * 2 + 1, {}, {}};
    for (int i = 0; i < to; ++i) {
        const double center = (i + 0.5) * step - 0.5;
        const int first = static_cast<int>(std::floor(center)) - result.count / 2;
        const auto start = result.weight.size();
        double sum = 0;
        for (int k = 0; k < result.count; ++k) {
            const int at = first + k;
            const double w = at < 0 || at >= from ? 0 : kernel(method, (at - center) / wide);
            result.at.push_back(std::clamp(at, 0, from - 1));
            result.weight.push_back(static_cast<float>(w));
            sum += w;
        }
        for (auto k = start; k < result.weight.size(); ++k)
            result.weight[k] = static_cast<float>(result.weight[k] / sum);
    }
    return result;
}

Raster apply(const Raster &from, const Taps &across, const Taps &down) {
    const int width = static_cast<int>(across.at.size()) / across.count;
    const int height = static_cast<int>(down.at.size()) / down.count;
    const int n = from.channels;
    Raster wide(width, from.height, n);
    for (int y = 0; y < from.height; ++y)
        for (int x = 0; x < width; ++x) {
            float *out = wide.at(x, y);
            const auto first = static_cast<std::size_t>(x * across.count);
            for (int k = 0; k < across.count; ++k) {
                const float w = across.weight[first + static_cast<std::size_t>(k)];
                if (w == 0) continue;
                const float *in = from.at(across.at[first + static_cast<std::size_t>(k)], y);
                for (int c = 0; c < n; ++c) out[c] += w * in[c];
            }
        }
    Raster result(width, height, n);
    for (int y = 0; y < height; ++y) {
        float *out = result.at(0, y);
        const auto first = static_cast<std::size_t>(y * down.count);
        for (int k = 0; k < down.count; ++k) {
            const float w = down.weight[first + static_cast<std::size_t>(k)];
            if (w == 0) continue;
            const float *in = wide.at(0, down.at[first + static_cast<std::size_t>(k)]);
            for (int i = 0; i < width * n; ++i) out[i] += w * in[i];
        }
    }
    return result;
}

} // namespace

Raster resample(const Raster &from, int width, int height, Resample method) {
    return apply(from, taps(from.width, width, method), taps(from.height, height, method));
}

Raster blurred(const Raster &from, float radius) {
    const int reach = static_cast<int>(std::ceil(radius * 3.5F));
    std::vector<float> bell;
    float sum = 0;
    for (int k = -reach; k <= reach; ++k) {
        const float x = static_cast<float>(k) / radius;
        sum += bell.emplace_back(std::exp(-0.5F * x * x));
    }
    for (auto &w : bell) w /= sum;
    const auto all = [&](int size) {
        Taps result{2 * reach + 1, {}, {}};
        for (int i = 0; i < size; ++i)
            for (int k = -reach; k <= reach; ++k) {
                result.at.push_back(std::clamp(i + k, 0, size - 1));
                result.weight.push_back(bell[static_cast<std::size_t>(k + reach)]);
            }
        return result;
    };
    return apply(from, all(from.width), all(from.height));
}

Raster grown_ground(const Raster &rgb) {
    const auto soft = blurred(rgb, 2.5F);
    Raster vote(rgb.width, rgb.height, 1);
    const auto ramp = [](float x) { return std::clamp(x, 0.0F, 1.0F); };
    constexpr float dark = 12.0F / 255.0F; // keeps shadows from voting
    for (std::size_t i = 0; i < vote.data.size(); ++i) {
        const float r = soft.data[3U * i], g = soft.data[3U * i + 1U], b = soft.data[3U * i + 2U];
        const float earthy = (g - b) / (std::max(r, g) + dark), red = (r - g) / (r + dark);
        vote.data[i] = ramp((earthy - 0.13F) / 0.10F) * ramp((0.42F - red) / 0.08F);
    }
    auto result = blurred(vote, 5);
    for (auto &v : result.data) v = ramp((v - 0.35F) / 0.3F);
    return result;
}

Raster noisy_ground(const Raster &rgb) {
    const int width = rgb.width, height = rgb.height;
    const auto ramp = [](float x) { return std::clamp(x, 0.0F, 1.0F); };
    Raster light(width, height, 1);
    for (std::size_t i = 0; i < light.data.size(); ++i)
        light.data[i] = (rgb.data[3U * i] + rgb.data[3U * i + 1U] + rgb.data[3U * i + 2U]) / 3.0F;
    const auto soft = blurred(light, 0.8F);
    // The finest detail as squares and sizes, and which way the light changes.
    Raster sums(width, height, 5);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const float fine = *light.at(x, y) - *soft.at(x, y);
            const float across = *soft.at(std::min(x + 1, width - 1), y) - *soft.at(std::max(x - 1, 0), y);
            const float down = *soft.at(x, std::min(y + 1, height - 1)) - *soft.at(x, std::max(y - 1, 0));
            float *out = sums.at(x, y);
            out[0] = fine * fine, out[1] = std::abs(fine);
            out[2] = across * across, out[3] = down * down, out[4] = across * down;
        }
    sums = blurred(sums, 4);
    Raster vote(width, height, 1);
    for (std::size_t i = 0; i < vote.data.size(); ++i) {
        const float *in = &sums.data[5U * i];
        const float strength = std::sqrt(std::max(0.0F, in[0]));
        const float spread = in[1] / (strength + 1.0F / 255.0F); // low where edges are rare
        const float turn = in[2] - in[3];
        const float direction = std::sqrt(turn * turn + 4 * in[4] * in[4]) / (in[2] + in[3] + 1e-5F);
        vote.data[i] = ramp((strength * 255.0F - 7) / 5) * ramp((spread - 0.60F) / 0.10F) *
                       ramp((0.88F - direction) / 0.10F);
    }
    auto result = blurred(vote, 6);
    for (auto &v : result.data) v = ramp((v - 0.65F) / 0.25F);
    return result;
}

} // namespace mcr::hd

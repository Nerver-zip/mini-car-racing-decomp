#include "mcr/hd/network.hpp"

#include "kernel.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace mcr::hd {
namespace embedded {
extern const unsigned char surfaces[], nature[];
extern const std::size_t surfaces_size, nature_size;
} // namespace embedded

namespace {

float half(unsigned bits) {
    const unsigned exponent = bits >> 10U & 31U, fraction = bits & 1023U;
    if (exponent == 31U) throw std::runtime_error("a network with a broken weight");
    const float size = exponent ? std::ldexp(1024.0F + static_cast<float>(fraction),
                                             static_cast<int>(exponent) - 25)
                                : std::ldexp(static_cast<float>(fraction), -24);
    return bits & 0x8000U ? -size : size;
}

struct Reader {
    std::span<const std::byte> rest;
    std::span<const std::byte> take(std::size_t size) {
        if (size > rest.size()) throw std::runtime_error("a network file that is cut off");
        const auto result = rest.first(size);
        rest = rest.subspan(size);
        return result;
    }
    int number() {
        std::uint32_t value = 0;
        const auto bytes = take(4);
        for (std::size_t i = 0; i < 4U; ++i)
            value |= std::to_integer<std::uint32_t>(bytes[i]) << 8U * i;
        return static_cast<int>(std::min(value, 0x7fffffffU));
    }
    std::vector<float> floats(int count) {
        const auto size = static_cast<std::size_t>(count);
        const auto bytes = take(2U * size);
        std::vector<float> result(size);
        for (std::size_t i = 0; i < size; ++i)
            result[i] = half(std::to_integer<unsigned>(bytes[2U * i]) |
                             std::to_integer<unsigned>(bytes[2U * i + 1U]) << 8U);
        return result;
    }
};

ConvolveRow fastest() {
#ifdef MCR_NETWORK_AVX2
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) return avx2::convolve_row;
#endif
    return baseline::convolve_row;
}

} // namespace

Network::Network(std::span<const std::byte> file) {
    Reader in{file};
    constexpr char magic[] = "MCRNET1\n";
    if (std::memcmp(in.take(8).data(), magic, 8) != 0) throw std::runtime_error("not a network");
    channels = in.number();
    const int inner = in.number();
    scale = in.number();
    if (channels < 16 || channels > 256 || channels % 16 != 0 || inner < 1 || inner > 256 ||
        scale < 1 || scale > 8 || 3 * scale * scale % 16 != 0) // rows of 16 values
        throw std::runtime_error("a network of an unknown shape");
    for (int i = 0; i < inner + 2; ++i) {
        const bool last = i == inner + 1;
        Convolution layer{i == 0 ? 3 : channels, last ? 3 * scale * scale : channels, {}, {}, {}};
        layer.weights = in.floats(layer.out * layer.in * 9);
        layer.bias = in.floats(layer.out);
        if (!last) layer.slope = in.floats(layer.out);
        layers.push_back(std::move(layer));
    }
    if (!in.rest.empty()) throw std::runtime_error("a network file with extra bytes");
}

const Network &network_for(NetworkUse use) {
    const auto open = [](const unsigned char *data, std::size_t size) {
        return Network(std::as_bytes(std::span(data, size)));
    };
    if (use == NetworkUse::surfaces) {
        static const auto network = open(embedded::surfaces, embedded::surfaces_size);
        return network;
    }
    static const auto network = open(embedded::nature, embedded::nature_size);
    return network;
}

void Workers::rows(int count, const std::function<void(int, int)> &work) const {
    const int parts = std::min(static_cast<int>(threads_), count);
    if (parts <= 1) {
        if (count > 0) work(0, count);
        return;
    }
    std::mutex lock;
    std::exception_ptr problem;
    const auto part = [&](int i) {
        try {
            work(static_cast<int>(static_cast<long long>(count) * i / parts),
                 static_cast<int>(static_cast<long long>(count) * (i + 1) / parts));
        } catch (...) {
            const std::scoped_lock held(lock);
            problem = std::current_exception();
        }
    };
    {
        std::vector<std::jthread> threads;
        for (int i = 1; i < parts; ++i) threads.emplace_back(part, i);
        part(0);
    }
    if (problem) std::rethrow_exception(problem);
}

Raster run_network(const Network &network, const Raster &rgb, const Workers &workers,
                   std::stop_token stop) {
    if (rgb.channels != 3) throw std::invalid_argument("a network needs RGB");
    static const auto convolve = fastest();
    const int width = rgb.width, height = rgb.height;
    // One spare pixel on every side, always zero.
    const auto padded = [&](int channels) { return Raster(width + 2, height + 2, channels); };
    Raster from = padded(3);
    for (int y = 0; y < height; ++y)
        std::copy_n(rgb.at(0, y), static_cast<std::size_t>(width) * 3U, from.at(1, y + 1));
    Raster to;
    std::vector<float> weights;
    for (const auto &layer : network.layers) {
        if (stop.stop_requested()) return {};
        if (to.channels != layer.out) to = padded(layer.out);
        const auto in = static_cast<std::size_t>(layer.in), out = static_cast<std::size_t>(layer.out);
        weights.resize(layer.weights.size());
        for (std::size_t o = 0; o < out; ++o)
            for (std::size_t i = 0; i < in; ++i)
                for (std::size_t t = 0; t < 9U; ++t)
                    weights[(o / 16U * 9U * in + t * in + i) * 16U + o % 16U] =
                        layer.weights[(o * in + i) * 9U + t];
        const Kernel kernel{layer.in, layer.out, weights.data(), layer.bias.data(),
                            layer.slope.empty() ? nullptr : layer.slope.data()};
        workers.rows(height, [&](int first, int last) {
            for (int y = first; y < last && !stop.stop_requested(); ++y) {
                const float *const rows[3]{from.at(0, y), from.at(0, y + 1), from.at(0, y + 2)};
                convolve(kernel, rows, to.at(1, y + 1), width);
            }
        });
        std::swap(from, to);
    }
    if (stop.stop_requested()) return {};
    const int scale = network.scale;
    Raster result(width * scale, height * scale, 3);
    workers.rows(result.height, [&](int first, int last) {
        for (int y = first; y < last; ++y)
            for (int x = 0; x < result.width; ++x) {
                const float *base = rgb.at(x / scale, y / scale);
                const float *more = from.at(x / scale + 1, y / scale + 1);
                const int within = y % scale * scale + x % scale;
                for (int c = 0; c < 3; ++c)
                    result.at(x, y)[c] = std::clamp(base[c] + more[c * scale * scale + within], 0.0F, 1.0F);
            }
    });
    return result;
}

} // namespace mcr::hd

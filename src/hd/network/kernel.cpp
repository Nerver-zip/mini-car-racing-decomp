// Compiled once for every processor, and once more with AVX2 and FMA as
// namespace mcr::hd::avx2. Keep library templates out: the linker could pick
// their AVX2 copy for the whole program.
#include "kernel.hpp"

#include <cstring>

#ifndef MCR_KERNEL
#define MCR_KERNEL baseline
#endif

namespace mcr::hd::MCR_KERNEL {
namespace {

typedef float Vector __attribute__((vector_size(32)));

inline Vector load(const float *from) {
    Vector v;
    std::memcpy(&v, from, sizeof v);
    return v;
}
inline void store(float *to, Vector v) { std::memcpy(to, &v, sizeof v); }

// 16 output channels of `Count` neighbouring pixels.
template <int Count>
inline void block(const Kernel &k, const float *weights, const float *const rows[3], float *to,
                  int first_out) {
    Vector low[Count], high[Count];
    for (int p = 0; p < Count; ++p)
        low[p] = load(k.bias + first_out), high[p] = load(k.bias + first_out + 8);
    for (int row = 0; row < 3; ++row) {
        const float *from = rows[row];
        // The three pixels of a row follow each other, and so do their weights.
        for (int i = 0; i < 3 * k.in; ++i, weights += 16) {
            const Vector a = load(weights), b = load(weights + 8);
            for (int p = 0; p < Count; ++p) {
                const float x = from[p * k.in + i];
                low[p] += a * x;
                high[p] += b * x;
            }
        }
    }
    for (int p = 0; p < Count; ++p) {
        float *const out = to + p * k.out + first_out;
        if (k.slope) {
            const Vector zero{};
            low[p] = low[p] < zero ? low[p] * load(k.slope + first_out) : low[p];
            high[p] = high[p] < zero ? high[p] * load(k.slope + first_out + 8) : high[p];
        }
        store(out, low[p]);
        store(out + 8, high[p]);
    }
}

} // namespace

void convolve_row(const Kernel &k, const float *const rows[3], float *to, int width) {
    constexpr int at_once = 6;
    for (int first = 0; first < k.out; first += 16) {
        const float *weights = k.weights + static_cast<std::ptrdiff_t>(first) * 9 * k.in;
        int x = 0;
        const auto step = [&](auto count) {
            const float *const here[3]{rows[0] + x * k.in, rows[1] + x * k.in, rows[2] + x * k.in};
            block<decltype(count)::value>(k, weights, here, to + x * k.out, first);
            x += decltype(count)::value;
        };
        struct Six { enum { value = at_once }; };
        struct One { enum { value = 1 }; };
        while (x + at_once <= width) step(Six{});
        while (x < width) step(One{});
    }
}

} // namespace mcr::hd::MCR_KERNEL

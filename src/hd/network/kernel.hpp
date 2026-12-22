#pragma once

#include <cstddef>

namespace mcr::hd {

// One layer of a network, prepared for convolve().
struct Kernel {
    int in{}, out{};             // out is a multiple of 16
    const float *weights{};      // [out / 16][tap][in][16]
    const float *bias{};         // [out]
    const float *slope{};        // [out], or null
};

// `rows` are the three input rows around each output pixel, with one spare
// pixel at both ends. Writes `width` pixels of `out` channels.
using ConvolveRow = void (*)(const Kernel &kernel, const float *const rows[3], float *to,
                             int width);

namespace baseline { void convolve_row(const Kernel &, const float *const[3], float *, int); }
#ifdef MCR_NETWORK_AVX2
namespace avx2 { void convolve_row(const Kernel &, const float *const[3], float *, int); }
#endif

} // namespace mcr::hd

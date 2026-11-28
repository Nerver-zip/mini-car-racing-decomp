#pragma once
#include <algorithm>
#include <cmath>

namespace mcr::audio {
// FUN_004429e0 (RVA 0x429e0) of the pinned executable fills table[1..255] with
// trunc(1000*log2(i/255)) hundredths of a decibel for IDirectSoundBuffer::
// SetVolume; table[0] is -10000. Returns the linear amplitude of an entry.
[[nodiscard]] inline float original_table_gain(unsigned index) noexcept {
    const double hundredths = index == 0U
        ? -10000.0
        : std::trunc(1000.0 * std::log2(std::min(index, 255U) / 255.0));
    return static_cast<float>(std::pow(10.0, hundredths / 2000.0));
}

// The streamed video soundtrack applies the 0..100 master once (0x443b50).
[[nodiscard]] inline float original_stream_gain(unsigned master) noexcept {
    master = std::min(master, 100U);
    return original_table_gain(master * 255U / 100U);
}

// A queued non-positional effect applies it twice: the request stores
// master*255/100 (0x443ea5) and the channel scales that by master/100 again
// (0x4431fd). Measured output at 100 and 50 agrees.
[[nodiscard]] inline float original_effect_gain(unsigned master) noexcept {
    master = std::min(master, 100U);
    return original_table_gain(master * 255U / 100U * master / 100U);
}
}  // namespace mcr::audio

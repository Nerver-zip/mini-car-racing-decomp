#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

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

// Race voices. The mixer update (0x444260) first runs every record through
// 0x4440d0, then the channel scales the result by master/100 and indexes the
// table with it (0x4431fd, 0x4432de, 0x4433d9). For a positional voice (one
// with world coordinates) 0x4440d0 also applies master/100, after distance
// attenuation, which is not modelled here: a source at a listener (the local
// player's car) is unattenuated. `level` is the record's volume byte: the
// SetVolume (0x443fc0) byte for loops and the barrier sound, or
// original_queued_level for other one-shots. There is no further mix trim.
[[nodiscard]] inline float original_race_voice_gain(unsigned level,
                                                    unsigned master,
                                                    bool positional) noexcept {
    level = std::min(level, 255U);
    master = std::min(master, 100U);
    if (positional) level = level * master / 100U;
    return original_table_gain(level * master / 100U);
}

// Distance fading of a positional voice (0x4440d0). Both points pass through
// 0x444690/0x4446f0 (turned by -pi/4, the second axis scaled by 0.6, 16.16);
// the level falls linearly to zero at 0x38000. The listener is the local
// driver. The master factor is applied by original_race_voice_gain.
[[nodiscard]] inline unsigned original_attenuated_level(
    unsigned level, float listener_x, float listener_y, float source_x,
    float source_y) noexcept {
    constexpr double half_root = 0.70710676908493042;
    const auto project = [](float x, float y, double& u, double& v) {
        u = std::trunc((x * half_root - y * half_root + 30.0) * 65536.0);
        v = std::trunc((-x * half_root - y * half_root + 30.0) * 65536.0 *
                       static_cast<double>(0.6F));
    };
    double lu{}, lv{}, su{}, sv{};
    project(listener_x, listener_y, lu, lv);
    project(source_x, source_y, su, sv);
    constexpr unsigned radius = 0x38000U;
    const double distance = std::trunc(std::hypot(lu - su, lv - sv));
    if (!(distance <= radius)) return 0U;
    return static_cast<unsigned>(
        (radius - static_cast<unsigned>(distance)) *
        static_cast<std::uint64_t>(std::min(level, 255U)) / radius);
}

// Volume byte stored by a queued one-shot (0x443ea5..0x443ecc).
[[nodiscard]] inline unsigned original_queued_level(unsigned master) noexcept {
    return std::min(master, 100U) * 255U / 100U;
}
}  // namespace mcr::audio

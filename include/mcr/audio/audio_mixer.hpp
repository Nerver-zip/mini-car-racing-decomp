#pragma once

#include "mcr/audio/audio_clip.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::audio {

// Deterministic portable mixer. Clips must outlive their active voices; caller
// synchronizes access with any device callback. Policy and interpolation are
// approximations until the original playback behavior has been captured.
class AudioMixer {
public:
    static constexpr std::size_t voice_count = 16U;
    struct Parameters {
        float gain{1.0F};
        float pan{}; // -1 left, +1 right
        float pitch{1.0F};
        int priority{};
        bool loop{};
    };
    explicit AudioMixer(std::uint32_t output_rate) noexcept : output_rate_(output_rate) {}
    // Returns the slot, or -1 if the clip/parameters are invalid or every
    // active voice has higher priority or is an equal-priority loop.
    // Equal-priority one-shots are replaced oldest first.
    int play(const AudioClip& clip, Parameters parameters) noexcept;
    bool update(std::size_t slot, Parameters parameters) noexcept;
    void stop(std::size_t slot) noexcept;
    void clear() noexcept;
    // Interleaved stereo float output; replaces all samples without allocating.
    void mix(std::span<float> output) noexcept;
private:
    struct Voice {
        const AudioClip* clip{};
        Parameters params{};
        double position{};
        std::uint64_t sequence{};
    };
    std::uint32_t output_rate_{};
    std::uint64_t sequence_{};
    std::array<Voice, voice_count> voices_{};
};
} // namespace mcr::audio

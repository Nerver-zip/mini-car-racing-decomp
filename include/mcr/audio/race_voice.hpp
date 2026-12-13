#pragma once

// Race voice policy (MCR-13 round 17). Portable: no SDL, no filesystem. The native race viewer
// builds the mixer parameters of its one-shots and vehicle loops here, and
// the offline playback tests (tests/audio/combat_audio_playback_test.cpp) use the same functions, so
// the gain, positional flag and loop flag they check are the ones the viewer passes to the mixer.

#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/sound_event.hpp"
#include "mcr/audio/race_audio_controls.hpp"

#include <array>
#include <optional>
#include <span>

namespace mcr::audio {

// Defaults for requests without explicit coordinates. A supplied position always
// takes precedence, including for keys shared by several game modes.
[[nodiscard]] bool is_positional_race_sound(SoundId id) noexcept;

struct RaceOneShotVoice {
    bool positional{};
    AudioMixer::Parameters parameters{};
};

// Mixer parameters for a one-shot queued with `volume` (the record's SetVolume byte) at the
// master volume 0..100. One-shots play once (no loop) at priority 0.
[[nodiscard]] RaceOneShotVoice race_one_shot_voice(
    SoundId id, unsigned volume, unsigned master,
    std::optional<std::array<float, 2>> source = std::nullopt,
    std::array<float, 2> listener = {}) noexcept;

// Mixer parameters for the persistent hazard loop 417 (FUN_0040c280). The loop record is at the
// car, which is the listener, so it is unattenuated at the SetVolume byte 255. Priority 1 and
// looping: the mixer keeps it until the caller stops its slot.
[[nodiscard]] AudioMixer::Parameters race_hazard_loop(unsigned master) noexcept;

// FUN_0040c150 binds the five records by resource key, independently of
// preload order. FUN_0040c280 updates each driver's own records.
struct RaceLoopVoice {
    SoundId id;
    bool active;
    AudioMixer::Parameters parameters;
};
using RaceVehicleLoops = std::array<RaceLoopVoice, 5>;
[[nodiscard]] RaceVehicleLoops race_vehicle_loops(
    const RaceLoopOutputs& controls, bool hazard, unsigned master,
    std::array<float, 2> listener, std::array<float, 2> source, bool local) noexcept;

// Native headroom policy. Pass only opponents, in race_vehicle_loops order.
void balance_opponent_loops(std::span<RaceVehicleLoops> opponents) noexcept;

} // namespace mcr::audio

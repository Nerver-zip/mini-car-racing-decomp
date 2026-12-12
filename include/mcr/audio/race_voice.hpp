#pragma once

// Race voice policy (MCR-13 round 17). Portable: no SDL, no filesystem. The native race viewer
// builds the mixer parameters of its one-shots and of the persistent hazard loop 417 here, and
// the offline playback tests (tests/combat_audio_playback_test.cpp) use the same functions, so
// the gain, positional flag and loop flag they check are the ones the viewer passes to the mixer.

#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/sound_event.hpp"

namespace mcr::audio {

// Whether a one-shot is a positional voice (its gain follows the world coordinates of the
// source, through original_race_voice_gain with positional = true). Countdown, green, finish,
// flag pickup and the terrain impacts carry no coordinates and are not in this list.
[[nodiscard]] bool is_positional_race_sound(SoundId id) noexcept;

struct RaceOneShotVoice {
    bool positional{};
    AudioMixer::Parameters parameters{};
};

// Mixer parameters for a one-shot queued with `volume` (the record's SetVolume byte) at the
// master volume 0..100. One-shots play once (no loop) at priority 0.
[[nodiscard]] RaceOneShotVoice race_one_shot_voice(SoundId id, unsigned volume,
                                                   unsigned master) noexcept;

// Mixer parameters for the persistent hazard loop 417 (FUN_0040c280). The loop record is at the
// car, which is the listener, so it is unattenuated at the SetVolume byte 255. Priority 1 and
// looping: the mixer keeps it until the caller stops its slot.
[[nodiscard]] AudioMixer::Parameters race_hazard_loop(unsigned master) noexcept;

} // namespace mcr::audio

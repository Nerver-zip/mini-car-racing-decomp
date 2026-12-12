#include "mcr/audio/race_voice.hpp"

#include "mcr/audio/original_volume.hpp"

namespace mcr::audio {

bool is_positional_race_sound(SoundId id) noexcept {
    switch (id) {
    case SoundId::barrier:
    case SoundId::segment_tracked:
    case SoundId::destruction:
    case SoundId::jumpjet:
    case SoundId::oil:
    case SoundId::glue:
    case SoundId::versus_pickup:
    case SoundId::ammo_pickup:
    case SoundId::armor_pickup:
    case SoundId::pickup_spawn:
    case SoundId::shield_block:
    case SoundId::mine_drop:
    case SoundId::mine_explode:
    case SoundId::oil_drop:
    case SoundId::glue_drop:
    case SoundId::empty_weapon:
        return true;
    default:
        return false;
    }
}

RaceOneShotVoice race_one_shot_voice(SoundId id, unsigned volume, unsigned master) noexcept {
    RaceOneShotVoice voice;
    voice.positional = is_positional_race_sound(id);
    voice.parameters.gain = original_race_voice_gain(volume, master, voice.positional);
    return voice;
}

AudioMixer::Parameters race_hazard_loop(unsigned master) noexcept {
    AudioMixer::Parameters parameters;
    parameters.gain = original_race_voice_gain(255U, master, true);
    parameters.priority = 1;
    parameters.loop = true;
    return parameters;
}

} // namespace mcr::audio

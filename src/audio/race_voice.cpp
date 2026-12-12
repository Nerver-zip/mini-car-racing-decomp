#include "mcr/audio/race_voice.hpp"

#include "mcr/audio/original_volume.hpp"

#include <algorithm>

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

RaceOneShotVoice race_one_shot_voice(
    SoundId id, unsigned volume, unsigned master,
    std::optional<std::array<float, 2>> source, std::array<float, 2> listener) noexcept {
    RaceOneShotVoice voice;
    voice.positional = source.has_value() || is_positional_race_sound(id);
    // The audio callback can consume samples before the next simulation tick.
    if (source)
        volume = original_attenuated_level(volume, listener[0], listener[1],
                                           (*source)[0], (*source)[1]);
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

RaceVehicleLoops race_vehicle_loops(
    const RaceLoopOutputs& controls, bool hazard, unsigned master,
    std::array<float, 2> listener, std::array<float, 2> source, bool local) noexcept {
    const auto voice = [&](SoundId id, bool active, unsigned level, float pitch = 1.0F) {
        if (active && !local)
            level = original_attenuated_level(level, listener[0], listener[1], source[0], source[1]);
        AudioMixer::Parameters p;
        p.pitch = pitch;
        p.loop = true;
        // Native 16-voice policy: keep local loops and one-shots audible,
        // then favour the loudest remote records. Skip out-of-range loops.
        p.priority = local ? 1 : static_cast<int>(level) - 256;
        active = active && level != 0U;
        if (active) p.gain = original_race_voice_gain(level, master, true);
        return RaceLoopVoice{id, active, p};
    };
    return {voice(SoundId::engine_loop, controls.engine_active, controls.engine_volume,
                  controls.engine_frequency / 22050.0F),
            voice(SoundId::skid_loop, controls.skid_active, controls.skid_volume),
            voice(SoundId::nitro_loop, controls.nitro_active, 255U),
            voice(SoundId::emp_loop, controls.emp_active, 255U),
            local ? RaceLoopVoice{SoundId::hazard_loop, hazard, race_hazard_loop(master)}
                  : voice(SoundId::hazard_loop, hazard, 255U)};
}

void balance_opponent_loops(std::span<RaceVehicleLoops> opponents) noexcept {
    if (opponents.size() < 2) return;
    // The grid can start seven copies of the same PCM in phase. Share
    // the loudest opponent's gain between them, preserving distance ratios.
    // Local loops and single opponents retain their original level.
    for (std::size_t i = 0; i < opponents.front().size(); ++i) {
        float sum = 0, peak = 0;
        for (const auto& car : opponents) {
            if (!car[i].active) continue;
            sum += car[i].parameters.gain;
            peak = std::max(peak, car[i].parameters.gain);
        }
        if (sum <= peak) continue;
        for (auto& car : opponents)
            if (car[i].active) car[i].parameters.gain *= peak / sum;
    }
}

} // namespace mcr::audio

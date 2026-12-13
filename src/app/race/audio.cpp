#include "audio.hpp"

#include "mcr/audio/combat_cues.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/audio/sound_event.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string_view>

namespace mcr::app::race {

namespace {

std::uint64_t clip_ticks(const audio::AudioClip &clip) {
    const std::uint64_t frames = clip.channels ? clip.samples.size() / clip.channels : 0U;
    return clip.sample_rate ? (frames * 120U + clip.sample_rate - 1U) / clip.sample_rate : 0U;
}

} // namespace

RaceAudio::RaceAudio(DatFile &dat, const Options &options) : master_volume(options.master_volume) {
    const char *audio_env = std::getenv("MCR_AUDIO");
    const bool audio_enabled = options.drive_mode && !options.no_audio &&
                               !(audio_env && std::string_view(audio_env) == "0");
    if (audio_enabled) {
        const auto preload = [&](audio::SoundId id) {
            if (sound_clips.contains(id)) return;
            const auto key = static_cast<std::size_t>(id);
            try {
                const auto bytes = dat.read(key, 8U * 1024U * 1024U, "race audio");
                sound_clips.emplace(id, audio::decode_original_pcm_u8(bytes));
            } catch (const std::exception &error) {
                std::cerr << "audio resource " << key << ": " << error.what() << '\n';
            }
        };
        for (const auto key :
             {360, 361, 364, 366, 368, 411, 413, 363, 422, 419, 420, 423, 424, 416, 408,
              409, 410, 412, 414, 398, 379, 383, 395, 401, 405, 381, 396, 399, 403, 406})
            preload(static_cast<audio::SoundId>(key));
        for (const auto key : audio::combat_playable_keys())
            preload(static_cast<audio::SoundId>(key));
        for (const auto &loop : audio::race_vehicle_loops({}, false, 0, {}, {}, true))
            preload(loop.id);
        sound_backend = std::make_unique<platform::SdlAudioBackend>();
        if (!sound_backend->available())
            std::cerr << "audio unavailable: " << SDL_GetError() << '\n';
    }
    if (const char *log_path = std::getenv("MCR_AUDIO_EVENT_LOG"); log_path && *log_path) {
        sound_log.open(log_path);
        if (!sound_log)
            std::cerr << "could not open audio event log\n";
        else
            sound_log << "tick,id,resource\n";
    }
    if (const char *path = std::getenv("MCR_AUDIO_LOOP_LOG"); path && *path) {
        loop_log.open(path);
        if (loop_log)
            loop_log << "tick,engine_active,engine_hz,engine_volume,skid_active,skid_volume,slip,"
                        "grounded\n";
        else
            std::cerr << "could not open audio loop log\n";
    }
}

bool RaceAudio::available() const { return sound_backend && sound_backend->available(); }

void RaceAudio::reset() {
    driver_audio = {};
    if (sound_backend) sound_backend->clear();
    placed = {};
    records.clear();
}

void RaceAudio::suspend() {
    if (sound_backend) sound_backend->suspend();
}

void RaceAudio::resume() {
    if (sound_backend) sound_backend->resume();
}

// `level` overrides the queued volume byte (the barrier, spark and tracked segment sounds).
void RaceAudio::play_sound(audio::SoundId id, std::uint64_t tick, std::optional<unsigned> level,
                           std::optional<std::array<float, 2U>> source) {
    const auto key = static_cast<std::size_t>(id);
    if (sound_log) sound_log << tick << ',' << key << ',' << key << std::endl;
    const auto found = sound_clips.find(id);
    if (sound_backend && found != sound_clips.end()) {
        const auto &clip = found->second;
        // FUN_00443e10: a full queue returns -1 and the request is dropped.
        const auto handle = records.enqueue(tick + clip_ticks(clip));
        if (handle < 0) return;
        // FUN_00443fc0: the request's volume byte is stored on its record.
        records.set_volume(handle, level.value_or(audio::original_queued_level(master_volume)));
        const auto volume = records.volume(handle).value_or(0U);
        // Countdown, green, Time Trial finish and flag requests carry no coordinates
        // (audio::race_one_shot_voice).
        const auto voice = audio::race_one_shot_voice(id, volume, master_volume, source, listener);
        // A silent remote request must not evict an audible car.
        if (source && voice.parameters.gain <= audio::original_table_gain(0U)) {
            records.release(handle);
            return;
        }
        const bool positional = voice.positional;
        const int slot = sound_backend->play(clip, voice.parameters);
        if (slot >= 0) {
            placed[static_cast<std::size_t>(slot)] = {source ? (*source)[0] : listener[0],
                                                      source ? (*source)[1] : listener[1], volume,
                                                      positional};
        } else {
            // No mixer voice: nothing plays, so the record is not kept.
            records.release(handle);
        }
    }
}

// Cue events resolve through the MCR-13 table; unwired cues are silent.
// Terrain impacts resolve through their expiry reason (simulation::sound_for_cue_event).
// The SetVolume byte of a spark or tracked-segment event is the record's volume.
void RaceAudio::play_cues(std::span<const simulation::CombatCueEvent> events) {
    simulation::route_cue_events_with_volume(
        events,
        [&](audio::SoundId id, std::uint64_t tick, std::optional<std::array<float, 2U>> source,
            std::optional<std::uint8_t> volume) {
            play_sound(id, tick, volume ? std::optional<unsigned>(*volume) : std::nullopt, source);
        });
}

audio::RaceVehicleLoops RaceAudio::vehicle_loops(std::size_t driver,
                                                 const simulation::OriginalVehicleState &state,
                                                 std::size_t model, float nominal_speed) {
    auto &car_audio = driver_audio.at(driver);
    car_audio.hazard.observe(state.car_active, state.hazard_cooldown);
    const auto attrs = simulation::original_vehicle_attributes(model);
    const int base = attrs ? static_cast<int>(attrs->engine_pitch_parameter * 441.0F) : 30870;
    const auto output = car_audio.controls.step(
        {state.vel_x, state.vel_y, state.ctrl_throttle_target, nominal_speed, state.slip_ratio,
         base, state.car_active, state.contact_state != simulation::GroundContactState::airborne,
         state.booster_timer > 0, state.emp.mask != 0U});
    if (driver == 0 && loop_log.is_open())
        loop_log << (state.tick ? state.tick - 1U : 0U) << ',' << output.engine_active << ','
                 << output.engine_frequency << ',' << static_cast<unsigned>(output.engine_volume)
                 << ',' << output.skid_active << ',' << static_cast<unsigned>(output.skid_volume)
                 << ',' << state.slip_ratio << ','
                 << (state.contact_state != simulation::GroundContactState::airborne) << '\n';
    const std::array source{static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
    return audio::race_vehicle_loops(output, car_audio.hazard.playing(), master_volume, listener,
                                     source, driver == 0);
}

void RaceAudio::update_audio_loops(std::size_t driver, const audio::RaceVehicleLoops &loops) {
    for (const auto &loop : loops) {
        const auto current = std::find_if(placed.begin(), placed.end(), [&](const auto &slot) {
            return slot.driver == driver && slot.loop == loop.id;
        });
        if (current != placed.end()) {
            const auto slot = static_cast<int>(current - placed.begin());
            if (loop.active && sound_backend->update(slot, loop.parameters)) continue;
            sound_backend->stop(slot);
            *current = {};
        }
        if (!loop.active) continue;
        const auto clip = sound_clips.find(loop.id);
        if (clip == sound_clips.end()) continue;
        const int slot = sound_backend->play(clip->second, loop.parameters);
        if (slot >= 0) placed[static_cast<std::size_t>(slot)] = {.driver = driver, .loop = loop.id};
    }
}

void RaceAudio::update_listener(const simulation::OriginalVehicleState &state) {
    listener = {static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
    for (std::size_t slot = 0U; slot < placed.size(); ++slot) {
        auto &voice = placed[slot];
        if (!voice.active || !sound_backend) continue;
        audio::AudioMixer::Parameters p;
        p.gain = audio::original_race_voice_gain(
            audio::original_attenuated_level(voice.level, listener[0], listener[1], voice.x,
                                             voice.y),
            master_volume, true);
        voice.active = sound_backend->update(static_cast<int>(slot), p);
    }
}

void RaceAudio::update_vehicles(Vehicle driver, std::span<const Vehicle> opponents) {
    const auto &state = *driver.state;
    const auto local = vehicle_loops(0, state, driver.model, driver.nominal_speed);
    if (available()) {
        update_audio_loops(0, local);
        std::array<audio::RaceVehicleLoops, 7> remote{};
        std::size_t count = 0;
        for (const auto &other : opponents) {
            remote[count] =
                vehicle_loops(count + 1U, *other.state, other.model, other.nominal_speed);
            ++count;
        }
        audio::balance_opponent_loops(std::span(remote).first(count));
        for (std::size_t i = 0; i < count; ++i) update_audio_loops(i + 1U, remote[i]);
    }
    const auto sound_tick = state.tick ? state.tick - 1U : 0U;
    records.release_finished(sound_tick);
    if (state.fun_shield_block_position)
        play_sound(audio::SoundId::shield_block, state.tick ? state.tick - 1U : 0U, std::nullopt,
                   state.fun_shield_block_position);
    if (state.barrier_sound_this_tick)
        play_sound(audio::SoundId::barrier, state.tick ? state.tick - 1U : 0U,
                   state.barrier_sound_level);
    for (std::size_t i = 0; i < state.hazard_sound_count; ++i)
        play_sound(state.hazard_sounds_this_tick[i], state.tick ? state.tick - 1U : 0U);
}

} // namespace mcr::app::race

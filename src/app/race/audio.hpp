#pragma once

#include "options.hpp"
#include "race/assets/dat.hpp"

#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/audio_mixer.hpp"
#include "mcr/audio/race_audio_controls.hpp"
#include "mcr/audio/race_voice.hpp"
#include "mcr/audio/sound_record_queue.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <span>

namespace mcr::app::race {

// Race-local voice ownership, event order and optional diagnostic logs.
// Callers supply vehicle inputs without depending on clips or mixer slots.
class RaceAudio {
  public:
    RaceAudio(DatFile &dat, const Options &options);
    void reset();
    void suspend();
    void resume();

    void play_sound(audio::SoundId id, std::uint64_t tick,
                    std::optional<unsigned> level = std::nullopt,
                    std::optional<std::array<float, 2U>> source = std::nullopt);
    void play_cues(std::span<const simulation::CombatCueEvent> events);
    void update_listener(const simulation::OriginalVehicleState &state);

    struct Vehicle {
        const simulation::OriginalVehicleState *state;
        std::size_t model;
        float nominal_speed;
    };
    [[nodiscard]] bool available() const;
    void update_vehicles(Vehicle local, std::span<const Vehicle> opponents);

  private:
    const unsigned master_volume;
    // Declare clips before the device so its callback is stopped before clip
    // storage is released. Only the statically mapped effects are preloaded.
    std::map<audio::SoundId, audio::AudioClip> sound_clips;
    std::unique_ptr<platform::SdlAudioBackend> sound_backend;
    std::ofstream sound_log;
    // Positional one-shots keep their source and fade with the car's distance.
    struct RaceVoiceSlot {
        float x{}, y{};
        unsigned level{};
        bool active{};
        // A mixer slot can be reassigned under load. Keep ownership on
        // the slot so the old driver cannot stop or retune the new voice.
        std::size_t driver{};
        audio::SoundId loop{};
    };
    std::array<RaceVoiceSlot, audio::AudioMixer::voice_count> placed{};
    std::array<float, 2U> listener{};
    // Live sound records (FUN_00443e10 queue, 100 records). A one-shot is released when its
    // clip has played out; the release tick is an inference (see SoundRecordQueue).
    audio::SoundRecordQueue records;

    struct DriverAudio {
        audio::RaceAudioControls controls;
        simulation::HazardLoopPresenter hazard;
    };
    std::array<DriverAudio, 8> driver_audio{};
    std::ofstream loop_log;

    audio::RaceVehicleLoops vehicle_loops(std::size_t driver,
                                          const simulation::OriginalVehicleState &state,
                                          std::size_t model, float nominal_speed);
    void update_audio_loops(std::size_t driver, const audio::RaceVehicleLoops &loops);
};

} // namespace mcr::app::race

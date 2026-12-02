#pragma once
#include "mcr/audio/audio_mixer.hpp"
#include <SDL3/SDL_audio.h>

namespace mcr::platform {
class SdlAudioBackend {
public:
    SdlAudioBackend() noexcept;
    ~SdlAudioBackend();
    SdlAudioBackend(const SdlAudioBackend&) = delete;
    SdlAudioBackend& operator=(const SdlAudioBackend&) = delete;
    [[nodiscard]] bool available() const noexcept { return stream_ != nullptr; }
    int play(const audio::AudioClip& clip, audio::AudioMixer::Parameters params) noexcept;
    bool update(int slot, audio::AudioMixer::Parameters params) noexcept;
    void stop(int slot) noexcept;
    void clear() noexcept;
    // Freeze or continue every voice in place (the original stops all playing
    // channels while its pause box is open, FUN_004436b0/00443720).
    void suspend() noexcept;
    void resume() noexcept;
private:
    static void SDLCALL callback(void* userdata, SDL_AudioStream* stream,
                                 int additional, int total);
    audio::AudioMixer mixer_{48000U};
    SDL_AudioStream* stream_{};
    bool audio_initialized_{};
};
} // namespace mcr::platform

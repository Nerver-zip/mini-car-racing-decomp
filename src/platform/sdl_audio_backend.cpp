#include "mcr/platform/sdl_audio_backend.hpp"
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <array>
#include <span>

namespace mcr::platform {
SdlAudioBackend::SdlAudioBackend() noexcept {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    audio_initialized_ = true;
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 48000};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                                        &spec, callback, this);
    if (stream_ && !SDL_ResumeAudioStreamDevice(stream_)) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
}
SdlAudioBackend::~SdlAudioBackend() {
    if (stream_) SDL_DestroyAudioStream(stream_);
    if (audio_initialized_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
int SdlAudioBackend::play(const audio::AudioClip& clip,
                           audio::AudioMixer::Parameters params) noexcept {
    if (!stream_ || !SDL_LockAudioStream(stream_)) return -1;
    const int slot = mixer_.play(clip, params);
    SDL_UnlockAudioStream(stream_);
    return slot;
}
bool SdlAudioBackend::update(int slot, audio::AudioMixer::Parameters params) noexcept {
    if (!stream_ || slot < 0 || !SDL_LockAudioStream(stream_)) return false;
    const bool ok = mixer_.update(static_cast<std::size_t>(slot), params);
    SDL_UnlockAudioStream(stream_);
    return ok;
}
void SdlAudioBackend::stop(int slot) noexcept {
    if (!stream_ || slot < 0 || !SDL_LockAudioStream(stream_)) return;
    mixer_.stop(static_cast<std::size_t>(slot));
    SDL_UnlockAudioStream(stream_);
}
void SdlAudioBackend::clear() noexcept {
    if (!stream_ || !SDL_LockAudioStream(stream_)) return;
    mixer_.clear();
    SDL_UnlockAudioStream(stream_);
    SDL_ClearAudioStream(stream_);
}
void SdlAudioBackend::suspend() noexcept {
    if (stream_) SDL_PauseAudioStreamDevice(stream_);
}
void SdlAudioBackend::resume() noexcept {
    if (stream_) SDL_ResumeAudioStreamDevice(stream_);
}
void SDLCALL SdlAudioBackend::callback(void* userdata, SDL_AudioStream* stream,
                                       int additional, int /*total*/) {
    auto& self = *static_cast<SdlAudioBackend*>(userdata);
    std::array<float, 1024U> buffer{};
    // Bound work per callback; SDL can request more on the next callback.
    int remaining = std::clamp(additional, 0, 65536);
    remaining -= remaining % static_cast<int>(2U * sizeof(float));
    while (remaining > 0) {
        const int bytes = std::min(remaining, static_cast<int>(sizeof(buffer)));
        self.mixer_.mix(std::span<float>(buffer.data(), static_cast<std::size_t>(bytes) / sizeof(float)));
        if (!SDL_PutAudioStreamData(stream, buffer.data(), bytes)) break;
        remaining -= bytes;
    }
}
} // namespace mcr::platform

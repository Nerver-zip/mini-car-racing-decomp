#include "mcr/platform/sdl_audio_backend.hpp"
#include <SDL3/SDL_timer.h>
#include <string_view>

int main(int argc, char** argv) {
    const bool expect_failure = argc > 1 && std::string_view(argv[1]) == "fail";
    mcr::audio::AudioClip clip{22050U, 1U, {0.0F, 0.5F, -0.5F, 0.0F}};
    mcr::platform::SdlAudioBackend backend;
    if (expect_failure) return backend.available() ? 1 : 0;
    if (!backend.available() || backend.play(clip, {}) < 0) return 1;
    SDL_Delay(40);
    backend.clear();
    return 0;
}

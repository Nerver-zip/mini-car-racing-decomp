#pragma once

#include "mcr/app/intro_playback.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "screen.hpp"

#include <cstdint>
#include <filesystem>

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::frontend {

// Play the canonical DAT 359 Championship terminal sequence through the same
// frame, clock, input, and soundtrack path used for the startup media.
[[nodiscard]] IntroEnd play_native_championship_ending(Screen &screen,
                                                       platform::SdlAudioBackend &audio_backend,
                                                       const std::filesystem::path &dat_path,
                                                       std::uint8_t volume,
                                                       const RuntimeEnhancements *runtime = nullptr,
                                                       mcr::platform::SdlGamepads *gamepads = nullptr);

} // namespace mcr::app::frontend

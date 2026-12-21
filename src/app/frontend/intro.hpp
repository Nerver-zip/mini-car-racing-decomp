#pragma once

#include "mcr/app/intro_playback.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "screen.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::frontend {

[[nodiscard]] IntroEnd
play_native_intro(Screen &screen, platform::SdlAudioBackend &audio_backend,
                  std::span<const std::byte> media, const formats::MsdContainer &container,
                  std::uint8_t volume, const std::optional<std::filesystem::path> &single_capture,
                  const std::optional<std::filesystem::path> &capture_sequence_directory,
                  std::size_t &capture_sequence_index,
                  const RuntimeEnhancements *runtime = nullptr,
                  mcr::platform::SdlGamepads *gamepads = nullptr);

} // namespace mcr::app::frontend

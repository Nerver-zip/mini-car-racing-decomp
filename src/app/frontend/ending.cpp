#include "ending.hpp"

#include "assets.hpp"
#include "intro.hpp"

#include "mcr/app/championship_ending.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <variant>

namespace mcr::app::frontend {
namespace {

constexpr std::size_t maximum_media_size = 128U * 1024U * 1024U;
} // namespace

IntroEnd play_native_championship_ending(Screen &screen,
                                         platform::SdlAudioBackend &audio_backend,
                                         const std::filesystem::path &dat_path,
                                         std::uint8_t volume,
                                         const RuntimeEnhancements *runtime,
                                         platform::SdlGamepads *gamepads) {
    auto media = load_dat_resource(dat_path, championship_ending_resource_id, maximum_media_size);
    auto parsed = formats::parse_msd_container(media);
    auto *container = std::get_if<formats::MsdContainer>(&parsed);
    if (container == nullptr || container->chunks.empty())
        throw std::runtime_error("Championship media resource 359 has invalid MSD0 framing");
    if (!valid_championship_movie(container->header))
        throw std::runtime_error("Championship media resource 359 has unexpected dimensions or timing");

    std::size_t sequence_index = 0U;
    return play_native_intro(screen, audio_backend, media, *container, volume, std::nullopt,
                             std::nullopt, sequence_index, runtime, gamepads);
}

} // namespace mcr::app::frontend
